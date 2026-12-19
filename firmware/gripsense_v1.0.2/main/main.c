/** @file main.c
 * @brief Existing-project entry; inhibit outputs before any console work.
 */
#include "control.h"
#include "console.h"
#include "net.h"
/** @brief Establish STOPPED output state then run USB diagnostics.
 * @pre ESP-IDF startup completed. Returns with outputs inhibited on failure.
 * @note Console runs indefinitely on success. No motion or sensor startup.
 */
void app_main(void)
{
    (void)control_start_stopped();
    console_run();
}
