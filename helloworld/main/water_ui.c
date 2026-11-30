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
enum { RESET_TEXT_MS=650, RESET_RELEASE_MS=420 };
static struct {
    bool active,releasing;
    uint64_t start_ms,last_ms,release_ms;
    float time;
    struct {float x,y,vx,vy,corner_x,corner_y;} particles[WATER_PARTICLES];
    WaterBody bodies[WATER_BODIES];
} reset_transition;

static uint64_t animation_clock_ms(void)
{
#ifdef ESP_PLATFORM
    return (uint64_t)esp_timer_get_time()/1000;
#else
    return gsp_sim_bridge_time_ms();
#endif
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
        if(!settings.open&&!reset_transition.active)water_physics_step(&physics,1.0f/60,(float)settings.wave);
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
    for(int i=0;i<WATER_BODIES;++i)
        water_physics_set_text_width(&physics,i,messages[i].width+6);
#ifndef ESP_PLATFORM
    last_tick_ms=0;
#endif
}
static void begin_reset_transition(void)
{
    reset_transition.start_ms=reset_transition.last_ms=animation_clock_ms();
    reset_transition.releasing=false;
    reset_transition.time=physics.time;
    memcpy(reset_transition.bodies,physics.bodies,sizeof reset_transition.bodies);
    for(int i=0;i<physics.count;++i){
        reset_transition.particles[i].x=physics.particles[i].x;
        reset_transition.particles[i].y=physics.particles[i].y;
        reset_transition.particles[i].vx=physics.particles[i].vx;
        reset_transition.particles[i].vy=physics.particles[i].vy;
    }
    reset_animation();
    for(int i=0;i<physics.count;++i){
        /* Each particle is drawn to its nearest lower corner. */
        const bool left=reset_transition.particles[i].x<WIDTH/2;
        const float center_x=left?WATER_RESET_X+16:WATER_GEAR_X-16;
        const uint32_t pattern=2654435761u*(uint32_t)(i+1);
        const float angle=(pattern>>16)*(6.2831853f/65536);
        const float radius=sqrtf((pattern&65535)/65535.0f);
        const float dx=cosf(angle)*radius,dy=sinf(angle)*radius;
        reset_transition.particles[i].corner_x=center_x+dx*24;
        reset_transition.particles[i].corner_y=WATER_ACTION_Y-11+dy*25;
    }
    reset_transition.active=true;
}

static float interpolate(float from,float to,float t){return from+(to-from)*t;}
static float ease_reset(float t)
{
    t=fmaxf(0,fminf(1,t));
    return t*t*(3-2*t);
}

static void move_reset_particles(uint64_t now)
{
    float remaining=fminf(0.05f,(now-reset_transition.last_ms)/1000.0f);
    reset_transition.last_ms=now;
    while(remaining>0.00001f){
        const float dt=fminf(remaining,1.0f/120);
        remaining-=dt;
        for(int i=0;i<physics.count;++i){
            float vx=reset_transition.particles[i].vx;
            float vy=reset_transition.particles[i].vy;
            if(reset_transition.releasing){
                vy+=710*dt;
            }else{
                const float dx=reset_transition.particles[i].corner_x-reset_transition.particles[i].x;
                const float dy=reset_transition.particles[i].corner_y-reset_transition.particles[i].y;
                const float d2=dx*dx+dy*dy;
                /* Near particles respond first. Distant ones pick up speed as they approach. */
                const float falloff=0.40f+0.60f*10000/(d2+10000);
                const float force=3800*falloff/sqrtf(d2+34*34);
                const float drag=1/(1+dt*(d2<70*70?11:2));
                vx=(vx+dx*force*dt)*drag;
                vy=(vy+dy*force*dt)*drag;
            }
            const float speed2=vx*vx+vy*vy;
            if(speed2>1050*1050){
                const float scale=1050/sqrtf(speed2);
                vx*=scale;vy*=scale;
            }
            const float x=reset_transition.particles[i].x+vx*dt;
            const float y=reset_transition.particles[i].y+vy*dt;
            reset_transition.particles[i].x=fmaxf(4,fminf(476,x));
            reset_transition.particles[i].y=fmaxf(4,fminf(474,y));
            const float bounce=reset_transition.releasing?-0.35f:0;
            reset_transition.particles[i].vx=x==reset_transition.particles[i].x?vx:bounce*vx;
            reset_transition.particles[i].vy=y==reset_transition.particles[i].y?vy:bounce*vy;
        }
    }
    for(int i=0;i<physics.count;++i){
        physics.particles[i].x=reset_transition.particles[i].x;
        physics.particles[i].y=reset_transition.particles[i].y;
    }
    water_physics_separate_particles(&physics);
    for(int i=0;i<physics.count;++i){
        reset_transition.particles[i].x=physics.particles[i].x;
        reset_transition.particles[i].y=physics.particles[i].y;
    }
}

static void release_reset_particles(uint64_t now)
{
    move_reset_particles(now);
    reset_transition.releasing=true;
    reset_transition.release_ms=now;
    for(int i=0;i<physics.count;++i){
        const float dx=reset_transition.particles[i].corner_x-reset_transition.particles[i].x;
        const float dy=reset_transition.particles[i].corner_y-reset_transition.particles[i].y;
        const float near=1/(1+(dx*dx+dy*dy)/11000);
        const float side=reset_transition.particles[i].corner_x<WIDTH/2?1:-1;
        const uint32_t pattern=2246822519u*(uint32_t)(i+1);
        const float spread_x=(pattern>>24)/255.0f,spread_y=((pattern>>8)&255)/255.0f;
        /* Reverse the pull. Scatter in a fan rather than aiming at another point. */
        reset_transition.particles[i].vx=side*(55+near*(90+255*spread_x));
        reset_transition.particles[i].vy=-55-near*(105+260*spread_y);
    }
}

static void on_pointer(esp_gsp_handle_t ui,int32_t x,int32_t y,bool pressed,void *ctx)
{
    (void)ui;(void)ctx;lock();
    if(reset_transition.active){
        if(!pressed&&!reset_transition.releasing)release_reset_particles(animation_clock_ms());
        pointer_pressed=pressed;
        unlock();
        return;
    }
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
    if(pressed&&!pointer_pressed&&water_reset_hit((int)x,(int)y)){
        begin_reset_transition();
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
static uint16_t rgb(unsigned r,unsigned g,unsigned b){return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));}
static void pixel(int x,int y,uint16_t color){if((unsigned)x<WIDTH&&(unsigned)y<HEIGHT)frame[y*WIDTH+x]=color;}
static void draw_text(int index,const WaterBody *body)
{
    const float cs=cosf(body->angle),sn=sinf(body->angle);
    const float cx=body->x+body->half_height*sn,cy=body->y-body->half_height*cs;
    const int width=messages[index].width,height=WATER_TEXT_HEIGHT;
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
            const uint16_t color=0xffff;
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
        const int x=(int)(view[i].x+0.5f),cy=(int)(view[i].y+0.5f);
        const int cx=x>WIDTH-5?WIDTH-5:x;
        const unsigned green=view[i].density<1.0f?205:125;
        const uint16_t core=rgb(30,green,255),edge=rgb(12,70,160);
        static const int span[]={0,2,3,3,4,3,3,2,0};
        static const int inner[]={-1,-1,1,2,2,2,1,-1,-1};
        for(int row=0;row<9;++row){
            uint16_t *dst=frame+(cy+row-4)*WIDTH+cx;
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
    const uint64_t now=animation_clock_ms();
#ifndef ESP_PLATFORM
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
    const bool returning=reset_transition.active;
    const float t=returning?ease_reset((now-reset_transition.start_ms)/(float)RESET_TEXT_MS):1;
    if(returning)move_reset_particles(now);
#ifndef ESP_PLATFORM
    if(!returning)water_physics_step(&physics,elapsed,(float)settings.wave);
#endif
    WaterBody bodies[WATER_BODIES];
    memcpy(bodies,physics.bodies,sizeof(bodies));
    const int count=physics.count;
    const float time=returning?interpolate(reset_transition.time,physics.time,t):physics.time;
    for(int i=0;i<count;++i){
        view[i].x=physics.particles[i].x;
        view[i].y=physics.particles[i].y;
        view[i].density=physics.particles[i].density;
        if(returning){
            view[i].x=reset_transition.particles[i].x;
            view[i].y=reset_transition.particles[i].y;
        }
    }
    if(returning){
        /* These are render poses. No body or particle collisions run during the return. */
        for(int i=0;i<WATER_BODIES;++i){
            bodies[i].x=interpolate(reset_transition.bodies[i].x,bodies[i].x,t);
            bodies[i].y=interpolate(reset_transition.bodies[i].y,bodies[i].y,t);
            bodies[i].angle=interpolate(reset_transition.bodies[i].angle,bodies[i].angle,t);
        }
        if(t>=1&&reset_transition.releasing&&now-reset_transition.release_ms>=RESET_RELEASE_MS){
            for(int i=0;i<count;++i){
                WaterParticle *p=&physics.particles[i];
                p->x=view[i].x;
                p->y=view[i].y;
                p->vx=fmaxf(-180,fminf(180,reset_transition.particles[i].vx));
                p->vy=fmaxf(-180,fminf(180,reset_transition.particles[i].vy));
            }
            /* Restore pressure gradually as the burst disperses. */
            physics.pressure_scale=0.03f;
            reset_transition.active=false;
        }
    }
    unlock();render(time,count);
    for(int i=0;i<WATER_BODIES;++i)draw_text(i,&bodies[i]);
    water_reset_icon(frame);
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
    pointer_pressed=false;
    reset_transition.active=false;
    for(int i=0;i<WATER_BODIES;++i)
        water_text_rasterize(settings.messages[i],&messages[i]);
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
#ifdef ESP_PLATFORM
    if(worker){vTaskDelete(worker);worker=NULL;}
#endif
    (void)esp_gsp_set_pointer_observer(ui,NULL,NULL);(void)esp_gsp_canvas_stop(ui,GSP_HELLO_BIND_WATER_SURFACE);
    water_settings_close_font();
    free(frame);
    frame=NULL;
}
