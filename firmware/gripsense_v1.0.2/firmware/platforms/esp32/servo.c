/** @file servo.c
 * @brief GPIO1 LEDC ownership, NVS calibration and nonblocking smooth trajectory.
 */
#include "servo.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "driver/ledc.h"
#include "esp_timer.h"
#include "nvs.h"

typedef struct { int32_t minimum; int32_t maximum; int32_t trim; int32_t reverse; } servo_config_t;
static servo_config_t calibration = {500,2400,0,0};
static bool enabled;
static bool configured;
static double angle;
static double origin;
static double target;
static double progress_s;
static double duration_s;
static int64_t last_us;

/* Validate both endpoints after trim; linear interpolation cannot exceed them. */
static bool valid(const servo_config_t *c)
{
    return c->minimum >= 500 && c->maximum <= 2500 && c->minimum < c->maximum &&
        c->trim >= -2000 && c->trim <= 2000 && c->minimum+c->trim >= 500 &&
        c->maximum+c->trim <= 2500 && (c->reverse == 0 || c->reverse == 1);
}

/* LEDC applies new duty on the next frame; all callers belong to control. */
static bool pulse(double degrees)
{
    const double directed = calibration.reverse != 0 ? -degrees : degrees;
    const double us = (double)calibration.minimum + (directed+90.0)/180.0 *
        (double)(calibration.maximum-calibration.minimum)+(double)calibration.trim;
    if (!isfinite(us) || us < 500.0 || us > 2500.0) { return false; }
    const uint32_t duty = (uint32_t)llround(us*8192.0/20000.0);
    if (!configured)
    {
        const ledc_timer_config_t timer = {.speed_mode=LEDC_LOW_SPEED_MODE,.duty_resolution=LEDC_TIMER_13_BIT,.timer_num=LEDC_TIMER_0,.freq_hz=50U,.clk_cfg=LEDC_AUTO_CLK};
        if (ledc_timer_config(&timer) != ESP_OK) { return false; }
        const ledc_channel_config_t channel = {.gpio_num=APP_SERVO_GPIO,.speed_mode=LEDC_LOW_SPEED_MODE,.channel=LEDC_CHANNEL_0,.intr_type=LEDC_INTR_DISABLE,.timer_sel=LEDC_TIMER_0,.duty=duty,.hpoint=0};
        if (ledc_channel_config(&channel) != ESP_OK) { return false; }
        configured = true;
    }
    else if (ledc_set_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,duty) != ESP_OK ||
             ledc_update_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0) != ESP_OK) { return false; }
    return true;
}

bool servo_init(void)
{
    nvs_handle_t handle;
    if (nvs_open("servo",NVS_READWRITE,&handle) != ESP_OK) { return false; }
    servo_config_t candidate;
    size_t bytes = sizeof(candidate);
    const esp_err_t err = nvs_get_blob(handle,"cal_v1",&candidate,&bytes);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) { return true; }
    if (err != ESP_OK || bytes != sizeof(candidate) || !valid(&candidate)) { return false; }
    calibration = candidate;
    return true;
}

bool servo_move(double degrees, bool home)
{
    if (!isfinite(degrees) || degrees < -90.0 || degrees > 90.0) { return false; }
    if (!enabled)
    {
        if (!home || degrees != 0.0 || !pulse(0.0)) { return false; }
        enabled = true; angle = 0.0;
    }
    origin = angle; target = degrees; progress_s = 0.0;
    /* Cubic smoothstep has peak slope 1.5: duration bounds speed to 45 deg/s. */
    duration_s = 1.5*fabs(target-origin)/45.0;
    last_us = esp_timer_get_time();
    return true;
}

bool servo_update(void)
{
    const int64_t now = esp_timer_get_time();
    if (!servo_busy() || now-last_us < INT64_C(20000)) { return true; }
    /* A late control tick never creates a position jump or catch-up burst. */
    last_us = now;
    const double next_s = fmin(progress_s+0.02,duration_s);
    const double fraction = next_s/duration_s;
    const double next = origin+(target-origin)*fraction*fraction*(3.0-2.0*fraction);
    if (!pulse(next)) { servo_freeze(); return false; }
    angle = next; progress_s = next_s;
    return true;
}
void servo_freeze(void) { target = angle; duration_s = 0.0; progress_s = 0.0; }
bool servo_off(void)
{
    servo_freeze();
    if (configured && ledc_stop(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,0U) != ESP_OK) { return false; }
    enabled = false;
    return true;
}
bool servo_busy(void) { return enabled && progress_s < duration_s; }
bool servo_enabled(void) { return enabled; }
double servo_angle(void) { return enabled ? angle : NAN; }

bool servo_setting(const char *line)
{
    if (line == NULL || enabled) { return false; }
    char key[16], direction[16], extra;
    double value;
    servo_config_t next = calibration;
    if (sscanf(line,"servo dir %15s %c",direction,&extra) == 1)
    {
        if (strcmp(direction,"normal") == 0) { next.reverse = 0; }
        else if (strcmp(direction,"reverse") == 0) { next.reverse = 1; }
        else { return false; }
    }
    else if (sscanf(line,"servo %15s %lf %c",key,&value,&extra) == 2 && isfinite(value) && value >= -2500.0 && value <= 2500.0 && trunc(value) == value)
    {
        if (strcmp(key,"min") == 0) { next.minimum = (int32_t)value; }
        else if (strcmp(key,"max") == 0) { next.maximum = (int32_t)value; }
        else if (strcmp(key,"trim") == 0) { next.trim = (int32_t)value; }
        else { return false; }
    }
    else { return false; }
    if (!valid(&next)) { return false; }
    nvs_handle_t handle;
    if (nvs_open("servo",NVS_READWRITE,&handle) != ESP_OK) { return false; }
    bool ok = nvs_set_blob(handle,"cal_v1",&next,sizeof(next)) == ESP_OK;
    if (ok) { ok = nvs_commit(handle) == ESP_OK; }
    nvs_close(handle);
    if (ok) { calibration = next; }
    return ok;
}
