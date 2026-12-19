/** @file net.h
 * @brief Queued laptop protocol boundary; control owns command execution.
 */
#ifndef NET_H
#define NET_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct { char type[16], uid[32], carriage[2]; double id; bool has_id; uint32_t generation; } net_command_t;
/** @brief Initialize station and protocol tasks without initiating motion.
 * @return true on successful initialization; false leaves console available.
 */
bool net_init(void);
/** @brief Parse and persist console Wi-Fi arguments; never logs secrets.
 * @param[in] arguments Borrowed name/password text, optionally quoted.
 * @return true if committed and queued for connection.
 */
bool net_wifi(const char *arguments);
/** @brief Copy current network diagnostic text.
 * @param[out] output Borrowed destination. @param[in] capacity Bytes available.
 */
void net_status(char *output, size_t capacity);
/** @brief Execute bounded protocol policy from the sole control task each tick. */
void net_control_tick(void);
/** @brief Control-only: consume one live assignment. No blocking.
 * @param[out] uid Writable 32-byte destination.
 * @param[out] carriage Writable destination character.
 * @return true when a nonexpired job and live link were consumed.
 */
bool net_take_job(char uid[32], char *carriage);
/** @brief Clear pending assignment from control context without waiting. */
void net_clear_job(void);
/** @brief Queue pick event/completion for the current client only.
 * @param[in] event Static event or failure code.
 * @param[in] done Emit completion as well as event.
 * @param[in] ok Completion success.
 * @param[in] uid Borrowed UID.
 * @param[in] carriage Destination L or R.
 */
void net_pick_event(const char *event, bool done, bool ok, const char *uid, char carriage);
#endif
