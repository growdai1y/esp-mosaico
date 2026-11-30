#include "water_ui.h"
#include "water_physics.h"
#define GSP_BUNDLE_ENABLE_RAW_IDS 1
#include "bundle_gsp.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#endif
#define WIDTH 480
#define HEIGHT 432
static void *timer;
static WaterPhysics physics;
static uint16_t *frame;
static struct {float x,y,density;} view[WATER_PARTICLES];
static int32_t strength_level=5,last_strength=-1;
static int viscosity_index,last_viscosity=-1;
static const float viscosity[]={0.3f,2,7};
static bool pointer_pressed;
static bool editing_strength,replace_digits;
static char strength_digits[16];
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
        water_physics_step(&physics,1.0f/60,(float)strength_level);unlock();
        const int64_t cost=esp_timer_get_time()-begin;total+=cost;if(cost>peak)peak=cost;
        if(++frames==300){
            ESP_LOGI("particle_fluid","%d particles, physics avg %.2fms peak %.2fms, PSRAM free %u",physics.count,total/300000.0,peak/1000.0,(unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
            frames=0;total=peak=0;
        }
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(16));
        /* Avoid catch-up busy loops if the actual board misses its budget. */
        if(xTaskGetTickCount()-wake>pdMS_TO_TICKS(16))wake=xTaskGetTickCount();
    }
}
#else
static void lock(void){}
static void unlock(void){}
#endif
static void on_pointer(esp_gsp_handle_t ui,int32_t x,int32_t y,bool pressed,void *ctx)
{
    (void)ui;(void)ctx;lock();
    if(!editing_strength&&pressed&&!pointer_pressed&&x>=0&&x<WIDTH&&y>=0&&y<HEIGHT){
        if(!water_physics_grab(&physics,(float)x,(float)y))
            water_physics_attract(&physics,(float)x,(float)y);
    }
    if(pressed&&physics.dragging)water_physics_drag(&physics,(float)x,(float)y);
    if(pressed&&physics.attracting)water_physics_attract(&physics,(float)x,(float)y);
    if(!pressed&&pointer_pressed&&physics.dragging){water_physics_drag(&physics,(float)x,(float)y);water_physics_release(&physics);}
    if(!pressed)water_physics_stop_attract(&physics);
    pointer_pressed=pressed;unlock();
}
static void on_event(esp_gsp_handle_t ui,const esp_gsp_event_t *event,void *ctx)
{
    (void)ctx;lock();
    if(!physics.dragging){
        if(gsp_hello_event_is_edit_strength(event)&&!editing_strength){
            editing_strength=true;replace_digits=true;
            snprintf(strength_digits,sizeof(strength_digits),"%ld",(long)strength_level);
            (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_STRENGTH_EDIT_TEXT,strength_digits);
            (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_EDIT_STATUS,"숫자입력후적용");
            (void)esp_gsp_set_visible(ui,GSP_HELLO_BIND_STRENGTH_EDITOR,true);
        }else if(editing_strength&&gsp_hello_event_is_enter_digit(event)){
            const unsigned digit=event->arg;
            const unsigned long current=replace_digits||!strength_digits[0]?0:strtoul(strength_digits,NULL,10);
            if(digit<=9&&current<=((unsigned long)INT32_MAX-digit)/10){
                snprintf(strength_digits,sizeof(strength_digits),"%lu",current*10+digit);
                replace_digits=false;
                (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_STRENGTH_EDIT_TEXT,strength_digits);
                (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_EDIT_STATUS,"숫자입력후적용");
            }else (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_EDIT_STATUS,"값이너무큽니다");
        }else if(editing_strength&&gsp_hello_event_is_delete_digit(event)){
            const size_t length=strlen(strength_digits);
            if(replace_digits)strength_digits[0]=0;
            else if(length)strength_digits[length-1]=0;
            replace_digits=false;
            (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_STRENGTH_EDIT_TEXT,strength_digits[0]?strength_digits:"_");
        }else if(editing_strength&&gsp_hello_event_is_apply_strength(event)){
            if(strength_digits[0]){
                strength_level=(int32_t)strtoul(strength_digits,NULL,10);
                editing_strength=false;
                (void)esp_gsp_set_visible(ui,GSP_HELLO_BIND_STRENGTH_EDITOR,false);
            }else (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_EDIT_STATUS,"숫자를입력하세요");
        }else if(editing_strength&&gsp_hello_event_is_cancel_strength(event)){
            editing_strength=false;
            (void)esp_gsp_set_visible(ui,GSP_HELLO_BIND_STRENGTH_EDITOR,false);
        }else if(!editing_strength&&gsp_hello_event_is_cycle_viscosity(event)){
            viscosity_index=(viscosity_index+1)%3;physics.damping=viscosity[viscosity_index];
        }
    }
    unlock();
}
static uint16_t rgb(unsigned r,unsigned g,unsigned b){return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));}
static void pixel(int x,int y,uint16_t color){if((unsigned)x<WIDTH&&(unsigned)y<HEIGHT)frame[y*WIDTH+x]=color;}
static void render(float time,int count)
{
    memset(frame,0,WIDTH*HEIGHT*2);
    const float angle=time*0.34f;
    float ray_cos[8],ray_sin[8];
    for(int i=0;i<8;++i){const float a=angle+i*0.78539816f;ray_cos[i]=cosf(a);ray_sin[i]=sinf(a);}
    for(int y=45;y<=115;++y)for(int x=357;x<=427;++x){
        const float dx=x-392.0f,dy=y-80.0f,r2=dx*dx+dy*dy;
        if(r2<400)pixel(x,y,rgb(255,204,70));
        else if(r2>26*26&&r2<35*35){
            for(int ray=0;ray<8;++ray){
                const float cs=ray_cos[ray],sn=ray_sin[ray];
                if(dx*cs+dy*sn>0&&fabsf(dx*sn-dy*cs)<1.3f){pixel(x,y,rgb(255,185,65));break;}
            }
        }
    }
    for(int i=0;i<count;++i){
        const int cx=(int)lroundf(view[i].x),cy=(int)lroundf(view[i].y);
        const unsigned green=view[i].density<1.0f?205:125;
        const uint16_t core=rgb(30,green,255),edge=rgb(12,70,160);
        for(int dy=-3;dy<=3;++dy)for(int dx=-3;dx<=3;++dx){const int d=dx*dx+dy*dy;if(d<=9)pixel(cx+dx,cy+dy,d<5?core:edge);}
    }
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
    (void)ctx;lock();
#ifndef ESP_PLATFORM
    water_physics_step(&physics,1.0f/30,(float)strength_level);
#endif
    const int x=(int)lroundf(physics.x-90+14*sinf(physics.angle));
    const int y=(int)lroundf(physics.y-60-14*cosf(physics.angle));
    const int angle=(int)lroundf(physics.angle*57.29578f),count=physics.count;
    const float time=physics.time;
    const int32_t strength=strength_level;const int visc=viscosity_index;
    for(int i=0;i<count;++i){view[i].x=physics.particles[i].x;view[i].y=physics.particles[i].y;view[i].density=physics.particles[i].density;}
    unlock();render(time,count);
    (void)esp_gsp_component_set_position(ui,GSP_HELLO_OBJ_KEY_FLOATING_MESSAGE,x,y);
    (void)gsp_hello_floating_message_set_rotation(ui,angle);
    if(strength!=last_strength){char value[16];snprintf(value,sizeof(value),"%ld",(long)strength);(void)esp_gsp_set_text(ui,GSP_HELLO_BIND_STRENGTH_READOUT,value);last_strength=strength;}
    if(visc!=last_viscosity){
        const char *labels[]={"점성:낮음","점성:보통","점성:높음"};
        (void)esp_gsp_set_text(ui,GSP_HELLO_BIND_VISCOSITY_READOUT,labels[visc]);last_viscosity=visc;
    }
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
    water_physics_init(&physics);physics.damping=viscosity[0];
    last_strength=last_viscosity=-1;strength_level=5;viscosity_index=0;pointer_pressed=false;
    editing_strength=false;replace_digits=false;strength_digits[0]=0;
    esp_gsp_err_t rc=esp_gsp_on_event(ui,on_event,NULL);if(rc!=ESP_GSP_OK)return rc;
    rc=esp_gsp_set_pointer_observer(ui,on_pointer,NULL);if(rc!=ESP_GSP_OK)return rc;
    tick(ui,NULL);
    rc=esp_gsp_canvas_set_draw_cb(ui,GSP_HELLO_BIND_WATER_SURFACE,draw,NULL);if(rc!=ESP_GSP_OK)return rc;
#ifdef ESP_PLATFORM
    if(xTaskCreatePinnedToCore(physics_worker,"sph_physics",8192,NULL,3,&worker,1)!=pdPASS)return ESP_GSP_ERR_NO_MEM;
#endif
    timer=esp_gsp_timer_create(ui,33,tick,NULL);return timer?ESP_GSP_OK:ESP_GSP_ERR_NO_MEM;
}
void water_ui_deinit(esp_gsp_handle_t ui)
{
    if(timer){(void)esp_gsp_timer_delete(ui,timer);timer=NULL;}
#ifdef ESP_PLATFORM
    if(worker){vTaskDelete(worker);worker=NULL;}
#endif
    (void)esp_gsp_set_pointer_observer(ui,NULL,NULL);(void)esp_gsp_canvas_stop(ui,GSP_HELLO_BIND_WATER_SURFACE);
    /* Static application lifetime on-device; bridge exits immediately after cleanup. */
}
