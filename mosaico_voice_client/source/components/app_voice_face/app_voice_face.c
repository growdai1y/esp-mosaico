#include "app_voice_face.h"
#include "face_model.h"
#include "face_render.h"
#include "face_status.h"
#include "face_settings.h"
#include <stdio.h>
#include "esp_log.h"
#include <string.h>
#define GSP_BUNDLE_ENABLE_RAW_IDS
#include "bundle_gsp.h"
#include <stdatomic.h>
#include <stdlib.h>

#define FLUSH_TIMEOUT_MS 1000u
#define PTT_LEFT 88
#define PTT_RIGHT 392
#define PTT_TOP 402
#define PTT_BOTTOM 456

struct app_voice_face {
    esp_gsp_handle_t ui;
    face_model_t model;
    face_status_t status;
    atomic_bool can_start, can_settings, settings_open, ptt_pending, language_picker, controls_enabled, settings_queue_failed, settings_pending;
    atomic_uint language_page;
    face_settings_t settings;
    app_voice_face_settings_cb_t settings_cb;
    void *settings_ctx;
    face_renderer_t renderer;
    _Atomic(const face_frame_t *) published;
    app_voice_face_ptt_cb_t ptt_cb;
    void *ptt_ctx;
    bool pointer_down;
    bool ptt_down;
    esp_gsp_err_t last_status_error;
};

/* Decode directly into each supplied render region. No framebuffer or per-tick
 * allocation: the immutable RLE row dictionaries stay in mapped flash. */
static void draw(const esp_gsp_canvas_surface_t *s, void *ctx)
{
    struct app_voice_face *f=ctx;
    const face_frame_t *frame=atomic_load_explicit(&f->published,memory_order_acquire);
    unsigned bpp=s->pixel_format==ESP_GSP_CANVAS_PIXEL_RGB888 ? 3 : 2;
    face_render_region(&f->renderer,frame,face_pixels,s->pixels,s->stride_bytes,
        s->x,s->y,s->width,s->height,bpp);
}

static void pointer(esp_gsp_handle_t ui,int32_t x,int32_t y,bool down,void *ctx)
{
    (void)ui;
    struct app_voice_face *f=ctx;
    bool inside=x>=PTT_LEFT && x<PTT_RIGHT && y>=PTT_TOP && y<PTT_BOTTOM;
    face_settings_t page={.open=atomic_load(&f->settings_open),.picker=atomic_load(&f->language_picker),.language_page=atomic_load(&f->language_page)};
    app_voice_settings_command_t command=page.open && !atomic_load(&f->controls_enabled) ? APP_VOICE_SETTINGS_NONE:face_settings_hit(&page,x,y,atomic_load(&f->can_settings));
    if(down && !f->pointer_down && command!=APP_VOICE_SETTINGS_NONE) {
        /* Close before enqueue: the worker may already repaint before the
         * callback returns. Relative language slots belong to this frame. */
        atomic_store(&f->controls_enabled,false);
        atomic_store(&f->settings_pending,true);
        if(command==APP_VOICE_SETTINGS_OPEN) {
            atomic_store(&f->can_start,false);
            atomic_store(&f->can_settings,false);
        }
        if(!f->settings_cb || !f->settings_cb(command,f->settings_ctx)) {
            atomic_store(&f->settings_pending,false);
            atomic_store(&f->settings_queue_failed,true);
        }
    } else if(down && !f->pointer_down && inside && atomic_load(&f->can_start)) {
        f->ptt_down=true;
        atomic_store(&f->ptt_pending,true);
        atomic_store(&f->can_start,false);
        atomic_store(&f->can_settings,false);
        if(f->ptt_cb) f->ptt_cb(true,f->ptt_ctx);
    } else if(f->ptt_down && (!down || !inside)) {
        f->ptt_down=false;
        if(f->ptt_cb) f->ptt_cb(false,f->ptt_ctx);
    }
    f->pointer_down=down;
}

static esp_gsp_err_t publish(struct app_voice_face *f)
{
    if(f->settings.open) return ESP_GSP_OK;
    const face_frame_t *frame=&f->model.asset->frames[f->model.frame];
    if(atomic_load_explicit(&f->published,memory_order_relaxed)==frame) return ESP_GSP_OK;
    /* Finish all partitions of the previous repaint before publishing another
     * immutable frame; one repaint can never mix two generations. */
    esp_gsp_err_t err=esp_gsp_flush(f->ui,FLUSH_TIMEOUT_MS);
    if(err!=ESP_GSP_OK) return err;
    const face_frame_t *previous=atomic_load_explicit(&f->published,memory_order_relaxed);
    atomic_store_explicit(&f->published,frame,memory_order_release);
    err=esp_gsp_canvas_invalidate(f->ui,GSP_VOICE_BIND_FACE);
    if(err!=ESP_GSP_OK) atomic_store_explicit(&f->published,previous,memory_order_release);
    return err;
}

static esp_gsp_err_t publish_status(struct app_voice_face *f)
{
    /* A failed/partially queued repaint never enables input. The stored
     * snapshot stays dirty and tick retries it without another network event. */
    atomic_store(&f->can_start,false);
    atomic_store(&f->can_settings,false);
    atomic_store(&f->controls_enabled,false);
    const char *phase="status setters";
    esp_gsp_err_t err=gsp_voice_connection_set_text(f->ui,face_status_connection_text(&f->status));
    if(err==ESP_GSP_OK) err=gsp_voice_connection_indicator_set_color_rgb888(f->ui,face_status_connection_color(&f->status));
    if(err==ESP_GSP_OK) err=gsp_voice_ptt_label_set_text(f->ui,face_status_ptt_text(&f->status));
    if(err==ESP_GSP_OK) err=gsp_voice_ptt_set_color_rgb888(f->ui,face_status_ptt_color(&f->status));
    if(err==ESP_GSP_OK) err=gsp_voice_main_page_set_visible(f->ui,!f->settings.open);
    if(err==ESP_GSP_OK) err=gsp_voice_settings_page_set_visible(f->ui,f->settings.open && !f->settings.picker);
    char volume[40];
    snprintf(volume,sizeof(volume),f->settings.volume ? "VOLUME %u%%":"VOLUME %u%% - MUTED",f->settings.volume);
    if(err==ESP_GSP_OK) err=gsp_voice_volume_label_set_text(f->ui,volume);
    if(err==ESP_GSP_OK) err=gsp_voice_volume_feedback_set_text(f->ui,f->settings.command_failed ? "BUSY - RETRY":f->settings.feedback==APP_VOICE_VOLUME_SAVED ? "SAVED":f->settings.feedback==APP_VOICE_VOLUME_LOAD_FAILED ? "LOAD FAILED - RETRY":"SAVE FAILED - RETRY");
    if(err==ESP_GSP_OK) err=gsp_voice_language_page_set_visible(f->ui,f->settings.open && f->settings.picker);
    snprintf(volume,sizeof(volume),f->settings.language_feedback==APP_VOICE_VOLUME_SAVED ? "LANGUAGE: %s":f->settings.language_feedback==APP_VOICE_VOLUME_LOAD_FAILED ? "LANGUAGE: %s - LOAD FAILED":"LANGUAGE: %s - SAVE FAILED",face_settings_language_label(f->settings.language_index));
    if(err==ESP_GSP_OK) err=gsp_voice_language_setting_set_text(f->ui,volume);
    snprintf(volume,sizeof(volume),"PAGE %u OF 6",f->settings.language_page+1);
    if(err==ESP_GSP_OK) err=gsp_voice_language_page_count_set_text(f->ui,volume);
    if(err==ESP_GSP_OK) err=gsp_voice_language_feedback_set_text(f->ui,f->settings.command_failed ? "BUSY - RETRY":f->settings.language_feedback==APP_VOICE_VOLUME_SAVED ? "SELECT LANGUAGE":f->settings.language_feedback==APP_VOICE_VOLUME_LOAD_FAILED ? "LOAD FAILED - RETRY":"SAVE FAILED - RETRY");
    static esp_gsp_err_t (*const labels[])(esp_gsp_handle_t,const char *)={gsp_voice_language_0_set_text,gsp_voice_language_1_set_text,gsp_voice_language_2_set_text,gsp_voice_language_3_set_text,gsp_voice_language_4_set_text,gsp_voice_language_5_set_text};
    static esp_gsp_err_t (*const slots[])(esp_gsp_handle_t,bool)={gsp_voice_language_slot_0_set_visible,gsp_voice_language_slot_1_set_visible,gsp_voice_language_slot_2_set_visible,gsp_voice_language_slot_3_set_visible,gsp_voice_language_slot_4_set_visible,gsp_voice_language_slot_5_set_visible};
    for(unsigned i=0;i<FACE_LANGUAGE_PAGE_SIZE && err==ESP_GSP_OK;i++) {
        unsigned index=f->settings.language_page*FACE_LANGUAGE_PAGE_SIZE+i;
        snprintf(volume,sizeof(volume),"%s%s",index==f->settings.language_index ? "* ":"",face_settings_language_label(index));
        err=labels[i](f->ui,volume);
        if(err==ESP_GSP_OK) err=slots[i](f->ui,index<FACE_LANGUAGE_COUNT);
    }
    if(err==ESP_GSP_OK) err=gsp_voice_settings_entry_set_color_rgb888(f->ui,face_status_busy(&f->status) ? 0x151a1d:0x253239);
    if(err==ESP_GSP_OK) { phase="status flush"; err=esp_gsp_flush(f->ui,FLUSH_TIMEOUT_MS); }
    if(err!=ESP_GSP_OK && err!=f->last_status_error) ESP_LOGW("voice_face","%s failed: 0x%x; input gated, snapshot retained",phase,err);
    f->last_status_error=err;
    face_status_rendered(&f->status,err==ESP_GSP_OK);
    f->settings.dirty=err!=ESP_GSP_OK;
    if(err==ESP_GSP_OK) {
        atomic_store(&f->settings_open,f->settings.open);
        atomic_store(&f->language_picker,f->settings.picker);
        atomic_store(&f->language_page,f->settings.language_page);
        atomic_store(&f->controls_enabled,!atomic_load(&f->settings_pending));
        atomic_store(&f->can_start,face_settings_ptt_enabled(&f->settings,face_status_can_start(&f->status)) && !atomic_load(&f->ptt_pending) && !atomic_load(&f->settings_pending));
        atomic_store(&f->can_settings,!face_status_busy(&f->status) && !f->settings.open && !atomic_load(&f->ptt_pending) && !atomic_load(&f->settings_pending));
    }
    return err;
}

esp_gsp_err_t app_voice_face_set_settings_callback(app_voice_face_handle_t f,app_voice_face_settings_cb_t cb,void *ctx)
{
    if(!f) return ESP_GSP_ERR_INVALID_ARG;
    f->settings_cb=cb; f->settings_ctx=ctx; return ESP_GSP_OK;
}
bool app_voice_face_settings_command(app_voice_face_handle_t f,app_voice_settings_command_t command,unsigned *requested)
{
    if(!f) return false;
    atomic_store(&f->settings_pending,false);
    f->settings.dirty=true;
    if(!face_settings_command(&f->settings,command,face_status_busy(&f->status) || atomic_load(&f->ptt_pending),requested)) return false;
    f->settings.command_failed=false;
    /* Load/apply actual settings before tick publishes the complete snapshot. */
    atomic_store(&f->can_start,false);
    atomic_store(&f->can_settings,false);
    atomic_store(&f->controls_enabled,false);
    return true;
}
const char *app_voice_face_language_code(unsigned index) { return face_settings_language_code(index); }
esp_gsp_err_t app_voice_face_set_language(app_voice_face_handle_t f,const char *code,app_voice_volume_feedback_t feedback,bool close_picker)
{
    if(!f || !face_settings_language(&f->settings,code,feedback,close_picker)) return ESP_GSP_ERR_INVALID_ARG;
    return ESP_GSP_OK;
}
esp_gsp_err_t app_voice_face_set_volume(app_voice_face_handle_t f,unsigned actual,app_voice_volume_feedback_t feedback)
{
    if(!f || actual>100) return ESP_GSP_ERR_INVALID_ARG;
    face_settings_volume(&f->settings,actual,feedback);
    return ESP_GSP_OK;
}

esp_gsp_err_t app_voice_face_set_connection(app_voice_face_handle_t f,const char *stage)
{
    if(!f || !face_status_set_connection(&f->status,stage)) return ESP_GSP_ERR_INVALID_ARG;
    if(strcmp(stage,"__net_ready")) atomic_store(&f->ptt_pending,false);
    return publish_status(f);
}

esp_gsp_err_t app_voice_face_create(esp_gsp_handle_t ui,app_voice_face_handle_t *out)
{
    if(!out) return ESP_GSP_ERR_INVALID_ARG;
    *out=NULL;
    if(!ui) return ESP_GSP_ERR_INVALID_ARG;
    struct app_voice_face *f=calloc(1,sizeof(*f));
    if(!f) { ESP_LOGE("voice_face","face context allocation failed"); return ESP_GSP_ERR_NO_MEM; }
    f->ui=ui; face_model_init(&f->model,0);
    face_status_init(&f->status);
    face_settings_init(&f->settings);
    atomic_init(&f->settings_pending,false);
    atomic_init(&f->settings_queue_failed,false);
    atomic_init(&f->language_picker,false);
    atomic_init(&f->language_page,0);
    atomic_init(&f->controls_enabled,false);
    atomic_init(&f->ptt_pending,false);
    atomic_init(&f->can_settings,false);
    atomic_init(&f->settings_open,false);
    atomic_init(&f->can_start,false);
    atomic_init(&f->published,&f->model.asset->frames[0]);
    esp_gsp_err_t err=esp_gsp_canvas_set_draw_cb(ui,GSP_VOICE_BIND_FACE,draw,f);
    if(err!=ESP_GSP_OK) { ESP_LOGE("voice_face","canvas registration failed: 0x%x",err); free(f); return err; }
    /* Publish the handle before fallible observer registration, so failure
     * cannot free callback context still retained by the renderer. */
    *out=f;
    err=esp_gsp_set_pointer_observer(ui,pointer,f);
    if(err!=ESP_GSP_OK) { ESP_LOGE("voice_face","pointer registration failed: 0x%x",err); return err; }
    err=publish_status(f);
    if(err==ESP_GSP_ERR_TIMEOUT) {
        /* Initial full-screen rendering can briefly fill the GSP command queue.
         * Tick retries the retained snapshot; no input is enabled before flush. */
        ESP_LOGW("voice_face","initial status timeout; deferring repaint to UI worker");
        return ESP_GSP_OK;
    }
    if(err!=ESP_GSP_OK) ESP_LOGE("voice_face","initial status failed: 0x%x",err);
    return err;
}
esp_gsp_err_t app_voice_face_set_ptt_callback(app_voice_face_handle_t f,app_voice_face_ptt_cb_t cb,void *ctx)
{
    if(!f) return ESP_GSP_ERR_INVALID_ARG;
    f->ptt_cb=cb; f->ptt_ctx=ctx; return ESP_GSP_OK;
}
esp_gsp_err_t app_voice_face_update(app_voice_face_handle_t f,const char *stage,const char *expression,const char *animation,uint32_t ttl,uint64_t now)
{
    if(!f) return ESP_GSP_ERR_INVALID_ARG;
    if(stage && (!strcmp(stage,"listening") || !strcmp(stage,"thinking") || !strcmp(stage,"transcribing") || !strcmp(stage,"synthesizing") || !strcmp(stage,"speaking") || !strcmp(stage,"idle") || !strcmp(stage,"ready") || !strcmp(stage,"error") || !strcmp(stage,"complete") || !strcmp(stage,"cancelled") || !strcmp(stage,"disconnected"))) atomic_store(&f->ptt_pending,false);
    face_model_update(&f->model,stage,expression,animation,ttl,now);
    face_status_set_stage(&f->status,stage);
    esp_gsp_err_t err=publish_status(f);
    if(err!=ESP_GSP_OK) return err;
    return publish(f);
}
esp_gsp_err_t app_voice_face_tick(app_voice_face_handle_t f,uint64_t now)
{
    if(!f) return ESP_GSP_ERR_INVALID_ARG;
    if(atomic_exchange(&f->settings_queue_failed,false)) { f->settings.command_failed=true; f->settings.dirty=true; }
    face_model_tick(&f->model,now);
    if(f->status.dirty || f->settings.dirty) {
        esp_gsp_err_t err=publish_status(f);
        if(err!=ESP_GSP_OK) return err;
    }
    return publish(f);
}
esp_gsp_err_t app_voice_face_destroy(app_voice_face_handle_t *handle)
{
    if(!handle) return ESP_GSP_ERR_INVALID_ARG;
    struct app_voice_face *f=*handle;
    if(!f) return ESP_GSP_OK;
    esp_gsp_err_t err=esp_gsp_set_pointer_observer(f->ui,NULL,NULL);
    if(err!=ESP_GSP_OK) return err;
    err=esp_gsp_canvas_stop(f->ui,GSP_VOICE_BIND_FACE);
    if(err!=ESP_GSP_OK) return err;
    err=esp_gsp_flush(f->ui,FLUSH_TIMEOUT_MS);
    if(err!=ESP_GSP_OK) return err;
    free(f); *handle=NULL; return ESP_GSP_OK;
}
