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
static const char *TAG = "motion";
static const gpio_num_t coil_pins[AXES][COILS] = {
    {APP_LIFT_IN1_GPIO, APP_LIFT_IN2_GPIO, APP_LIFT_IN3_GPIO, APP_LIFT_IN4_GPIO},
    {APP_JAW_IN1_GPIO, APP_JAW_IN2_GPIO, APP_JAW_IN3_GPIO, APP_JAW_IN4_GPIO}};
const gpio_num_t limit_pins[AXES] = {APP_LIFT_LIMIT_GPIO, APP_JAW_LIMIT_GPIO};
static const uint8_t sequence[PHASES] = {1U,3U,2U,6U,4U,12U,8U,9U};
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
axis_state_t axes[AXES];
saved_config_t settings;
static gptimer_handle_t timer;
bool referenced;
/* Five consecutive 100 us HIGH samples stop positive motion before its next step. */
static bool step_tick(gptimer_handle_t handle, const gptimer_alarm_event_data_t *event, void *context)
{
    (void)handle;
    (void)event;
    (void)context;
    portENTER_CRITICAL_ISR(&lock);
    for (unsigned int a = 0U; a < AXES; ++a)
    {
        axis_state_t *m = &axes[a];
        if (!m->active) { continue; }
        m->raw = gpio_get_level(limit_pins[a]) != 0;
        if (!m->raw) { m->high_samples = 0U; }
        else if (m->high_samples < LIMIT_HIGH_SAMPLES) { ++m->high_samples; }
        if ((m->direction > 0) && m->high_samples >= LIMIT_HIGH_SAMPLES)
        {
            m->active = false;
            m->hit_limit = true;
            continue;
        }
        m->elapsed_us += TIMER_TICK_US;
        if (m->elapsed_us < m->interval_us) { continue; }
        /* Do not catch up missed ticks with a burst of steps. */
        m->elapsed_us = 0U;
        const bool reverse = (m->direction < 0) != (settings.axis[a].inverted != 0U);
        m->phase = (uint8_t)((m->phase + (reverse ? 7U : 1U)) % PHASES);
        bool io_ok = true;
        for (unsigned int p = 0U; p < COILS; ++p)
        {
            if (gpio_set_level(coil_pins[a][p], (uint32_t)((sequence[m->phase] >> p) & 1U)) != ESP_OK)
            { io_ok = false; }
        }
        if (!io_ok) { m->io_fault = true; m->active = false; continue; }
        m->steps += m->direction;
        ++m->emitted;
        --m->remaining;
        if (m->remaining == 0U) { m->active = false; }
        const uint32_t ramp_steps = (START_US > m->cruise_us) ? (START_US - m->cruise_us) / RAMP_US : 0U;
        if ((m->remaining <= ramp_steps) && (m->interval_us < START_US)) { m->interval_us += RAMP_US; }
        else if (m->interval_us > m->cruise_us)
        { m->interval_us = (m->interval_us - m->cruise_us > RAMP_US) ? m->interval_us - RAMP_US : m->cruise_us; }
    }
    portEXIT_CRITICAL_ISR(&lock);
    return false;
}

void motion_sample_limits(void)
{
        const int64_t now_us = esp_timer_get_time();
        portENTER_CRITICAL(&lock);
        for (unsigned int a = 0U; a < AXES; ++a)
        {
            axis_state_t *m = &axes[a];
            const bool raw = gpio_get_level(limit_pins[a]) != 0;
            m->raw = raw;
            if (raw != m->candidate) { m->candidate = raw; m->changed_us = now_us; }
            if (now_us - m->changed_us >= DEBOUNCE_US) { m->stable = raw; }
        }
        portEXIT_CRITICAL(&lock);
}
/* Called only by control, after revoking ISR activity before changing coil levels. */
bool coils_off(unsigned int a)
{
    bool ok = true;
    for (unsigned int p = 0U; p < COILS; ++p)
    { if (gpio_set_level(coil_pins[a][p], 0U) != ESP_OK) { ok = false; } }
    return ok;
}

bool coils_hold(unsigned int a)
{
    if (a>=AXES) { return false; }
    bool ok=true;
    portENTER_CRITICAL(&lock);
    for (unsigned int p=0U;p<COILS;++p)
    { if (gpio_set_level(coil_pins[a][p],(uint32_t)((sequence[axes[a].phase]>>p)&1U))!=ESP_OK) { ok=false; } }
    portEXIT_CRITICAL(&lock); return ok;
}

/* Values are checked before any conversion to a bounded step budget. */
static bool config_valid(const saved_config_t *s)
{
    if (s->version != SETTINGS_VERSION) { return false; }
    for (unsigned int a = 0U; a < AXES; ++a)
    {
        const axis_config_t *c = &s->axis[a];
        if (!isfinite(c->steps_mm) || c->steps_mm < 1.0 || c->steps_mm > MAX_STEPS_MM ||
            !isfinite(c->low_mm) || !isfinite(c->high_mm) || c->low_mm < (a == 0U ? 0.0 : 40.0) ||
            c->high_mm > (a == 0U ? 60.0 : 90.0) || c->low_mm >= c->high_mm ||
            c->interval_us < FASTEST_US || c->interval_us > MAX_INTERVAL_US || c->inverted > 1U) { return false; }
    }
    return true;
}

/* No partition erasure on NVS errors: unrelated settings and credentials survive. */
static bool load_settings(void)
{
    settings = (saved_config_t){.version = SETTINGS_VERSION, .axis = {
        {.steps_mm=90.1,.low_mm=0.0,.high_mm=60.0,.interval_us=1000U},
        {.steps_mm=36.0,.low_mm=40.0,.high_mm=90.0,.interval_us=1000U}}};
    if (nvs_flash_init() != ESP_OK) { return false; }
    nvs_handle_t nvs;
    if (nvs_open("motion", NVS_READWRITE, &nvs) != ESP_OK) { return false; }
    saved_config_t candidate;
    size_t size = sizeof(candidate);
    const esp_err_t err = nvs_get_blob(nvs, "axes_v1", &candidate, &size);
    bool ok = true;
    if (err == ESP_ERR_NVS_NOT_FOUND)
    { ok = nvs_set_blob(nvs, "axes_v1", &settings, sizeof(settings)) == ESP_OK; if (ok) { ok = nvs_commit(nvs) == ESP_OK; } }
    else if (err == ESP_OK && size == sizeof(candidate) && config_valid(&candidate)) { settings = candidate; }
    else { ok = false; }
    nvs_close(nvs);
    return ok;
}

/* Commit before publishing settings so a failed write cannot change live calibration. */
bool save_settings(const saved_config_t *next)
{
    nvs_handle_t nvs;
    if (!config_valid(next) || nvs_open("motion", NVS_READWRITE, &nvs) != ESP_OK) { return false; }
    bool ok = nvs_set_blob(nvs, "axes_v1", next, sizeof(*next)) == ESP_OK;
    if (ok) { ok = nvs_commit(nvs) == ESP_OK; }
    nvs_close(nvs);
    if (ok) { portENTER_CRITICAL(&lock); settings = *next; referenced = false; portEXIT_CRITICAL(&lock); }
    return ok;
}

/* Relative moves remain bounded even before an absolute reference exists. */
bool arm_move(unsigned int a, double mm, bool slow)
{
    const double magnitude = fabs(mm) * settings.axis[a].steps_mm;
    if (!isfinite(magnitude) || magnitude < 0.5 || magnitude > 2000000.0) { return false; }
    const uint32_t count = (uint32_t)llround(magnitude);
    portENTER_CRITICAL(&lock);
    axis_state_t *m = &axes[a];
    const int64_t endpoint = (int64_t)m->steps + (mm > 0.0 ? (int64_t)count : -(int64_t)count);
    const bool outside_travel = referenced && ((double)endpoint / settings.axis[a].steps_mm < settings.axis[a].low_mm - 0.5 / settings.axis[a].steps_mm || (double)endpoint / settings.axis[a].steps_mm > settings.axis[a].high_mm + (slow ? MAX_SWITCH_WINDOW_MM : 0.0) + 0.5 / settings.axis[a].steps_mm);
    const bool blocked = m->active || m->hit_limit || m->io_fault || outside_travel || endpoint < INT32_MIN || endpoint > INT32_MAX || ((mm > 0.0) && gpio_get_level(limit_pins[a]) != 0);
    if (!blocked)
    {
        m->direction = mm > 0.0 ? 1 : -1;
        m->remaining = count;
        m->emitted = 0U;
        m->elapsed_us = 0U;
        m->high_samples = 0U;
        m->hit_limit = false;
        m->io_fault = false;
        m->cruise_us = slow ? SLOW_HOME_US : settings.axis[a].interval_us;
        if (m->cruise_us < settings.axis[a].interval_us) { m->cruise_us = settings.axis[a].interval_us; }
        m->interval_us = m->cruise_us > START_US ? m->cruise_us : START_US;
        /* Independent wall-clock bound also covers manual relative moves. */
        m->deadline_us = esp_timer_get_time() + (int64_t)count * MAX_INTERVAL_US + INT64_C(1000000);
        m->active = true;
    }
    portEXIT_CRITICAL(&lock);
    return !blocked;
}

bool motion_init(void)
{

    if (!load_settings()) { ESP_LOGE(TAG,"NVS settings invalid/unavailable; motion disabled"); return false; }
    const gpio_config_t inputs = {.pin_bit_mask=(UINT64_C(1)<<APP_LIFT_LIMIT_GPIO)|(UINT64_C(1)<<APP_JAW_LIMIT_GPIO),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    if (gpio_config(&inputs) != ESP_OK) { return false; }
    for (unsigned int a = 0U; a < AXES; ++a)
    { axes[a].raw = gpio_get_level(limit_pins[a]) != 0; axes[a].stable = axes[a].raw; axes[a].candidate = axes[a].raw; axes[a].changed_us = esp_timer_get_time(); }
    const gptimer_config_t config = {.clk_src=GPTIMER_CLK_SRC_DEFAULT,.direction=GPTIMER_COUNT_UP,.resolution_hz=1000000U};
    const gptimer_event_callbacks_t callbacks = {.on_alarm=step_tick};
    const gptimer_alarm_config_t alarm = {.alarm_count=TIMER_TICK_US,.reload_count=0U,.flags.auto_reload_on_alarm=true};
    if (gptimer_new_timer(&config,&timer) != ESP_OK || gptimer_register_event_callbacks(timer,&callbacks,NULL) != ESP_OK || gptimer_set_alarm_action(timer,&alarm) != ESP_OK || gptimer_enable(timer) != ESP_OK || gptimer_start(timer) != ESP_OK) { return false; }
    return true;
}
