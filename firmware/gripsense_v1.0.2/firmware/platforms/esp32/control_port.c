/** @file motion_port.c
 * @brief Dual GPTimer step scheduling, NC limits, persisted axis settings and control ownership.
 * The control task alone arms moves; the ISR owns emitted step counts under a spinlock.
 */
#include "motion.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "motion_internal.h"
#include "servo.h"
#include "inputs.h"
#include "net.h"
#include "pick.h"
#define AXES 2U
#define COILS 4U
#define PHASES 8U
#define COMMAND_BYTES 64U
#define COMMAND_DEPTH 8U
#define TIMER_TICK_US 100U
#define LIMIT_HIGH_SAMPLES 5U
#define MAX_SWITCH_WINDOW_MM 3.0
#define START_US 1200U
#define FASTEST_US 900U
#define SLOW_HOME_US 2400U
#define RAMP_US 5U
#define DEBOUNCE_US INT64_C(5000)
#define JOG_MAX_MM 5.0
#define TRAVEL_FACTOR 1.3
#define SETTINGS_VERSION 1U
#define MAX_STEPS_MM 10000.0
#define MAX_INTERVAL_US 10000U
#define CONTROL_STACK_BYTES 6144U
#define INPUT_STACK_BYTES 2048U
#define TASK_PRIORITY 5U

typedef enum { HOME_NONE, HOME_RELEASE, HOME_SEEK, HOME_QUALIFY, HOME_SERVO } home_phase_t;
static const char *TAG = "motion";
static QueueHandle_t commands;
static TaskHandle_t control_task;
static bool ready;
static bool homing;
static unsigned int home_axis;
static home_phase_t home_phase;
static int64_t home_deadline_us;
static const char *state_name = "STOPPED";
static char last_error[64] = "none";
static motion_snapshot_t published_status = {.state="STOPPED",.error="initializing"};
static bool maximum_pending[AXES];
static bool maximum_seeking[AXES];
static int64_t maximum_deadline_us[AXES];
static void publish_status(void);
static pick_t pick;
static char pick_uid[32];
static bool pick_dispatch;
static bool blocked_timing;
static uint64_t blocked_since_us, pick_timeout_us;
typedef struct { double box_w, squeeze, place_h; } pick_settings_t;
static pick_settings_t pick_settings={60.0,2.0,0.0};

/* Persist only finite mechanically bounded values; reject corrupt stored blobs. */
static bool pick_settings_valid(const pick_settings_t *s)
{
    return isfinite(s->box_w) && s->box_w>=40.0 && s->box_w<=90.0 &&
        isfinite(s->squeeze) && s->squeeze>=0.0 && s->squeeze<=25.0 &&
        isfinite(s->place_h) && s->place_h>=0.0 && s->place_h<=60.0;
}

/* Common physical start gates apply to automatic and console sequences. */
static bool pick_can_start(bool dryrun, uint64_t now_us)
{
    bool raw, blocked, valid; inputs_snapshot(&raw,&blocked,&valid);
    bool position_ok;
    portENTER_CRITICAL(&lock);
    position_ok=referenced && axes[0].raw && axes[0].stable && !axes[0].active && !axes[1].active &&
        fabs((double)axes[0].steps/settings.axis[0].steps_mm-settings.axis[0].high_mm)<=0.5/settings.axis[0].steps_mm &&
        fabs((double)axes[1].steps/settings.axis[1].steps_mm-90.0)<=0.5/settings.axis[1].steps_mm;
    portEXIT_CRITICAL(&lock);
    return pick.state==PICK_IDLE && strcmp(state_name,"IDLE")==0 && position_ok &&
        servo_enabled() && !servo_busy() && fabs(servo_angle())<0.001 && valid &&
        (dryrun ? !blocked : (blocked && blocked_timing && now_us-blocked_since_us>=UINT64_C(1500000)));
}

/* All faults invalidate reference; recovery is a fresh explicit home command. */
static void stop_all(const char *error)
{
    bool was_pick=pick.state!=PICK_IDLE && pick.state!=PICK_STOPPED;
    portENTER_CRITICAL(&lock);
    for (unsigned int a = 0U; a < AXES; ++a) { axes[a].active = false; }
    servo_freeze();
    homing = false;
    maximum_pending[0] = false; maximum_pending[1] = false;
    maximum_seeking[0] = false; maximum_seeking[1] = false;
    referenced = false;
    state_name = "STOPPED";
    (void)snprintf(last_error, sizeof(last_error), "%s", error);
    portEXIT_CRITICAL(&lock);
    bool ok = true;
    for (unsigned int a = 0U; a < AXES; ++a) { if (!pick.hold && !coils_off(a)) { ok = false; } }
    if (was_pick) { pick_stop(&pick); }
    net_clear_job();
    if (was_pick) { net_pick_event(error,true,false,pick_uid,pick.carriage); }
    else if (strcmp(error,"STOPPED")==0) { net_pick_event("STOPPED",false,false,pick_uid,pick.carriage); }
    ESP_LOGW(TAG, "STOPPED: %s%s", error, ok ? "" : " GPIO_OFF_FAILED");
}

/* Start each axis with release when already HIGH; reference seeking always runs slowly. */
static void start_home_axis(void)
{
    const unsigned int a = home_axis;
    const bool high = gpio_get_level(limit_pins[a]) != 0;
    home_phase = high ? HOME_RELEASE : HOME_SEEK;
    const double distance = high ? -JOG_MAX_MM : TRAVEL_FACTOR * (settings.axis[a].high_mm - settings.axis[a].low_mm);
    const double duration_us = fabs(distance) * settings.axis[a].steps_mm * (double)MAX_INTERVAL_US;
    home_deadline_us = esp_timer_get_time() + (int64_t)duration_us + INT64_C(1000000);
    if (!arm_move(a, distance, true)) { stop_all("HOME_START_FAILED"); }
}

/* Non-blocking homing sequence; ISR limit events are qualified without further positive steps. */
static void advance_home(void)
{
    if (home_phase == HOME_SERVO)
    {
        if (servo_busy()) { home_deadline_us = esp_timer_get_time()+INT64_C(1000000); return; }
        if (esp_timer_get_time() < home_deadline_us) { return; }
        homing = false; state_name = "IDLE";
        ESP_LOGI(TAG,"HOMED lift then jaws then turntable 0; settled 1 s");
        return;
    }
    axis_state_t m;
    portENTER_CRITICAL(&lock); m = axes[home_axis]; portEXIT_CRITICAL(&lock);
    if (esp_timer_get_time() > home_deadline_us) { stop_all("HOME_TIMEOUT"); return; }
    if (m.io_fault) { stop_all("GPIO_STEP_FAILED"); return; }
    if (home_phase == HOME_RELEASE)
    {
        if (!m.raw && !m.stable)
        {
            portENTER_CRITICAL(&lock); axes[home_axis].active = false; portEXIT_CRITICAL(&lock);
            home_phase = HOME_SEEK;
            const double travel = TRAVEL_FACTOR * (settings.axis[home_axis].high_mm - settings.axis[home_axis].low_mm);
            home_deadline_us = esp_timer_get_time() + (int64_t)(travel * settings.axis[home_axis].steps_mm * (double)MAX_INTERVAL_US) + INT64_C(1000000);
            if (!arm_move(home_axis, travel, true)) { stop_all("HOME_REAPPROACH_BLOCKED"); }
        }
        else if (!m.active) { stop_all("HOME_SWITCH_NOT_RELEASED_WITHIN_5MM"); }
    }
    else if (home_phase == HOME_SEEK)
    {
        if (m.hit_limit) { home_phase = HOME_QUALIFY; }
        else if (!m.active) { stop_all("HOME_SWITCH_NOT_REACHED_1.3_TRAVEL"); }
    }
    else if (home_phase == HOME_QUALIFY)
    {
        if (!m.raw) { stop_all("HOME_SWITCH_UNSTABLE"); }
        else if (m.stable)
        {
            portENTER_CRITICAL(&lock);
            axes[home_axis].steps = (int32_t)llround(settings.axis[home_axis].high_mm * settings.axis[home_axis].steps_mm);
            axes[home_axis].hit_limit = false;
            portEXIT_CRITICAL(&lock);
            if (!coils_off(home_axis)) { stop_all("GPIO_OFF_FAILED"); return; }
            if (home_axis == 0U) { home_axis = 1U; start_home_axis(); }
            else
            {
                portENTER_CRITICAL(&lock); referenced = true; portEXIT_CRITICAL(&lock);
                if (!servo_enabled()) { ESP_LOGW(TAG,"home: first pulse to 0 degrees cannot be ramped: hobby servo has no feedback; wait 1 s"); }
                if (!servo_move(0.0,true)) { stop_all("SERVO_HOME_FAILED"); return; }
                home_phase = HOME_SERVO;
                home_deadline_us = esp_timer_get_time()+INT64_C(1000000);
            }
        }
    }
    else { stop_all("INVALID_HOME_PHASE"); }
}

/* Strict parsing rejects trailing tokens, NaN, infinity and partial numbers. */
static void dispatch(const char *line)
{
    char verb[16] = {0}; char axis[16] = {0}; char extra;
    double value = 0.0;
    bool active;
    portENTER_CRITICAL(&lock); active = axes[0].active || axes[1].active; portEXIT_CRITICAL(&lock);
    if (strcmp(line, "stop") == 0) { stop_all("STOPPED"); return; }
    if (!pick_dispatch && pick.state!=PICK_IDLE && pick.state!=PICK_STOPPED) { ESP_LOGW(TAG,"BUSY"); return; }
    if (pick.state==PICK_STOPPED && strcmp(line,"home")!=0 && strcmp(line,"show")!=0) { ESP_LOGW(TAG,"STOPPED: home required"); return; }
    if (strcmp(line,"show")==0) { ESP_LOGI(TAG,"grip=steps box_w=%.3f squeeze=%.3f place_h=%.3f",pick_settings.box_w,pick_settings.squeeze,pick_settings.place_h); return; }
    if (strncmp(line,"set ",4U)==0)
    {
        char key[16]; double mm;
        if (active || homing || servo_busy()) { ESP_LOGW(TAG,"BUSY"); return; }
        if (sscanf(line,"set %15s %lf %c",key,&mm,&extra)!=2) { ESP_LOGW(TAG,"BAD_ARG"); return; }
        pick_settings_t next=pick_settings;
        if (strcmp(key,"box_w")==0) { next.box_w=mm; }
        else if (strcmp(key,"squeeze")==0) { next.squeeze=mm; }
        else if (strcmp(key,"place_h")==0) { next.place_h=mm; }
        else { ESP_LOGW(TAG,"BAD_ARG"); return; }
        if (!pick_settings_valid(&next)) { ESP_LOGW(TAG,"RANGE"); return; }
        nvs_handle_t h; bool ok=nvs_open("pick",NVS_READWRITE,&h)==ESP_OK;
        if (ok) { ok=nvs_set_blob(h,"steps_v1",&next,sizeof(next))==ESP_OK && nvs_commit(h)==ESP_OK; nvs_close(h); }
        if (ok) { pick_settings=next; }
        ESP_LOGI(TAG,"pick settings %s",ok ? "saved" : "COMMIT_FAILED"); return;
    }
    if (strncmp(line,"pick ",5U)==0 || strncmp(line,"dryrun ",7U)==0)
    {
        char destination; bool dryrun=strncmp(line,"dryrun ",7U)==0; uint64_t now=(uint64_t)esp_timer_get_time();
        if (sscanf(line,dryrun ? "dryrun %c %c" : "pick %c %c",&destination,&extra)!=1 || (destination!='L' && destination!='R')) { ESP_LOGW(TAG,"BAD_ARG"); return; }
        if (!pick_can_start(dryrun,now)) { ESP_LOGW(TAG,"PICK_INTERLOCK"); return; }
        net_clear_job(); pick_uid[0]='\0';
        if (pick_start(&pick,destination,dryrun,now)) { net_pick_event("PICK_START",false,true,pick_uid,destination); }
        return;
    }
    if (strcmp(line, "limits") == 0)
    {
        for (unsigned int a = 0U; a < AXES; ++a)
        { ESP_LOGI(TAG, "%s min=%.3f max=%.3f steps/mm=%.4f invert=%lu interval_us=%lu", a == 0U ? "lift" : "jaw", settings.axis[a].low_mm, settings.axis[a].high_mm, settings.axis[a].steps_mm, (unsigned long)settings.axis[a].inverted, (unsigned long)settings.axis[a].interval_us); }
        return;
    }
    if (strcmp(line,"servo off") == 0)
    {
        if (active || homing) { ESP_LOGW(TAG,"BUSY"); return; }
        if (!servo_off()) { stop_all("SERVO_OFF_FAILED"); return; }
        stop_all("SERVO_OFF_REHOME_REQUIRED"); return;
    }
    if (strncmp(line,"turn ",5U) == 0)
    {
        double degrees;
        if (sscanf(line,"turn %lf %c",&degrees,&extra) != 1 || !isfinite(degrees) || (degrees != -90.0 && degrees != 0.0 && degrees != 90.0)) { ESP_LOGW(TAG,"RANGE turn -90|0|90"); return; }
        double lift;
        bool top;
        portENTER_CRITICAL(&lock);
        lift = (double)axes[0].steps/settings.axis[0].steps_mm;
        top = axes[0].stable && axes[0].raw && !axes[0].hit_limit && !axes[0].io_fault && !axes[1].hit_limit && !axes[1].io_fault;
        portEXIT_CRITICAL(&lock);
        if (!referenced || homing || active || servo_busy() || !top || fabs(lift-settings.axis[0].high_mm) > 0.5/settings.axis[0].steps_mm) { ESP_LOGW(TAG,"TURN_INTERLOCK"); return; }
        if (!servo_move(degrees,false)) { ESP_LOGW(TAG,"SERVO_DISABLED_OR_FAILED"); return; }
        state_name = "TURN"; return;
    }
    if (strncmp(line,"irjaw_active ",13U) == 0)
    {
        if (active || homing || servo_busy()) { ESP_LOGW(TAG,"BUSY"); return; }
        if (strcmp(line+13,"low") != 0 && strcmp(line+13,"high") != 0) { ESP_LOGW(TAG,"BAD_ARG"); return; }
        ESP_LOGI(TAG,"irjaw setting %s",inputs_set_active(strcmp(line+13,"high") == 0) ? "saved" : "FAILED"); return;
    }
    if (strncmp(line,"servo ",6U) == 0)
    {
        if (active || homing || servo_busy()) { ESP_LOGW(TAG,"BUSY"); return; }
        ESP_LOGI(TAG,"servo setting %s",servo_setting(line) ? "saved; rehome required" : "INVALID_OR_COMMIT_FAILED (servo must be off)"); return;
    }
    if (servo_busy()) { ESP_LOGW(TAG,"BUSY TURN"); return; }
    if (strcmp(line, "home") == 0)
    {
        if (active || homing || (strcmp(state_name,"STOPPED")!=0 && strcmp(state_name,"IDLE")!=0)) { ESP_LOGW(TAG,"BUSY"); return; }
        if (pick.hold) { ESP_LOGW(TAG,"Support the box by hand: homing opens the jaws"); }
        pick=(pick_t){0}; blocked_timing=false; net_clear_job();
        portENTER_CRITICAL(&lock); referenced = false; homing = true; state_name = "HOMING"; last_error[0] = '\0'; portEXIT_CRITICAL(&lock);
        home_axis = 0U; start_home_axis(); return;
    }
    if (homing) { ESP_LOGW(TAG,"BUSY HOMING"); return; }
    const int fields = sscanf(line, "%15s %15s %lf %c", verb, axis, &value, &extra);
    const bool is_lift = strcmp(axis,"lift") == 0;
    const bool is_jaw = strcmp(axis,"jaw") == 0;
    const unsigned int a = is_lift ? 0U : 1U;
    if ((strcmp(verb,"invert") == 0 && fields == 2) || (strcmp(verb,"cal") == 0 && fields == 3))
    {
        if ((!is_lift && !is_jaw) || active || homing || servo_busy()) { ESP_LOGW(TAG,"BAD_ARG or BUSY"); return; }
        saved_config_t next = settings;
        if (strcmp(verb,"invert") == 0) { next.axis[a].inverted ^= 1U; }
        else { next.axis[a].steps_mm = value; }
        if (!save_settings(&next)) { ESP_LOGE(TAG,"SETTINGS_INVALID_OR_COMMIT_FAILED"); return; }
        stop_all("SETTINGS_SAVED_REHOME_REQUIRED"); return;
    }
    if (strcmp(verb,"jog") == 0 && fields == 3 && (is_lift || is_jaw))
    {
        if (active || homing) { ESP_LOGW(TAG,"BUSY"); return; }
        if (!isfinite(value) || fabs(value) > JOG_MAX_MM || value == 0.0) { ESP_LOGW(TAG,"RANGE jog <=5 mm"); return; }
        double position;
        portENTER_CRITICAL(&lock); position = (double)axes[a].steps / settings.axis[a].steps_mm; portEXIT_CRITICAL(&lock);
        if (referenced && (position + value < settings.axis[a].low_mm || position + value > settings.axis[a].high_mm)) { ESP_LOGW(TAG,"RANGE"); return; }
        if (!arm_move(a,value,false)) { ESP_LOGW(TAG,"BUSY_OR_LIMIT_OR_SUBSTEP"); return; }
        portENTER_CRITICAL(&lock); state_name = a == 0U ? "LIFT" : "JAW_MOVE"; portEXIT_CRITICAL(&lock);
        return;
    }
    if (sscanf(line,"%15s %lf %c",verb,&value,&extra) == 2 && (strcmp(verb,"lift") == 0 || strcmp(verb,"jaw") == 0))
    {
        const unsigned int index = strcmp(verb,"lift") == 0 ? 0U : 1U;
        if (!referenced) { ESP_LOGW(TAG,"NOT_HOMED"); return; }
        if (!isfinite(value) || value < settings.axis[index].low_mm || value > settings.axis[index].high_mm) { ESP_LOGW(TAG,"RANGE"); return; }
        double current;
        portENTER_CRITICAL(&lock); current = (double)axes[index].steps / settings.axis[index].steps_mm; portEXIT_CRITICAL(&lock);
        bool completed_at_switch = false;
        bool busy_or_fault;
        portENTER_CRITICAL(&lock);
        axis_state_t *motor = &axes[index];
        busy_or_fault = motor->active || motor->hit_limit || motor->io_fault;
        current = (double)motor->steps / settings.axis[index].steps_mm;
        if (!busy_or_fault && value == settings.axis[index].high_mm &&
            fabs(current - settings.axis[index].high_mm) <= MAX_SWITCH_WINDOW_MM &&
            gpio_get_level(limit_pins[index]) != 0)
        {
            motor->steps = (int32_t)llround(settings.axis[index].high_mm * settings.axis[index].steps_mm);
            completed_at_switch = true;
        }
        portEXIT_CRITICAL(&lock);
        if (busy_or_fault || maximum_pending[0] || maximum_pending[1]) { ESP_LOGW(TAG,"BUSY_OR_PENDING_FAULT"); return; }
        if (completed_at_switch) { ESP_LOGI(TAG,"DONE %s at maximum",verb); return; }
        maximum_pending[index] = value == settings.axis[index].high_mm;
        maximum_seeking[index] = false;
        maximum_deadline_us[index] = esp_timer_get_time() + (int64_t)((fabs(value-current)+MAX_SWITCH_WINDOW_MM)*settings.axis[index].steps_mm*(double)MAX_INTERVAL_US) + INT64_C(100000);
        if (maximum_pending[index] && fabs(value-current)*settings.axis[index].steps_mm < 0.5) { state_name = index == 0U ? "LIFT" : "JAW_MOVE"; return; }
        if (fabs(value-current)*settings.axis[index].steps_mm < 0.5) { ESP_LOGI(TAG,"DONE already at target"); return; }
        if (!arm_move(index,value-current,false)) { maximum_pending[index]=false; ESP_LOGW(TAG,"BUSY_OR_LIMIT"); return; }
        portENTER_CRITICAL(&lock); state_name = index == 0U ? "LIFT" : "JAW_MOVE"; portEXIT_CRITICAL(&lock);
        return;
    }
    ESP_LOGW(TAG,"BAD_ARG motion command");
}

/* Execute one sequence action through the existing guarded motion dispatch path.
 * State deadlines cover distance at the slowest allowed step period plus 50% and 1 s.
 */
static void advance_pick(void)
{
    const uint64_t now=(uint64_t)esp_timer_get_time();
    bool raw, blocked, valid; inputs_snapshot(&raw,&blocked,&valid);
    if (!valid || !blocked) { blocked_timing=false; }
    else if (!blocked_timing) { blocked_timing=true; blocked_since_us=now; }
    if (pick.state==PICK_IDLE)
    {
        char destination;
        if (pick_can_start(false,now) && net_take_job(pick_uid,&destination))
        { if (pick_start(&pick,destination,false,now)) { net_pick_event("PICK_START",false,true,pick_uid,destination); } }
    }
    if (pick.state==PICK_IDLE || pick.state==PICK_STOPPED) { return; }
    if (!pick.entered)
    {
        char command[64]={0}; unsigned axis=0U; double target=0.0;
        bool turn=false;
        switch (pick.state)
        {
            case PICK_LOWER: target=0.0; break;
            case PICK_CLOSE: axis=1U; target=fmax(40.0,pick_settings.box_w-2.0*pick_settings.squeeze); break;
            case PICK_CHECK: break;
            case PICK_LIFT: case PICK_RAISE: target=settings.axis[0].high_mm; break;
            case PICK_TURN: turn=true; target=pick.carriage=='L' ? -90.0 : 90.0; break;
            case PICK_LOWER_PLACE: target=pick_settings.place_h; break;
            case PICK_RELEASE: case PICK_OPEN: axis=1U; target=90.0; break;
            case PICK_RETURN: turn=true; target=0.0; break;
            default: stop_all("INVALID_PICK_STATE"); return;
        }
        double current;
        portENTER_CRITICAL(&lock); current=(double)axes[axis].steps/settings.axis[axis].steps_mm; portEXIT_CRITICAL(&lock);
        double budget=turn ? fabs(target-servo_angle())*1.5/45.0*1500000.0 :
            (fabs(target-current)+MAX_SWITCH_WINDOW_MM)*settings.axis[axis].steps_mm*(double)MAX_INTERVAL_US*1.5;
        pick_timeout_us=(uint64_t)budget+UINT64_C(1000000);
        pick.entered_us=now; pick.entered=true;
        if (pick.hold && (!coils_hold(0U) || !coils_hold(1U))) { stop_all("GPIO_HOLD_FAILED"); return; }
        if (pick.state!=PICK_CHECK)
        {
            if (turn) { (void)snprintf(command,sizeof(command),"turn %.6f",target); }
            else if (axis==0U) { (void)snprintf(command,sizeof(command),"lift %.6f",target); }
            else { (void)snprintf(command,sizeof(command),"jaw %.6f",target); }
            pick_dispatch=true; dispatch(command); pick_dispatch=false;
            if (pick.state==PICK_STOPPED) { return; }
            bool started;
            portENTER_CRITICAL(&lock); started=axes[axis].active || maximum_pending[axis] || fabs((double)axes[axis].steps/settings.axis[axis].steps_mm-target)<=0.5/settings.axis[axis].steps_mm; portEXIT_CRITICAL(&lock);
            if (turn) { started=servo_busy() || fabs(servo_angle()-target)<0.001; }
            if (!started) { stop_all("PICK_MOVE_REJECTED"); return; }
        }
    }
    bool complete;
    portENTER_CRITICAL(&lock);
    complete=!axes[0].active && !axes[1].active && !maximum_pending[0] && !maximum_pending[1];
    portEXIT_CRITICAL(&lock);
    complete=complete && !servo_busy();
    if (now-pick.entered_us>pick_timeout_us)
    {
        if (pick.failed || pick.carry) { stop_all("PICK_TIMEOUT"); return; }
        portENTER_CRITICAL(&lock); axes[0].active=false; axes[1].active=false; portEXIT_CRITICAL(&lock);
        maximum_pending[0]=false; maximum_pending[1]=false; servo_freeze();
        pick_fail(&pick); net_pick_event("PICK_TIMEOUT",true,false,pick_uid,pick.carriage); return;
    }
    const char *event=pick_tick(&pick,complete,valid,blocked,now);
    if (pick.hold && (!coils_hold(0U) || !coils_hold(1U))) { stop_all("GPIO_HOLD_FAILED"); return; }
    if (event!=NULL)
    {
        bool ok=strcmp(event,"GRIP_MISS")!=0;
        net_pick_event(event,!ok || strcmp(event,"PLACED")==0,ok,pick_uid,pick.carriage);
        if (pick.state==PICK_STOPPED) { stop_all("GRIP_MISS"); }
    }
}

/* Stop notification bypasses the normal command queue and prevents stale queued moves restarting. */
static void control_loop(void *argument)
{
    (void)argument;
    char line[COMMAND_BYTES];
    bool was_active[AXES] = {false,false};
    for (;;)
    {
        if (ulTaskNotifyTake(pdTRUE,0U) != 0U)
        {
            stop_all("STOPPED");
            if (xQueueReset(commands) != pdPASS) { ESP_LOGE(TAG,"COMMAND_RESET_FAILED"); }
        }
        else if (xQueueReceive(commands,line,0U) == pdTRUE) { dispatch(line); }
        if (!servo_update()) { stop_all("SERVO_PWM_FAILED"); }
        if (homing) { advance_home(); }
        else
        {
            bool any_active = false;
            for (unsigned int a = 0U; a < AXES; ++a)
            {
                axis_state_t m;
                portENTER_CRITICAL(&lock); m = axes[a]; portEXIT_CRITICAL(&lock);
                if (m.active && esp_timer_get_time()>m.deadline_us) { stop_all("MOVE_TIMEOUT"); break; }
                any_active = any_active || m.active;
                if (maximum_pending[a] && esp_timer_get_time() > maximum_deadline_us[a]) { stop_all("LIMIT_NOT_REACHED"); break; }
                bool completed_at_switch = false;
                if (m.io_fault || m.hit_limit)
                {
                    portENTER_CRITICAL(&lock);
                    const double position_mm = (double)m.steps / settings.axis[a].steps_mm;
                    completed_at_switch = maximum_pending[a] && m.raw && !m.io_fault && m.hit_limit && referenced && m.direction > 0 &&
                        fabs(position_mm - settings.axis[a].high_mm) <= MAX_SWITCH_WINDOW_MM;
                    if (completed_at_switch && !m.stable) { portEXIT_CRITICAL(&lock); continue; }
                    if (completed_at_switch)
                    { axes[a].steps = (int32_t)llround(settings.axis[a].high_mm * settings.axis[a].steps_mm); }
                    axes[a].hit_limit = false; axes[a].io_fault = false;
                    portEXIT_CRITICAL(&lock);
                    if (!completed_at_switch)
                    {
                        stop_all(m.io_fault ? "GPIO_STEP_FAILED" : "LIMIT_HIGH");
                        was_active[0] = false; was_active[1] = false;
                        break;
                    }
                }
                if (completed_at_switch) { maximum_pending[a] = false; maximum_seeking[a] = false; }
                if (!m.active && maximum_pending[a] && !completed_at_switch)
                {
                    if (m.raw)
                    {
                        if (!m.stable) { continue; }
                        portENTER_CRITICAL(&lock);
                        axes[a].steps = (int32_t)llround(settings.axis[a].high_mm * settings.axis[a].steps_mm);
                        portEXIT_CRITICAL(&lock);
                        maximum_pending[a] = false; maximum_seeking[a] = false;
                    }
                    else if (!maximum_seeking[a])
                    {
                        maximum_seeking[a] = true;
                        maximum_deadline_us[a] = esp_timer_get_time() + (int64_t)(MAX_SWITCH_WINDOW_MM * settings.axis[a].steps_mm * (double)MAX_INTERVAL_US) + INT64_C(100000);
                        if (!arm_move(a,MAX_SWITCH_WINDOW_MM,true)) { stop_all("LIMIT_NOT_REACHED"); }
                        continue;
                    }
                    else { stop_all("LIMIT_NOT_REACHED"); break; }
                }
                if (!m.active)
                {
                    if (!pick.hold && !coils_off(a)) { stop_all("GPIO_OFF_FAILED"); }
                    if (was_active[a] || completed_at_switch) { ESP_LOGI(TAG,"DONE %s",a == 0U ? "lift" : "jaw"); }
                }
                was_active[a] = m.active;
            }
            portENTER_CRITICAL(&lock);
            any_active = axes[0].active || axes[1].active;
            if (!any_active && !maximum_pending[0] && !maximum_pending[1]) { state_name = servo_busy() ? "TURN" : (referenced ? "IDLE" : "STOPPED"); }
            portEXIT_CRITICAL(&lock);
        }
        advance_pick();
        publish_status();
        net_control_tick();
        vTaskDelay(1U);
    }
}

bool motion_command(const char *line)
{
    if (!ready || line == NULL || strlen(line) >= COMMAND_BYTES) { return false; }
    if (strcmp(line,"stop") == 0) { xTaskNotifyGive(control_task); return true; }
    char command[COMMAND_BYTES] = {0};
    (void)snprintf(command,sizeof(command),"%s",line);
    return xQueueSend(commands,command,0U) == pdTRUE;
}

static void publish_status(void)
{
    motion_snapshot_t next = {0};
    portENTER_CRITICAL(&lock);
    next.lift_mm = settings.axis[0].steps_mm > 0.0 ? (double)axes[0].steps/settings.axis[0].steps_mm : 0.0;
    next.jaw_mm = settings.axis[1].steps_mm > 0.0 ? (double)axes[1].steps/settings.axis[1].steps_mm : 0.0;
    next.referenced = referenced;
    next.lift_limit = axes[0].stable; next.jaw_limit = axes[1].stable;
    memcpy(next.error,last_error,sizeof(next.error));
    strncpy(next.state,state_name,sizeof(next.state)-1U);
    portEXIT_CRITICAL(&lock);
    /* Telemetry releases at entry; safety carry remains latched until opening completes. */
    next.carry=pick.carry && pick.state!=PICK_RELEASE;
    if (pick.state!=PICK_IDLE) { (void)snprintf(next.state,sizeof(next.state),"%s",pick_state_name(&pick)); }
    next.turn_deg = servo_angle(); next.servo_on = servo_enabled();
    inputs_snapshot(&next.ir_raw,&next.ir_blocked,&next.ir_valid);
    portENTER_CRITICAL(&lock); published_status = next; portEXIT_CRITICAL(&lock);
}

void motion_snapshot(motion_snapshot_t *output)
{
    if (output == NULL) { return; }
    portENTER_CRITICAL(&lock); *output = published_status; portEXIT_CRITICAL(&lock);
}

void motion_startup_failed(const char *reason)
{
    ready = false;
    portENTER_CRITICAL(&lock);
    strncpy(published_status.error,reason,sizeof(published_status.error)-1U);
    portEXIT_CRITICAL(&lock);
}

bool control_port_init(void)
{
    nvs_handle_t h;
    esp_err_t stored=nvs_open("pick",NVS_READWRITE,&h);
    if (stored!=ESP_OK) { return false; }
    pick_settings_t candidate; size_t bytes=sizeof(candidate);
    stored=nvs_get_blob(h,"steps_v1",&candidate,&bytes); nvs_close(h);
    if (stored==ESP_OK) { if (bytes!=sizeof(candidate) || !pick_settings_valid(&candidate)) { return false; } pick_settings=candidate; }
    else if (stored!=ESP_ERR_NVS_NOT_FOUND) { return false; }
    commands = xQueueCreate(COMMAND_DEPTH,COMMAND_BYTES);
    if (commands == NULL || !servo_init() || !inputs_init()) { return false; }
    if (xTaskCreate(control_loop,"control",CONTROL_STACK_BYTES,NULL,TASK_PRIORITY,&control_task) != pdPASS) { return false; }
    ready = true;
    return true;
}

void motion_status(char *output, size_t capacity)
{
    if (output == NULL || capacity == 0U) { return; }
    motion_snapshot_t snapshot;
    motion_snapshot(&snapshot);
    (void)snprintf(output,capacity,"state=%s lift_mm=%.3f jaw_mm=%.3f turn_deg=%.3f reference=%d lim_lift=%d lim_jaw=%d irjaw_valid=%d irjaw_blocked=%d error=%s\r\n",snapshot.state,snapshot.lift_mm,snapshot.jaw_mm,snapshot.turn_deg,snapshot.referenced,snapshot.lift_limit,snapshot.jaw_limit,snapshot.ir_valid,snapshot.ir_blocked,snapshot.error);
}
