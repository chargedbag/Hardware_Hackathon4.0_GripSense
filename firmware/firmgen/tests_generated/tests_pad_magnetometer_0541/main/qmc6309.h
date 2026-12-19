/* Software I2C pad sensor ownership; calls serialized by main task. */
#ifndef QMC6309_H
#define QMC6309_H
#include <stdint.h>
/** @brief Configure released open-drain pad lines; returns NULL or error reason. */
const char *qmc6309_init(void);
/** @brief Probe and configure one pad.
 * @param[in] pad 0 left, 1 right.
 * @param[out] id Actual ID or -1 if unreadable. Borrowed during call.
 * @return NULL on success, otherwise static error reason. Blocks for reset delay.
 */
const char *qmc6309_probe(unsigned pad, int *id);
/** @brief Poll fresh XYZ, consuming read-to-clear status.
 * @param[in] pad 0 left, 1 right.
 * @param[out] xyz Borrowed three-element signed raw sample destination.
 * @return NULL for fresh data, "WAITING" if not ready, or error reason.
 * @note Bounded synchronous bus operation; no retained caller buffers.
 */
const char *qmc6309_sample(unsigned pad, int16_t xyz[3]);
#endif
