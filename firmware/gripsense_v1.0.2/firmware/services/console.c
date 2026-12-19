/** @file console.c
 * @brief Delegates diagnostic console transport to the ESP-IDF platform.
 */
#include "console.h"
#include "board_port.h"
void console_run(void)
{
    board_console_run();
}
