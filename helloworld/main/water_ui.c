#include "water_ui.h"
#include "water_reset.h"
#include "water_scene.h"
#include "water_captions.h"
#include "water_time_policy.h"
#define GSP_BUNDLE_ENABLE_RAW_IDS 1
#include "bundle_gsp.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "water_settings.h"
#include "weather_service.h"
#include "weather_render.h"
#include "weather_map_ui.h"
#include "weather_map_service.h"
#include <time.h>
#ifndef ESP_PLATFORM
#include "gsp_sim_bridge.h"
#endif
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#endif
#define WIDTH 480
#define HEIGHT 480
static void *timer;
static WaterPhysics physics;
static uint16_t *frame;
static WaterSceneSnapshot scene;
static WaterCaptionTransition captions;
static WaterTimePolicy time_policy;
static WaterTimeSlider time_slider;
static uint64_t last_slider_ms;
static uint64_t gear_open_at,reset_released_at;
enum { GEAR_TURN_MS=160, RESET_RIPPLE_MS=420 };
static WaterSettings settings;
static WaterText messages[WATER_BODIES];
static bool pointer_pressed;
static WaterReset reset_transition;
static WeatherServiceState weather_view;
static bool weather_started;
static WeatherMapUi map_ui;
static int64_t last_clock_minute=-1;

static uint64_t animation_clock_ms(void)
{
#ifdef ESP_PLATFORM
    return (uint64_t)esp_timer_get_time()/1000;
#else
    return gsp_sim_bridge_time_ms();
#endif
}

static void advance_animation(float elapsed)
{
    if(reset_transition.active)water_reset_step(&reset_transition,&physics,elapsed);
    else water_physics_step(&physics,elapsed,(float)settings.wave);
}
#ifdef ESP_PLATFORM
static SemaphoreHandle_t physics_mutex;
static TaskHandle_t worker;
static void lock(void){xSemaphoreTake(physics_mutex,portMAX_DELAY);}
static void unlock(void){xSemaphoreGive(physics_mutex);}
static void physics_worker(void *ctx)
{
    (void)ctx;TickType_t wake=xTaskGetTickCount();
    unsigned frames=0;int64_t total=0,peak=0;
    for(;;){
        const int64_t begin=esp_timer_get_time();lock();
        if(!settings.open)advance_animation(1.0f/60);
        const int count=physics.count;unlock();
        const int64_t cost=esp_timer_get_time()-begin;total+=cost;if(cost>peak)peak=cost;
        if(++frames==300){
            ESP_LOGI("particle_fluid","%d particles, physics avg %.2fms peak %.2fms, PSRAM free %u",count,total/300000.0,peak/1000.0,(unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
            frames=0;total=peak=0;
        }
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(16));
        /* Avoid catch-up busy loops if the actual board misses its budget. */
        if(xTaskGetTickCount()-wake>pdMS_TO_TICKS(16))wake=xTaskGetTickCount();
    }
}
#else
static uint64_t last_tick_ms;
static void lock(void){}
static void unlock(void){}
#endif
/* The caller holds the physics mutex once the worker has started. */
static void reset_animation(void)
{
    water_physics_init(&physics);
    physics.energy=(float)settings.wave;
    physics.damping=settings.viscosity;
    water_physics_set_particle_count(&physics,settings.particles);
    water_time_policy_apply(&time_policy,&settings,&physics,&weather_view.weather,(int64_t)time(NULL));
    const int64_t display_time=water_time_slider_now(&time_slider,(int64_t)time(NULL));
    water_captions_begin(&captions,&physics,&settings,messages,weather_caption_mode(&weather_view.weather,display_time));
#ifndef ESP_PLATFORM
    last_tick_ms=0;
#endif
}
static void on_pointer(esp_gsp_handle_t ui,int32_t x,int32_t y,bool pressed,void *ctx)
{
    (void)ui;(void)ctx;lock();
    if(reset_transition.active){
        if(!pressed){
            water_reset_end(&reset_transition,&physics);
            reset_released_at=animation_clock_ms();
        }
        pointer_pressed=pressed;
        unlock();
        return;
    }
    if(gear_open_at){
        pointer_pressed=pressed;
        unlock();
        return;
    }
    if(settings.open){
        if(settings.map_page){
            const WeatherMapUiEvent event=weather_map_ui_pointer(&map_ui,(int)x,(int)y,pressed);
            if(event==WEATHER_MAP_UI_CLOSE)settings.map_page=false;
            else if(event==WEATHER_MAP_UI_SEARCH)water_settings_begin_map_search(&settings);
            settings.dirty=true;pointer_pressed=pressed;unlock();return;
        }
        if(pressed&&!pointer_pressed&&water_settings_tap(&settings,(int)x,(int)y)){
            physics.damping=settings.viscosity;
            water_physics_set_particle_count(&physics,settings.particles);
            water_captions_apply(&physics,&settings,messages,captions.mode);
        }
        if(settings.map_page){
            weather_service_get(&weather_view);
            settings.map_page=weather_map_ui_open(&map_ui,&weather_view.weather.location,weather_started);
        }
        pointer_pressed=pressed;
        unlock();
        return;
    }
    if(!pointer_pressed&&pressed&&water_settings_gear_hit((int)x,(int)y)){
        gear_open_at=animation_clock_ms()+GEAR_TURN_MS;
        pointer_pressed=true;
        unlock();
        return;
    }
    if(water_time_slider_pointer(&time_slider,(int)x,(int)y,pressed,pressed&&!pointer_pressed)){
        water_physics_stop_attract(&physics);water_physics_release(&physics);
        if(!pressed||!pointer_pressed)last_slider_ms=animation_clock_ms();
        pointer_pressed=pressed;settings.dirty=true;
        unlock();return;
    }
    if(pressed&&!pointer_pressed&&water_reset_hit((int)x,(int)y)){
        water_reset_begin(&reset_transition,&physics);
        reset_released_at=0;
        pointer_pressed=true;
        unlock();
        return;
    }
    if(pressed&&!pointer_pressed&&x>=0&&x<WIDTH&&y>=0&&y<HEIGHT){
        if(!water_physics_grab(&physics,(float)x,(float)y))
            water_physics_attract(&physics,(float)x,(float)y);
    }
    if(pressed&&physics.dragging)water_physics_drag(&physics,(float)x,(float)y);
    if(pressed&&physics.attracting)water_physics_attract(&physics,(float)x,(float)y);
    if(!pressed&&pointer_pressed&&physics.dragging){
        water_physics_drag(&physics,(float)x,(float)y);
        water_physics_release(&physics);
    }
    if(!pressed)water_physics_stop_attract(&physics);
    pointer_pressed=pressed;
    unlock();
}

static void draw(const esp_gsp_canvas_surface_t *surface,void *ctx)
{
    (void)ctx;
    for(int y=0;y<surface->height;++y){
        unsigned char *row=(unsigned char *)surface->pixels+y*surface->stride_bytes;
        const uint16_t *source=frame+(surface->y+y)*WIDTH+surface->x;
        if(surface->pixel_format==ESP_GSP_CANVAS_PIXEL_RGB565)memcpy(row,source,surface->width*2);
        else for(int x=0;x<surface->width;++x){const uint16_t c=source[x];row[x*3]=(uint8_t)((c>>11)*255/31);row[x*3+1]=(uint8_t)(((c>>5)&63)*255/63);row[x*3+2]=(uint8_t)((c&31)*255/31);}
    }
}
static void tick(esp_gsp_handle_t ui,void *ctx)
{
    (void)ctx;
    const int64_t wall_time=(int64_t)time(NULL);
    const unsigned previous_revision=weather_view.revision;
    if(weather_started)weather_service_get(&weather_view);
    lock();
    const uint64_t slider_now=animation_clock_ms();
    const float slider_elapsed=last_slider_ms?(slider_now-last_slider_ms)/1000.0f:0;
    last_slider_ms=slider_now;
    if(water_time_slider_step(&time_slider,slider_elapsed))settings.dirty=true;
    const int64_t display_time=water_time_slider_now(&time_slider,wall_time);
    water_time_policy_apply(&time_policy,&settings,&physics,&weather_view.weather,wall_time);
    water_captions_step(&captions,&physics,&settings,messages,
                        weather_caption_mode(&weather_view.weather,display_time),fminf(0.05f,slider_elapsed));
    if(previous_revision!=weather_view.revision||last_clock_minute!=display_time/60)settings.dirty=true;
    last_clock_minute=display_time/60;
#ifndef ESP_PLATFORM
    const uint64_t now=animation_clock_ms();
    const float elapsed=last_tick_ms?fminf(0.05f,(now-last_tick_ms)/1000.0f):0;
    last_tick_ms=now;
#endif
    if(gear_open_at&&slider_now>=gear_open_at){
        gear_open_at=0;
        water_settings_tap(&settings,WATER_GEAR_X,WATER_ACTION_Y);
    }
    if(settings.open){
        if(settings.map_page){
            weather_map_ui_render(&map_ui,frame);
            unlock();
            (void)esp_gsp_canvas_invalidate(ui,GSP_HELLO_BIND_WATER_SURFACE);return;
        }
        if(settings.dirty){
            water_settings_render(&settings,frame);
            weather_render_clock(frame,&weather_view.weather,display_time);
            settings.dirty=false;
            unlock();
            (void)esp_gsp_canvas_invalidate(ui,GSP_HELLO_BIND_WATER_SURFACE);
            return;
        }
        unlock();
        return;
    }
#ifndef ESP_PLATFORM
    advance_animation(elapsed);
#endif
    memcpy(scene.bodies,physics.bodies,sizeof scene.bodies);
    memcpy(scene.surface,physics.surface,sizeof scene.surface);
    scene.particle_count=physics.count;scene.body_count=physics.body_count;
    scene.time_slider=time_slider;
    scene.caption_opacity=captions.opacity;
    scene.reset_active=reset_transition.active;
    scene.reset_angle=water_reset_angle(&reset_transition);
    scene.reset_ripple=reset_released_at?fmaxf(0,1-(slider_now-reset_released_at)/(float)RESET_RIPPLE_MS):0;
    scene.gear_turn=gear_open_at?1-(gear_open_at-slider_now)/(float)GEAR_TURN_MS:0;
    const int count=physics.count;
    for(int i=0;i<count;++i){
        const WaterParticle *p=&physics.particles[i];
        scene.particles[i].x=p->x;
        scene.particles[i].y=p->y;
        scene.particles[i].density=p->density;
        scene.particles[i].wake=p->wake;
    }
    unlock();
    water_scene_render(frame,&scene,messages,&weather_view.weather,display_time,slider_now/1000.0);
    (void)esp_gsp_canvas_invalidate(ui,GSP_HELLO_BIND_WATER_SURFACE);
}
esp_gsp_err_t water_ui_init(esp_gsp_handle_t ui)
{
#ifdef ESP_PLATFORM
    physics_mutex=xSemaphoreCreateMutex();if(!physics_mutex)return ESP_GSP_ERR_NO_MEM;
    frame=heap_caps_malloc(WIDTH*HEIGHT*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    frame=malloc(WIDTH*HEIGHT*2);
#endif
    if(!frame)return ESP_GSP_ERR_NO_MEM;
    if(!water_settings_init(&settings)){free(frame);frame=NULL;return ESP_GSP_FAIL;}
    memset(&weather_view,0,sizeof weather_view);weather_view.weather.location=weather_default_location();
    weather_started=weather_service_init();last_clock_minute=-1;
    memset(&time_policy,0,sizeof time_policy);
    memset(&time_slider,0,sizeof time_slider);last_slider_ms=0;
    gear_open_at=reset_released_at=0;
    pointer_pressed=false;
    reset_transition.active=false;
    reset_animation();
    esp_gsp_err_t rc=esp_gsp_set_pointer_observer(ui,on_pointer,NULL);if(rc!=ESP_GSP_OK)return rc;
    tick(ui,NULL);
    rc=esp_gsp_canvas_set_draw_cb(ui,GSP_HELLO_BIND_WATER_SURFACE,draw,NULL);if(rc!=ESP_GSP_OK)return rc;
#ifdef ESP_PLATFORM
    if(xTaskCreatePinnedToCore(physics_worker,"sph_physics",8192,NULL,3,&worker,1)!=pdPASS)return ESP_GSP_ERR_NO_MEM;
#endif
#ifdef ESP_PLATFORM
    const uint32_t period_ms=33;
#else
    const uint32_t period_ms=22;
#endif
    timer=esp_gsp_timer_create(ui,period_ms,tick,NULL);
    return timer?ESP_GSP_OK:ESP_GSP_ERR_NO_MEM;
}
void water_ui_deinit(esp_gsp_handle_t ui)
{
    if(timer){(void)esp_gsp_timer_delete(ui,timer);timer=NULL;}
    if(weather_started)weather_map_service_close();
    if(weather_started){weather_service_shutdown();weather_started=false;}
#ifdef ESP_PLATFORM
    if(worker){vTaskDelete(worker);worker=NULL;}
#endif
    (void)esp_gsp_set_pointer_observer(ui,NULL,NULL);(void)esp_gsp_canvas_stop(ui,GSP_HELLO_BIND_WATER_SURFACE);
    water_settings_close_font();
    free(frame);
    frame=NULL;
}
