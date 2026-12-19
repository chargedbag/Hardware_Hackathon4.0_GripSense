/** @file control_port.h
 * @brief Platform control scheduler initialization boundary.
 */
#ifndef CONTROL_PORT_H
#define CONTROL_PORT_H
#include <stdbool.h>
/** @brief Start sole motor-control task after motion initialization.
 * @return true on successful resource creation; false keeps commands disabled.
 */
bool control_port_init(void);
#endif
