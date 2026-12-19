/** @file motion_internal.h
 * @brief Private axis/control boundary; ISR-shared fields require lock.
 */
#ifndef MOTION_INTERNAL_H
#define MOTION_INTERNAL_H
#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#define AXES 2U
#define COILS 4U
#define PHASES 8U
#define COMMAND_BYTES 64U
#define COMMAND_DEPTH 8U
#define TIMER_TICK_US 100U
#define LIMIT_HIGH_SAMPLES 5U
#define MAX_SWITCH_WINDOW_MM 3.0
#define START_US 1200U
#define FASTEST_US 900U
#define SLOW_HOME_US 2400U
#define RAMP_US 5U
#define DEBOUNCE_US INT64_C(5000)
#define JOG_MAX_MM 5.0
#define TRAVEL_FACTOR 1.3
#define SETTINGS_VERSION 1U
#define MAX_STEPS_MM 10000.0
#define MAX_INTERVAL_US 10000U
#define CONTROL_STACK_BYTES 6144U
#define INPUT_STACK_BYTES 2048U
#define TASK_PRIORITY 5U
typedef struct { double steps_mm; double low_mm; double high_mm; uint32_t interval_us; uint32_t inverted; } axis_config_t;
typedef struct { uint32_t version; axis_config_t axis[AXES]; } saved_config_t;
typedef struct {
    int64_t deadline_us;
    int32_t steps; uint32_t remaining; uint32_t elapsed_us; uint32_t interval_us;
    uint32_t cruise_us; uint32_t emitted; uint8_t high_samples; uint8_t phase;
    int8_t direction; bool active; bool hit_limit; bool io_fault; bool raw;
    bool stable; bool candidate; int64_t changed_us;
} axis_state_t;
/* Control owns settings writes; timer and snapshot readers take lock. */
extern portMUX_TYPE lock;
extern axis_state_t axes[AXES];
extern saved_config_t settings;
extern const gpio_num_t limit_pins[AXES];
extern bool referenced;
/** @brief Disable one stationary axis's coils. @param[in] a Axis 0 or 1.
 * @return true on GPIO success. @pre Control has revoked ISR activity.
 */
bool coils_off(unsigned int a);
/** @brief Energize the retained phase without moving.
 * @param[in] a Axis 0 or 1. @return false on invalid axis or GPIO failure.
 * @pre Sole control caller. Non-blocking.
 */
bool coils_hold(unsigned int a);
/** @brief Arm bounded relative travel. @param[in] a Axis 0 or 1.
 * @param[in] mm Signed travel in mm. @param[in] slow Use homing rate.
 * @return false for unsafe or substep requests. @pre Sole control caller.
 */
bool arm_move(unsigned int a, double mm, bool slow);
/** @brief Commit validated axis settings before publishing.
 * @param[in] next Borrowed candidate. @return true on durable success.
 * @pre Stationary axes, sole control caller.
 */
bool save_settings(const saved_config_t *next);
/** @brief Sample NC limits with unchanged 5 ms debounce from sensor task. */
void motion_sample_limits(void);
/** @brief Create command queue/control task after axis initialization.
 * @return true on success; false leaves command interface unavailable.
 */
bool control_port_init(void);
#endif
