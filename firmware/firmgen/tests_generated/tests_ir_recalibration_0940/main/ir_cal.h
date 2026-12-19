/* Portable arch IR capture validation and exact persisted calibration layout. */
#ifndef IR_CAL_H
#define IR_CAL_H
#include <stdint.h>
#include "app_config.h"
typedef struct { uint32_t magic; int mv[2][3]; uint8_t mask[2]; } calibration_t;
typedef struct { int mean[2]; int minimum[2]; int maximum[2]; } ir_capture_t;
/** @brief Aggregate actual millivolt samples and check the selected command.
 * @param[in] index Command index 0..7 (top then side).
 * @param[in] samples Borrowed 20 by 2 nonnegative millivolt readings.
 * @param[out] result Statistics, valid for either acceptance or range rejection.
 * @return NULL if accepted, otherwise OUT_OF_RANGE, UNSTABLE or ADC_ERROR.
 * @note No hardware calls; invalid arguments leave result unchanged.
 */
const char *ir_cal_check(unsigned index, const int samples[APP_READINGS][2], ir_capture_t *result);
/** @brief Derive the exact NVS blob from eight accepted capture means.
 * @param[in] means Borrowed eight accepted nonnegative means in command order.
 * @param[out] result Zero-padded blob, modified only on success.
 * @return NULL on success, otherwise INVALID_ARG, SINGLE_MISMATCH or LEVEL_SPACING.
 * @pre Caller has collected all eight accepted captures. No hardware side effects.
 */
const char *ir_cal_levels(const int means[8], calibration_t *result);
#endif
