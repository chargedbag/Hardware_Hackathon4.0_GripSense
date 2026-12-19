/** @file control.h
 * @brief Startup safety orchestration for console-controlled stepper motion.
 */
#ifndef CONTROL_H
#define CONTROL_H
#include <stdbool.h>
/** @brief Inhibit actuators, then initialize settings, limits, timer and control task.
 * @return true when inhibition and motion initialization succeed; false otherwise.
 * @pre Called once by app_main before console startup; initializes NVS and RTOS resources. No motion is requested.
 */
bool control_start_stopped(void);
#endif
