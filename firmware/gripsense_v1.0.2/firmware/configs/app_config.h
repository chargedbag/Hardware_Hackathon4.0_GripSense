/** @file app_config.h
 * @brief Console timing and bounded buffers for motion commands and diagnostics. Pins are in pins.h.
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H
#include "pins.h"
#define APP_STATUS_PERIOD_US INT64_C(2000000)
#define APP_CONSOLE_RX_WAIT_MS 20U
#define APP_CONSOLE_TX_WAIT_MS 20U
#define APP_CONSOLE_USB_BUFFER_BYTES 256U
#define APP_STATUS_BUFFER_BYTES 512U
#define APP_RFID_SPI_HZ 1000000
#define APP_ARCH_SETTLE_MS 5U
#define APP_ARCH_ADC_SAMPLES 32U
#define APP_ARCH_MIN_LEVEL_MV 300
/* Millivolts for 0, 1 and 2 sensors covered, measured on the real arch on 19 Dec 2026. */
#define APP_ARCH_DEFAULT_TOP_MV {3260,1159,102}
#define APP_ARCH_DEFAULT_SIDE_MV {3259,1154,106}
#define APP_SENSOR_BUDGET_US INT64_C(1200000)
#endif
