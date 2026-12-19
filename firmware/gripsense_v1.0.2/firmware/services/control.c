/** @file control.c
 * @brief Inhibit outputs before initializing platform motion and its control task.
 */
#include "control.h"
#include "board_port.h"
#include "motion.h"
#include "control_port.h"
bool control_start_stopped(void)
{
    if (!board_outputs_inhibit()) { motion_startup_failed("OUTPUT_INHIBIT_FAILED"); return false; }
    if (!motion_init()) { motion_startup_failed("SETTINGS_OR_MOTION_INIT_FAILED"); return false; }
    if (!control_port_init()) { motion_startup_failed("CONTROL_OR_SENSOR_INIT_FAILED"); return false; }
    return true;
}
