/** @file sensor_hw.c
 * @brief RC522 and calibrated arch acquisition; sole worker owns SPI2 and ADC1.
 */
#include "sensor_hw.h"
#include "app_config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
static spi_device_handle_t spi;
static bool bus;
static SemaphoreHandle_t shared;
static StaticSemaphore_t shared_storage;
static int64_t deadline;
static bool io_ok;
static uint8_t version;
typedef struct { uint32_t magic; int mv[2][3]; uint8_t mask[2]; } calibration_t;
static calibration_t calibration={
    .magic=0x41524331U,
    .mv={APP_ARCH_DEFAULT_TOP_MV,APP_ARCH_DEFAULT_SIDE_MV},
    .mask={7U,7U}
};
/* Rebuild the public SPI routing rather than relying on private GPIO matrix APIs. */
static bool spi_restore(void)
{
    if (gpio_set_level(APP_RFID_SS_GPIO,1)!=ESP_OK) { return false; }
    if (!bus)
    {
        spi_bus_config_t config={.mosi_io_num=APP_RFID_MOSI_ARCH_SIDE_GPIO,.miso_io_num=APP_RFID_MISO_GPIO,.sclk_io_num=APP_RFID_SCK_ARCH_TOP_GPIO,.quadwp_io_num=-1,.quadhd_io_num=-1,.max_transfer_sz=32};
        if (spi_bus_initialize(SPI2_HOST,&config,SPI_DMA_DISABLED)!=ESP_OK) { return false; }
        bus=true;
    }
    if (spi==NULL)
    {
        spi_device_interface_config_t device={.clock_speed_hz=APP_RFID_SPI_HZ,.mode=0,.spics_io_num=-1,.queue_size=1};
        if (spi_bus_add_device(SPI2_HOST,&device,&spi)!=ESP_OK) { return false; }
    }
    return true;
}
/* Two-byte full-duplex transfers complete before manual SS is released. */
static uint8_t reg_access(uint8_t reg,uint8_t value,bool read)
{
    if (spi==NULL) { io_ok=false; return 0; }
    spi_transaction_t t={.flags=SPI_TRANS_USE_TXDATA|SPI_TRANS_USE_RXDATA,.length=16};
    t.tx_data[0]=(uint8_t)((reg<<1U)|(read ? 0x80U : 0U)); t.tx_data[1]=value;
    esp_err_t low=gpio_set_level(APP_RFID_SS_GPIO,0);
    esp_err_t transfer=low==ESP_OK ? spi_device_polling_transmit(spi,&t) : low;
    esp_err_t high=gpio_set_level(APP_RFID_SS_GPIO,1);
    if (transfer!=ESP_OK || high!=ESP_OK) { io_ok=false; }
    return t.rx_data[1];
}
static void wr(uint8_t reg,uint8_t value) { (void)reg_access(reg,value,false); }
static uint8_t rd(uint8_t reg) { return reg_access(reg,0,true); }
/* ISO14443-A CRC, initial value 0x6363, least significant byte first. */
static void crc_append(uint8_t *bytes,size_t length)
{
    uint16_t crc=0x6363U;
    for (size_t i=0;i<length;++i)
    {
        uint8_t value=(uint8_t)(bytes[i]^(uint8_t)crc);
        value=(uint8_t)(value^(uint8_t)(value<<4U));
        crc=(uint16_t)((crc>>8U)^((uint16_t)value<<8U)^((uint16_t)value<<3U)^(value>>4U));
    }
    bytes[length]=(uint8_t)crc; bytes[length+1U]=(uint8_t)(crc>>8U);
}
/* Poll at most 35 ms per exchange and never beyond the enclosing operation budget. */
static bool exchange(uint8_t command,const uint8_t *tx,size_t count,unsigned last_bits,uint8_t *rx,size_t *length,unsigned *bits)
{
    if (!io_ok || esp_timer_get_time()>=deadline) { return false; }
    wr(1,0); wr(4,0x7f); wr(10,0x80);
    for (size_t i=0;i<count;++i) { wr(9,tx[i]); }
    wr(13,(uint8_t)last_bits); wr(1,command);
    if (command==0x0cU) { wr(13,(uint8_t)(0x80U|last_bits)); }
    int64_t start=esp_timer_get_time(); uint8_t irq=0;
    while (io_ok && esp_timer_get_time()-start<35000 && esp_timer_get_time()<deadline)
    {
        irq=rd(4);
        if ((irq&(command==0x0eU ? 0x10U : 0x30U))!=0U) { break; }
        vTaskDelay(1);
    }
    wr(13,0);
    if (!io_ok || (irq&(command==0x0eU ? 0x10U : 0x30U))==0U || (rd(6)&0x1bU)!=0U) { return false; }
    if (command==0x0eU) { return (rd(8)&8U)!=0U; }
    size_t received=rd(10); unsigned tail=rd(12)&7U;
    if (received>*length) { return false; }
    for (size_t i=0;i<received;++i) { rx[i]=rd(9); }
    *length=received; *bits=received==0U ? 0U : (unsigned)((received-1U)*8U)+(tail==0U ? 8U : tail);
    return io_ok;
}
/* Validate CRC on full-byte PICC replies. */
static bool transceive(uint8_t *tx,size_t count,uint8_t *rx,size_t *length)
{
    unsigned bits=0;
    if (!exchange(0x0c,tx,count,0,rx,length,&bits) || bits!=*length*8U || *length<3U) { return false; }
    uint8_t check[20];
    if (*length>sizeof(check)) { return false; }
    memcpy(check,rx,*length); crc_append(check,*length-2U);
    return memcmp(check+*length-2U,rx+*length-2U,2)==0;
}
/* Cascade tags contribute 3 UID bytes until the final four-byte level. */
static bool select_tag(uint8_t uid[10],size_t *uid_length)
{
    uint8_t tx[12]={0x52},rx[20]; size_t length=sizeof(rx); unsigned bits=0;
    wr(20,(uint8_t)(rd(20)|3U)); vTaskDelay(pdMS_TO_TICKS(5)+1U);
    if (!exchange(0x0c,tx,1,7,rx,&length,&bits) || bits!=16U) { return false; }
    *uid_length=0;
    for (unsigned level=0;level<3U;++level)
    {
        tx[0]=(uint8_t)(0x93U+level*2U); tx[1]=0x20;
        length=sizeof(rx);
        if (!exchange(0x0c,tx,2,0,rx,&length,&bits) || bits!=40U || (rx[0]^rx[1]^rx[2]^rx[3])!=rx[4]) { return false; }
        bool cascade=rx[0]==0x88U;
        size_t added=cascade ? 3U : 4U;
        if (*uid_length+added>10U || (level==2U && cascade)) { return false; }
        memcpy(uid+*uid_length,rx+(cascade ? 1U : 0U),added); *uid_length+=added;
        tx[1]=0x70; memcpy(tx+2,rx,5); crc_append(tx,7); length=sizeof(rx);
        if (!transceive(tx,9,rx,&length) || length!=3U || (((rx[0]&4U)!=0U)!=cascade)) { return false; }
        if (!cascade) { return (rx[0]&0x18U)==8U; }
    }
    return false;
}
static bool authenticate(const uint8_t *uid,size_t length)
{
    uint8_t tx[12]={0x60,4,255,255,255,255,255,255},rx[1]; size_t size=sizeof(rx); unsigned bits=0;
    memcpy(tx+8,uid+length-4U,4);
    return exchange(0x0e,tx,sizeof(tx),0,rx,&size,&bits);
}
static bool read_block(uint8_t block,uint8_t bytes[16])
{
    if (block<4U || block>6U) { return false; }
    uint8_t tx[4]={0x30,block},rx[18]; size_t size=sizeof(rx); crc_append(tx,2);
    if (!transceive(tx,4,rx,&size) || size!=18U) { return false; }
    memcpy(bytes,rx,16); return true;
}
static bool ack(uint8_t *tx,size_t length)
{
    uint8_t rx[2]; size_t size=sizeof(rx); unsigned bits=0;
    return exchange(0x0c,tx,length,0,rx,&size,&bits) && bits==4U && (rx[0]&15U)==10U;
}
/* This guard applies to every write, including diagnostic restore. */
static bool write_block(uint8_t block,const uint8_t bytes[16])
{
    if (block<4U || block>6U) { return false; }
    uint8_t tx[18]={0xa0,block}; crc_append(tx,2);
    if (!ack(tx,4)) { return false; }
    memcpy(tx,bytes,16); crc_append(tx,16); return ack(tx,18);
}
static bool read_all(uint8_t blocks[3][16])
{
    for (unsigned i=0;i<3U;++i) { if (!read_block((uint8_t)(4U+i),blocks[i])) { return false; } }
    return true;
}
static bool write_all(uint8_t blocks[3][16])
{
    bool ok=true;
    for (unsigned i=0;i<3U;++i) { if (!write_block((uint8_t)(4U+i),blocks[i])) { ok=false; } }
    uint8_t check[3][16]; return read_all(check) && memcmp(check,blocks,sizeof(check))==0 && ok;
}
/* Cleanup does not depend on success of the preceding exchange. */
static void reader_cleanup(void)
{
    int64_t saved=deadline;
    int64_t cleanup_limit=esp_timer_get_time()+40000;
    if (cleanup_limit<deadline) { deadline=cleanup_limit; }
    uint8_t halt[4]={0x50,0},rx[2]; size_t size=sizeof(rx); unsigned bits=0;
    crc_append(halt,2); (void)exchange(0x0c,halt,4,0,rx,&size,&bits);
    wr(8,(uint8_t)(rd(8)&~8U)); wr(1,0); wr(20,(uint8_t)(rd(20)&~3U));
    if (gpio_set_level(APP_RFID_SS_GPIO,1)!=ESP_OK) { io_ok=false; }
    deadline=saved;
}
/* Acquire calibrated ADC channels only while the SPI bus is detached. */
static bool arch_sample(int mv[2])
{
    bool ok=gpio_set_level(APP_RFID_SS_GPIO,1)==ESP_OK;
    if (spi!=NULL) { if (spi_bus_remove_device(spi)!=ESP_OK) { ok=false; } else { spi=NULL; } }
    if (bus && spi==NULL) { if (spi_bus_free(SPI2_HOST)!=ESP_OK) { ok=false; } else { bus=false; } }
    adc_oneshot_unit_handle_t adc=NULL; adc_cali_handle_t cal[2]={NULL,NULL};
    const adc_channel_t channels[2]={ADC_CHANNEL_1,ADC_CHANNEL_2};
    gpio_config_t pins={.pin_bit_mask=(UINT64_C(1)<<APP_RFID_SCK_ARCH_TOP_GPIO)|(UINT64_C(1)<<APP_RFID_MOSI_ARCH_SIDE_GPIO),.mode=GPIO_MODE_DISABLE,.pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    if (ok) { ok=gpio_config(&pins)==ESP_OK; }
    adc_oneshot_unit_init_cfg_t unit={.unit_id=ADC_UNIT_1};
    if (ok) { ok=adc_oneshot_new_unit(&unit,&adc)==ESP_OK; }
    for (unsigned p=0;p<2U && ok;++p)
    {
        adc_oneshot_chan_cfg_t chan={.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT};
        adc_cali_curve_fitting_config_t cfg={.unit_id=ADC_UNIT_1,.chan=channels[p],.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT};
        ok=adc_oneshot_config_channel(adc,channels[p],&chan)==ESP_OK && adc_cali_create_scheme_curve_fitting(&cfg,&cal[p])==ESP_OK;
    }
    vTaskDelay(pdMS_TO_TICKS(APP_ARCH_SETTLE_MS)+1U);
    for (unsigned p=0;p<2U && ok;++p)
    {
        int sum=0;
        for (unsigned i=0;i<APP_ARCH_ADC_SAMPLES && ok;++i)
        { int value=0; ok=esp_timer_get_time()<deadline && adc_oneshot_get_calibrated_result(adc,cal[p],channels[p],&value)==ESP_OK; sum+=value; }
        mv[p]=sum/(int)APP_ARCH_ADC_SAMPLES;
    }
    for (unsigned p=0;p<2U;++p) { if (cal[p]!=NULL && adc_cali_delete_scheme_curve_fitting(cal[p])!=ESP_OK) { ok=false; } }
    if (adc!=NULL && adc_oneshot_del_unit(adc)!=ESP_OK) { ok=false; }
    bool restored=spi_restore(); return ok && restored;
}
/* Count labels follow measured voltages, supporting either sensor polarity. */
static bool decode(const int mv[2],bool bits[4])
{
    for (unsigned p=0;p<2U;++p)
    {
        if (calibration.mask[p]!=7U) { return false; }
        unsigned order[3]={0,1,2};
        for (unsigned i=0;i<3U;++i) { for (unsigned j=i+1U;j<3U;++j) { if (calibration.mv[p][order[j]]<calibration.mv[p][order[i]]) { unsigned swap=order[i]; order[i]=order[j]; order[j]=swap; } } }
        int lower=(calibration.mv[p][order[0]]+calibration.mv[p][order[1]])/2;
        int upper=(calibration.mv[p][order[1]]+calibration.mv[p][order[2]])/2;
        unsigned count=order[mv[p]<lower ? 0 : (mv[p]<upper ? 1 : 2)];
        bits[p*2U]=count>=1U; bits[p*2U+1U]=count==2U;
    }
    return true;
}
void sensor_hw_init(void)
{
    shared=xSemaphoreCreateMutexStatic(&shared_storage);
    io_ok=true;
    bool saved=false;
    nvs_handle_t handle; size_t size=sizeof(calibration); calibration_t stored={0};
    if (nvs_open("arch_ir",NVS_READONLY,&handle)==ESP_OK)
    {
        bool valid=nvs_get_blob(handle,"levels",&stored,&size)==ESP_OK && size==sizeof(stored) && stored.magic==0x41524331U;
        for (unsigned p=0;p<2U && valid;++p)
        {
            if (stored.mask[p]>7U) { valid=false; }
            for (unsigned i=0;i<3U;++i)
            {
                if (stored.mv[p][i]<0 || stored.mv[p][i]>5000) { valid=false; }
                for (unsigned j=i+1U;j<3U;++j)
                { if ((stored.mask[p]&(1U<<i))!=0U && (stored.mask[p]&(1U<<j))!=0U && abs(stored.mv[p][i]-stored.mv[p][j])<APP_ARCH_MIN_LEVEL_MV) { valid=false; } }
            }
        }
        if (valid) { calibration=stored; saved=true; }
        nvs_close(handle);
    }
    ESP_LOGI("sensors","arch calibration=%s top=%d,%d,%d side=%d,%d,%d mV",
             saved ? "saved" : "default",
             calibration.mv[0][0],calibration.mv[0][1],calibration.mv[0][2],
             calibration.mv[1][0],calibration.mv[1][1],calibration.mv[1][2]);
    if (gpio_set_level(APP_RFID_SS_GPIO,1)!=ESP_OK || gpio_set_direction(APP_RFID_SS_GPIO,GPIO_MODE_OUTPUT)!=ESP_OK || !spi_restore()) { ESP_LOGE("rfid","SPI unavailable"); return; }
    deadline=esp_timer_get_time()+100000; wr(1,0x0f); vTaskDelay(pdMS_TO_TICKS(50)+1U);
    version=rd(0x37); ESP_LOGI("rfid","version=0x%02X present=%s",version,version!=0 && version!=255 && io_ok ? "yes" : "no");
    wr(0x2a,0x8d); wr(0x2b,0x3e); wr(0x2c,0); wr(0x2d,30); wr(0x15,0x40); wr(0x11,0x3d); reader_cleanup();
}
void sensor_hw_run(sensor_result_t *r)
{
    if (r==NULL) { return; }
    deadline=r->request.accepted_us+APP_SENSOR_BUDGET_US; io_ok=true;
    if (shared==NULL || xSemaphoreTake(shared,pdMS_TO_TICKS(10))!=pdTRUE) { strcpy(r->error,"BUSY"); return; }
    if (r->request.op>=SENSOR_MEASURE)
    {
        bool ok=true, first[4]={false};
        unsigned samples=r->request.op==SENSOR_MEASURE ? 3U : 1U;
        for (unsigned i=0;i<samples && ok;++i)
        {
            ok=arch_sample(r->mv);
            if (ok && r->request.op!=SENSOR_CAL)
            { ok=decode(r->mv,r->bits); if (i==0U) { memcpy(first,r->bits,sizeof(first)); } else if (memcmp(first,r->bits,sizeof(first))!=0) { ok=false; } }
        }
        if (ok && r->request.op==SENSOR_CAL)
        {
            unsigned p=r->request.pair,l=r->request.level;
            calibration_t next=calibration;
            ok=p<2U && l<3U;
            if (ok)
            {
                for (unsigned i=0;i<3U;++i) { if (i!=l && (next.mask[p]&(1U<<i))!=0U && abs(r->mv[p]-next.mv[p][i])<APP_ARCH_MIN_LEVEL_MV) { ok=false; } }
                next.mv[p][l]=r->mv[p]; next.mask[p]|=(uint8_t)(1U<<l); next.magic=0x41524331U;
                nvs_handle_t h;
                if (ok) { ok=nvs_open("arch_ir",NVS_READWRITE,&h)==ESP_OK; if (ok) { ok=nvs_set_blob(h,"levels",&next,sizeof(next))==ESP_OK && nvs_commit(h)==ESP_OK; nvs_close(h); } }
                if (ok) { calibration=next; }
            }
        }
        r->valid=ok && r->request.op!=SENSOR_CAL;
        if (!ok) { strcpy(r->error,"IR_UNSTABLE"); }
    }
    else
    {
        uint8_t uid[10]; size_t length=0; bool found=false;
        if (!spi_restore()) { io_ok=false; }
        /* Recover a reader powered after boot; reset and configuration share the request budget. */
        wr(1,0x0f);
        int64_t reset_start=esp_timer_get_time();
        while (io_ok && esp_timer_get_time()<deadline && esp_timer_get_time()-reset_start<50000) { vTaskDelay(1U); }
        wr(0x2a,0x8d); wr(0x2b,0x3e); wr(0x2c,0); wr(0x2d,30); wr(0x15,0x40); wr(0x11,0x3d);
        r->version=rd(0x37);
        if (r->request.op!=SENSOR_INFO)
        {
            for (unsigned attempt=0U;attempt<3U && !found && esp_timer_get_time()<deadline;++attempt)
            {
                wr(8,(uint8_t)(rd(8)&~8U));
                found=select_tag(uid,&length) && authenticate(uid,length);
                if (!found) { wr(8,(uint8_t)(rd(8)&~8U)); }
            }
            if (!found) { strcpy(r->error,"NO_TAG"); }
            else
            {
                for (size_t i=0;i<length;++i) { (void)snprintf(r->uid+i*3U,sizeof(r->uid)-i*3U,i+1U==length ? "%02X" : "%02X:",uid[i]); }
                bool ok=read_all(r->blocks);
                if (r->request.op==SENSOR_WRITE) { ok=ok && write_all(r->request.blocks); }
                if (r->request.op==SENSOR_TEST && ok)
                {
                    uint8_t pattern[3][16]; memset(pattern,0xa5,sizeof(pattern));
                    /* Always restore all backup blocks, even if pattern verification failed. */
                    bool tested=write_all(pattern);
                    deadline=esp_timer_get_time()+APP_SENSOR_BUDGET_US;
                    r->restore_failed=!write_all(r->blocks); ok=tested && !r->restore_failed;
                }
                if (!ok) { strcpy(r->error,r->request.op==SENSOR_READ ? "NO_TAG" : "WRITE_FAIL"); }
            }
        }
        else if (!io_ok || r->version==0U || r->version==255U) { strcpy(r->error,"NO_TAG"); }
        reader_cleanup();
    }
    if (xSemaphoreGive(shared)!=pdTRUE) { ESP_LOGE("sensors","mutex release failed"); }
}
