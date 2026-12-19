/** @file board_port.h
 * @brief Platform boundary for startup output inhibition and USB console ownership.
 */
#ifndef BOARD_PORT_H
#define BOARD_PORT_H
#include <stdbool.h>
/** @brief Preload eight coil latches low, enable outputs, release servo as input.
 * @return true on success; false if any GPIO configuration fails.
 * @pre Call before any other application initialization, from the startup owner.
 * @note Does not configure GPIO0 or generate servo pulses. No blocking waits.
 */
bool board_outputs_inhibit(void);
/** @brief Run the sole-owner USB command/status loop indefinitely.
 * @pre Outputs inhibited; called once from the main task. Blocks on bounded RX.
 * @note Installs the USB driver once; no UART, NVS or network initialization.
 */
void board_console_run(void);
#endif
