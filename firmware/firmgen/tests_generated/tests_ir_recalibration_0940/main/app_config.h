/* Rev D arch IR pins and bounded capture/console resources. */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H
#define APP_COIL_PINS {9,8,4,5,24,23,15,10}
#define APP_SERVO_GPIO (1)
#define APP_READER_SS_GPIO (28)
#define APP_TOP_GPIO (2)
#define APP_SIDE_GPIO (3)
#define APP_TOP_CHANNEL (1)
#define APP_SIDE_CHANNEL (2)
#define APP_READINGS (20U)
#define APP_CONVERSIONS (32U)
#define APP_INTERVAL_MS (50U)
#define APP_SPREAD_MV (150)
#define APP_SEPARATION_MV (300)
#define APP_EMPTY_MIN_MV (2600)
#define APP_EMPTY_MAX_MV (3400)
#define APP_SINGLE_MIN_MV (700)
#define APP_SINGLE_MAX_MV (1700)
#define APP_BOTH_MIN_MV (20)
#define APP_BOTH_MAX_MV (450)
#define APP_LINE_BYTES (80U)
#define APP_USB_BUFFER_BYTES (4096U)
#endif
