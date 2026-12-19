/** @file pins.h
 * @brief Rev D carrier pin ownership from docs/PIN_MAP.md; no GPIO operations.
 * GPIO0 is input-only by project policy. GPIO13/14 are USB, 16..22 flash.
 */
#ifndef PINS_H
#define PINS_H
#define APP_LIFT_IN1_GPIO 9
#define APP_LIFT_IN2_GPIO 8
#define APP_LIFT_IN3_GPIO 4
#define APP_LIFT_IN4_GPIO 5
#define APP_JAW_IN1_GPIO 24
#define APP_JAW_IN2_GPIO 23
#define APP_JAW_IN3_GPIO 15
#define APP_JAW_IN4_GPIO 10
#define APP_SERVO_GPIO 1
#define APP_SERVO_CURRENT_GPIO 6
#define APP_LIFT_LIMIT_GPIO 26
#define APP_JAW_LIMIT_GPIO 27
#define APP_RFID_SCK_ARCH_TOP_GPIO 2
#define APP_RFID_MOSI_ARCH_SIDE_GPIO 3
#define APP_RFID_MISO_GPIO 12
#define APP_RFID_SS_GPIO 28
#define APP_PADS_SCL_GPIO 7
#define APP_PAD_LEFT_SDA_GPIO 25
#define APP_PAD_RIGHT_SDA_GPIO 11
#define APP_JAW_IR_GPIO 0
#define APP_USB_DM_GPIO 13
#define APP_USB_DP_GPIO 14
/* RC522 reset is tied to 3V3; IRQ is not connected. SS must be high at reset.
 * Limit inputs have external pull-ups: high means pressed or broken wire.
 * Shared SPI/ADC pins must be arbitrated before either peripheral is added.
 */
#endif
