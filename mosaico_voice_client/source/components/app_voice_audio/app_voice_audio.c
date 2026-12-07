// SPDX-License-Identifier: Apache-2.0
#include "app_voice_audio.h"
#include "voice_volume.h"
#include "bsp/esp_mosaico.h"
#include "driver/i2s_std.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <stdatomic.h>
#include <string.h>
#define CAPTURE_CHUNK_BYTES 640
#define CAPTURE_QUEUE_CHUNKS 8
#define CAPTURE_STOP_TIMEOUT_MS 100
#define PLAYBACK_BYTES 8192
#define PLAYBACK_PREFILL_BYTES 3840
#define PLAYBACK_WRITE_BYTES 640
#ifndef CONFIG_APP_VOICE_SIMULATOR
#include "esp_codec_dev_defaults.h"
#endif
static struct {
    i2s_chan_handle_t tx, rx;
    bool capture;
    atomic_bool play;
    atomic_bool rx_overflow;
    atomic_uint sent_events;
    uint8_t silence[1280];
    TaskHandle_t reader;
    SemaphoreHandle_t reader_idle, data_ready;
    bool reader_started;
    atomic_bool read_requested;
    atomic_int read_error;
    atomic_uint head, tail, generation;
    uint8_t pcm[CAPTURE_QUEUE_CHUNKS][CAPTURE_CHUNK_BYTES], read_buffer[CAPTURE_CHUNK_BYTES];
    size_t pcm_size[CAPTURE_QUEUE_CHUNKS];
    atomic_uint read_calls, captured_bytes, dma_overflows, queue_overflows;
    atomic_uint max_read_gap_us, max_read_us, queue_peak;
    SemaphoreHandle_t control_lock, tx_ready, writer_idle;
    TaskHandle_t writer;
    bool writer_started;
    atomic_bool tx_requested, tx_closing, tx_started;
    atomic_int tx_error;
    atomic_uint tx_head, tx_tail, tx_accepted, tx_written, tx_underruns, tx_peak, tx_max_gap;
    uint8_t tx_pcm[PLAYBACK_BYTES];
} audio;
static void stat_max(atomic_uint *value, unsigned candidate)
{
    unsigned previous = atomic_load(value);
    while (candidate > previous && !atomic_compare_exchange_weak(value,&previous,candidate)) {}
}
static void capture_reader(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        unsigned generation = atomic_load(&audio.generation);
        uint32_t previous_end = (uint32_t)esp_timer_get_time();
        while (atomic_load(&audio.read_requested)) {
            uint32_t started = (uint32_t)esp_timer_get_time();
            stat_max(&audio.max_read_gap_us,started-previous_end);
            size_t n = 0;
            esp_err_t err = i2s_channel_read(audio.rx,audio.read_buffer,sizeof(audio.read_buffer),&n,25);
            previous_end = (uint32_t)esp_timer_get_time();
            atomic_fetch_add(&audio.read_calls,1);
            stat_max(&audio.max_read_us,previous_end-started);
            if (generation != atomic_load(&audio.generation)) break;
            if (atomic_load(&audio.rx_overflow)) err = ESP_ERR_INVALID_SIZE;
            if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
                atomic_store(&audio.read_error,err); break;
            }
            if (!n) continue;
            unsigned head = atomic_load_explicit(&audio.head,memory_order_relaxed);
            unsigned tail = atomic_load_explicit(&audio.tail,memory_order_acquire);
            if (head-tail >= CAPTURE_QUEUE_CHUNKS || n > CAPTURE_CHUNK_BYTES || n%2) {
                atomic_fetch_add(&audio.queue_overflows,1);
                atomic_store(&audio.read_error,ESP_ERR_INVALID_SIZE); break;
            }
            unsigned index = head%CAPTURE_QUEUE_CHUNKS;
            memcpy(audio.pcm[index],audio.read_buffer,n); audio.pcm_size[index] = n;
            atomic_store_explicit(&audio.head,head+1,memory_order_release);
            atomic_fetch_add(&audio.captured_bytes,n);
            stat_max(&audio.queue_peak,head-tail+1);
            xSemaphoreGive(audio.data_ready);
        }
        atomic_store(&audio.read_requested,false);
        xSemaphoreGive(audio.data_ready);
        xSemaphoreGive(audio.reader_idle);
    }
}
void app_voice_audio_capture_stats(app_voice_audio_capture_stats_t *out)
{
    if (!out) return;
    *out = (app_voice_audio_capture_stats_t){.read_calls=atomic_load(&audio.read_calls),
        .captured_bytes=atomic_load(&audio.captured_bytes), .dma_overflows=atomic_load(&audio.dma_overflows),
        .queue_overflows=atomic_load(&audio.queue_overflows), .max_read_gap_us=atomic_load(&audio.max_read_gap_us),
        .max_read_us=atomic_load(&audio.max_read_us), .queue_peak=atomic_load(&audio.queue_peak),
        .generation=atomic_load(&audio.generation)};
}
#ifndef CONFIG_APP_VOICE_SIMULATOR
/* Use the public codec interface rather than the BSP audio singleton: the
   application must own its channels to bound reads and observe DMA drain. */
static struct {
    const audio_codec_gpio_if_t *gpio;
    const audio_codec_ctrl_if_t *ctrl;
    const audio_codec_if_t *adc, *dac;
} codec;
static void codec_cleanup(void)
{
    if (codec.adc) audio_codec_delete_codec_if(codec.adc);
    if (codec.dac) audio_codec_delete_codec_if(codec.dac);
    if (codec.ctrl) audio_codec_delete_ctrl_if(codec.ctrl);
    if (codec.gpio) audio_codec_delete_gpio_if(codec.gpio);
    codec.adc = codec.dac = NULL; codec.ctrl = NULL; codec.gpio = NULL;
}
static esp_err_t codec_init(void)
{
    esp_err_t e = bsp_power_set_vcc_3v3(true); if (e) return e;
    e = bsp_power_set_codec_3v3(true); if (e) return e;
    vTaskDelay(pdMS_TO_TICKS(10));
    e = bsp_i2c_init(); if (e) return e;
    codec.gpio = audio_codec_new_gpio();
    audio_codec_i2c_cfg_t bus = {.addr = BSP_AUDIO_CODEC_I2C_ADDR, .bus_handle = bsp_i2c_get_handle()};
    codec.ctrl = audio_codec_new_i2c_ctrl(&bus);
    if (!codec.gpio || !codec.ctrl) { codec_cleanup(); return ESP_FAIL; }
    /* A retained predecessor may have left PA high. Codec enable(false) is a
       no-op until its first enable, so establish the initial inactive level. */
    if (codec.gpio->setup(BSP_AUDIO_PA_CTRL, AUDIO_GPIO_DIR_OUT, AUDIO_GPIO_MODE_FLOAT) ||
        codec.gpio->set(BSP_AUDIO_PA_CTRL, false)) { codec_cleanup(); return ESP_FAIL; }
    es8311_codec_cfg_t cfg = {.ctrl_if = codec.ctrl, .gpio_if = codec.gpio,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_ADC, .pa_pin = GPIO_NUM_NC,
        .master_mode = false, .use_mclk = true, .digital_mic = false,
        .hw_gain = {.pa_voltage = 5.0f, .codec_dac_voltage = 3.3f}, .no_dac_ref = true};
    codec.adc = es8311_codec_new(&cfg);
    cfg.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC; cfg.pa_pin = BSP_AUDIO_PA_CTRL;
    codec.dac = es8311_codec_new(&cfg);
    if (!codec.adc || !codec.dac) { codec_cleanup(); return ESP_FAIL; }
    return ESP_OK;
}
static esp_err_t codec_start_impl(bool capture)
{
    const audio_codec_if_t *dev = capture ? codec.adc : codec.dac;
    esp_codec_dev_sample_info_t info = {.sample_rate = capture ? 16000 : 24000, .channel = 1, .bits_per_sample = 16};
    if (!dev || dev->set_fs(dev, &info)) return ESP_FAIL;
    if (dev->enable(dev, true)) { dev->enable(dev, false); return ESP_FAIL; }
    float db=voice_volume_db();
    int ret = capture ? dev->set_mic_gain(dev, 30.0f) : dev->set_vol(dev, db);
    if (!ret && !capture) ret = dev->mute ? dev->mute(dev,db==-96.0f) : ESP_FAIL;
    if (ret) { dev->enable(dev, false); return ESP_FAIL; }
    return ESP_OK;
}
static void codec_stop_impl(void)
{
    if (codec.adc) codec.adc->enable(codec.adc, false);
    if (codec.dac) codec.dac->enable(codec.dac, false);
}
#else
static esp_err_t codec_init(void) { return ESP_OK; }
static esp_err_t codec_start_impl(bool capture) { (void)capture; return ESP_OK; }
static void codec_stop_impl(void) { }
#endif
static esp_err_t apply_volume(uint8_t percent,void *ctx)
{
    (void)ctx;
#ifndef CONFIG_APP_VOICE_SIMULATOR
    if (!codec.dac || !codec.dac->mute) return ESP_ERR_INVALID_STATE;
    float db=percent ? ((int)percent*6-600)/10.0f : -96.0f;
    if (codec.dac->set_vol(codec.dac,db) || codec.dac->mute(codec.dac,percent==0)) return ESP_FAIL;
#else
    (void)percent;
#endif
    return ESP_OK;
}
esp_err_t app_voice_audio_get_volume(uint8_t *percent) { return voice_volume_get(percent); }
esp_err_t app_voice_audio_set_volume(uint8_t percent) { return voice_volume_set(percent); }
static esp_err_t codec_start(bool capture)
{
    xSemaphoreTake(audio.control_lock,portMAX_DELAY);
    esp_err_t e=codec_start_impl(capture);
    xSemaphoreGive(audio.control_lock); return e;
}
static void codec_stop(void)
{
    if (audio.control_lock) xSemaphoreTake(audio.control_lock,portMAX_DELAY);
    codec_stop_impl();
    if (audio.control_lock) xSemaphoreGive(audio.control_lock);
}
size_t app_voice_audio_play_available(void)
{
    unsigned used=atomic_load_explicit(&audio.tx_head,memory_order_acquire)-atomic_load_explicit(&audio.tx_tail,memory_order_acquire);
    return used<=PLAYBACK_BYTES ? PLAYBACK_BYTES-used : 0;
}
esp_err_t app_voice_audio_play_error(void) { return atomic_load(&audio.tx_error); }
void app_voice_audio_playback_stats(app_voice_audio_playback_stats_t *out)
{
    if (out) *out=(app_voice_audio_playback_stats_t){.accepted_bytes=atomic_load(&audio.tx_accepted),
        .written_bytes=atomic_load(&audio.tx_written),.underruns=atomic_load(&audio.tx_underruns),
        .queue_peak=atomic_load(&audio.tx_peak),.max_feed_gap_us=atomic_load(&audio.tx_max_gap),
        .started=atomic_load(&audio.tx_started)};
}
static void playback_writer(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        unsigned generation=atomic_load(&audio.generation);
        uint32_t previous_end=0;
        while (atomic_load(&audio.tx_requested) && generation==atomic_load(&audio.generation)) {
            unsigned tail=atomic_load_explicit(&audio.tx_tail,memory_order_relaxed);
            unsigned head=atomic_load_explicit(&audio.tx_head,memory_order_acquire);
            unsigned available=head-tail;
            bool closing=atomic_load(&audio.tx_closing);
            if (!atomic_load(&audio.tx_started)) {
                if (available<PLAYBACK_PREFILL_BYTES && !closing) { xSemaphoreTake(audio.tx_ready,pdMS_TO_TICKS(20)); continue; }
                if (!available && closing) break;
                esp_err_t e=i2s_channel_enable(audio.tx);
                if (!e) { audio.play=true; e=codec_start(false); }
                if (e) { atomic_store(&audio.tx_error,e); break; }
                atomic_store(&audio.tx_started,true);
            }
            if (!available) {
                if (closing) {
                    uint32_t start=atomic_load(&audio.sent_events);
                    int64_t deadline=esp_timer_get_time()+500000;
                    while (atomic_load(&audio.tx_requested) && generation==atomic_load(&audio.generation) &&
                           (uint32_t)(atomic_load(&audio.sent_events)-start)<4 && esp_timer_get_time()<deadline) vTaskDelay(1);
                    if (atomic_load(&audio.tx_requested) && (uint32_t)(atomic_load(&audio.sent_events)-start)<4)
                        atomic_store(&audio.tx_error,ESP_ERR_TIMEOUT);
                    break;
                }
                if (xSemaphoreTake(audio.tx_ready,pdMS_TO_TICKS(20))!=pdTRUE && atomic_load(&audio.tx_head)==tail &&
                    !atomic_load(&audio.tx_closing) && atomic_load(&audio.tx_requested)) {
                    atomic_fetch_add(&audio.tx_underruns,1); atomic_store(&audio.tx_error,ESP_ERR_TIMEOUT); break;
                }
                continue;
            }
            unsigned n=available<PLAYBACK_WRITE_BYTES ? available : PLAYBACK_WRITE_BYTES;
            unsigned offset=tail%PLAYBACK_BYTES;
            if (n>PLAYBACK_BYTES-offset)n=PLAYBACK_BYTES-offset;
            uint32_t now=(uint32_t)esp_timer_get_time();
            if (previous_end)stat_max(&audio.tx_max_gap,now-previous_end);
            size_t written=0;
            esp_err_t e=i2s_channel_write(audio.tx,audio.tx_pcm+offset,n,&written,25);
            previous_end=(uint32_t)esp_timer_get_time();
            if (generation!=atomic_load(&audio.generation))break;
            if (e || written!=n) { atomic_store(&audio.tx_error,e ? e : ESP_FAIL); break; }
            atomic_store_explicit(&audio.tx_tail,tail+n,memory_order_release);
            atomic_fetch_add(&audio.tx_written,n);
        }
        codec_stop();
        if (audio.play) i2s_channel_disable(audio.tx);
        audio.play=false; atomic_store(&audio.tx_requested,false);
        xSemaphoreGive(audio.writer_idle);
    }
}
static bool tx_sent(i2s_chan_handle_t channel, i2s_event_data_t *event, void *ctx)
{
    (void)channel;
    (void)event;
    (void)ctx;
    audio.sent_events++;
    return false;
}
static bool rx_overflow(i2s_chan_handle_t channel, i2s_event_data_t *event, void *ctx)
{
    (void)channel; (void)event; (void)ctx; audio.rx_overflow = true;
    atomic_fetch_add(&audio.dma_overflows,1); return false;
}
esp_err_t app_voice_audio_init(void)
{
    if (!audio.control_lock)audio.control_lock=xSemaphoreCreateMutex();
    if (!audio.control_lock)return ESP_ERR_NO_MEM;
    /* Storage errors preserve the default gain and remain observable to get(). */
    (void)voice_volume_init(audio.control_lock,apply_volume,NULL);
    i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    c.dma_desc_num = 4; c.dma_frame_num = 160; c.auto_clear = true;
    esp_err_t e = i2s_new_channel(&c, &audio.tx, &audio.rx); if (e)return e;
    i2s_std_config_t s = {.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
                          .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
                          .gpio_cfg = {.mclk = BSP_AUDIO_I2S_MCLK, .bclk = BSP_AUDIO_I2S_SCLK, .ws = BSP_AUDIO_I2S_LRCLK, .dout = BSP_AUDIO_I2S_SDOUT, .din = BSP_AUDIO_I2S_DSIN}
                         };
    e = i2s_channel_init_std_mode(audio.tx, &s); if (e)goto failed;
    /* The S31 MONO helper still selects BOTH slots. Unlike TX duplication,
       RX needs one slot to preserve the 16 kHz mono PCM wire format. */
    s.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    e = i2s_channel_init_std_mode(audio.rx, &s); if (e)goto failed;
    i2s_event_callbacks_t callbacks = {.on_sent = tx_sent};
    e = i2s_channel_register_event_callback(audio.tx, &callbacks, NULL); if (e)goto failed;
    i2s_event_callbacks_t rx_callbacks = {.on_recv_q_ovf = rx_overflow};
    e = i2s_channel_register_event_callback(audio.rx, &rx_callbacks, NULL); if (e)goto failed;
    /* ES8311 initialization needs the externally supplied MCLK, as in BSP. */
    e = i2s_channel_enable(audio.tx); if (e)goto failed;
    audio.play = true;
    e = codec_init();
    app_voice_audio_stop();
    if (!e) {
        audio.reader_idle = xSemaphoreCreateBinary();
        audio.data_ready = xSemaphoreCreateCounting(CAPTURE_QUEUE_CHUNKS+1,0);
        audio.writer_idle=xSemaphoreCreateBinary(); audio.tx_ready=xSemaphoreCreateBinary();
        if (audio.reader_idle && audio.data_ready && audio.writer_idle && audio.tx_ready &&
            xTaskCreate(capture_reader,"voice_rx",3072,NULL,6,&audio.reader) == pdPASS &&
            xTaskCreate(playback_writer,"voice_tx",3072,NULL,6,&audio.writer) == pdPASS) return ESP_OK;
        if (audio.reader) { vTaskDelete(audio.reader); audio.reader=NULL; }
        if (audio.writer) { vTaskDelete(audio.writer); audio.writer=NULL; }
        if (audio.reader_idle) vSemaphoreDelete(audio.reader_idle);
        if (audio.data_ready) vSemaphoreDelete(audio.data_ready);
        if (audio.writer_idle)vSemaphoreDelete(audio.writer_idle);
        if (audio.tx_ready)vSemaphoreDelete(audio.tx_ready);
        audio.reader_idle = audio.data_ready = audio.writer_idle = audio.tx_ready = NULL;
#ifndef CONFIG_APP_VOICE_SIMULATOR
        codec_cleanup();
#endif
        e = ESP_ERR_NO_MEM;
    }
failed:
    app_voice_audio_stop();
    if (audio.rx) i2s_del_channel(audio.rx);
    if (audio.tx) i2s_del_channel(audio.tx);
    audio.rx = audio.tx = NULL;
    return e;
}
static esp_err_t stop_audio(bool preserve_capture)
{
    if (!preserve_capture) atomic_fetch_add(&audio.generation,1);
    atomic_store(&audio.read_requested,false);
    atomic_store(&audio.tx_requested,false);
    if (audio.tx_ready)xSemaphoreGive(audio.tx_ready);
    if (audio.reader_started) {
        if (xSemaphoreTake(audio.reader_idle,pdMS_TO_TICKS(CAPTURE_STOP_TIMEOUT_MS)) != pdTRUE) return ESP_ERR_TIMEOUT;
        audio.reader_started = false;
    }
    if (audio.writer_started) {
        if (xSemaphoreTake(audio.writer_idle,pdMS_TO_TICKS(CAPTURE_STOP_TIMEOUT_MS))!=pdTRUE)return ESP_ERR_TIMEOUT;
        audio.writer_started=false;
    }
    codec_stop();
    if (audio.capture) {
        i2s_channel_disable(audio.rx);
    } if (audio.play) {
        i2s_channel_disable(audio.tx);
    } audio.capture = audio.play = false;
    if (!preserve_capture) {
        atomic_store(&audio.head,0); atomic_store(&audio.tail,0);
        atomic_store(&audio.tx_head,0); atomic_store(&audio.tx_tail,0);
        if (audio.data_ready) while (xSemaphoreTake(audio.data_ready,0) == pdTRUE) {}
    }
    return ESP_OK;
}
void app_voice_audio_stop(void)
{
    (void)stop_audio(false);
}
esp_err_t app_voice_audio_capture_start(void)
{
    esp_err_t e = stop_audio(false); if (e)return e;
    audio.rx_overflow = false; atomic_store(&audio.read_error,ESP_OK);
    atomic_store(&audio.read_calls,0); atomic_store(&audio.captured_bytes,0);
    atomic_store(&audio.dma_overflows,0); atomic_store(&audio.queue_overflows,0);
    atomic_store(&audio.max_read_gap_us,0); atomic_store(&audio.max_read_us,0); atomic_store(&audio.queue_peak,0);
    i2s_std_clk_config_t c = I2S_STD_CLK_DEFAULT_CONFIG(16000); e = i2s_channel_reconfig_std_clock(audio.tx, &c); if (e)return e; e = i2s_channel_reconfig_std_clock(audio.rx, &c); if (e)return e;
    /* RX is the internal duplex slave; TX supplies its 16kHz bit clock with silence. */
    size_t loaded = 0; e = i2s_channel_preload_data(audio.tx, audio.silence, sizeof(audio.silence), &loaded); if (e || loaded != sizeof(audio.silence))return e ? e : ESP_FAIL;
    e = i2s_channel_enable(audio.tx); if (e)return e; audio.play = true;
    e = codec_start(true); if (e) { app_voice_audio_stop(); return e; }
    e = i2s_channel_enable(audio.rx); audio.capture = e == ESP_OK; if (e) { app_voice_audio_stop(); return e; }
    audio.reader_started = true; atomic_store(&audio.read_requested,true); xTaskNotifyGive(audio.reader);
    return ESP_OK;
}
esp_err_t app_voice_audio_read(void *p, size_t n, size_t *got)
{
    *got = 0;
    esp_err_t error = atomic_load(&audio.read_error);
    if (audio.rx_overflow || error != ESP_OK) {
        return error != ESP_OK ? error : ESP_ERR_INVALID_SIZE;
    }
    unsigned tail = atomic_load_explicit(&audio.tail,memory_order_relaxed);
    unsigned head = atomic_load_explicit(&audio.head,memory_order_acquire);
    if (tail == head && audio.reader_started) {
        xSemaphoreTake(audio.data_ready,pdMS_TO_TICKS(25));
        error = atomic_load(&audio.read_error);
        if (error != ESP_OK || audio.rx_overflow) return error != ESP_OK ? error : ESP_ERR_INVALID_SIZE;
        head = atomic_load_explicit(&audio.head,memory_order_acquire);
    } else if (tail != head) {
        xSemaphoreTake(audio.data_ready,0);
    }
    if (tail == head) return audio.reader_started ? ESP_ERR_TIMEOUT : ESP_OK;
    unsigned index = tail%CAPTURE_QUEUE_CHUNKS;
    if (n < audio.pcm_size[index]) {
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(p,audio.pcm[index],audio.pcm_size[index]); *got = audio.pcm_size[index];
    atomic_store_explicit(&audio.tail,tail+1,memory_order_release);
    return ESP_OK;
}
esp_err_t app_voice_audio_capture_end(void)
{
    esp_err_t e = stop_audio(true); if (e)return e;
    e = atomic_load(&audio.read_error);
    return audio.rx_overflow ? ESP_ERR_INVALID_SIZE : e;
}
esp_err_t app_voice_audio_play_start(void)
{
    esp_err_t stopped = stop_audio(false); if (stopped) return stopped;
    i2s_std_clk_config_t c = I2S_STD_CLK_DEFAULT_CONFIG(24000);
    esp_err_t e = i2s_channel_reconfig_std_clock(audio.rx, &c);
    if (e) {
        return e;
    } e = i2s_channel_reconfig_std_clock(audio.tx, &c);
    if (e) {
        return e;
    }
    atomic_store(&audio.tx_head,0); atomic_store(&audio.tx_tail,0);
    atomic_store(&audio.tx_accepted,0); atomic_store(&audio.tx_written,0);
    atomic_store(&audio.tx_underruns,0); atomic_store(&audio.tx_peak,0); atomic_store(&audio.tx_max_gap,0);
    atomic_store(&audio.tx_error,ESP_OK); atomic_store(&audio.tx_started,false); atomic_store(&audio.tx_closing,false);
    while (xSemaphoreTake(audio.tx_ready,0)==pdTRUE) {}
    audio.writer_started=true; atomic_store(&audio.tx_requested,true); xTaskNotifyGive(audio.writer);
    return ESP_OK;
}
esp_err_t app_voice_audio_write(const void *p, size_t n)
{
    esp_err_t e=atomic_load(&audio.tx_error); if(e)return e;
    if (!audio.writer_started || atomic_load(&audio.tx_closing))return ESP_ERR_INVALID_STATE;
    if (!p || !n || n%2 || n>4096)return ESP_ERR_INVALID_SIZE;
    if (n>app_voice_audio_play_available())return ESP_ERR_TIMEOUT;
    unsigned head=atomic_load_explicit(&audio.tx_head,memory_order_relaxed);
    unsigned offset=head%PLAYBACK_BYTES;
    size_t first=n<PLAYBACK_BYTES-offset ? n : PLAYBACK_BYTES-offset;
    memcpy(audio.tx_pcm+offset,p,first);
    if (first<n)memcpy(audio.tx_pcm,(const uint8_t*)p+first,n-first);
    atomic_store_explicit(&audio.tx_head,head+n,memory_order_release);
    atomic_fetch_add(&audio.tx_accepted,n);
    stat_max(&audio.tx_peak,head+n-atomic_load(&audio.tx_tail));
    xSemaphoreGive(audio.tx_ready); return ESP_OK;
}
esp_err_t app_voice_audio_finish(void)
{
    if (!audio.writer_started)return ESP_ERR_INVALID_STATE;
    atomic_store(&audio.tx_closing,true); xSemaphoreGive(audio.tx_ready);
    if (xSemaphoreTake(audio.writer_idle,pdMS_TO_TICKS(500))!=pdTRUE) { app_voice_audio_stop(); return ESP_ERR_TIMEOUT; }
    audio.writer_started=false;
    esp_err_t e=atomic_load(&audio.tx_error);
    if (!e && atomic_load(&audio.tx_written)!=atomic_load(&audio.tx_accepted))e=ESP_FAIL;
    app_voice_audio_stop(); return e;
}
