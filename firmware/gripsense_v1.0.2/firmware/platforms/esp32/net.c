/** @file net.c
 * @brief Station, single-client WebSocket transport and queued check-in policy.
 * JSON allocations are bounded by the 1024-byte frame and released in the HTTP task.
 */
#include "net.h"
#include "motion.h"
#include "sensors.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs.h"
#include "nvs_flash.h"
#define FRAME_BYTES 1024U
#define QUEUE_DEPTH 16U
#define HEARTBEAT_US INT64_C(200000)
#define LINK_US INT64_C(3000000)
#define JOB_US INT64_C(60000000)
typedef struct { net_command_t command; char error[16]; char event[24]; bool pick_done, pick_ok; } reply_t;
typedef struct { char ssid[33]; char password[65]; } credentials_t;
static QueueHandle_t incoming, outgoing, credentials;
static httpd_handle_t server;
static portMUX_TYPE net_lock = portMUX_INITIALIZER_UNLOCKED;
static int client = -1;
static uint32_t generation;
static bool connected, link_up;
static int64_t last_message, job_time;
static char job[32];
static char job_carriage;
static char diagnostic[96] = "wifi=off no stored hotspot";
static uint32_t sequence;
static bool home_pending;
static bool home_observed;
static bool transmit_pending;
static bool close_requested;
/* HTTP work and handshake run serially, preventing descriptor reuse during sends. */
static void send_json(cJSON *json)
{
    char text[FRAME_BYTES+1U];
    if (json != NULL && cJSON_PrintPreallocated(json,text,(int)sizeof(text),false) && client >= 0)
    {
        httpd_ws_frame_t frame = {.type=HTTPD_WS_TYPE_TEXT,.payload=(uint8_t *)text,.len=strlen(text)};
        if (httpd_ws_send_frame_async(server,client,&frame) != ESP_OK)
        { if (httpd_sess_trigger_close(server,client) != ESP_OK) { ESP_LOGW("net","close failed"); } client = -1; }
    }
    cJSON_Delete(json);
}
/* Build ACKs only outside control; queue entries contain no heap ownership. */
static void send_reply(const reply_t *reply)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json,"t",reply->event[0] != '\0' ? "evt" : "ack");
    if (reply->event[0] != '\0') { cJSON_AddStringToObject(json,"code",reply->event); }
    else
    {
        cJSON_AddNumberToObject(json,"id",reply->command.id);
        cJSON_AddBoolToObject(json,"ok",reply->error[0] == '\0');
        if (reply->error[0] != '\0') { cJSON_AddStringToObject(json,"err",reply->error); }
        else { cJSON_AddNullToObject(json,"err"); }
    }
    if (strcmp(reply->event,"GRIP_OK")==0) { cJSON_AddStringToObject(json,"msg","by step count"); }
    send_json(json);
    if (reply->pick_done)
    {
        json=cJSON_CreateObject(); cJSON_AddStringToObject(json,"t","done");
        cJSON_AddStringToObject(json,"op","pick"); cJSON_AddNullToObject(json,"id");
        cJSON_AddBoolToObject(json,"ok",reply->pick_ok);
        if (reply->pick_ok) { cJSON_AddStringToObject(json,"uid",reply->command.uid); cJSON_AddStringToObject(json,"carriage",reply->command.carriage); }
        else { cJSON_AddStringToObject(json,"err",reply->event); }
        send_json(json);
    }
}
/* Drop a slow session rather than block control on a full result queue. */
static void enqueue_reply(reply_t *reply)
{
    if (xQueueSend(outgoing,reply,0U) != pdTRUE) { portENTER_CRITICAL(&net_lock); close_requested=true; portEXIT_CRITICAL(&net_lock); }
}
/* Control owns assignment and link timers; network only supplies parsed commands. */
void net_clear_job(void)
{
    portENTER_CRITICAL(&net_lock); job[0]='\0'; portEXIT_CRITICAL(&net_lock);
}
bool net_take_job(char uid[32], char *carriage)
{
    if (uid==NULL || carriage==NULL) { return false; }
    int64_t now=esp_timer_get_time();
    portENTER_CRITICAL(&net_lock);
    bool available=link_up && now-last_message<LINK_US && job[0]!='\0' && now-job_time<JOB_US;
    if (available) { memcpy(uid,job,sizeof(job)); *carriage=job_carriage; job[0]='\0'; }
    portEXIT_CRITICAL(&net_lock); return available;
}
void net_pick_event(const char *event, bool done, bool ok, const char *uid, char carriage)
{
    if (outgoing==NULL) { return; }
    reply_t reply={.pick_done=done,.pick_ok=ok};
    portENTER_CRITICAL(&net_lock); reply.command.generation=generation; portEXIT_CRITICAL(&net_lock);
    (void)snprintf(reply.event,sizeof(reply.event),"%s",event);
    (void)snprintf(reply.command.uid,sizeof(reply.command.uid),"%s",uid);
    reply.command.carriage[0]=carriage; enqueue_reply(&reply);
}
void net_control_tick(void)
{
    if (incoming == NULL || outgoing == NULL) { return; }
    int64_t now = esp_timer_get_time();
    net_command_t command;
    motion_snapshot_t snapshot;
    motion_snapshot(&snapshot);
    if (xQueueReceive(incoming,&command,0U) == pdTRUE)
    {
        portENTER_CRITICAL(&net_lock); uint32_t current_generation=generation; portEXIT_CRITICAL(&net_lock);
        if (command.generation!=current_generation) { return; }
        reply_t reply = {.command=command};
        portENTER_CRITICAL(&net_lock); link_up = true; last_message = now; portEXIT_CRITICAL(&net_lock);
        bool idle = strcmp(snapshot.state,"IDLE") == 0;
        if (strcmp(command.type,"mode") == 0)
        { if (!idle) { strcpy(reply.error,"BUSY"); } else { portENTER_CRITICAL(&net_lock); job[0]='\0'; portEXIT_CRITICAL(&net_lock); } }
        else if (strcmp(command.type,"assign") == 0) { if (!idle) { strcpy(reply.error,"BUSY"); } else { portENTER_CRITICAL(&net_lock); strcpy(job,command.uid); job_carriage=command.carriage[0]; job_time=now; portEXIT_CRITICAL(&net_lock); } }
        else if (strcmp(command.type,"hold") == 0) { portENTER_CRITICAL(&net_lock); job[0]='\0'; portEXIT_CRITICAL(&net_lock); }
        else if (strcmp(command.type,"stop") == 0)
        { portENTER_CRITICAL(&net_lock); job[0]='\0'; portEXIT_CRITICAL(&net_lock); if (!motion_command("stop")) { strcpy(reply.error,"BUSY"); } }
        else if (strcmp(command.type,"home") == 0)
        { if (!idle && strcmp(snapshot.state,"STOPPED") != 0) { strcpy(reply.error,"BUSY"); } else if (!motion_command("home")) { strcpy(reply.error,"BUSY"); } else { home_pending=true; home_observed=false; } }
        if (command.has_id) { enqueue_reply(&reply); }
    }
    reply_t event = {0};
    portENTER_CRITICAL(&net_lock);
    event.command.generation=generation;
    bool lost=link_up && now-last_message>=LINK_US;
    bool expired=job[0]!='\0' && now-job_time>=JOB_US;
    if (lost) { link_up=false; job[0]='\0'; }
    else if (expired) { job[0]='\0'; }
    portEXIT_CRITICAL(&net_lock);
    if (lost) { strcpy(event.event,"LINK_LOST"); enqueue_reply(&event); }
    else if (expired) { strcpy(event.event,"ASSIGN_EXPIRED"); enqueue_reply(&event); }
    if (home_pending && strcmp(snapshot.state,"HOMING")==0) { home_observed=true; }
    if (home_pending && home_observed && strcmp(snapshot.state,"IDLE") == 0) { home_pending=false; strcpy(event.event,"HOMED"); enqueue_reply(&event); }
}
/* All output is serialized in the HTTP task; heartbeat skips missed periods. */
static void transmit(void *argument)
{
    (void)argument;
    portENTER_CRITICAL(&net_lock); bool close=close_requested; close_requested=false; portEXIT_CRITICAL(&net_lock);
    if (close && client>=0) { if (httpd_sess_trigger_close(server,client)!=ESP_OK) { ESP_LOGW("net","close failed"); } client=-1; }
    reply_t reply;
    while (xQueueReceive(outgoing,&reply,0U) == pdTRUE)
    { if (reply.event[0]!='\0' || reply.command.generation == generation) { send_reply(&reply); } }
    sensor_result_t sensor;
    if (sensors_result(false,&sensor) && sensor.request.generation==generation)
    {
        cJSON *ack=cJSON_CreateObject();
        cJSON_AddStringToObject(ack,"t","ack"); cJSON_AddNumberToObject(ack,"id",sensor.request.id);
        bool ok=sensor.error[0]=='\0'; cJSON_AddBoolToObject(ack,"ok",ok);
        if (!ok) { cJSON_AddStringToObject(ack,"err",sensor.error); }
        else
        {
            cJSON_AddNullToObject(ack,"err");
            if (sensor.request.op==SENSOR_MEASURE)
            { const char *keys[]={"w1","w2","s1","s2"}; for (unsigned i=0;i<4U;++i) { cJSON_AddBoolToObject(ack,keys[i],sensor.bits[i]); } }
            else
            {
                cJSON_AddStringToObject(ack,"uid",sensor.uid);
                if (sensor.request.op==SENSOR_READ)
                {
                    cJSON *blocks=cJSON_AddArrayToObject(ack,"blocks");
                    for (unsigned i=0;i<3U;++i)
                    { char hex[33]; for (unsigned k=0;k<16U;++k) { (void)snprintf(hex+k*2U,3,"%02X",sensor.blocks[i][k]); } cJSON_AddItemToArray(blocks,cJSON_CreateString(hex)); }
                }
            }
        }
        send_json(ack);
    }
    motion_snapshot_t s; motion_snapshot(&s);
    cJSON *j=cJSON_CreateObject();
    cJSON_AddStringToObject(j,"t","hb"); cJSON_AddNumberToObject(j,"seq",sequence++);
    cJSON_AddNumberToObject(j,"ms",(double)(esp_timer_get_time()/1000));
    cJSON_AddStringToObject(j,"state",s.state); cJSON_AddStringToObject(j,"mode","sort");
    cJSON_AddNumberToObject(j,"jaw_mm",s.jaw_mm); cJSON_AddNumberToObject(j,"lift_mm",s.lift_mm); cJSON_AddNumberToObject(j,"turn_deg",s.turn_deg);
    cJSON_AddBoolToObject(j,"carry",s.carry);
    cJSON *limits=cJSON_AddObjectToObject(j,"lim"); cJSON_AddBoolToObject(limits,"jaw",s.jaw_limit); cJSON_AddBoolToObject(limits,"lift",s.lift_limit);
    cJSON *ir=cJSON_AddObjectToObject(j,"ir");
    const char *names[]={"w1","w2","s1","s2"};
    bool arch[4]; bool arch_valid=sensors_cached(arch);
    for (size_t i=0U;i<4U;++i) { if (arch_valid) { cJSON_AddBoolToObject(ir,names[i],arch[i]); } else { cJSON_AddNullToObject(ir,names[i]); } }
    if (s.ir_valid) { cJSON_AddBoolToObject(ir,"jaw",s.ir_blocked); } else { cJSON_AddNullToObject(ir,"jaw"); }
    cJSON *mag=cJSON_AddObjectToObject(j,"mag"); cJSON_AddNullToObject(mag,"l"); cJSON_AddNullToObject(mag,"r");
    char assignment[sizeof(job)]; bool live;
    portENTER_CRITICAL(&net_lock); memcpy(assignment,job,sizeof(assignment)); live=link_up; portEXIT_CRITICAL(&net_lock);
    if (assignment[0] != '\0') { cJSON_AddStringToObject(j,"assign",assignment); } else { cJSON_AddNullToObject(j,"assign"); }
    cJSON_AddBoolToObject(j,"link",live); send_json(j);
    portENTER_CRITICAL(&net_lock); transmit_pending=false; portEXIT_CRITICAL(&net_lock);
}
/* Validate one complete object, preserving numeric request IDs without integer narrowing. */
static esp_err_t websocket(httpd_req_t *request)
{
    if (request->method == HTTP_GET)
    {
        int next=httpd_req_to_sockfd(request);
        if (client >= 0 && client != next) { if (httpd_sess_trigger_close(server,client) != ESP_OK) { return ESP_FAIL; } }
        client=next; portENTER_CRITICAL(&net_lock); ++generation; portEXIT_CRITICAL(&net_lock); return ESP_OK;
    }
    if (httpd_req_to_sockfd(request)!=client) { return ESP_FAIL; }
    httpd_ws_frame_t frame={0};
    esp_err_t error=httpd_ws_recv_frame(request,&frame,0U);
    if (error != ESP_OK || frame.len > FRAME_BYTES || frame.type != HTTPD_WS_TYPE_TEXT || frame.fragmented) { return ESP_FAIL; }
    char text[FRAME_BYTES+1U]={0}; frame.payload=(uint8_t *)text;
    if (httpd_ws_recv_frame(request,&frame,FRAME_BYTES) != ESP_OK || memchr(text,0,frame.len) != NULL) { return ESP_FAIL; }
    const char *end=NULL;
    cJSON *json=cJSON_ParseWithLengthOpts(text,frame.len+1U,&end,true);
    if (!cJSON_IsObject(json)) { cJSON_Delete(json); return ESP_OK; }
    for (cJSON *field=json->child;field!=NULL;field=field->next)
    { for (cJSON *other=field->next;other!=NULL;other=other->next) { if (strcmp(field->string,other->string)==0) { cJSON_Delete(json); return ESP_OK; } } }
    cJSON *type=cJSON_GetObjectItemCaseSensitive(json,"t"), *id=cJSON_GetObjectItemCaseSensitive(json,"id");
    net_command_t command={.generation=generation};
    command.has_id=cJSON_IsNumber(id) && isfinite(id->valuedouble); if (command.has_id) { command.id=id->valuedouble; }
    reply_t reply={.command=command}; const char *failure=NULL;
    bool sensor_command=false;
    sensor_request_t sensor={.id=command.id,.generation=generation,.accepted_us=esp_timer_get_time()};
    if (!cJSON_IsString(type) || strlen(type->valuestring) >= sizeof(command.type)) { failure="BAD_ARG"; }
    else
    {
        strcpy(command.type,type->valuestring);
        if (!command.has_id && strcmp(command.type,"hello")!=0 && strcmp(command.type,"ping")!=0) { cJSON_Delete(json); return ESP_OK; }
        if (strcmp(command.type,"hello") == 0)
        {
          cJSON *proto=cJSON_GetObjectItemCaseSensitive(json,"proto"), *app=cJSON_GetObjectItemCaseSensitive(json,"app");
          if (!cJSON_IsNumber(proto) || proto->valuedouble!=1.0 || !cJSON_IsString(app)) { cJSON_Delete(json); return ESP_OK; }
          cJSON *hello=cJSON_CreateObject(); cJSON_AddStringToObject(hello,"t","hello"); cJSON_AddNumberToObject(hello,"proto",1); cJSON_AddStringToObject(hello,"fw","gripsense-1.0.2"); cJSON_AddStringToObject(hello,"board","GLYPH C5"); send_json(hello); }
        else if (strcmp(command.type,"jaw") == 0) { failure="WRONG_MODE"; }
        else if (strcmp(command.type,"mode") == 0)
        { cJSON *mode=cJSON_GetObjectItemCaseSensitive(json,"mode"); if (!cJSON_IsString(mode) || strcmp(mode->valuestring,"sort") != 0) { failure="BAD_ARG"; } }
        else if (strcmp(command.type,"assign") == 0)
        {
            cJSON *uid=cJSON_GetObjectItemCaseSensitive(json,"uid"), *carriage=cJSON_GetObjectItemCaseSensitive(json,"carriage");
            if (!cJSON_IsString(uid) || uid->valuestring[0]=='\0' || strlen(uid->valuestring)>=sizeof(command.uid) || !cJSON_IsString(carriage) || (strcmp(carriage->valuestring,"L") != 0 && strcmp(carriage->valuestring,"R") != 0)) { failure="BAD_ARG"; }
            else { strcpy(command.uid,uid->valuestring); strcpy(command.carriage,carriage->valuestring); }
        }
        else if (strcmp(command.type,"write_tag")==0)
        {
            cJSON *blocks=cJSON_GetObjectItemCaseSensitive(json,"blocks");
            bool valid=cJSON_IsArray(blocks) && cJSON_GetArraySize(blocks)==3;
            for (int i=0;i<3 && valid;++i)
            {
                cJSON *block=cJSON_GetArrayItem(blocks,i);
                valid=cJSON_IsString(block) && strlen(block->valuestring)==32U;
                if (valid) { for (size_t k=0U;k<32U;++k) { if (strchr("0123456789ABCDEFabcdef",block->valuestring[k])==NULL) { valid=false; } } }
            }
            if (!valid) { failure="BAD_ARG"; }
            else
            {
                sensor_command=true; sensor.op=SENSOR_WRITE;
                for (int i=0;i<3;++i)
                {
                    const char *hex=cJSON_GetArrayItem(blocks,i)->valuestring;
                    for (unsigned k=0;k<16U;++k)
                    {
                        unsigned value=0;
                        for (unsigned n=0;n<2U;++n) { char ch=hex[k*2U+n]; value=value*16U+(unsigned)(ch<='9' ? ch-'0' : (ch<='F' ? ch-'A'+10 : ch-'a'+10)); }
                        sensor.blocks[i][k]=(uint8_t)value;
                    }
                }
            }
        }
        else if (strcmp(command.type,"measure")==0 || strcmp(command.type,"read_tag")==0) { sensor_command=true; sensor.op=strcmp(command.type,"measure")==0 ? SENSOR_MEASURE : SENSOR_READ; }
        else if (strcmp(command.type,"hold")==0) { if (!cJSON_IsString(cJSON_GetObjectItemCaseSensitive(json,"reason"))) { failure="BAD_ARG"; } }
        else if (strcmp(command.type,"ping")!=0 && strcmp(command.type,"stop")!=0 && strcmp(command.type,"home")!=0 && strcmp(command.type,"hold")!=0) { failure="UNKNOWN"; }
    }
    /* STOP bypasses admission pressure; only its ACK belongs to this session. */
    if (failure==NULL && strcmp(command.type,"stop")==0)
    {
        portENTER_CRITICAL(&net_lock); link_up=true; last_message=esp_timer_get_time(); portEXIT_CRITICAL(&net_lock);
        if (!motion_command("stop")) { strcpy(reply.error,"BUSY"); }
        send_reply(&reply); cJSON_Delete(json); return ESP_OK;
    }
    if (sensor_command && failure==NULL)
    {
        net_command_t refresh={.generation=generation}; strcpy(refresh.type,"ping");
        if (xQueueSend(incoming,&refresh,0U)!=pdTRUE) { ESP_LOGW("net","link refresh queue full"); }
        if (!sensors_submit(&sensor)) { strcpy(reply.error,"BUSY"); send_reply(&reply); }
        cJSON_Delete(json); return ESP_OK;
    }
    if (failure != NULL && strcmp(failure,"BAD_ARG")!=0 && strcmp(failure,"UNKNOWN")!=0)
    { net_command_t refresh={.generation=generation}; strcpy(refresh.type,"ping"); if (xQueueSend(incoming,&refresh,0U)!=pdTRUE) { ESP_LOGW("net","link refresh queue full"); } }
    if (failure != NULL) { if (command.has_id) { strcpy(reply.error,failure); send_reply(&reply); } }
    else if (xQueueSend(incoming,&command,0U)!=pdTRUE && command.has_id) { strcpy(reply.error,"BUSY"); send_reply(&reply); }
    cJSON_Delete(json); return ESP_OK;
}
/* Wi-Fi callbacks publish connection state only; retries run in the network task. */
static void wifi_event(void *argument, esp_event_base_t base, int32_t id, void *data)
{
    (void)argument;
    portENTER_CRITICAL(&net_lock);
    if (base==IP_EVENT && id==IP_EVENT_STA_GOT_IP)
    { ip_event_got_ip_t *event=data; connected=true; (void)snprintf(diagnostic,sizeof(diagnostic),"wifi=connected ip=" IPSTR,IP2STR(&event->ip_info.ip)); }
    else if (base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) { connected=false; strcpy(diagnostic,"wifi=disconnected retrying"); }
    portEXIT_CRITICAL(&net_lock);
    if (base==IP_EVENT) { ip_event_got_ip_t *event=data; ESP_LOGI("net","IP " IPSTR,IP2STR(&event->ip_info.ip)); }
}
/* A single network owner serializes credential replacement and exponential reconnect. */
static void network_loop(void *argument)
{
    (void)argument; credentials_t next; bool configured=false, started=false;
    int64_t retry_at=0, last_tx=0; uint32_t delay_s=1U;
    for (;;)
    {
        int64_t now=esp_timer_get_time();
        if (xQueueReceive(credentials,&next,0U)==pdTRUE)
        {
            if (started && esp_wifi_disconnect()!=ESP_OK) { ESP_LOGD("net","already disconnected"); }
            wifi_config_t config={0}; memcpy(config.sta.ssid,next.ssid,strlen(next.ssid)); memcpy(config.sta.password,next.password,strlen(next.password));
            configured=esp_wifi_set_config(WIFI_IF_STA,&config)==ESP_OK;
            memset(&config,0,sizeof(config)); memset(&next,0,sizeof(next));
            if (configured && !started) { started=esp_wifi_start()==ESP_OK; configured=started; }
            retry_at=0; delay_s=1U;
        }
        bool online; portENTER_CRITICAL(&net_lock); online=connected; portEXIT_CRITICAL(&net_lock);
        if (online) { delay_s=1U; }
        else if (configured && now>=retry_at)
        { if (esp_wifi_connect()!=ESP_OK) { ESP_LOGW("net","connect retry"); } retry_at=now+(int64_t)delay_s*1000000; if (delay_s<32U) { delay_s*=2U; } }
        if (now-last_tx>=HEARTBEAT_US)
        {
            last_tx=now;
            portENTER_CRITICAL(&net_lock); bool pending=transmit_pending; transmit_pending=true; portEXIT_CRITICAL(&net_lock);
            if (!pending && httpd_queue_work(server,transmit,NULL)!=ESP_OK) { portENTER_CRITICAL(&net_lock); transmit_pending=false; portEXIT_CRITICAL(&net_lock); }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
/* Quoted arguments support spaces; input is never echoed. */
static bool argument_read(const char **cursor,char *output,size_t capacity)
{
    const char *p=*cursor; while (*p==' ') { ++p; } bool quoted=*p=='"'; if (quoted) { ++p; }
    size_t used=0;
    while (*p!='\0' && (quoted ? *p!='"' : *p!=' '))
    { if (quoted && *p=='\\' && (p[1]=='\\' || p[1]=='"')) { ++p; } if (used+1U>=capacity) { return false; } output[used++]=*p++; }
    if (quoted) { if (*p!='"') { return false; } ++p; if (*p!=' ' && *p!='\0') { return false; } }
    output[used]='\0'; *cursor=p; return true;
}
bool net_wifi(const char *arguments)
{
    if (arguments==NULL || credentials==NULL) { return false; }
    credentials_t next={0}; const char *cursor=arguments;
    bool valid=argument_read(&cursor,next.ssid,sizeof(next.ssid)) && argument_read(&cursor,next.password,sizeof(next.password));
    while (*cursor==' ') { ++cursor; }
    size_t length=strlen(next.password);
    if (length==64U) { for (size_t i=0U;i<length;++i) { if (strchr("0123456789abcdefABCDEF",next.password[i])==NULL) { valid=false; } } }
    valid=valid && *cursor=='\0' && next.ssid[0]!='\0' && (length==0U || (length>=8U && length<=64U));
    nvs_handle_t handle;
    if (valid) { valid=nvs_open("network",NVS_READWRITE,&handle)==ESP_OK; if (valid) { valid=nvs_set_blob(handle,"hotspot",&next,sizeof(next))==ESP_OK && nvs_commit(handle)==ESP_OK; nvs_close(handle); } }
    if (valid) { valid=xQueueOverwrite(credentials,&next)==pdPASS; }
    memset(&next,0,sizeof(next)); return valid;
}
void net_status(char *output,size_t capacity)
{
    if (output==NULL || capacity==0U) { return; }
    char copy[sizeof(diagnostic)]; portENTER_CRITICAL(&net_lock); memcpy(copy,diagnostic,sizeof(copy)); portEXIT_CRITICAL(&net_lock);
    (void)snprintf(output,capacity,"%s\r\n",copy);
}
bool net_init(void)
{
    incoming=xQueueCreate(QUEUE_DEPTH,sizeof(net_command_t)); outgoing=xQueueCreate(QUEUE_DEPTH,sizeof(reply_t)); credentials=xQueueCreate(1U,sizeof(credentials_t));
    if (incoming==NULL || outgoing==NULL || credentials==NULL || nvs_flash_init()!=ESP_OK || esp_netif_init()!=ESP_OK) { return false; }
    esp_err_t error=esp_event_loop_create_default(); if (error!=ESP_OK && error!=ESP_ERR_INVALID_STATE) { return false; }
    if (esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_event,NULL)!=ESP_OK || esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,wifi_event,NULL)!=ESP_OK || esp_netif_create_default_wifi_sta()==NULL) { return false; }
    wifi_init_config_t config=WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&config)!=ESP_OK || esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK || esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK) { return false; }
    httpd_config_t http=HTTPD_DEFAULT_CONFIG(); http.server_port=81; http.send_wait_timeout=1; http.recv_wait_timeout=1; http.stack_size=8192;
    const httpd_uri_t uri={.uri="/",.method=HTTP_GET,.handler=websocket,.is_websocket=true};
    if (httpd_start(&server,&http)!=ESP_OK || httpd_register_uri_handler(server,&uri)!=ESP_OK) { return false; }
    if (mdns_init()!=ESP_OK || mdns_hostname_set("gripsense")!=ESP_OK || mdns_service_add(NULL,"_http","_tcp",81,NULL,0)!=ESP_OK) { ESP_LOGW("net","mDNS unavailable"); }
    nvs_handle_t handle; credentials_t stored={0}; size_t size=sizeof(stored);
    if (nvs_open("network",NVS_READONLY,&handle)==ESP_OK)
    { if (nvs_get_blob(handle,"hotspot",&stored,&size)==ESP_OK && size==sizeof(stored) && memchr(stored.ssid,0,sizeof(stored.ssid))!=NULL && memchr(stored.password,0,sizeof(stored.password))!=NULL) { if (xQueueOverwrite(credentials,&stored)!=pdPASS) { nvs_close(handle); return false; } } nvs_close(handle); }
    memset(&stored,0,sizeof(stored));
    return xTaskCreate(network_loop,"net",6144,NULL,3,NULL)==pdPASS;
}
