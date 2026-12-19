/* Lift-only test configuration; fixed Rev D wiring from docs/PIN_MAP.md. */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H
#define APP_COIL_PINS {9, 8, 4, 5, 24, 23, 15, 10}
#define APP_LIFT_PINS {9, 8, 4, 5}
#define APP_READER_SS_GPIO (28)
#define APP_SERVO_GPIO (1)
#define APP_STEPS_PER_TURN (4096U)
#define APP_TURNS_PER_LEG (5U)
#define APP_STEPS_PER_LEG (APP_STEPS_PER_TURN * APP_TURNS_PER_LEG)
#define APP_RAMP_STEPS (200U)
#define APP_START_PERIOD_US (4000U)
#define APP_RUN_PERIOD_US (2000U)
#define APP_PAUSE_US (1000000LL)
#define APP_RX_POLL_US (1000U)
#define APP_REPORT_BYTES (2048U)
#define APP_USB_BUFFER_BYTES (256U)
#define APP_COMMAND_BATCH_BYTES (APP_USB_BUFFER_BYTES)
#endif
