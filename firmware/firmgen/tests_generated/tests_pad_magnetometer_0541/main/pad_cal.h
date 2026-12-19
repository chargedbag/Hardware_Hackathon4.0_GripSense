/* Pure pad calibration data and maths; no hardware or SDK dependencies. */
#ifndef PAD_CAL_H
#define PAD_CAL_H
#include <stdbool.h>
#include <stdint.h>
#include "app_config.h"
typedef struct { float xyz[3]; float noise; } pad_reading_t;
typedef struct { float mm; pad_reading_t field; } pad_point_t;
typedef struct {
    bool zeroed;
    unsigned count;
    pad_reading_t zero;
    pad_point_t points[APP_POINTS];
} pad_capture_t;
typedef struct {
    float zero[3];
    float direction[3];
    unsigned count;
    float mm[APP_POINTS+1U];
    float signal[APP_POINTS+1U];
} pad_model_t;
typedef struct {
    unsigned count;
    double sum[3];
    int16_t low[3];
    int16_t high[3];
} pad_batch_t;
/** @brief Reset borrowed batch before collecting 32 fresh samples.
 * @param[out] batch Non-NULL destination; no hardware access.
 */
void pad_cal_begin(pad_batch_t *batch);
/** @brief Accumulate raw XYZ; range/spread errors invalidate this batch.
 * @param[in,out] batch Non-NULL batch with fewer than 32 samples.
 * @param[in] xyz Three borrowed raw signed axes.
 * @return NULL or static rejection reason; no I/O.
 */
const char *pad_cal_add(pad_batch_t *batch, const int16_t xyz[3]);
/** @brief Obtain mean raw axes and conservative noise bound in uT.
 * @param[in] batch Exactly 32 accepted samples.
 * @param[out] reading Borrowed result, written on success only.
 * @return NULL or reason. Nonblocking, pure maths.
 */
const char *pad_cal_reading(const pad_batch_t *batch, pad_reading_t *reading);
/** @brief Validate point range, separation and capture ordering.
 * @param[in,out] capture Working state with a zero.
 * @param[in] mm Known compression in 0.2..10 mm.
 * @param[in] reading Valid 32-sample reading, copied on success.
 * @return NULL or reason; unchanged on error.
 */
const char *pad_cal_point(pad_capture_t *capture, float mm, const pad_reading_t *reading);
/** @brief Fit sorted piecewise linear signal with zero and noise checks.
 * @param[in] capture Zero plus 3..8 known captures.
 * @param[out] model Result only on successful fit.
 * @return NULL or reason. No hardware calls.
 */
const char *pad_cal_fit(const pad_capture_t *capture, pad_model_t *model);
/** @brief Validate loaded numeric model independently of storage CRC.
 * @param[in] model Borrowed candidate.
 * @return true for finite normalized monotonic model, false otherwise.
 */
bool pad_cal_valid(const pad_model_t *model);
/** @brief Convert valid field using interpolation; never extrapolate high.
 * @param[in] model Valid fitted model.
 * @param[in] reading Valid field in raw LSB.
 * @param[out] mm Compression, clamped at zero below range.
 * @return NULL, "OVER", or invalid argument/model reason.
 */
const char *pad_cal_mm(const pad_model_t *model, const pad_reading_t *reading, float *mm);
#endif
