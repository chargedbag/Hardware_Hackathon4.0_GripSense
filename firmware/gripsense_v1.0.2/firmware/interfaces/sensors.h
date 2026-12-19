/** @file sensors.h
 * @brief Bounded sensor-worker messages; requests and results own all their bytes.
 */
#ifndef SENSORS_H
#define SENSORS_H
#include <stdbool.h>
#include <stdint.h>
typedef enum { SENSOR_READ, SENSOR_WRITE, SENSOR_INFO, SENSOR_TEST, SENSOR_MEASURE, SENSOR_ARCH_READ, SENSOR_CAL } sensor_op_t;
typedef struct {
    sensor_op_t op;
    double id;
    uint32_t generation;
    bool console;
    uint8_t blocks[3][16];
    unsigned pair, level;
    int64_t accepted_us;
} sensor_request_t;
typedef struct {
    sensor_request_t request;
    char error[24], uid[32];
    uint8_t blocks[3][16], version;
    int mv[2];
    bool bits[4], valid, restore_failed;
} sensor_result_t;
/** @brief Start the single worker. Hardware absence is nonfatal.
 * @return true if its queue and task were created; false otherwise.
 */
bool sensors_init(void);
/** @brief Admit one copied request without waiting; false means BUSY/unavailable.
 * @param[in] request Borrowed non-null request; not retained after return.
 * @return true if queued; false if invalid, busy or unavailable.
 */
bool sensors_submit(const sensor_request_t *request);
/** @brief Poll a copied completion without waiting.
 * @param[in] console Select console versus network result destination.
 * @param[out] result Non-null destination, changed only on success.
 * @return true if a completion was consumed; false otherwise.
 */
bool sensors_result(bool console, sensor_result_t *result);
/** @brief Copy the last successfully decoded arch sample without sampling.
 * @param[out] bits Four booleans; changed only if a valid cached sample exists.
 * @return true if cached data exists, false before the first good sample.
 */
bool sensors_cached(bool bits[4]);
#endif
