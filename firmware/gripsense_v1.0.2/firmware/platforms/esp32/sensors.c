/** @file sensors.c
 * @brief Single sensor worker, admission and completion ownership; never commands motion.
 */
#include "sensors.h"
#include "sensor_hw.h"
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
static QueueHandle_t requests, results[2];
static StaticQueue_t request_control, result_control[2];
static uint8_t request_storage[sizeof(sensor_request_t)], result_storage[2][sizeof(sensor_result_t)];
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool busy, cached_valid, cached[4];
/* One owner executes every bus operation, including console diagnostics. */
static void sensor_loop(void *argument)
{
    (void)argument;
    sensor_hw_init();
    for (;;)
    {
        sensor_request_t request;
        if (xQueueReceive(requests,&request,portMAX_DELAY)!=pdTRUE) { continue; }
        sensor_result_t result={.request=request};
        sensor_hw_run(&result);
        if (request.op>=SENSOR_MEASURE)
        {
            portENTER_CRITICAL(&lock);
            cached_valid=result.valid;
            if (result.valid) { memcpy(cached,result.bits,sizeof(cached)); }
            portEXIT_CRITICAL(&lock);
        }
        if (xQueueOverwrite(results[request.console ? 1 : 0],&result)!=pdPASS)
        { ESP_LOGE("sensors","completion queue failure"); }
        portENTER_CRITICAL(&lock); busy=false; portEXIT_CRITICAL(&lock);
    }
}
bool sensors_init(void)
{
    if (requests!=NULL) { return true; }
    requests=xQueueCreateStatic(1,sizeof(sensor_request_t),request_storage,&request_control);
    for (unsigned i=0;i<2U;++i) { results[i]=xQueueCreateStatic(1,sizeof(sensor_result_t),result_storage[i],&result_control[i]); }
    return requests!=NULL && results[0]!=NULL && results[1]!=NULL && xTaskCreate(sensor_loop,"sensors",6144,NULL,2,NULL)==pdPASS;
}
bool sensors_submit(const sensor_request_t *request)
{
    if (request==NULL || requests==NULL) { return false; }
    portENTER_CRITICAL(&lock);
    bool accepted=!busy;
    if (accepted) { busy=true; }
    portEXIT_CRITICAL(&lock);
    if (!accepted) { return false; }
    /* An unconsumed result also reserves admission, so no completion is overwritten. */
    if (uxQueueMessagesWaiting(results[0])!=0U || uxQueueMessagesWaiting(results[1])!=0U || xQueueSend(requests,request,0)!=pdTRUE)
    { portENTER_CRITICAL(&lock); busy=false; portEXIT_CRITICAL(&lock); return false; }
    return true;
}
bool sensors_result(bool console,sensor_result_t *result)
{
    return result!=NULL && results[console ? 1 : 0]!=NULL && xQueueReceive(results[console ? 1 : 0],result,0)==pdTRUE;
}
bool sensors_cached(bool bits[4])
{
    if (bits==NULL) { return false; }
    portENTER_CRITICAL(&lock);
    bool valid=cached_valid;
    if (valid) { memcpy(bits,cached,sizeof(cached)); }
    portEXIT_CRITICAL(&lock);
    return valid;
}
