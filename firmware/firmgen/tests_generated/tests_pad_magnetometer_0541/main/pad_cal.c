/* Hardware-free raw averaging and monotonic pad compression interpolation. */
#include "pad_cal.h"
#include <math.h>
#include <stddef.h>
#include <string.h>
void pad_cal_begin(pad_batch_t *batch)
{
    if (batch != NULL) { memset(batch, 0, sizeof(*batch)); }
}
const char *pad_cal_add(pad_batch_t *batch, const int16_t xyz[3])
{
    if (batch == NULL || xyz == NULL || batch->count >= APP_SAMPLES) { return "sample argument"; }
    for (unsigned i = 0U; i < 3U; ++i) {
        if (xyz[i] < -30000 || xyz[i] > 30000) { return "axis range"; }
        if (batch->count == 0U || xyz[i] < batch->low[i]) { batch->low[i] = xyz[i]; }
        if (batch->count == 0U || xyz[i] > batch->high[i]) { batch->high[i] = xyz[i]; }
        if ((int32_t)batch->high[i] - batch->low[i] > 200) { return "pad moving"; }
        batch->sum[i] += xyz[i];
    }
    ++batch->count;
    return NULL;
}
const char *pad_cal_reading(const pad_batch_t *batch, pad_reading_t *reading)
{
    if (batch == NULL || reading == NULL || batch->count != APP_SAMPLES) { return "32 samples required"; }
    float squared_spread = 0.0F;
    for (unsigned i = 0U; i < 3U; ++i) {
        reading->xyz[i] = (float)(batch->sum[i] / APP_SAMPLES);
        const float spread_ut = (float)((int32_t)batch->high[i] - batch->low[i]) * 0.1F;
        squared_spread += spread_ut * spread_ut;
    }
    /* Euclidean peak-to-peak bound is conservative for any fitted direction;
     * unlike standard error it does not hide movement by averaging it down. */
    reading->noise = sqrtf(squared_spread);
    return NULL;
}
const char *pad_cal_point(pad_capture_t *capture, float mm, const pad_reading_t *reading)
{
    if (capture == NULL || reading == NULL) { return "argument"; }
    if (!capture->zeroed) { return "zero first"; }
    if (!isfinite(mm) || mm < 0.2F || mm > 10.0F) { return "point range 0.2..10 mm"; }
    if (capture->count >= APP_POINTS) { return "8 points maximum"; }
    for (unsigned i = 0U; i < capture->count; ++i) {
        if (fabsf(mm - capture->points[i].mm) < 0.19999F) { return "points must differ by 0.2 mm"; }
    }
    capture->points[capture->count].mm = mm;
    capture->points[capture->count].field = *reading;
    ++capture->count;
    return NULL;
}
bool pad_cal_valid(const pad_model_t *model)
{
    if (model == NULL || model->count < 4U || model->count > APP_POINTS+1U) { return false; }
    float norm = 0.0F;
    for (unsigned i = 0U; i < 3U; ++i) {
        if (!isfinite(model->zero[i]) || fabsf(model->zero[i]) > 30000.0F || !isfinite(model->direction[i])) { return false; }
        norm += model->direction[i]*model->direction[i];
    }
    if (fabsf(norm - 1.0F) > 0.001F || model->mm[0] != 0.0F || model->signal[0] != 0.0F) { return false; }
    for (unsigned i = 1U; i < model->count; ++i) {
        if (!isfinite(model->mm[i]) || !isfinite(model->signal[i]) || model->mm[i] > 10.0F ||
            model->mm[i]-model->mm[i-1U] < 0.19999F || model->signal[i]-model->signal[i-1U] < 20.0F) { return false; }
    }
    return true;
}
const char *pad_cal_fit(const pad_capture_t *capture, pad_model_t *model)
{
    if (capture == NULL || model == NULL || !capture->zeroed || capture->count < 3U || capture->count > APP_POINTS) { return "zero and 3..8 points required"; }
    pad_point_t sorted[APP_POINTS];
    memcpy(sorted, capture->points, capture->count * sizeof(sorted[0]));
    for (unsigned i = 1U; i < capture->count; ++i) {
        const pad_point_t value = sorted[i]; unsigned j = i;
        while (j > 0U && sorted[j-1U].mm > value.mm) { sorted[j] = sorted[j-1U]; --j; }
        sorted[j] = value;
    }
    pad_model_t candidate = {0}; candidate.count = capture->count + 1U;
    float norm = 0.0F;
    for (unsigned axis = 0U; axis < 3U; ++axis) {
        candidate.zero[axis] = capture->zero.xyz[axis];
        candidate.direction[axis] = (sorted[capture->count-1U].field.xyz[axis] - candidate.zero[axis]) * 0.1F;
        norm += candidate.direction[axis]*candidate.direction[axis];
    }
    norm = sqrtf(norm);
    if (!isfinite(norm) || norm <= 0.0F) { return "no magnetic direction"; }
    for (unsigned axis = 0U; axis < 3U; ++axis) { candidate.direction[axis] /= norm; }
    float previous_noise = capture->zero.noise;
    for (unsigned i = 0U; i < capture->count; ++i) {
        const unsigned index = i+1U;
        candidate.mm[index] = sorted[i].mm;
        for (unsigned axis = 0U; axis < 3U; ++axis) {
            candidate.signal[index] += (sorted[i].field.xyz[axis]-candidate.zero[axis])*0.1F*candidate.direction[axis];
        }
        const float rise = candidate.signal[index]-candidate.signal[index-1U];
        const float noise = fmaxf(previous_noise, sorted[i].field.noise);
        if (!isfinite(noise) || rise < 20.0F || rise < 5.0F*noise) { return "signal rise below 20 uT or 5x noise"; }
        previous_noise = sorted[i].field.noise;
    }
    if (!pad_cal_valid(&candidate)) { return "invalid fitted model"; }
    *model = candidate; return NULL;
}
const char *pad_cal_mm(const pad_model_t *model, const pad_reading_t *reading, float *mm)
{
    if (!pad_cal_valid(model) || reading == NULL || mm == NULL) { return "no valid calibration"; }
    float signal = 0.0F;
    for (unsigned i = 0U; i < 3U; ++i) {
        if (!isfinite(reading->xyz[i])) { return "invalid field"; }
        signal += (reading->xyz[i]-model->zero[i])*0.1F*model->direction[i];
    }
    if (signal <= 0.0F) { *mm = 0.0F; return NULL; }
    if (signal > model->signal[model->count-1U]) { return "OVER"; }
    for (unsigned i = 1U; i < model->count; ++i) {
        if (signal <= model->signal[i]) {
            const float fraction = (signal-model->signal[i-1U])/(model->signal[i]-model->signal[i-1U]);
            *mm = model->mm[i-1U]+fraction*(model->mm[i]-model->mm[i-1U]); return NULL;
        }
    }
    return "invalid signal";
}
