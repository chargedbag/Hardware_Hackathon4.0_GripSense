/** @file board_port.c
 * @brief ESP-IDF GPIO inhibition and sole-owner bounded USB diagnostic console.
 */
#include "board_port.h"
#include "motion.h"
#include "net.h"
#include "sensors.h"
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

bool board_outputs_inhibit(void)
{
    const gpio_num_t coils[] = {APP_LIFT_IN1_GPIO, APP_LIFT_IN2_GPIO,
        APP_LIFT_IN3_GPIO, APP_LIFT_IN4_GPIO, APP_JAW_IN1_GPIO,
        APP_JAW_IN2_GPIO, APP_JAW_IN3_GPIO, APP_JAW_IN4_GPIO};
    bool succeeded = true;
    uint64_t mask = 0U;
    for (size_t i = 0U; i < sizeof(coils) / sizeof(coils[0]); ++i)
    {
        /* Preload every latch before any output driver is enabled. */
        if (gpio_set_level(coils[i], 0U) != ESP_OK)
        {
            succeeded = false;
        }
        mask |= UINT64_C(1) << (unsigned int)coils[i];
    }
    const gpio_config_t coil_config = {.pin_bit_mask = mask,
        .mode = GPIO_MODE_OUTPUT, .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE};
    if (gpio_config(&coil_config) != ESP_OK)
    {
        succeeded = false;
    }
    const gpio_config_t servo_config = {
        .pin_bit_mask = UINT64_C(1) << APP_SERVO_GPIO,
        .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE};
    if (gpio_config(&servo_config) != ESP_OK)
    {
        succeeded = false;
    }
    return succeeded;
}

/* Output is best effort when no host is draining USB; never wait forever. */
static void console_write(const char *text)
{
    const size_t length = strlen(text);
    const int written = usb_serial_jtag_write_bytes(text, length,
        pdMS_TO_TICKS(APP_CONSOLE_TX_WAIT_MS));
    if ((written < 0) || ((size_t)written != length))
    {
        /* Drop this diagnostic rather than stall startup or accumulate messages. */
        return;
    }
}

/* Reset reason is captured once; unknown future SDK values remain explicit. */
static const char *reset_name(esp_reset_reason_t reason)
{
    switch (reason)
    {
        case ESP_RST_POWERON: return "POWERON";
        case ESP_RST_EXT: return "EXTERNAL";
        case ESP_RST_SW: return "SOFTWARE";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INT_WDT";
        case ESP_RST_TASK_WDT: return "TASK_WDT";
        case ESP_RST_WDT: return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO: return "SDIO";
        case ESP_RST_USB: return "USB";
        case ESP_RST_JTAG: return "JTAG";
        case ESP_RST_EFUSE: return "EFUSE";
        case ESP_RST_PWR_GLITCH: return "POWER_GLITCH";
        case ESP_RST_CPU_LOCKUP: return "CPU_LOCKUP";
        default: return "UNKNOWN";
    }
}

/* The command and periodic report share one snapshot formatter. */
static void print_status(esp_reset_reason_t reason)
{
    char output[APP_STATUS_BUFFER_BYTES];
    motion_status(output, sizeof(output));
    console_write(output);
    net_status(output,sizeof(output));
    console_write(output);
    const int length = snprintf(output, sizeof(output),
        "uptime_ms=%" PRId64 " free_heap_bytes=%" PRIu32
        " reset=%s(%d) other_sensors=unavailable\r\n",
        esp_timer_get_time() / INT64_C(1000), esp_get_free_heap_size(),
        reset_name(reason), (int)reason);
    if ((length > 0) && ((size_t)length < sizeof(output)))
    {
        console_write(output);
    }
    /* These application tasks persist once created. Never pass a missing
     * handle as NULL: FreeRTOS would report the caller instead. */
    static const char *const task_names[] = {"main","control","inputs","sensors","net","httpd"};
    for (size_t i=0U; i<sizeof(task_names)/sizeof(task_names[0]); ++i)
    {
        TaskHandle_t task=xTaskGetHandle(task_names[i]);
        if (task==NULL)
        {
            (void)snprintf(output,sizeof(output),"stack_min_free_bytes %s=unavailable\r\n",task_names[i]);
        }
        else
        {
            const size_t free_bytes=(size_t)uxTaskGetStackHighWaterMark(task)*sizeof(StackType_t);
            (void)snprintf(output,sizeof(output),"stack_min_free_bytes %s=%zu\r\n",task_names[i],free_bytes);
        }
        console_write(output);
    }
}

/* Exact whole-line matching rejects arguments rather than ignoring them. */
static void dispatch_command(const char *line, bool *quiet, esp_reset_reason_t reason)
{
    if (strcmp(line, "help") == 0)
    {
        console_write("pick L|R | dryrun L|R | show | set box_w|squeeze|place_h <mm> | home | jog lift|jaw <mm> | lift <mm> | jaw <mm> | stop | invert lift|jaw | cal lift|jaw <steps_per_mm> | turn -90|0|90 | servo off | servo min|max|trim <us> | servo dir normal|reverse | irjaw_active low|high | limits | status | reboot | quiet\r\n");
    }
    else if (strcmp(line, "status") == 0)
    {
        print_status(reason);
    }
    else if (strcmp(line, "quiet") == 0)
    {
        *quiet = !*quiet;
        console_write(*quiet ? "periodic status OFF\r\n" : "periodic status ON\r\n");
    }
    else if (strcmp(line, "reboot") == 0)
    {
        console_write("rebooting\r\n");
        esp_restart();
    }
    else if (strncmp(line,"wifi ",5U)==0)
    {
        console_write(net_wifi(line+5) ? "hotspot saved\r\n" : "invalid hotspot or persistence unavailable\r\n");
    }
    else if (strncmp(line,"rfid ",5U)==0 || strncmp(line,"arch ",5U)==0)
    {
        sensor_request_t request={.console=true,.accepted_us=esp_timer_get_time()};
        bool valid=true;
        if (strcmp(line,"rfid info")==0) { request.op=SENSOR_INFO; }
        else if (strcmp(line,"rfid read")==0) { request.op=SENSOR_READ; }
        else if (strcmp(line,"rfid test")==0) { request.op=SENSOR_TEST; console_write("test writes blocks 4-6 temporarily; do not remove tag until restore completes\r\n"); }
        else if (strcmp(line,"arch read")==0) { request.op=SENSOR_ARCH_READ; }
        else
        {
            char pair[8],extra; unsigned level;
            valid=sscanf(line,"arch cal %7s %u %c",pair,&level,&extra)==2 && level<3U && (strcmp(pair,"top")==0 || strcmp(pair,"side")==0);
            if (valid) { request.op=SENSOR_CAL; request.pair=strcmp(pair,"top")==0 ? 0U : 1U; request.level=level; }
        }
        console_write(!valid ? "BAD_ARG\r\n" : (sensors_submit(&request) ? "sensor queued\r\n" : "BUSY\r\n"));
    }
    else if (line[0] != '\0')
    {
        console_write(motion_command(line) ? "queued\r\n" : "motion queue unavailable/full\r\n");
    }
}

void board_console_run(void)
{
    if (usb_serial_jtag_is_driver_installed())
    {
        return;
    }
    usb_serial_jtag_driver_config_t config = {
        .tx_buffer_size = APP_CONSOLE_USB_BUFFER_BYTES,
        .rx_buffer_size = APP_CONSOLE_USB_BUFFER_BYTES};
    if (usb_serial_jtag_driver_install(&config) != ESP_OK)
    {
        return;
    }
    /* Route VFS logging through the same interrupt-driven transport as replies. */
    usb_serial_jtag_vfs_use_driver();
    const esp_reset_reason_t reason = esp_reset_reason();
    char line[256];
    size_t used = 0U;
    bool overflow = false;
    bool quiet = true;
    int64_t last_report_us = esp_timer_get_time();
    if (!net_init()) { console_write("network initialization failed; motion diagnostics remain available\r\n"); }
    if (!sensors_init()) { console_write("sensor task unavailable; existing services remain active\r\n"); }
    console_write("rfid info|read|test; arch read; arch cal top|side 0|1|2\r\n");
    console_write("GripSense STOPPED; explicit home or <=5 mm jog only. Type help\r\n");
    print_status(reason);
    for (;;)
    {
        sensor_result_t result;
        if (sensors_result(true,&result))
        {
            char report[256];
            (void)snprintf(report,sizeof(report),"sensor %s version=%02X uid=%s top_mv=%d side_mv=%d valid=%d w1=%d w2=%d s1=%d s2=%d restore=%s\r\n",result.error[0]=='\0' ? "OK" : result.error,result.version,result.uid,result.mv[0],result.mv[1],result.valid,result.bits[0],result.bits[1],result.bits[2],result.bits[3],result.request.op!=SENSOR_TEST ? "not-run" : (result.restore_failed ? "FAILED" : (result.error[0]=='\0' ? "verified" : "not-established")));
            console_write(report);
            if (result.request.op==SENSOR_READ && result.error[0]=='\0')
            {
                for (unsigned i=0;i<3U;++i)
                { char hex[35]; for (unsigned k=0;k<16U;++k) { (void)snprintf(hex+k*2U,3,"%02X",result.blocks[i][k]); } strcpy(hex+32,"\r\n"); console_write(hex); }
            }
        }
        char received = '\0';
        const int count = usb_serial_jtag_read_bytes(&received, 1U,
            pdMS_TO_TICKS(APP_CONSOLE_RX_WAIT_MS));
        if (count == 1)
        {
            if ((received == '\r') || (received == '\n'))
            {
                if (overflow)
                {
                    console_write("Command too long; discarded\r\n");
                }
                else
                {
                    line[used] = '\0';
                    dispatch_command(line, &quiet, reason);
                    memset(line,0,sizeof(line));
                }
                used = 0U;
                overflow = false;
            }
            else if ((received == '\b') || (received == '\177'))
            {
                if (used > 0U)
                {
                    --used;
                }
            }
            else if (!overflow)
            {
                if ((received < ' ') || (received > '~') || (used >= sizeof(line) - 1U))
                {
                    overflow = true;
                }
                else
                {
                    line[used++] = received;
                }
            }
        }
        else if (count < 0)
        {
            console_write("USB receive error\r\n");
        }
        const int64_t now_us = esp_timer_get_time();
        if (now_us - last_report_us >= APP_STATUS_PERIOD_US)
        {
            /* Skip missed periods; never emit catch-up bursts. */
            last_report_us = now_us;
            if (!quiet)
            {
                print_status(reason);
            }
        }
    }
}
