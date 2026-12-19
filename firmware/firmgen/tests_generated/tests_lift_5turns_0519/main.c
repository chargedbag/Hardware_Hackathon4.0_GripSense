/* Lift-only ULN2003 test. Single-task ownership of GPIO and USB RX.
 * No limit switch, position feedback, homing, holding torque or automatic motion.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "app_config.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const gpio_num_t coil_pins[] = APP_COIL_PINS;
static const gpio_num_t lift_pins[] = APP_LIFT_PINS;
/* Bit zero is IN1; adjacent patterns differ by one energized coil. */
static const uint8_t phases[] = {0x01U, 0x03U, 0x02U, 0x06U,
                                 0x04U, 0x0CU, 0x08U, 0x09U};
static const char *TAG = "lift_test";

/* Try every output even when an earlier GPIO operation fails. */
static esp_err_t coils_off(void)
{
    esp_err_t result = ESP_OK;
    for (size_t i = 0U; i < sizeof(coil_pins) / sizeof(coil_pins[0]); ++i) {
        const esp_err_t error = gpio_set_level(coil_pins[i], 0U);
        if (error != ESP_OK) { result = error; }
    }
    return result;
}

/* Latch faults until reset, with a best-effort shutdown rather than a reboot. */
static void require_success(esp_err_t error)
{
    if (error != ESP_OK) {
        const esp_err_t shutdown = coils_off();
        ESP_LOGE(TAG, "FAIL GPIO/USB: %s; shutdown=%s; reset required",
                 esp_err_to_name(error), esp_err_to_name(shutdown));
        for (;;) { vTaskDelay(1U); }
    }
}

/* First application action: preload LOW before enabling all eight outputs. */
static void motors_initialize(void)
{
    esp_err_t result = ESP_OK;
    for (size_t i = 0U; i < sizeof(coil_pins) / sizeof(coil_pins[0]); ++i) {
        esp_err_t error = gpio_reset_pin(coil_pins[i]);
        if (error != ESP_OK) { result = error; }
        error = gpio_set_level(coil_pins[i], 0U);
        if (error != ESP_OK) { result = error; }
        error = gpio_set_direction(coil_pins[i], GPIO_MODE_OUTPUT);
        if (error != ESP_OK) { result = error; }
    }
    require_success(result);
}

/* Turn unwanted coils off before turning new coils on; abort on GPIO failure. */
static void phase_apply(uint8_t phase)
{
    const uint8_t pattern = phases[phase];
    for (uint32_t level = 0U; level <= 1U; ++level) {
        for (size_t i = 0U; i < sizeof(lift_pins) / sizeof(lift_pins[0]); ++i) {
            const uint32_t desired = ((uint32_t)pattern >> i) & 1U;
            if (desired == level) {
                require_success(gpio_set_level(lift_pins[i], desired));
            }
        }
    }
}

/* Fixed bounded telemetry, owned only by the motion task. A disconnected host
 * cannot block stepping; a new run waits until previous reports are delivered. */
static char reports[APP_REPORT_BYTES];
static size_t report_used;
static size_t report_sent;

/* Append complete records without allocating or overwriting unsent reports. */
static void report_append(const char *text)
{
    const size_t length = strlen(text);
    if (length >= sizeof(reports) - report_used) {
        require_success(ESP_ERR_NO_MEM);
    }
    memcpy(&reports[report_used], text, length);
    report_used += length;
}

/* Zero-wait writes retain unwritten bytes for a later wakeup. */
static void report_flush(void)
{
    if (report_used > report_sent) {
        const int written = usb_serial_jtag_write_bytes(&reports[report_sent],
                                                       report_used - report_sent, 0U);
        if (written < 0) { require_success(ESP_FAIL); }
        report_sent += (size_t)written;
        if (report_sent == report_used) {
            report_sent = 0U;
            report_used = 0U;
        }
    }
}

/* Callback never touches GPIO or waits; the owner blocks between alarms. */
static void timer_wake(void *argument)
{
    xTaskNotifyGive((TaskHandle_t)argument);
}

/* Phase 1 dwells 4000 us, phase 200 and later dwell 2000 us. */
static uint32_t phase_period_us(uint32_t emitted)
{
    if (emitted >= APP_RAMP_STEPS) { return APP_RUN_PERIOD_US; }
    return APP_START_PERIOD_US -
        ((APP_START_PERIOD_US - APP_RUN_PERIOD_US) * (emitted - 1U)) /
        (APP_RAMP_STEPS - 1U);
}

typedef enum {
    MOTION_IDLE,
    MOTION_LEG,
    MOTION_PAUSE,
    MOTION_DRAIN
} motion_state_t;

/**
 * @brief Execute g/b commanded five-turn legs, with microsecond phase deadlines.
 * @pre Lift is supported and has clearance for five output-shaft rotations.
 * @note No boot movement. x cancels either leg or pause. Timer notifications
 * wake this single GPIO/RX owner independently of the RTOS tick. Physical
 * rotations and the requested 10 ms stop latency require hardware measurement.
 */
void app_main(void)
{
    motors_initialize();
    require_success(gpio_set_level(APP_SERVO_GPIO, 0U));
    require_success(gpio_set_direction(APP_SERVO_GPIO, GPIO_MODE_OUTPUT));
    require_success(gpio_set_level(APP_READER_SS_GPIO, 1U));
    require_success(gpio_set_direction(APP_READER_SS_GPIO, GPIO_MODE_OUTPUT));
    /* IDF owns fixed driver buffers and one timer until reset. Creation failure
     * latches outputs off; neither resource is repeatedly allocated per move. */
    usb_serial_jtag_driver_config_t usb = {
        .rx_buffer_size = APP_USB_BUFFER_BYTES,
        .tx_buffer_size = APP_USB_BUFFER_BYTES
    };
    require_success(usb_serial_jtag_driver_install(&usb));
    const esp_timer_create_args_t timer_config = {
        .callback = timer_wake,
        .arg = xTaskGetCurrentTaskHandle(),
        .dispatch_method = ESP_TIMER_TASK,
        .name = "lift_wake"
    };
    esp_timer_handle_t timer = NULL;
    require_success(esp_timer_create(&timer_config, &timer));
    report_append("Lift ready: g=forward/reverse, b=reverse/forward, x=stop, h=help\r\n"
                  "5 turns each way; NO LIMIT SWITCH. Support lift. Coils release.\r\n");
    motion_state_t state = MOTION_DRAIN;
    bool reverse = false;
    uint8_t phase = 0U;
    uint32_t emitted = 0U;
    uint32_t leg = 0U;
    int64_t deadline_us = 0;
    for (;;) {
        uint8_t commands[APP_COMMAND_BATCH_BYTES];
        const int count = usb_serial_jtag_read_bytes(commands, sizeof(commands), 0U);
        if (count < 0) { require_success(ESP_FAIL); }
        char request = 0;
        bool stop = false;
        for (int i = 0; i < count; ++i) {
            if (commands[i] == 'x') { stop = true; }
            if (request == 0 && (commands[i] == 'g' || commands[i] == 'b' || commands[i] == 'h')) {
                request = (char)commands[i];
            }
        }
        int64_t now_us = esp_timer_get_time();
        if (stop) {
            require_success(coils_off());
            if (state == MOTION_LEG || state == MOTION_PAUSE) {
                report_append("STOP: coils off; run cancelled\r\n");
            }
            state = MOTION_DRAIN;
        } else {
            switch (state) {
            case MOTION_DRAIN:
                if (count == 0 && report_used == 0U) { state = MOTION_IDLE; }
                break;
            case MOTION_IDLE:
                if (request == 'h') {
                    report_append("g:5 forward/5 reverse; b:5 reverse/5 forward; x:stop\r\n");
                    state = MOTION_DRAIN;
                } else if (request == 'g' || request == 'b') {
                    reverse = request == 'b';
                    leg = 1U;
                    emitted = 0U;
                    state = MOTION_LEG;
                    deadline_us = now_us;
                }
                break;
            case MOTION_PAUSE:
                if (now_us >= deadline_us) {
                    reverse = !reverse;
                    leg = 2U;
                    emitted = 0U;
                    state = MOTION_LEG;
                }
                break;
            case MOTION_LEG:
                if (now_us >= deadline_us) {
                    if (emitted != 0U && emitted % APP_STEPS_PER_TURN == 0U) {
                        char record[96];
                        const int length = snprintf(record, sizeof(record),
                            "Leg %lu %s rotation %lu/5 commanded\r\n",
                            (unsigned long)leg, reverse ? "reverse" : "forward",
                            (unsigned long)(emitted / APP_STEPS_PER_TURN));
                        if (length < 0 || (size_t)length >= sizeof(record)) {
                            require_success(ESP_FAIL);
                        }
                        report_append(record);
                    }
                    if (emitted == APP_STEPS_PER_LEG) {
                        require_success(coils_off());
                        if (leg == 1U) {
                            state = MOTION_PAUSE;
                            deadline_us = esp_timer_get_time() + APP_PAUSE_US;
                        } else {
                            state = MOTION_DRAIN;
                            report_append("DONE\r\n");
                        }
                    } else {
                        phase = (uint8_t)((phase + (reverse ? 7U : 1U)) % 8U);
                        phase_apply(phase);
                        ++emitted;
                        deadline_us = esp_timer_get_time() + (int64_t)phase_period_us(emitted);
                    }
                }
                break;
            default:
                require_success(ESP_ERR_INVALID_STATE);
                break;
            }
        }
        report_flush();
        now_us = esp_timer_get_time();
        uint64_t wait_us = APP_RX_POLL_US;
        if (state == MOTION_LEG || state == MOTION_PAUSE) {
            const int64_t remaining_us = deadline_us - now_us;
            if (remaining_us > 0 && remaining_us < (int64_t)wait_us) {
                wait_us = (uint64_t)remaining_us;
            }
        }
        require_success(esp_timer_start_once(timer, wait_us));
        /* Infinite wait is intentional: the one-shot alarm is the sole wake
         * source and prevents tick-quantized sleeps and idle-task starvation. */
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
}
