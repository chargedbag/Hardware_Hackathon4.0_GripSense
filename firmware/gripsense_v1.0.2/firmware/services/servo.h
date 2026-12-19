/** @file servo.h
 * @brief Control-owned turntable trajectory and persistent pulse calibration.
 */
#ifndef SERVO_H
#define SERVO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/** @brief Load calibration without enabling PWM. @return false on NVS failure. */
bool servo_init(void);
/** @brief Start zero reference or ramp to a target.
 * @param[in] degrees Target in [-90,90] degrees.
 * @param[in] home Permit first zero pulse without feedback.
 * @return false on invalid target or PWM failure. @pre Sole control caller, interlocks checked.
 */
bool servo_move(double degrees, bool home);
/** @brief Advance trajectory without waiting; missed frames do not catch up.
 * @return false on PWM failure. @pre Sole control caller.
 */
bool servo_update(void);
/** @brief Cancel trajectory while retaining last commanded pulse. */
void servo_freeze(void);
/** @brief Disable pulses. @return false on LEDC failure. @pre Sole control caller. */
bool servo_off(void);
/** @brief Query trajectory activity. @return true while ramping. @pre Control task only. */
bool servo_busy(void);
/** @brief Query output enable. @return true if pulses enabled. @pre Control task only. */
bool servo_enabled(void);
/** @brief Read commanded angle, not feedback. @return Degrees or NAN when disabled. */
double servo_angle(void);
/** @brief Validate and commit a calibration command while off.
 * @param[in] line Borrowed command. @return true on durable valid setting.
 */
bool servo_setting(const char *line);
#endif
