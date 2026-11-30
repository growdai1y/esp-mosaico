#include "water_ui.h"
#include "water_physics.h"
#define GSP_BUNDLE_ENABLE_RAW_IDS 1
#include "bundle_gsp.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "water_settings.h"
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
static struct {float x,y,density;} view[WATER_PARTICLES];
static WaterSettings settings;
static WaterText messages[WATER_BODIES];
static bool pointer_pressed;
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
        if(!settings.open)water_physics_step(&physics,1.0f/60,(float)settings.wave);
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
static void on_pointer(esp_gsp_handle_t ui,int32_t x,int32_t y,bool pressed,void *ctx)
{
    (void)ui;(void)ctx;lock();
    if(settings.open||(!pointer_pressed&&pressed&&water_settings_gear_hit((int)x,(int)y))){
        if(pressed&&!pointer_pressed&&water_settings_tap(&settings,(int)x,(int)y)){
            physics.damping=settings.viscosity;
            water_physics_set_particle_count(&physics,settings.particles);
            for(int i=0;i<WATER_BODIES;++i){
                water_text_rasterize(settings.messages[i],&messages[i]);
                water_physics_set_text_width(&physics,i,messages[i].width+6);
            }
        }
        pointer_pressed=pressed;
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
static uint16_t rgb(unsigned r,unsigned g,unsigned b){return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));}
static void pixel(int x,int y,uint16_t color){if((unsigned)x<WIDTH&&(unsigned)y<HEIGHT)frame[y*WIDTH+x]=color;}
static void draw_text(int index,const WaterBody *body)
{
    const float cs=cosf(body->angle),sn=sinf(body->angle);
    const float cx=body->x+body->half_height*sn,cy=body->y-body->half_height*cs;
    const int width=messages[index].width,height=WATER_TEXT_HEIGHT;
    const uint16_t color=0xffff;
    const float hw=width*0.5f,hh=height*0.5f;
    const float ex=hw*fabsf(cs)+hh*fabsf(sn),ey=hw*fabsf(sn)+hh*fabsf(cs);
    const int x0=(int)fmaxf(0,floorf(cx-ex)),x1=(int)fminf(WIDTH,ceilf(cx+ex));
    const int y0=(int)fmaxf(0,floorf(cy-ey)),y1=(int)fminf(HEIGHT,ceilf(cy+ey));
    for(int y=y0;y<y1;++y){
        const float dx=x0+0.5f-cx,dy=y+0.5f-cy;
        float u=dx*cs+dy*sn+hw,v=-dx*sn+dy*cs+hh;
        for(int x=x0;x<x1;++x,u+=cs,v-=sn){
            if(u<0||u>=width||v<0||v>=height)continue;
            const unsigned alpha=messages[index].alpha[(int)v*width+(int)u];
            if(alpha==0)continue;
            uint16_t *dst=frame+y*WIDTH+x;
            if(alpha==255){*dst=color;continue;}
            const unsigned inv=255-alpha;
            const unsigned r=((color>>11)*alpha+(*dst>>11)*inv+127)/255;
            const unsigned g=(((color>>5)&63)*alpha+((*dst>>5)&63)*inv+127)/255;
            const unsigned b=((color&31)*alpha+(*dst&31)*inv+127)/255;
            *dst=(uint16_t)((r<<11)|(g<<5)|b);
        }
    }
}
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
        const int cx=(int)(view[i].x+0.5f),cy=(int)(view[i].y+0.5f);
        const unsigned green=view[i].density<1.0f?205:125;
        const uint16_t core=rgb(30,green,255),edge=rgb(12,70,160);
        /* Particle centers stay at least 3 pixels inside the canvas. */
        static const int span[]={0,2,2,3,2,2,0};
        static const int inner[]={-1,0,1,2,1,0,-1};
        for(int row=0;row<7;++row){
            uint16_t *dst=frame+(cy+row-3)*WIDTH+cx;
            for(int x=-span[row];x<=span[row];++x)dst[x]=abs(x)<=inner[row]?core:edge;
        }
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
    const uint64_t now=gsp_sim_bridge_time_ms();
    const float elapsed=last_tick_ms?fminf(0.05f,(now-last_tick_ms)/1000.0f):0;
    last_tick_ms=now;
#endif
    if(settings.open){
        if(settings.dirty){
            water_settings_render(&settings,frame);
            settings.dirty=false;
            unlock();
            (void)esp_gsp_canvas_invalidate(ui,GSP_HELLO_BIND_WATER_SURFACE);
            return;
        }
        unlock();
        return;
    }
#ifndef ESP_PLATFORM
    water_physics_step(&physics,elapsed,(float)settings.wave);
#endif
    WaterBody bodies[WATER_BODIES];
    memcpy(bodies,physics.bodies,sizeof(bodies));
    const int count=physics.count;
    const float time=physics.time;
    for(int i=0;i<count;++i){view[i].x=physics.particles[i].x;view[i].y=physics.particles[i].y;view[i].density=physics.particles[i].density;}
    unlock();render(time,count);
    for(int i=0;i<WATER_BODIES;++i)draw_text(i,&bodies[i]);
    water_settings_gear(frame);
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
    water_physics_init(&physics);
    physics.damping=settings.viscosity;
    pointer_pressed=false;
    for(int i=0;i<WATER_BODIES;++i){
        water_text_rasterize(settings.messages[i],&messages[i]);
        water_physics_set_text_width(&physics,i,messages[i].width+6);
    }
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
#ifdef ESP_PLATFORM
    if(worker){vTaskDelete(worker);worker=NULL;}
#endif
    (void)esp_gsp_set_pointer_observer(ui,NULL,NULL);(void)esp_gsp_canvas_stop(ui,GSP_HELLO_BIND_WATER_SURFACE);
    water_settings_close_font();
    free(frame);
    frame=NULL;
}
