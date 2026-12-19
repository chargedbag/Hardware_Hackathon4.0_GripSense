/* Pad-only USB calibration console and isolated NVS storage. Owns bus task.
 * No motion, PWM, UART0, Wi-Fi, or partition erase operations.
 */
#include "app_config.h"
#include "qmc6309.h"
#include "pad_cal.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *names[] = {"left", "right"};
static pad_capture_t captures[2];
static pad_model_t models[2];
static bool available[2];
static bool calibrated[2];
static bool storage;
static unsigned selected;
static nvs_handle_t store;
/* Bounded response backlog. RX pauses when nearly full; streaming drops frames
 * rather than overwriting responses. USB short writes retain the unsent tail. */
static char output[16384];
static size_t output_used;
static size_t output_sent;

/* Format one bounded record, preserving all existing queued responses. */
static void say(const char *format, ...)
{
    char line[256]; va_list args; va_start(args, format);
    const int count = vsnprintf(line, sizeof(line), format, args); va_end(args);
    if (count < 0 || (size_t)count >= sizeof(line)) { return; }
    if ((size_t)count <= sizeof(output)-output_used) {
        memcpy(output+output_used, line, (size_t)count); output_used += (size_t)count;
    }
}
/* Attempt progress without waiting for a USB host. */
static void flush_output(void)
{
    if (output_used > output_sent) {
        const int sent = usb_serial_jtag_write_bytes(output+output_sent, output_used-output_sent, 0U);
        if (sent > 0) { output_sent += (size_t)sent; }
        if (output_sent == output_used) { output_sent = 0U; output_used = 0U; }
    }
}
/* Attempt every coil shutdown before allowing any bus or console setup. */
static void motors_initialize(void)
{
    const gpio_num_t pins[] = APP_COIL_PINS;
    esp_err_t result = ESP_OK;
    for (size_t i = 0U; i < sizeof(pins)/sizeof(pins[0]); ++i) {
        esp_err_t e = gpio_reset_pin(pins[i]); if (e != ESP_OK) { result = e; }
        e = gpio_set_level(pins[i], 0U); if (e != ESP_OK) { result = e; }
        e = gpio_set_direction(pins[i], GPIO_MODE_OUTPUT); if (e != ESP_OK) { result = e; }
    }
    if (result != ESP_OK) {
        ESP_LOGE("padcal", "FAIL safe outputs: %s", esp_err_to_name(result));
        for (;;) { vTaskDelay(1U); }
    }
}
/* Initialization errors never reboot into uncontrolled outputs. */
static void require_success(esp_err_t error)
{
    if (error != ESP_OK) {
        ESP_LOGE("padcal", "FAIL setup: %s", esp_err_to_name(error));
        for (;;) { vTaskDelay(1U); }
    }
}

/* CRC32/ISO-HDLC over explicit little-endian words, not compiler padding. */
static uint32_t crc32(const uint8_t *bytes, size_t length)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0U; i < length; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0U; bit < 8U; ++bit) { crc = (crc >> 1U) ^ ((crc & 1U) ? 0xEDB88320U : 0U); }
    }
    return ~crc;
}
enum { BLOB_WORDS = 29, BLOB_BYTES = BLOB_WORDS*4, BLOB_VERSION = 1 };
/* Serialize a 32-bit word in platform-independent byte order. */
static void put_word(uint8_t *bytes, unsigned index, uint32_t value)
{
    for (unsigned i = 0U; i < 4U; ++i) { bytes[index*4U+i] = (uint8_t)(value >> (8U*i)); }
}
/* Decode only bounded fixed-format blob indices. */
static uint32_t get_word(const uint8_t *bytes, unsigned index)
{
    uint32_t value = 0U;
    for (unsigned i = 0U; i < 4U; ++i) { value |= (uint32_t)bytes[index*4U+i] << (8U*i); }
    return value;
}
/* Float payload is IEEE binary32 on this target; memcpy avoids aliasing. */
static void put_float(uint8_t *bytes, unsigned index, float value)
{
    uint32_t word; _Static_assert(sizeof(float) == sizeof(word), "32-bit float required");
    memcpy(&word, &value, sizeof(word)); put_word(bytes, index, word);
}
/* Reconstruct binary32 without pointer punning. */
static float get_float(const uint8_t *bytes, unsigned index)
{
    const uint32_t word = get_word(bytes, index); float value;
    memcpy(&value, &word, sizeof(value)); return value;
}
/* Load only selected key; never modify NVS during reads or corruption handling. */
static bool load_model(unsigned pad, pad_model_t *model)
{
    if (!storage) { say("storage unavailable\r\n"); return false; }
    uint8_t bytes[BLOB_BYTES]; size_t size = sizeof(bytes);
    const esp_err_t error = nvs_get_blob(store, names[pad], bytes, &size);
    if (error != ESP_OK) { say("%s saved: %s\r\n", names[pad], esp_err_to_name(error)); return false; }
    if (size != sizeof(bytes) || get_word(bytes, 0U) != BLOB_VERSION ||
        get_word(bytes, 1U) != BLOB_BYTES || get_word(bytes, 28U) != crc32(bytes, BLOB_BYTES-4U)) {
        say("%s saved: invalid size/version/CRC\r\n", names[pad]); return false;
    }
    pad_model_t candidate = {0}; candidate.count = get_word(bytes, 2U);
    for (unsigned i = 0U; i < 3U; ++i) { candidate.zero[i] = get_float(bytes, 3U+i); candidate.direction[i] = get_float(bytes, 6U+i); }
    for (unsigned i = 0U; i <= APP_POINTS; ++i) { candidate.mm[i] = get_float(bytes, 9U+i); candidate.signal[i] = get_float(bytes, 18U+i); }
    if (!pad_cal_valid(&candidate)) { say("%s saved: invalid model\r\n", names[pad]); return false; }
    *model = candidate; return true;
}
/* Commit only a successfully fitted model, preserving all unrelated namespaces. */
static void save_model(void)
{
    if (!storage) { say("FIT OK; UNSAVED (storage unavailable)\r\n"); return; }
    uint8_t bytes[BLOB_BYTES] = {0}; const pad_model_t *model = &models[selected];
    put_word(bytes, 0U, BLOB_VERSION); put_word(bytes, 1U, BLOB_BYTES); put_word(bytes, 2U, model->count);
    for (unsigned i = 0U; i < 3U; ++i) { put_float(bytes, 3U+i, model->zero[i]); put_float(bytes, 6U+i, model->direction[i]); }
    for (unsigned i = 0U; i <= APP_POINTS; ++i) { put_float(bytes, 9U+i, model->mm[i]); put_float(bytes, 18U+i, model->signal[i]); }
    put_word(bytes, 28U, crc32(bytes, BLOB_BYTES-4U));
    esp_err_t error = nvs_set_blob(store, names[selected], bytes, sizeof(bytes));
    if (error == ESP_OK) { error = nvs_commit(store); }
    say(error == ESP_OK ? "FIT OK; SAVED\r\n" : "FIT OK; UNSAVED: %s\r\n", esp_err_to_name(error));
}
/* Print the committed calibration, not a newer unsaved RAM fit. */
static void show_saved(void)
{
    pad_model_t model;
    if (!load_model(selected, &model)) { return; }
    say("pad=%s version=%u units=uT,mm\r\n", names[selected], BLOB_VERSION);
    say("B0_raw=%.6f %.6f %.6f\r\nu=%.7f %.7f %.7f\r\n", (double)model.zero[0], (double)model.zero[1], (double)model.zero[2],
        (double)model.direction[0], (double)model.direction[1], (double)model.direction[2]);
    for (unsigned i = 0U; i < model.count; ++i) { say("mm=%.4f s_uT=%.5f\r\n", (double)model.mm[i], (double)model.signal[i]); }
}

typedef enum { CAP_NONE, CAP_ZERO, CAP_POINT, CAP_CHECK, CAP_STREAM } capture_job_t;
static capture_job_t job;
static pad_batch_t batch;
static float known_mm;
static int64_t last_sample_us;
static bool raw_enabled;
static bool live_enabled;
static int64_t report_us;

/* Begin an independent 32-new-sample window; no cached readings are reused. */
static void capture_start(capture_job_t next, float mm)
{
    pad_cal_begin(&batch); job = next; known_mm = mm;
    last_sample_us = esp_timer_get_time();
}
/* Publish only completed fresh averages; invalid results carry no fake number. */
static void capture_result(const char *error, const pad_reading_t *reading)
{
    if (error != NULL) { say("%s INVALID %s\r\n", names[selected], error); job = CAP_NONE; return; }
    pad_capture_t *capture = &captures[selected];
    if (job == CAP_ZERO) {
        memset(capture, 0, sizeof(*capture)); capture->zero = *reading; capture->zeroed = true;
        say("zero captured; working points cleared\r\n");
    } else if (job == CAP_POINT) {
        error = pad_cal_point(capture, known_mm, reading);
        if (error != NULL) { say("REJECT %s\r\n", error); } else { say("point %u captured\r\n", capture->count); }
    } else if (job == CAP_CHECK || (job == CAP_STREAM && live_enabled)) {
        float mm = 0.0F;
        error = calibrated[selected] ? pad_cal_mm(&models[selected], reading, &mm) : "no calibration";
        if (error != NULL) { say("%s %s\r\n", names[selected], error); }
        else if (job == CAP_CHECK) {
            const float difference = mm-known_mm;
            say("measured=%.3f expected=%.3f error=%+.3f mm %s\r\n", (double)mm, (double)known_mm, (double)difference,
                fabsf(difference) <= 0.3F ? "PASS" : "FAIL");
        } else { say("%s %.2f mm\r\n", names[selected], (double)mm); }
    }
    if (job == CAP_STREAM && raw_enabled) {
        float total = 0.0F; float maximum = 0.0F;
        for (unsigned i = 0U; i < 3U; ++i) { total += reading->xyz[i]*reading->xyz[i]; maximum = fmaxf(maximum, fabsf(reading->xyz[i])); }
        say("%s X=%.2f Y=%.2f Z=%.2f uT total=%.2f uT range=%.2f%%\r\n", names[selected],
            (double)(reading->xyz[0]*0.1F), (double)(reading->xyz[1]*0.1F), (double)(reading->xyz[2]*0.1F),
            (double)(sqrtf(total)*0.1F), (double)(maximum*100.0F/32000.0F));
    }
    job = CAP_NONE;
}
/* Strict finite numeric parsing with trailing whitespace permitted, no suffix. */
static bool parse_mm(const char *text, float *mm)
{
    char *end; const float value = strtof(text, &end);
    if (end == text || !isfinite(value)) { return false; }
    while (*end == ' ' || *end == '\t') { ++end; }
    if (*end != 0) { return false; }
    *mm = value; return true;
}
/* Execute one whole line; selections cancel acquisition, never another pad's data. */
static void command(char *line)
{
    if (strcmp(line,"l") == 0 || strcmp(line,"r") == 0) {
        job = CAP_NONE; selected = line[0] == 'l' ? 0U : 1U;
        say("selected %s %s\r\n", names[selected], available[selected] ? "ready" : "NOT FOUND"); return;
    }
    if (strcmp(line,"?") == 0) {
        say("l r raw zero p <mm> list undo finish live check <mm> show clear ?\r\n"); return;
    }
    if (strcmp(line,"raw") == 0) { raw_enabled = !raw_enabled; say("raw %s\r\n", raw_enabled ? "on" : "off"); return; }
    if (strcmp(line,"live") == 0) {
        if (!calibrated[selected]) { say("REJECT finish/load calibration first\r\n"); return; }
        live_enabled = !live_enabled; say("live %s\r\n", live_enabled ? "on" : "off"); return;
    }
    if (job != CAP_NONE && job != CAP_STREAM) { say("REJECT capture busy\r\n"); return; }
    pad_capture_t *capture = &captures[selected];
    if (strcmp(line,"list") == 0) {
        say("%s zero=%s points=%u raw XYZ in LSB\r\n", names[selected], capture->zeroed ? "yes" : "no", capture->count);
        if (capture->zeroed) { say("zero %.3f %.3f %.3f noise=%.3f uT\r\n", (double)capture->zero.xyz[0], (double)capture->zero.xyz[1], (double)capture->zero.xyz[2], (double)capture->zero.noise); }
        for (unsigned i = 0U; i < capture->count; ++i) {
            const pad_point_t *point = &capture->points[i];
            say("%u mm=%.3f XYZ=%.3f %.3f %.3f noise=%.3f uT\r\n", i+1U, (double)point->mm,
                (double)point->field.xyz[0], (double)point->field.xyz[1], (double)point->field.xyz[2], (double)point->field.noise);
        }
        return;
    }
    if (strcmp(line,"undo") == 0) {
        if (capture->count == 0U) { say("REJECT no point\r\n"); } else { --capture->count; say("last point removed\r\n"); } return;
    }
    if (strcmp(line,"show") == 0) { show_saved(); return; }
    if (strcmp(line,"clear") == 0) {
        if (!storage) { say("REJECT storage unavailable\r\n"); return; }
        esp_err_t e = nvs_erase_key(store, names[selected]);
        if (e == ESP_ERR_NVS_NOT_FOUND) { say("no saved calibration\r\n"); return; }
        if (e == ESP_OK) { e = nvs_commit(store); }
        if (e == ESP_OK) { calibrated[selected] = false; say("selected saved key cleared\r\n"); }
        else { say("clear failed: %s\r\n", esp_err_to_name(e)); }
        return;
    }
    if (strcmp(line,"finish") == 0) {
        pad_model_t candidate; const char *e = pad_cal_fit(capture, &candidate);
        if (e != NULL) { say("REJECT %s\r\n", e); }
        else { models[selected] = candidate; calibrated[selected] = true; save_model(); }
        return;
    }
    capture_job_t next = CAP_NONE; float mm = 0.0F;
    if (strcmp(line,"zero") == 0) { next = CAP_ZERO; }
    else if (strncmp(line,"p ",2U) == 0) {
        if (!parse_mm(line+2, &mm)) { say("REJECT numeric mm required\r\n"); return; }
        pad_capture_t trial = *capture; const pad_reading_t dummy = {0};
        const char *e = pad_cal_point(&trial, mm, &dummy);
        if (e != NULL) { say("REJECT %s\r\n", e); return; }
        next = CAP_POINT;
    } else if (strncmp(line,"check ",6U) == 0) {
        if (!parse_mm(line+6, &mm) || !calibrated[selected] || mm < 0.0F || mm > models[selected].mm[models[selected].count-1U]) {
            say("REJECT check requires calibrated in-range mm\r\n"); return;
        }
        for (unsigned i = 0U; i < models[selected].count; ++i) {
            if (fabsf(mm-models[selected].mm[i]) < 0.0001F) { say("REJECT use independent check point\r\n"); return; }
        }
        next = CAP_CHECK;
    } else { say("REJECT unknown command; ? for help\r\n"); return; }
    if (!available[selected]) { say("REJECT pad NOT FOUND\r\n"); return; }
    capture_start(next, mm); say("capturing %s; hold still\r\n", names[selected]);
}
/* High-resolution task wakeup avoids polling at a potentially 10 ms RTOS tick. */
static void wake(void *arg) { xTaskNotifyGive((TaskHandle_t)arg); }

/** @brief Initialize safe outputs, independently probe pads, then serve USB lines.
 * @note Runs forever. NVS failure disables storage without erasing any data.
 * Only the selected pad is sampled; switching preserves both working models.
 */
void app_main(void)
{
    motors_initialize();
    require_success(gpio_set_level(APP_SERVO_GPIO, 0U));
    require_success(gpio_set_direction(APP_SERVO_GPIO, GPIO_MODE_OUTPUT));
    require_success(gpio_set_level(APP_READER_SS_GPIO, 1U));
    require_success(gpio_set_direction(APP_READER_SS_GPIO, GPIO_MODE_OUTPUT));
    usb_serial_jtag_driver_config_t usb = {.rx_buffer_size=APP_USB_BUFFER_BYTES, .tx_buffer_size=APP_USB_BUFFER_BYTES};
    require_success(usb_serial_jtag_driver_install(&usb));
    const char *bus_error = qmc6309_init();
    for (unsigned pad = 0U; pad < 2U; ++pad) {
        int id = -1; const char *e = bus_error == NULL ? qmc6309_probe(pad, &id) : bus_error;
        available[pad] = e == NULL;
        if (id < 0) { say("%s NOT FOUND ID=unavailable %s\r\n", names[pad], e == NULL ? "" : e); }
        else { say("%s %s ID=0x%02X %s\r\n", names[pad], available[pad] ? "FOUND" : "NOT FOUND", (unsigned)id, e == NULL ? "" : e); }
    }
    esp_err_t e = nvs_flash_init();
    if (e == ESP_OK) { e = nvs_open("padcal", NVS_READWRITE, &store); }
    storage = e == ESP_OK;
    if (!storage) { say("storage disabled: %s; no erase attempted\r\n", esp_err_to_name(e)); }
    if (storage) { for (unsigned pad = 0U; pad < 2U; ++pad) { calibrated[pad] = load_model(pad, &models[pad]); } }
    say("selected left; ? for help. Capture zero with pad FREE.\r\n");
    const esp_timer_create_args_t timer_args = {.callback=wake, .arg=xTaskGetCurrentTaskHandle(), .name="pad_poll"};
    esp_timer_handle_t timer = NULL; require_success(esp_timer_create(&timer_args, &timer));
    char line[APP_LINE_BYTES]; size_t length = 0U; bool discard = false;
    report_us = esp_timer_get_time();
    for (;;) {
        flush_output();
        if (sizeof(output)-output_used > 4096U) {
            uint8_t byte;
            for (unsigned n = 0U; n < APP_LINE_BYTES; ++n) {
                const int got = usb_serial_jtag_read_bytes(&byte, 1U, 0U);
                if (got <= 0) { break; }
                if (byte == '\r' || byte == '\n') {
                    if (discard) { say("REJECT line too long/invalid\r\n"); }
                    else if (length != 0U) { line[length] = 0; command(line); }
                    length = 0U; discard = false;
                } else if (byte < 32U || byte > 126U || length+1U >= sizeof(line)) { discard = true; }
                else if (!discard) { line[length++] = (char)byte; }
                if (sizeof(output)-output_used <= 4096U) { break; }
            }
        }
        const int64_t now = esp_timer_get_time();
        if (now-report_us >= APP_REPORT_US) {
            report_us = now;
            if ((raw_enabled || live_enabled) && sizeof(output)-output_used > 4096U) {
                if (!available[selected]) { say("%s INVALID NOT FOUND\r\n", names[selected]); }
                else if (job == CAP_NONE) { capture_start(CAP_STREAM, 0.0F); }
                else if (job == CAP_STREAM) { say("%s WAITING 32 fresh samples\r\n", names[selected]); }
            }
        }
        if (job != CAP_NONE) {
            int16_t xyz[3]; const char *error = qmc6309_sample(selected, xyz);
            if (error == NULL) {
                last_sample_us = esp_timer_get_time(); error = pad_cal_add(&batch, xyz);
                if (error != NULL) { capture_result(error, NULL); }
                else if (batch.count == APP_SAMPLES) {
                    pad_reading_t reading; error = pad_cal_reading(&batch, &reading); capture_result(error, &reading);
                }
            } else if (strcmp(error,"WAITING") != 0) { capture_result(error, NULL); }
            else if (esp_timer_get_time()-last_sample_us >= APP_SAMPLE_TIMEOUT_US) { capture_result("no new sample for 100 ms", NULL); }
        }
        require_success(esp_timer_start_once(timer, 1000U));
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
}
