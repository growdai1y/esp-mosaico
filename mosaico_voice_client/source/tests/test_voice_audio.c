// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
#include <windows.h>
#include "app_voice_audio.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev_defaults.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
typedef struct { HANDLE notification,thread; void (*entry)(void *); void *arg; } test_task_t;
static _Thread_local test_task_t *current_task;
static DWORD WINAPI reader_thread(void *arg) { current_task=arg; current_task->entry(current_task->arg); return 0; }
int xTaskCreate(void (*fn)(void *),const char *name,unsigned stack,void *arg,unsigned priority,TaskHandle_t *out)
{ (void)name; (void)stack; assert(priority>5); test_task_t *task=calloc(1,sizeof(*task)); assert(task); task->entry=fn;task->arg=arg;task->notification=CreateSemaphore(NULL,0,64,NULL);task->thread=CreateThread(NULL,0,reader_thread,task,0,NULL);*out=task;return task->thread ? pdPASS : pdFALSE; }
unsigned ulTaskNotifyTake(int clear,unsigned timeout) { (void)clear; return WaitForSingleObject(current_task->notification,timeout==portMAX_DELAY ? INFINITE : timeout*10)==WAIT_OBJECT_0; }
void xTaskNotifyGive(TaskHandle_t h) { test_task_t *task=h;assert(task);ReleaseSemaphore(task->notification,1,NULL); }
void vTaskDelete(TaskHandle_t h) { test_task_t *task=h;if(task)TerminateThread(task->thread,0); }
SemaphoreHandle_t xSemaphoreCreateBinary(void) { return CreateSemaphore(NULL,0,1,NULL); }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return CreateSemaphore(NULL,1,1,NULL); }
SemaphoreHandle_t xSemaphoreCreateCounting(unsigned maximum,unsigned initial) { return CreateSemaphore(NULL,initial,maximum,NULL); }
int xSemaphoreTake(SemaphoreHandle_t h,unsigned ticks) { return WaitForSingleObject(h,ticks==portMAX_DELAY ? INFINITE : ticks*10)==WAIT_OBJECT_0; }
int xSemaphoreGive(SemaphoreHandle_t h) { return ReleaseSemaphore(h,1,NULL); }
void vSemaphoreDelete(SemaphoreHandle_t h) { CloseHandle(h); }
esp_err_t nvs_open(const char *ns,int mode,nvs_handle_t *h) { (void)mode;assert(!strcmp(ns,"app_voice"));*h=1;return ESP_OK; }
esp_err_t nvs_get_u8(nvs_handle_t h,const char *key,uint8_t *p) { (void)h;(void)key;*p=80;return ESP_OK; }
esp_err_t nvs_set_u8(nvs_handle_t h,const char *key,uint8_t p) { (void)h;(void)key;(void)p;return ESP_OK; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h;return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }
static bool adc_on, dac_on, fail_codec;
static bool dac_muted;static float dac_db;
static bool amp_on = true;
static unsigned adc_rate, dac_rate;
static int adc_enable(const audio_codec_if_t *h, bool on) { (void)h; adc_on = on; return 0; }
static int dac_enable(const audio_codec_if_t *h, bool on) { (void)h; if(dac_on != on) { dac_on=on; amp_on=on; } return 0; }
static int adc_fs(const audio_codec_if_t *h, esp_codec_dev_sample_info_t *s) { (void)h; assert(s->channel == 1 && s->bits_per_sample == 16); adc_rate = s->sample_rate; return fail_codec ? -1 : 0; }
static int dac_fs(const audio_codec_if_t *h, esp_codec_dev_sample_info_t *s) { (void)h; dac_rate = s->sample_rate; return fail_codec ? -1 : 0; }
static int gain(const audio_codec_if_t *h, float db) { (void)h; (void)db; return 0; }
static int dac_gain(const audio_codec_if_t *h,float db) { (void)h;dac_db=db;return 0; }
static int mute(const audio_codec_if_t *h,bool on) { (void)h;dac_muted=on;return 0; }
static const audio_codec_if_t adc = {.enable=adc_enable, .set_fs=adc_fs, .set_mic_gain=gain};
static const audio_codec_if_t dac = {.enable=dac_enable, .set_fs=dac_fs, .set_vol=dac_gain,.mute=mute};
esp_err_t bsp_power_set_vcc_3v3(bool on) { assert(on); return ESP_OK; }
esp_err_t bsp_power_set_codec_3v3(bool on) { assert(on); return ESP_OK; }
esp_err_t bsp_i2c_init(void) { return ESP_OK; }
void *bsp_i2c_get_handle(void) { return (void*)1; }
static int gpio_setup(int pin,int direction,int mode) { assert(pin==6 && !direction && !mode); return 0; }
static int gpio_set(int pin,bool on) { assert(pin==6); amp_on=on; return 0; }
const audio_codec_gpio_if_t *audio_codec_new_gpio(void) { static audio_codec_gpio_if_t g={.setup=gpio_setup,.set=gpio_set}; return &g; }
const audio_codec_ctrl_if_t *audio_codec_new_i2c_ctrl(audio_codec_i2c_cfg_t *c) { static audio_codec_ctrl_if_t i; assert(c->addr == 0x32 && c->bus_handle); return &i; }
const audio_codec_if_t *es8311_codec_new(es8311_codec_cfg_t *c) { assert(c->use_mclk && !c->master_mode && c->no_dac_ref); if(c->codec_mode == ESP_CODEC_DEV_WORK_MODE_ADC) { assert(c->pa_pin == -1); return &adc; } assert(c->pa_pin == 6); return &dac; }
int audio_codec_delete_codec_if(const audio_codec_if_t *c) { (void)c; return 0; }
int audio_codec_delete_ctrl_if(const audio_codec_ctrl_if_t *c) { (void)c; return 0; }
int audio_codec_delete_gpio_if(const audio_codec_gpio_if_t *c) { (void)c; return 0; }
static i2s_cb_t sent, overflow;
static atomic_uint clock_us;
static atomic_uint driver_reads, sample_index;
static atomic_uint driver_writes;
static atomic_bool paced_tx,tx_failure;
static unsigned char transmitted[32768];
static unsigned transmitted_size;
static atomic_bool driver_error;
static bool advance_dma, tx_enabled, rx_enabled;
static bool fail_init;
static unsigned deleted_channels;
static unsigned tx_rate, rx_rate;
static unsigned waits;
static void wait_reads(unsigned target)
{
    ULONGLONG deadline=GetTickCount64()+2000;
    while(atomic_load(&driver_reads)<target && GetTickCount64()<deadline) Sleep(1);
    assert(atomic_load(&driver_reads)>=target);
}
int64_t esp_timer_get_time(void)
{
    return clock_us;
}
void vTaskDelay(unsigned ticks)
{
    assert(ticks > 0); /* 5 ms truncates to zero at the production 100 Hz tick rate. */
    clock_us += (int64_t)ticks * 10000; waits++;
    if (advance_dma && tx_enabled && sent) {
        sent((void*)(uintptr_t)1, NULL, NULL);
    }
}
esp_err_t i2s_new_channel(const i2s_chan_config_t *cfg, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx)
{
    (void)cfg;
    *tx = (void*)(uintptr_t)1;
    *rx = (void*)(uintptr_t)2;
    return ESP_OK;
}
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t h, const i2s_std_config_t *c)
{
    /* S31's default macro keeps BOTH enabled even for MONO. RX must select
       one ES8311 slot to deliver exactly one sample per 16 kHz frame. */
    if (h == (void*)(uintptr_t)2) assert(c->slot_cfg.slot_mask == I2S_STD_SLOT_LEFT);
    return fail_init ? ESP_FAIL : ESP_OK;
}
esp_err_t i2s_del_channel(i2s_chan_handle_t h) { assert(h); deleted_channels++; return ESP_OK; }
esp_err_t i2s_channel_register_event_callback(i2s_chan_handle_t h, const i2s_event_callbacks_t *c, void *ctx)
{
    (void)ctx;
    if (h == (void*)(uintptr_t)1) {
        sent = c->on_sent;
    } else {
        overflow = c->on_recv_q_ovf;
    } return ESP_OK;
}
esp_err_t i2s_channel_disable(i2s_chan_handle_t h)
{
    if (h == (void*)(uintptr_t)1) {
        tx_enabled = false;
    } else {
        rx_enabled = false;
    } return ESP_OK;
}
esp_err_t i2s_channel_enable(i2s_chan_handle_t h)
{
    if (h == (void*)(uintptr_t)1) {
        tx_enabled = true;
    } else {
        assert(tx_enabled && tx_rate == rx_rate);
        rx_enabled = true;
    } return ESP_OK;
}
esp_err_t i2s_channel_reconfig_std_clock(i2s_chan_handle_t h, const i2s_std_clk_config_t *c)
{
    if (h == (void*)(uintptr_t)1) {
        tx_rate = c->rate;
    } else {
        rx_rate = c->rate;
    } return ESP_OK;
}
esp_err_t i2s_channel_preload_data(i2s_chan_handle_t h, const void *p, size_t n, size_t *got)
{
    (void)h;
    (void)p;
    *got = n;
    return ESP_OK;
}
esp_err_t i2s_channel_read(i2s_chan_handle_t h, void *p, size_t n, size_t *got, unsigned ms)
{
    (void)h;
    (void)ms;
    Sleep(20);
    atomic_fetch_add(&clock_us,20000);
    atomic_fetch_add(&driver_reads,1);
    if (atomic_load(&driver_error)) { *got=0; return ESP_FAIL; }
    memset(p,(unsigned char)atomic_fetch_add(&sample_index,1),n);
    *got = n;
    return ESP_OK;
}
esp_err_t i2s_channel_write(i2s_chan_handle_t h, const void *p, size_t n, size_t *got, unsigned ms)
{
    (void)h;
    (void)ms;
    if(atomic_load(&paced_tx)) { Sleep((DWORD)((n+47)/48));atomic_fetch_add(&clock_us,(unsigned)(n*1000000/48000)); }
    if(atomic_load(&tx_failure)){*got=0;return ESP_FAIL;}
    assert(transmitted_size+n<=sizeof(transmitted));memcpy(transmitted+transmitted_size,p,n);transmitted_size+=n;
    atomic_fetch_add(&driver_writes,1);
    *got = n;
    return ESP_OK;
}
int main(void)
{
    fail_init = true;
    assert(app_voice_audio_init() == ESP_FAIL);
    assert(deleted_channels == 2);
    fail_init = false;
    assert(app_voice_audio_init() == ESP_OK);
    assert(!amp_on);
    waits = 0; clock_us = 0;
    assert(app_voice_audio_play_start() == ESP_OK);
    assert(!dac_on && !adc_on && !amp_on);
    static unsigned char initial[1920];
    assert(app_voice_audio_write(initial,sizeof(initial))==ESP_OK);
    advance_dma = true;
    assert(app_voice_audio_finish() == ESP_OK);
    assert(waits == 4 && clock_us >= 40000 && !tx_enabled);
    assert(!dac_on && !adc_on && !amp_on);
    /* A second capture must restore BOTH clocks after 24k playback. */
    assert(app_voice_audio_capture_start() == ESP_OK);
    assert(tx_rate == 16000 && rx_rate == 16000 && tx_enabled && rx_enabled);
    assert(adc_on && !dac_on && !amp_on && adc_rate == 16000);
    assert(overflow);
    overflow((void*)(uintptr_t)2, NULL, NULL);
    assert(app_voice_audio_capture_end() == ESP_ERR_INVALID_SIZE);
    assert(!tx_enabled && !rx_enabled);
    waits = 0; clock_us = 0; advance_dma = false;
    assert(app_voice_audio_play_start() == ESP_OK);
    assert(tx_rate == 24000 && rx_rate == 24000 && !tx_enabled && !rx_enabled);
    assert(app_voice_audio_write(initial,sizeof(initial))==ESP_OK);
    assert(app_voice_audio_finish() == ESP_ERR_TIMEOUT);
    assert(waits == 50 && clock_us >= 500000 && !tx_enabled);
    fail_codec = true;
    assert(app_voice_audio_capture_start() == ESP_FAIL);
    assert(!tx_enabled && !rx_enabled && !adc_on && !dac_on);
    fail_codec = false;
    assert(app_voice_audio_capture_start() == ESP_OK);
    unsigned before = atomic_load(&driver_reads);
    wait_reads(before+4); /* Consumer remains blocked for four 20 ms PCM reads. */
    assert(atomic_load(&driver_reads) >= before+4);
    unsigned char pcm[640]; size_t got=0;
    assert(app_voice_audio_read(pcm,sizeof(pcm),&got)==ESP_OK && got==640);
    assert(app_voice_audio_capture_end()==ESP_OK);
    app_voice_audio_capture_stats_t stats;
    app_voice_audio_capture_stats(&stats);
    size_t drained=640;
    do { assert(app_voice_audio_read(pcm,sizeof(pcm),&got)==ESP_OK); drained+=got; } while(got);
    assert(drained==stats.captured_bytes && stats.read_calls>=4 && stats.queue_peak>=3);
    /* A cancelled generation's queued PCM must not enter a new capture. */
    assert(app_voice_audio_capture_start()==ESP_OK);
    wait_reads(atomic_load(&driver_reads)+2);
    app_voice_audio_stop();
    unsigned expected = atomic_load(&sample_index);
    assert(app_voice_audio_capture_start()==ESP_OK);
    wait_reads(atomic_load(&driver_reads)+1);
    assert(app_voice_audio_read(pcm,sizeof(pcm),&got)==ESP_OK && got==640 && pcm[0]==(unsigned char)expected);
    assert(app_voice_audio_capture_end()==ESP_OK);
    assert(app_voice_audio_capture_start()==ESP_OK);
    wait_reads(atomic_load(&driver_reads)+9); /* Eight queued chunks plus overflow. */
    assert(app_voice_audio_capture_end()==ESP_ERR_INVALID_SIZE);
    assert(app_voice_audio_read(pcm,sizeof(pcm),&got)==ESP_ERR_INVALID_SIZE && got==0);
    assert(app_voice_audio_capture_start()==ESP_OK);
    atomic_store(&driver_error,true); wait_reads(atomic_load(&driver_reads)+1);
    assert(app_voice_audio_read(pcm,sizeof(pcm),&got)==ESP_FAIL && got==0);
    app_voice_audio_stop();
    assert(!tx_enabled && !rx_enabled && !adc_on && !dac_on);
    atomic_store(&driver_error,false);
    assert(app_voice_audio_play_start()==ESP_OK);
    app_voice_audio_stop();
    assert(app_voice_audio_play_start()==ESP_OK);
    unsigned writes_before=atomic_load(&driver_writes);
    static unsigned char output[1920];
    assert(app_voice_audio_write(output,sizeof(output))==ESP_OK);
    assert(atomic_load(&driver_writes)==writes_before); /* Prefill, never an early DMA write. */
    app_voice_audio_stop();
    /* Clock-paced driver continues while the producer is blocked by network work. */
    atomic_store(&paced_tx,true);advance_dma=true;transmitted_size=0;
    static unsigned char stream[5760];for(unsigned i=0;i<sizeof(stream);i++)stream[i]=(unsigned char)(i*17);
    assert(app_voice_audio_play_start()==ESP_OK);
    unsigned start_writes=atomic_load(&driver_writes);
    assert(app_voice_audio_write(stream,1920)==ESP_OK);assert(app_voice_audio_write(stream+1920,1920)==ESP_OK);
    ULONGLONG deadline=GetTickCount64()+2000;
    while(atomic_load(&driver_writes)==start_writes && GetTickCount64()<deadline)Sleep(1);
    assert(atomic_load(&driver_writes)>start_writes);Sleep(30);
    assert(app_voice_audio_write(stream+3840,1920)==ESP_OK);assert(app_voice_audio_finish()==ESP_OK);
    app_voice_audio_playback_stats_t txs;app_voice_audio_playback_stats(&txs);
    assert(txs.started && txs.accepted_bytes==sizeof(stream) && txs.written_bytes==sizeof(stream) && !txs.underruns);
    assert(transmitted_size==sizeof(stream) && !memcmp(transmitted,stream,sizeof(stream)));
    transmitted_size=0;assert(app_voice_audio_play_start()==ESP_OK);assert(app_voice_audio_write(initial,sizeof(initial))==ESP_OK);app_voice_audio_stop();
    assert(app_voice_audio_play_start()==ESP_OK);assert(app_voice_audio_write(stream,3840)==ESP_OK);assert(app_voice_audio_finish()==ESP_OK);
    assert(transmitted_size==3840 && !memcmp(transmitted,stream,3840));
    assert(app_voice_audio_play_start()==ESP_OK);assert(app_voice_audio_write(stream,3840)==ESP_OK);
    deadline=GetTickCount64()+2000;while(app_voice_audio_play_error()==ESP_OK && GetTickCount64()<deadline)Sleep(1);
    assert(app_voice_audio_play_error()==ESP_ERR_TIMEOUT);app_voice_audio_playback_stats(&txs);assert(txs.underruns==1);
    assert(app_voice_audio_finish()==ESP_ERR_TIMEOUT);
    atomic_store(&tx_failure,true);assert(app_voice_audio_play_start()==ESP_OK);assert(app_voice_audio_write(initial,sizeof(initial))==ESP_OK);assert(app_voice_audio_finish()==ESP_FAIL);
    atomic_store(&tx_failure,false);assert(app_voice_audio_capture_start()==ESP_OK);app_voice_audio_stop();
    uint8_t volume=255;assert(app_voice_audio_set_volume(0)==ESP_OK);assert(app_voice_audio_get_volume(&volume)==ESP_OK && volume==0);
    assert(dac_muted && dac_db==-96.0f);
    assert(app_voice_audio_play_start()==ESP_OK);start_writes=atomic_load(&driver_writes);assert(app_voice_audio_write(stream,3840)==ESP_OK);
    deadline=GetTickCount64()+2000;while(atomic_load(&driver_writes)==start_writes && GetTickCount64()<deadline)Sleep(1);
    assert(dac_muted && dac_db==-96.0f);assert(app_voice_audio_set_volume(80)==ESP_OK);assert(!dac_muted && dac_db==-12.0f);
    assert(app_voice_audio_finish()==ESP_OK);
    return 0;
}
