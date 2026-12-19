/* Command-only USB arch IR console. Owns safe boot outputs and isolated NVS writes. */
#include "app_config.h"
#include "ir_adc.h"
#include "ir_cal.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *const names[8] = {"t0","t1","t2","t3","s0","s1","s2","s3"};
static int means[8];
static bool captured[8];
static esp_err_t storage_error;
static char output[APP_USB_BUFFER_BYTES];
static size_t output_used;
static size_t output_sent;

/* Queue bounded command responses; RX resumes only after the queue drains. */
static void say(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    const int count = vsnprintf(output + output_used, sizeof(output) - output_used, format, args);
    va_end(args);
    if (count > 0 && (size_t)count < sizeof(output) - output_used) { output_used += (size_t)count; }
}

/* Preload inactive levels before enabling each output, without PWM or motion. */
static esp_err_t safe_boot(void)
{
    const gpio_num_t coils[] = APP_COIL_PINS;
    esp_err_t first = ESP_OK;
    for (size_t n = 0U; n < sizeof(coils) / sizeof(coils[0]); ++n) {
        esp_err_t error = gpio_reset_pin(coils[n]);
        if (error != ESP_OK && first == ESP_OK) { first = error; }
        error = gpio_set_level(coils[n], 0U);
        if (error != ESP_OK && first == ESP_OK) { first = error; }
        error = gpio_set_direction(coils[n], GPIO_MODE_OUTPUT);
        if (error != ESP_OK && first == ESP_OK) { first = error; }
    }
    esp_err_t error = gpio_reset_pin(APP_SERVO_GPIO);
    if (error != ESP_OK && first == ESP_OK) { first = error; }
    error = gpio_set_level(APP_SERVO_GPIO, 0U);
    if (error != ESP_OK && first == ESP_OK) { first = error; }
    error = gpio_set_direction(APP_SERVO_GPIO, GPIO_MODE_OUTPUT);
    if (error != ESP_OK && first == ESP_OK) { first = error; }
    error = gpio_set_level(APP_READER_SS_GPIO, 1U);
    if (error != ESP_OK && first == ESP_OK) { first = error; }
    const gpio_config_t reader_ss = {
        .pin_bit_mask = UINT64_C(1) << APP_READER_SS_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    error = gpio_config(&reader_ss);
    if (error != ESP_OK && first == ESP_OK) { first = error; }
    return first;
}

/* Never read old calibration; verify only the blob just committed. */
static void save(void)
{
    bool missing = false;
    for (unsigned n = 0U; n < 8U; ++n) {
        if (!captured[n]) {
            if (!missing) { say("SAVE REFUSED missing"); }
            say(" %s", names[n]);
            missing = true;
        }
    }
    if (missing) { say("\r\n"); return; }
    calibration_t blob;
    const char *reason = ir_cal_levels(means, &blob);
    if (reason != NULL) { say("SAVE REFUSED %s\r\n", reason); return; }
    esp_err_t error = storage_error;
    nvs_handle_t handle = 0U;
    if (error == ESP_OK) { error = nvs_open("arch_ir", NVS_READWRITE, &handle); }
    if (error == ESP_OK) {
        error = nvs_set_blob(handle, "levels", &blob, sizeof(blob));
        if (error == ESP_OK) { error = nvs_commit(handle); }
        calibration_t readback;
        size_t size = sizeof(readback);
        if (error == ESP_OK) { error = nvs_get_blob(handle, "levels", &readback, &size); }
        if (error == ESP_OK && (size != sizeof(blob) || memcmp(&blob, &readback, sizeof(blob)) != 0)) {
            error = ESP_ERR_INVALID_RESPONSE;
        }
        nvs_close(handle);
    }
    if (error != ESP_OK) { say("SAVE FAILED %s\r\n", esp_err_to_name(error)); return; }
    say("SAVED top=%d/%d/%d side=%d/%d/%d\r\n", blob.mv[0][0], blob.mv[0][1], blob.mv[0][2],
        blob.mv[1][0], blob.mv[1][1], blob.mv[1][2]);
}

/* One command triggers at most one real capture; rejected repeats retain RAM data. */
static void command(const char *line)
{
    for (unsigned index = 0U; index < 8U; ++index) {
        if (strcmp(line, names[index]) != 0) { continue; }
        int samples[APP_READINGS][2];
        const esp_err_t error = ir_adc_capture(samples);
        if (error != ESP_OK) {
            say("RESULT %s REJECTED ADC_ERROR top=- min=- max=- side=- mV\r\n", names[index]);
            return;
        }
        ir_capture_t result;
        const char *reason = ir_cal_check(index, (const int (*)[2])samples, &result);
        const unsigned pair = index / 4U;
        if (reason == NULL) {
            means[index] = result.mean[pair];
            captured[index] = true;
            say("RESULT %s ACCEPTED", names[index]);
        } else { say("RESULT %s REJECTED %s", names[index], reason); }
        say(" top=%d min=%d max=%d side=%d mV\r\n", result.mean[0], result.minimum[pair],
            result.maximum[pair], result.mean[1]);
        return;
    }
    if (strcmp(line, "show") == 0) {
        for (unsigned n = 0U; n < 8U; ++n) {
            say("%s=", names[n]);
            if (captured[n]) { say("%d", means[n]); } else { say("-"); }
            say(n == 7U ? " mV\r\n" : " ");
        }
    } else if (strcmp(line, "save") == 0) { save(); }
    else if (strcmp(line, "?") == 0) {
        say("t0: top clear; t1: IR1 only; t2: IR2 only; t3: both top\r\n"
            "s0: side clear; s1: IR3 only; s2: IR4 only; s3: both side\r\nshow save ?\r\n");
    } else { say("ERR unknown command\r\n"); }
}

/** @brief Set inactive outputs first, then serve command-only USB calibration.
 * @note Never returns. NVS failure disables save without erasing any settings.
 * ADC calibration failure refuses capture; GPIO0 and UART0 remain untouched.
 */
void app_main(void)
{
    const esp_err_t safety = safe_boot();
    const usb_serial_jtag_driver_config_t usb = {
        .rx_buffer_size = APP_USB_BUFFER_BYTES, .tx_buffer_size = APP_USB_BUFFER_BYTES
    };
    const esp_err_t console = usb_serial_jtag_driver_install(&usb);
    if (console != ESP_OK) { return; }
    if (safety != ESP_OK) { say("FAIL safe outputs %s\r\n", esp_err_to_name(safety)); }
    storage_error = nvs_flash_init();
    if (storage_error != ESP_OK) { say("FAIL NVS %s\r\n", esp_err_to_name(storage_error)); }
    const esp_err_t adc = safety == ESP_OK ? ir_adc_init() : safety;
    if (adc != ESP_OK) { say("FAIL ADC %s\r\n", esp_err_to_name(adc)); }
    char line[APP_LINE_BYTES];
    size_t length = 0U;
    bool discard = false;
    for (;;) {
        if (output_sent < output_used) {
            const int sent = usb_serial_jtag_write_bytes(output + output_sent, output_used - output_sent, 0U);
            if (sent > 0) { output_sent += (size_t)sent; }
            if (output_sent == output_used) { output_sent = 0U; output_used = 0U; }
        } else {
            uint8_t byte;
            const int got = usb_serial_jtag_read_bytes(&byte, 1U, pdMS_TO_TICKS(10U));
            if (got > 0) {
                if (byte == '\r' || byte == '\n') {
                    if (discard) { say("ERR unknown command\r\n"); }
                    else if (length != 0U) { line[length] = '\0'; command(line); }
                    length = 0U;
                    discard = false;
                } else if (byte < 32U || byte > 126U || length + 1U >= sizeof(line)) { discard = true; }
                else if (!discard) { line[length++] = (char)byte; }
            }
        }
        vTaskDelay(1U);
    }
}
