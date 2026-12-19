/* QMC6309 Rev C transactions only; single owner, shared SCL, isolated SDA. */
#include "qmc6309.h"
#include "app_config.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
static const gpio_num_t sdas[2] = {APP_PAD_LEFT_SDA, APP_PAD_RIGHT_SDA};
static gpio_num_t sda;
static bool failed;
/* Open-drain one means release, never push HIGH. */
static void line(gpio_num_t pin, unsigned value)
{
    if (gpio_set_level(pin, value) != ESP_OK) { failed = true; }
    esp_rom_delay_us(APP_I2C_EDGE_US);
}
/* Bound each clock stretch; failed reads still release both bus lines. */
static void clock_high(void)
{
    line(APP_PAD_SCL, 1U);
    const int64_t start = esp_timer_get_time();
    while (!gpio_get_level(APP_PAD_SCL)) {
        if (esp_timer_get_time() - start >= APP_I2C_STRETCH_US) { failed = true; break; }
        esp_rom_delay_us(1U);
    }
}
/* Generate START or repeated START with selected SDA only. */
static void start(void)
{
    line(sda, 1U); clock_high(); line(sda, 0U); line(APP_PAD_SCL, 0U);
}
/* Release the selected device even following NACK or stretch timeout. */
static void stop(void)
{
    line(APP_PAD_SCL, 0U); line(sda, 0U); clock_high(); line(sda, 1U);
}
/* Transmit MSB first and sample device ACK on the ninth clock. */
static bool send_byte(uint8_t value)
{
    for (unsigned bit = 0U; bit < 8U; ++bit) {
        line(sda, (value & 0x80U) != 0U); clock_high();
        line(APP_PAD_SCL, 0U); value = (uint8_t)(value << 1U);
        if (failed) { return false; }
    }
    line(sda, 1U); clock_high();
    const bool ack = gpio_get_level(sda) == 0;
    line(APP_PAD_SCL, 0U);
    return ack && !failed;
}
/* NACK the final byte to terminate a read burst. */
static uint8_t receive_byte(bool last)
{
    uint8_t value = 0U;
    line(sda, 1U);
    for (unsigned bit = 0U; bit < 8U; ++bit) {
        clock_high(); value = (uint8_t)((value << 1U) | (gpio_get_level(sda) ? 1U : 0U));
        line(APP_PAD_SCL, 0U);
        if (failed) { return 0U; }
    }
    line(sda, last ? 1U : 0U); clock_high(); line(APP_PAD_SCL, 0U); line(sda, 1U);
    return value;
}
/* Only documented registers are passed here; both branches finish with STOP. */
static const char *transfer(unsigned pad, uint8_t reg, uint8_t *bytes, size_t count, bool read)
{
    if (pad > 1U || bytes == NULL || count == 0U || count > 6U) { return "argument"; }
    sda = sdas[pad]; failed = false;
    line(sdas[1U-pad], 1U); line(sda, 1U); clock_high();
    if (!gpio_get_level(sda) || failed) { stop(); return "bus stuck"; }
    start();
    bool ok = send_byte((uint8_t)(APP_PAD_ADDRESS << 1U));
    if (ok) { ok = send_byte(reg); }
    if (ok && read) { start(); ok = send_byte((uint8_t)((APP_PAD_ADDRESS << 1U) | 1U)); }
    for (size_t i = 0U; i < count && ok; ++i) {
        if (read) { bytes[i] = receive_byte(i + 1U == count); ok = !failed; }
        else { ok = send_byte(bytes[i]); }
    }
    stop();
    return ok && !failed ? NULL : "I2C NACK/stretch/GPIO";
}
const char *qmc6309_init(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << APP_PAD_SCL) | (1ULL << APP_PAD_LEFT_SDA) | (1ULL << APP_PAD_RIGHT_SDA),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD, .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE
    };
    if (gpio_config(&config) != ESP_OK) { return "GPIO configuration"; }
    failed = false;
    line(APP_PAD_SCL, 1U); line(sdas[0], 1U); line(sdas[1], 1U);
    return failed ? "GPIO release" : NULL;
}
const char *qmc6309_probe(unsigned pad, int *id)
{
    if (id == NULL) { return "argument"; }
    *id = -1;
    uint8_t value = 0U;
    const char *error = transfer(pad, 0x00U, &value, 1U, true);
    if (error != NULL) { return error; }
    *id = value;
    if (value != 0x90U) { return "chip ID mismatch"; }
    const uint8_t registers[] = {0x0BU,0x0BU,0x0BU,0x0AU};
    const uint8_t values[] = {0x80U,0x00U,0x40U,0x61U};
    for (size_t i = 0U; i < sizeof(values); ++i) {
        value = values[i]; error = transfer(pad, registers[i], &value, 1U, false);
        if (error != NULL) { return error; }
        if (i == 1U) { vTaskDelay(pdMS_TO_TICKS(10U) + 1U); }
    }
    for (size_t i = 2U; i < sizeof(values); ++i) {
        error = transfer(pad, registers[i], &value, 1U, true);
        if (error != NULL) { return error; }
        if (value != values[i]) { return "setup readback"; }
    }
    return NULL;
}
const char *qmc6309_sample(unsigned pad, int16_t xyz[3])
{
    if (xyz == NULL) { return "argument"; }
    uint8_t status = 0U;
    const char *error = transfer(pad, 0x09U, &status, 1U, true);
    if (error != NULL) { return error; }
    if ((status & 2U) != 0U) { return "OVFL"; }
    if ((status & 1U) == 0U) { return "WAITING"; }
    uint8_t bytes[6]; error = transfer(pad, 0x01U, bytes, sizeof(bytes), true);
    if (error != NULL) { return error; }
    for (size_t i = 0U; i < 3U; ++i) {
        const uint16_t raw = (uint16_t)((uint16_t)bytes[2U*i] | ((uint16_t)bytes[2U*i+1U] << 8U));
        const int32_t signed_raw = raw <= 32767U ? (int32_t)raw : (int32_t)raw - 65536;
        if (signed_raw < -30000 || signed_raw > 30000) { return "axis range"; }
        xyz[i] = (int16_t)signed_raw;
    }
    return NULL;
}
