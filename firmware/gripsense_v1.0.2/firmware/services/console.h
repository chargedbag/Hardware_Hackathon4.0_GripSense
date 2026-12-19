/** @file console.h
 * @brief USB diagnostic console entry; owns no motor or sensor resources.
 */
#ifndef CONSOLE_H
#define CONSOLE_H
/** @brief Run help/status/reboot/quiet console and 2 s reporting indefinitely.
 * @pre Startup inhibition succeeded. Call once from main task; blocks on RX.
 */
void console_run(void);
#endif
