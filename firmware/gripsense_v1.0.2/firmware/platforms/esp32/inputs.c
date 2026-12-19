/** @file inputs.c
 * @brief Sole GPIO0 sampler; never drives the pin or enables internal pulls.
 */
#include "inputs.h"
#include "motion_internal.h"
#include "app_config.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "nvs.h"
static portMUX_TYPE input_lock = portMUX_INITIALIZER_UNLOCKED;
static bool raw_level;
static bool stable_level;
static bool qualified;
static bool active_high;

/* Limit debounce retains its original task cadence independently of IR qualification. */
static void sample_task(void *argument)
{
    (void)argument;
    bool candidate = gpio_get_level(APP_JAW_IR_GPIO) != 0;
    int64_t changed_us = esp_timer_get_time();
    for (;;)
    {
        motion_sample_limits();
        const bool raw = gpio_get_level(APP_JAW_IR_GPIO) != 0;
        const int64_t now = esp_timer_get_time();
        if (raw != candidate) { candidate = raw; changed_us = now; }
        portENTER_CRITICAL(&input_lock);
        raw_level = raw;
        if (now-changed_us >= INT64_C(20000)) { stable_level = candidate; qualified = true; }
        portEXIT_CRITICAL(&input_lock);
        vTaskDelay(1U);
    }
}
bool inputs_init(void)
{
    nvs_handle_t handle;
    if (nvs_open("inputs",NVS_READWRITE,&handle) != ESP_OK) { return false; }
    uint8_t value = 0U;
    const esp_err_t err = nvs_get_u8(handle,"irjaw_high",&value);
    nvs_close(handle);
    if ((err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) || value > 1U) { return false; }
    active_high = value != 0U;
    const gpio_config_t config = {.pin_bit_mask=UINT64_C(1)<<APP_JAW_IR_GPIO,.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    if (gpio_config(&config) != ESP_OK) { return false; }
    return xTaskCreate(sample_task,"inputs",INPUT_STACK_BYTES,NULL,TASK_PRIORITY,NULL) == pdPASS;
}
void inputs_snapshot(bool *raw, bool *blocked, bool *valid)
{
    if (raw == NULL || blocked == NULL || valid == NULL) { return; }
    portENTER_CRITICAL(&input_lock);
    *raw = raw_level; *blocked = stable_level == active_high; *valid = qualified;
    portEXIT_CRITICAL(&input_lock);
}
bool inputs_set_active(bool high)
{
    nvs_handle_t handle;
    if (nvs_open("inputs",NVS_READWRITE,&handle) != ESP_OK) { return false; }
    bool ok = nvs_set_u8(handle,"irjaw_high",high ? 1U : 0U) == ESP_OK;
    if (ok) { ok = nvs_commit(handle) == ESP_OK; }
    nvs_close(handle);
    if (ok) { portENTER_CRITICAL(&input_lock); active_high = high; portEXIT_CRITICAL(&input_lock); }
    return ok;
}
