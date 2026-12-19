/* Hardware-independent range checks and level arithmetic for arch IR. */
#include "ir_cal.h"
#include <stddef.h>
#include <string.h>
#include <limits.h>

const char *ir_cal_check(unsigned index, const int samples[APP_READINGS][2], ir_capture_t *result)
{
    if (index >= 8U || samples == NULL || result == NULL) { return "ADC_ERROR"; }
    ir_capture_t candidate = {0};
    for (unsigned pair = 0U; pair < 2U; ++pair) {
        int64_t sum = 0;
        candidate.minimum[pair] = INT_MAX;
        for (unsigned n = 0U; n < APP_READINGS; ++n) {
            const int mv = samples[n][pair];
            if (mv < 0) { return "ADC_ERROR"; }
            sum += mv;
            if (mv < candidate.minimum[pair]) { candidate.minimum[pair] = mv; }
            if (mv > candidate.maximum[pair]) { candidate.maximum[pair] = mv; }
        }
        candidate.mean[pair] = (int)((sum + APP_READINGS / 2U) / APP_READINGS);
    }
    *result = candidate;
    const unsigned pair = index / 4U;
    const unsigned position = index % 4U;
    const int lower = position == 0U ? APP_EMPTY_MIN_MV : (position == 3U ? APP_BOTH_MIN_MV : APP_SINGLE_MIN_MV);
    const int upper = position == 0U ? APP_EMPTY_MAX_MV : (position == 3U ? APP_BOTH_MAX_MV : APP_SINGLE_MAX_MV);
    if (candidate.mean[pair] < lower || candidate.mean[pair] > upper) { return "OUT_OF_RANGE"; }
    if (candidate.maximum[pair] - candidate.minimum[pair] > APP_SPREAD_MV) { return "UNSTABLE"; }
    return NULL;
}

const char *ir_cal_levels(const int means[8], calibration_t *result)
{
    if (means == NULL || result == NULL) { return "INVALID_ARG"; }
    calibration_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = UINT32_C(0x41524331);
    for (unsigned pair = 0U; pair < 2U; ++pair) {
        const unsigned base = pair * 4U;
        for (unsigned n = 0U; n < 4U; ++n) {
            if (means[base+n] < 0) { return "INVALID_ARG"; }
        }
        const int64_t difference = (int64_t)means[base+1U] - means[base+2U];
        if (difference > APP_SEPARATION_MV || difference < -APP_SEPARATION_MV) { return "SINGLE_MISMATCH"; }
        candidate.mv[pair][0] = means[base];
        candidate.mv[pair][1] = (int)(((int64_t)means[base+1U] + means[base+2U] + 1) / 2);
        candidate.mv[pair][2] = means[base+3U];
        for (unsigned a = 0U; a < 3U; ++a) {
            for (unsigned b = a+1U; b < 3U; ++b) {
                const int64_t gap = (int64_t)candidate.mv[pair][a] - candidate.mv[pair][b];
                if (gap > -APP_SEPARATION_MV && gap < APP_SEPARATION_MV) { return "LEVEL_SPACING"; }
            }
        }
        candidate.mask[pair] = 7U;
    }
    memcpy(result, &candidate, sizeof(candidate));
    return NULL;
}
