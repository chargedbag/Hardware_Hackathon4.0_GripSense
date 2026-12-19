/* ADC1 acquisition ownership; no fabricated or uncalibrated conversion path. */
#ifndef IR_ADC_H
#define IR_ADC_H
#include "esp_err.h"
#include "app_config.h"
/** @brief Initialize ADC1 and per-channel curve-fitting calibration once.
 * @return ESP_OK when ready; SDK error otherwise; captures remain disabled.
 * @pre Safe outputs have been set. Owns ADC resources for application lifetime.
 */
esp_err_t ir_adc_init(void);
/** @brief Capture 20 paired averages of 32 calibrated conversions, 50 ms apart.
 * @param[out] samples Borrowed output array in mV; discard entirely on failure.
 * @return ESP_OK on complete capture, ESP_ERR_INVALID_ARG for NULL,
 * ESP_ERR_INVALID_STATE before successful init, or the ADC/conversion error.
 * @note Blocks the calling task for approximately 950 ms; task context only.
 */
esp_err_t ir_adc_capture(int samples[APP_READINGS][2]);
#endif
