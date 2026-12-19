/* Rev D pad calibration hardware and bounded application resources. */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H
#define APP_COIL_PINS {9,8,4,5,24,23,15,10}
#define APP_SERVO_GPIO (1)
#define APP_READER_SS_GPIO (28)
#define APP_PAD_SCL (7)
#define APP_PAD_LEFT_SDA (25)
#define APP_PAD_RIGHT_SDA (11)
#define APP_I2C_EDGE_US (10U)
#define APP_I2C_STRETCH_US (2000)
#define APP_PAD_ADDRESS (0x7CU)
#define APP_SAMPLES (32U)
#define APP_POINTS (8U)
#define APP_SAMPLE_TIMEOUT_US (100000)
#define APP_REPORT_US (200000)
#define APP_LINE_BYTES (80U)
#define APP_USB_BUFFER_BYTES (4096U)
#endif
