/** @file motion.h
 * @brief Control-task boundary for two independently timed stepper axes.
 */
#ifndef MOTION_H
#define MOTION_H
#include <stdbool.h>
#include <stddef.h>
/** @brief Plain copied control state; positions are emitted-step estimates in mm. */
typedef struct {
    double lift_mm, jaw_mm, turn_deg;
    bool carry;
    bool referenced, lift_limit, jaw_limit, ir_raw, ir_blocked, ir_valid, servo_on;
    char state[24], error[64];
} motion_snapshot_t;
/** @brief Copy latest control snapshot without formatting or I/O.
 * @param[out] output Borrowed destination; NULL is ignored.
 */
void motion_snapshot(motion_snapshot_t *output);
/** @brief Latch a startup diagnostic while leaving all command entry points disabled.
 * @param[in] reason Static diagnostic text copied immediately.
 */
void motion_startup_failed(const char *reason);
/** @brief Initialize settings, limit sampling, timer and sole motor control task.
 * @return true if all resources initialized; false leaves outputs inhibited.
 * @pre Call once after board_outputs_inhibit(). Does not initiate motion.
 */
bool motion_init(void);
/** @brief Queue a console command without waiting for motion completion.
 * @param[in] line Borrowed NUL-terminated command, fewer than 64 bytes.
 * @return true if accepted into queue; false if full or not initialized.
 * @note Non-blocking; only the control task changes motion state.
 */
bool motion_command(const char *line);
/** @brief Format a coherent position and limit snapshot.
 * @param[out] output Writable borrowed output buffer.
 * @param[in] capacity Buffer capacity in bytes, including terminator.
 * @note Positions before reference are relative, not absolute measurements.
 */
void motion_status(char *output, size_t capacity);
#endif
