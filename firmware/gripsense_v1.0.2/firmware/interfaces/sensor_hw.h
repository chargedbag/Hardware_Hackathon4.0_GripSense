/** @file sensor_hw.h
 * @brief Worker-only hardware boundary; owns shared SPI/ADC resources.
 */
#ifndef SENSOR_HW_H
#define SENSOR_HW_H
#include "sensors.h"
/** @brief Initialize reader and calibration storage; log hardware failures without aborting. */
void sensor_hw_init(void);
/** @brief Execute a worker-owned request with bounded polling and unconditional cleanup.
 * @param[in,out] result Non-null owned request/result, used only during this call.
 */
void sensor_hw_run(sensor_result_t *result);
#endif
