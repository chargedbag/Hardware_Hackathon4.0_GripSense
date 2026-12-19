/* Owns ADC1 channels and curve-fitting handles for paired arch IR capture. */
#include "ir_adc.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static adc_oneshot_unit_handle_t unit;
static adc_cali_handle_t calibration[2];
static const adc_channel_t channels[2] = {APP_TOP_CHANNEL, APP_SIDE_CHANNEL};
static bool ready;

esp_err_t ir_adc_init(void)
{
    const gpio_config_t pins = {
        .pin_bit_mask = (UINT64_C(1) << APP_TOP_GPIO) | (UINT64_C(1) << APP_SIDE_GPIO),
        .mode = GPIO_MODE_DISABLE, .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE
    };
    esp_err_t error = gpio_config(&pins);
    if (error != ESP_OK) { return error; }
    const adc_oneshot_unit_init_cfg_t config = {.unit_id = ADC_UNIT_1};
    error = adc_oneshot_new_unit(&config, &unit);
    if (error != ESP_OK) { return error; }
    const adc_oneshot_chan_cfg_t channel_config = {
        .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT
    };
    for (unsigned pair = 0U; pair < 2U; ++pair) {
        error = adc_oneshot_config_channel(unit, channels[pair], &channel_config);
        if (error != ESP_OK) { return error; }
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        const adc_cali_curve_fitting_config_t cal = {
            .unit_id = ADC_UNIT_1, .chan = channels[pair],
            .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT
        };
        error = adc_cali_create_scheme_curve_fitting(&cal, &calibration[pair]);
        if (error != ESP_OK) { return error; }
#else
        return ESP_ERR_NOT_SUPPORTED;
#endif
    }
    ready = true;
    return ESP_OK;
}

esp_err_t ir_adc_capture(int samples[APP_READINGS][2])
{
    if (samples == NULL) { return ESP_ERR_INVALID_ARG; }
    if (!ready) { return ESP_ERR_INVALID_STATE; }
    for (unsigned n = 0U; n < APP_READINGS; ++n) {
        for (unsigned pair = 0U; pair < 2U; ++pair) {
            int64_t sum = 0;
            for (unsigned conversion = 0U; conversion < APP_CONVERSIONS; ++conversion) {
                int raw;
                int mv;
                esp_err_t error = adc_oneshot_read(unit, channels[pair], &raw);
                if (error != ESP_OK) { return error; }
                error = adc_cali_raw_to_voltage(calibration[pair], raw, &mv);
                if (error != ESP_OK) { return error; }
                if (mv < 0) { return ESP_ERR_INVALID_RESPONSE; }
                sum += mv;
            }
            samples[n][pair] = (int)((sum + APP_CONVERSIONS / 2U) / APP_CONVERSIONS);
        }
        if (n + 1U < APP_READINGS) { vTaskDelay(pdMS_TO_TICKS(APP_INTERVAL_MS)); }
    }
    return ESP_OK;
}
