/** @file inputs.h
 * @brief Jaw IR debounced snapshot and persisted active polarity.
 */
#ifndef INPUTS_H
#define INPUTS_H
#include <stdbool.h>
/** @brief Initialize no-pull GPIO0 and sensor task. @return false on failure. */
bool inputs_init(void);
/** @brief Copy synchronized IR state.
 * @param[out] raw Electrical level, nonnull.
 * @param[out] blocked Debounced decoded level, nonnull.
 * @param[out] valid True after 20 ms qualification, nonnull.
 */
void inputs_snapshot(bool *raw, bool *blocked, bool *valid);
/** @brief Persist active polarity before changing decoding.
 * @param[in] high True for active-high. @return false on NVS failure.
 */
bool inputs_set_active(bool high);
#endif
