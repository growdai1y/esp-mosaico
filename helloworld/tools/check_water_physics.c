#include "water_physics.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
static WaterPhysics s;
static void validate(void)
{
    assert(s.count==WATER_PARTICLES && isfinite(s.x) && isfinite(s.y));
    for(int i=0;i<s.count;++i){
        const WaterParticle *p=&s.particles[i];
        assert(isfinite(p->x)&&isfinite(p->y)&&isfinite(p->density));
        assert(p->x>=3.99f&&p->x<=476.01f&&p->y>=3.99f&&p->y<=426.01f);
    }
    const float sn=sinf(s.angle),cs=cosf(s.angle);
    const float ex=65*fabsf(cs)+12*fabsf(sn),ey=65*fabsf(sn)+12*fabsf(cs);
    assert(s.x+12*sn-ex>=0.9f&&s.x+12*sn+ex<=479.1f);
    assert(s.y-12*cs-ey>=0.9f&&s.y-12*cs+ey<=430.1f);
}
int main(void)
{
#ifdef _MSC_VER
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
#endif
    water_physics_init(&s);
    clock_t begin=clock();
    for(int i=0;i<180;++i){water_physics_step(&s,1.0f/60,15);validate();}
    const double ms=1000.0*(clock()-begin)/CLOCKS_PER_SEC/180;
    printf("PASS: %d conserved particles, pressure/viscosity/gravity finite, host step %.2fms, state %u bytes\n",s.count,ms,(unsigned)sizeof(s));
    assert(!water_physics_grab(&s,0,0));
    assert(water_physics_grab(&s,s.x,s.y-12));
    water_physics_drag(&s,145,80);
    const float x=s.x,y=s.y,time=s.time;
    for(int i=0;i<30;++i)water_physics_step(&s,1.0f/60,5);
    assert(s.x==x&&s.y==y&&s.time>time);
    water_physics_release(&s);water_physics_step(&s,0.15f,0);
    assert(!s.dragging&&s.y>y&&s.vy>0);validate();
    puts("PASS: drag captures greeting, water keeps flowing, release restores gravity");
    for(int wall=0;wall<4;++wall){
        water_physics_init(&s);s.angle=0;
        if(wall==0){s.x=65;s.vx=-200;}
        if(wall==1){s.x=415;s.vx=200;}
        if(wall==2){s.y=25;s.vy=-200;}
        if(wall==3){s.y=430;s.vy=200;}
        water_physics_step(&s,0.005f,0);assert(s.wall_hits>0);
        if(wall==0)assert(s.vx>0);if(wall==1)assert(s.vx<0);
        if(wall==2)assert(s.vy>0);if(wall==3)assert(s.vy<0);
        validate();
    }
    puts("PASS: glyph and particles stay in the animation area; four walls reflect velocity");
    water_physics_init(&s);
    for(int i=0;i<120;++i){water_physics_step(&s,1.0f/60,200);validate();}
    puts("PASS: high-energy particle simulation remains bounded without a percentage ceiling");
    water_physics_init(&s);
    s.energy=0; /* A calm initial state, not a transition from a running paddle. */
    float draft=0,vertical_speed=0;
    for(int i=0;i<480;++i){
        water_physics_step(&s,1.0f/60,0);
        if(i>=360){draft+=(s.y-water_height(&s,s.x))/120;vertical_speed+=fabsf(s.vy)/120;}
    }
    printf("Calm-water mean draft %.1fpx, mean vertical speed %.1fpx/s\n",draft,vertical_speed);
    fflush(stdout);
    assert(draft>2&&draft<24&&vertical_speed<45);
    puts("PASS: buoyancy finds a partially submerged equilibrium instead of hovering over droplets");
    water_physics_init(&s);
    float span_sum=0,span_peak=0;
    int samples=0;
    for(int frame=0;frame<600;++frame){
        water_physics_step(&s,1.0f/60,5);
        validate();
        if(frame<180)continue;
        float low=1000,high=-1000;
        for(int x=15;x<466;x+=5){const float y=water_height(&s,(float)x);low=fminf(low,y);high=fmaxf(high,y);}
        const float span=high-low;span_sum+=span;span_peak=fmaxf(span_peak,span);++samples;
    }
    printf("Default level 5: mean bulk-wave span %.1fpx, peak %.1fpx\n",span_sum/samples,span_peak);
    assert(span_sum/samples>50); /* Regressions must not restore the weak default swell. */
    water_physics_init(&s);s.energy=0;
    water_physics_attract(&s,240,100);
    for(int i=0;i<240;++i){water_physics_step(&s,1.0f/60,0);validate();}
    float held_y=0,held_distance=0;
    for(int i=0;i<s.count;++i){const WaterParticle *p=&s.particles[i];held_y+=p->y/s.count;held_distance+=hypotf(p->x-240,p->y-100)/s.count;}
    printf("Held water: mean y %.1f, radius %.1f\n",held_y,held_distance);fflush(stdout);
    assert(held_y<150&&held_distance<100);
    water_physics_attract(&s,360,130);
    for(int i=0;i<120;++i){water_physics_step(&s,1.0f/60,5);validate();}
    float moved_x=0;for(int i=0;i<s.count;++i)moved_x+=s.particles[i].x/s.count;
    assert(moved_x>310);
    const float before_vy=s.particles[0].vy;
    water_physics_stop_attract(&s);assert(!s.attracting&&s.particles[0].vy==before_vy);
    for(int i=0;i<90;++i){water_physics_step(&s,1.0f/60,0);validate();}
    float released_y=0;for(int i=0;i<s.count;++i)released_y+=s.particles[i].y/s.count;
    assert(released_y>held_y+100);
    for(int edge=0;edge<4;++edge){
        water_physics_attract(&s,(edge&1)?900:-100,(edge&2)?900:-100);
        for(int i=0;i<45;++i){water_physics_step(&s,1.0f/60,200);validate();}
        water_physics_stop_attract(&s);
    }
    puts("PASS: held water gathers, follows pointer, falls after release, stays bounded at corners");
    return 0;
}
