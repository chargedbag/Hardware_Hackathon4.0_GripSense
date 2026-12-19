/** @file pick.h
 * @brief Portable, control-owned steps-grip sequence; owns no hardware resources.
 */
#ifndef PICK_H
#define PICK_H
#include <stdbool.h>
#include <stdint.h>
typedef enum { PICK_IDLE, PICK_LOWER, PICK_CLOSE, PICK_CHECK, PICK_LIFT, PICK_TURN, PICK_LOWER_PLACE, PICK_RELEASE, PICK_RAISE, PICK_RETURN, PICK_OPEN, PICK_STOPPED } pick_state_t;
typedef struct {
    pick_state_t state;
    bool dryrun, carry, hold, failed, entered, clear_timing;
    char carriage;
    uint64_t entered_us, clear_us;
} pick_t;
/** @brief Start LOWER from IDLE after caller validates all start interlocks.
 * @param[in,out] p Control-owned context, non-null.
 * @param[in] carriage Destination L or R.
 * @param[in] dryrun Bypass grip sensor checks only.
 * @param[in] now_us Monotonic microseconds.
 * @return true on start; false on invalid input or non-IDLE state. Non-blocking.
 */
bool pick_start(pick_t *p, char carriage, bool dryrun, uint64_t now_us);
/** @brief Advance a completed state; CHECK requires 300 ms. No hardware access.
 * @param[in,out] p Non-null control-owned context.
 * @param[in] complete Current movement completed successfully.
 * @param[in] valid Jaw sensor validity.
 * @param[in] blocked Jaw beam blocked.
 * @param[in] now_us Monotonic microseconds.
 * @return Event string or NULL; caller emits it once. Non-blocking.
 */
const char *pick_tick(pick_t *p, bool complete, bool valid, bool blocked, uint64_t now_us);
/** @brief Latch failure, choosing pre-lift recovery or powered carrying stop.
 * @param[in,out] p Non-null context; holding is retained on STOPPED.
 */
void pick_fail(pick_t *p);
/** @brief Cancel sequence without releasing a potentially held box.
 * @param[in,out] p Non-null context. Non-blocking.
 */
void pick_stop(pick_t *p);
/** @brief Return protocol state name.
 * @param[in] p Borrowed non-null context.
 * @return Static name, or STOPPED for invalid input.
 */
const char *pick_state_name(const pick_t *p);
#endif
