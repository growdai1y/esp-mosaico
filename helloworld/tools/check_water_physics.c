#include "water_physics.h"
#include "water_settings.h"
#include "water_reset.h"
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
static WaterPhysics s;
static WaterText captions[WATER_BODIES];
static WaterText impact_caption;

static void init_scene(void)
{
    water_physics_init(&s);
    for(int i=0;i<WATER_BODIES;++i){
        const WaterText *caption=&captions[i];
        water_physics_set_text_width(&s,i,caption->width+6);
        water_physics_set_text_contact(&s,i,caption->contact,caption->width,WATER_TEXT_HEIGHT);
    }
}

static void check_text_contact(void)
{
    enum { W=16,H=12 };
    uint8_t alpha[W*H]={0},contact[W*H];
    for(int y=2;y<10;++y)for(int x=3;x<13;++x){
        if(x<5||x>=11||y==2||y==9)alpha[y*W+x]=255;
    }
    water_physics_build_text_contact(alpha,W,H,contact);
    assert(contact[5*W+4]!=0&&contact[5*W+8]==0);
    for(int in_gap=0;in_gap<=1;++in_gap){
        water_physics_init(&s);
        s.count=1;s.energy=0;
        WaterBody *body=&s.bodies[1];
        body->x=240;body->y=216;body->angle=0.12f;
        water_physics_set_text_contact(&s,1,contact,W,H);
        const float u=(in_gap?8.5f:4.5f)-W*0.5f;
        const float v=5.5f-H*0.5f-body->half_height;
        WaterParticle *p=&s.particles[0];
        const float cs=cosf(body->angle),sn=sinf(body->angle);
        p->x=body->x+u*cs-v*sn;
        p->y=body->y+u*sn+v*cs;
        p->vx=60;p->vy=0;
        const float x=p->x;
        water_physics_step(&s,1.0f/120,0);
        if(in_gap){
            assert(p->wake==0&&fabsf(p->x-x-0.5f)<0.02f);
        }else{
            assert(p->wake>0&&fabsf(p->x-x-0.5f)>0.5f);
            water_physics_set_text_contact(&s,1,NULL,0,0);
            water_physics_step(&s,0.45f,0);
            assert(p->wake==0);
        }
    }
    puts("PASS: water crosses a rotated glyph's gap, hits ink, and leaves a fading wake");
}

static void check_settings_punctuation(void)
{
    for(int message=0;message<WATER_BODIES;++message){
        WaterSettings edit={.open=true,.field=3+message,.initial=-1,.vowel=-1};
        /* Existing English ! and ? keys must append and save literally. */
        water_settings_tap(&edit,16+6*45+20,201+2*52+20);
        water_settings_tap(&edit,16+7*45+20,201+2*52+20);
        assert(strcmp(edit.input,"!?")==0);
        assert(water_settings_tap(&edit,400,440));
        assert(strcmp(edit.messages[message],"!?")==0);
    }
    puts("PASS: English punctuation keys append and save in all three messages");
    for(int mode=0;mode<3;++mode){
        WaterSettings edit={.open=true,.field=3,.keyboard=mode,.initial=-1,.vowel=-1};
        if(mode==2){
            /* Compose a pending Korean syllable: h + a + n. */
            water_settings_tap(&edit,216,273);
            water_settings_tap(&edit,351,273);
            water_settings_tap(&edit,81,273);
        }
        water_settings_tap(&edit,145,440); /* Dedicated symbols button. */
        water_settings_tap(&edit,36,221);  /* ! */
        water_settings_tap(&edit,81,221);  /* ? */
        assert(strcmp(edit.input,mode==2?"한!?":"!?")==0);
        water_settings_tap(&edit,145,440);
        assert(edit.keyboard==mode);
        water_settings_tap(&edit,215,440); /* Space still has its own button. */
        assert(strcmp(edit.input,mode==2?"한!? ":"!? ")==0);
        water_settings_tap(&edit,300,440);
        assert(water_settings_tap(&edit,400,440));
        assert(strcmp(edit.messages[0],mode==2?"한!?":"!?")==0);
    }
    puts("PASS: symbols work from every language, commit Korean, and return to the previous keyboard");
}

static void check_touch_distance(void)
{
    /* Isolate particles from fluid pressure and text: a distant particle must
       receive less initial acceleration and travel less in the same time. */
    const float positions[]={300,360,4}; /* 60, 120, 236px from touch. */
    float speed[3],travel[3];
    for(int i=0;i<3;++i){
        water_physics_init(&s);s.count=1;s.energy=0;
        s.particles[0]=(WaterParticle){.x=positions[i],.y=100};
        const float initial=s.particles[0].x;
        water_physics_attract(&s,240,100);
        water_physics_step(&s,1.0f/120,0);
        speed[i]=fabsf(s.particles[0].vx);
        for(int frame=1;frame<12;++frame)water_physics_step(&s,1.0f/120,0);
        travel[i]=fabsf(s.particles[0].x-initial);
    }
    printf("Touch response: speed %.2f/%.2f/%.2f, travel %.2f/%.2f/%.2f\n",
           speed[0],speed[1],speed[2],travel[0],travel[1],travel[2]);fflush(stdout);
    assert(speed[0]>speed[1]*1.5f&&speed[1]>speed[2]*1.5f);
    assert(travel[0]>travel[1]&&travel[1]>travel[2]&&travel[2]>0);
    /* The softened centre must stay finite, including an exact hit. */
    water_physics_init(&s);s.count=1;
    s.particles[0]=(WaterParticle){.x=240,.y=100};
    water_physics_attract(&s,240,100);
    for(int i=0;i<120;++i)water_physics_step(&s,1.0f/120,0);
    assert(isfinite(s.particles[0].vx)&&isfinite(s.particles[0].vy));
    assert(hypotf(s.particles[0].x-240,s.particles[0].y-100)<0.01f);
    puts("PASS: nearby water accelerates and arrives faster; touch centre stays finite");
}

static float circular_current(int direction)
{
    const float cx=240,cy=220,radius=58;
    const float dt=1.0f/60;
    init_scene();
    water_physics_attract(&s,cx,cy);
    for(int i=0;i<110;++i)water_physics_step(&s,dt,0);
    float angular_momentum=0;
    for(int i=0;i<180;++i){
        const float angle=direction*i*0.059f;
        water_physics_attract(&s,cx+radius*cosf(angle),cy+radius*sinf(angle));
        water_physics_step(&s,dt,0);
        if(i<60)continue;
        for(int j=0;j<s.count;++j){
            const WaterParticle *p=&s.particles[j];
            angular_momentum+=(p->x-cx)*p->vy-(p->y-cy)*p->vx;
        }
    }
    return angular_momentum/(120*s.count);
}
static void validate(void)
{
    assert(s.count>=WATER_PARTICLES_MIN && s.count<=WATER_PARTICLES && isfinite(s.bodies[0].x) && isfinite(s.bodies[0].y));
    for(int i=0;i<s.count;++i){
        const WaterParticle *p=&s.particles[i];
        assert(isfinite(p->x)&&isfinite(p->y)&&isfinite(p->density));
        assert(p->x>=3.99f&&p->x<=476.01f&&p->y>=3.99f&&p->y<=474.01f);
    }
    for(int i=0;i<WATER_BODIES;++i){
        const WaterBody *b=&s.bodies[i];const float sn=sinf(b->angle),cs=cosf(b->angle);
        const float ex=b->half_width*fabsf(cs)+b->half_height*fabsf(sn),ey=b->half_width*fabsf(sn)+b->half_height*fabsf(cs);
        assert(isfinite(b->x)&&isfinite(b->y)&&isfinite(b->vx)&&isfinite(b->vy)&&isfinite(b->angle));
        assert(fabsf(b->angle)<=1.051f&&isfinite(b->angular_velocity));
        assert(b->x+b->half_height*sn-ex>=0.9f&&b->x+b->half_height*sn+ex<=479.1f);
        assert(b->y-b->half_height*cs-ey>=0.9f&&b->y-b->half_height*cs+ey<=478.1f);
        for(int j=i+1;j<WATER_BODIES;++j)assert(water_body_overlap(b,&s.bodies[j])<0.1f);
    }

}

static void check_tank_flip(void)
{
    enum { PARTICLES=640 };
    init_scene();
    water_physics_set_particle_count(&s,PARTICLES);
    WaterReset reset={0};
    water_reset_begin(&reset,&s);
    const int frames[]={58,110,165,307};
    float positions[4][2]={0};
    for(int frame=1,sample=0;frame<=frames[3];++frame){
        water_reset_step(&reset,&s,1.0f/60);
        assert(reset.active&&s.count==PARTICLES);
        validate();
        if(frame!=frames[sample])continue;
        for(int i=0;i<s.count;++i){
            positions[sample][0]+=s.particles[i].x/s.count;
            positions[sample][1]+=s.particles[i].y/s.count;
        }
        ++sample;
    }
    printf("Held tank flip: right %.0f, ceiling %.0f, left %.0f, second ceiling %.0f\n",
           positions[0][0],positions[1][1],positions[2][0],positions[3][1]);
    assert(positions[0][0]>290&&positions[1][1]<155&&positions[2][0]<195&&positions[3][1]<155);
    WaterBody released[WATER_BODIES];
    for(int i=0;i<WATER_BODIES;++i)released[i]=s.bodies[i];
    const WaterParticle particle=s.particles[0];
    water_reset_end(&reset,&s);
    assert(!reset.active);
    for(int i=0;i<WATER_BODIES;++i){
        const WaterBody *b=&s.bodies[i],*before=&released[i];
        assert(b->x==before->x&&b->y==before->y&&b->angle==before->angle);
        assert(b->vx==before->vx&&b->vy==before->vy&&b->angular_velocity==before->angular_velocity);
    }
    assert(s.particles[0].x==particle.x&&s.particles[0].y==particle.y);
    assert(s.particles[0].vx==particle.vx&&s.particles[0].vy==particle.vy);
    for(int i=0;i<145;++i){water_physics_step(&s,1.0f/60,WATER_WAVE_DEFAULT);validate();}
    float y=0;
    for(int i=0;i<s.count;++i)y+=s.particles[i].y/s.count;
    assert(y>285&&s.bodies[2].y>released[2].y+15);
    puts("PASS: holding repeats the flip and release preserves motion under downward gravity");
}
int main(void)
{
#ifdef _MSC_VER
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
#endif
    WaterSettings settings;
    assert(water_settings_init(&settings));
    for(int i=0;i<WATER_BODIES;++i)water_text_rasterize(settings.messages[i],&captions[i]);
    water_text_rasterize("Hello Leo!!",&impact_caption);
    water_settings_close_font();
    check_settings_punctuation();
    check_touch_distance();
    check_text_contact();
    check_tank_flip();
    /* Coincident particles can arise when a wave hits a boundary. */
    const float contacts[3][2]={{240,474},{4,240},{476,240}};
    for(int wall=0;wall<3;++wall){
        water_physics_init(&s);
        s.count=2;
        for(int i=0;i<2;++i){
            s.particles[i].x=contacts[wall][0];
            s.particles[i].y=contacts[wall][1];
        }
        water_physics_separate_particles(&s);
        assert(hypotf(s.particles[0].x-s.particles[1].x,
                     s.particles[0].y-s.particles[1].y)>8.4f);
        for(int i=0;i<2;++i){
            assert(s.particles[i].x>=4&&s.particles[i].x<=476);
            assert(s.particles[i].y>=4&&s.particles[i].y<=474);
        }
    }
    puts("PASS: coincident particles separate along the floor and side walls");
    init_scene();
    assert(s.energy==WATER_WAVE_DEFAULT&&s.damping==WATER_VISCOSITY_DEFAULT);
    clock_t begin=clock();
    for(int i=0;i<180;++i){water_physics_step(&s,1.0f/60,15);validate();}
    const double ms=1000.0*(clock()-begin)/CLOCKS_PER_SEC/180;
    printf("PASS: %d conserved particles, pressure/viscosity/gravity finite, host step %.2fms, state %u bytes\n",s.count,ms,(unsigned)sizeof(s));
    assert(!water_physics_grab(&s,0,0));
    assert(water_physics_grab(&s,s.bodies[0].x,s.bodies[0].y-12));
    water_physics_drag(&s,145,80);
    const float time=s.time;
    for(int i=0;i<30;++i)water_physics_step(&s,1.0f/60,5);
    const WaterBody *held=&s.bodies[0];
    const float y=held->y;
    const float cs=cosf(held->angle),sn=sinf(held->angle);
    const float offset=s.grab_local_y-held->half_height;
    assert(fabsf(held->x+s.grab_local_x*cs-offset*sn-145)<0.02f);
    assert(fabsf(held->y+s.grab_local_x*sn+offset*cs-80)<0.02f&&s.time>time);
    water_physics_release(&s);water_physics_step(&s,0.15f,0);
    assert(!s.dragging&&s.bodies[0].y>y&&s.bodies[0].vy>0);validate();
    puts("PASS: drag captures greeting, water keeps flowing, release restores gravity");
    for(int wall=0;wall<4;++wall){
        water_physics_init(&s);
        WaterBody *body=&s.bodies[wall==3?2:0];
        body->angle=0;
        if(wall==0){body->x=body->half_width;body->vx=-200;}
        if(wall==1){body->x=480-body->half_width;body->vx=200;}
        if(wall==2){body->y=2*body->half_height;body->vy=-200;}
        if(wall==3){body->y=478;body->vy=200;}
        water_physics_step(&s,0.005f,0);assert(body->wall_hits>0);
        if(wall==0)assert(body->vx>0);if(wall==1)assert(body->vx<0);
        if(wall==2)assert(body->vy>0);if(wall==3)assert(body->vy<0);
        validate();
    }
    puts("PASS: glyph and particles stay in the animation area; four walls reflect velocity");
    water_physics_init(&s);
    for(int i=0;i<120;++i){water_physics_step(&s,1.0f/60,200);assert(s.energy<=WATER_WAVE_MAX);validate();}
    puts("PASS: excessive wave input is capped and particles remain bounded");
    water_physics_init(&s);
    for(int j=0;j<WATER_BODIES;++j)s.bodies[j].angle=0.12f;
    for(int i=0;i<22;++i)water_physics_step(&s,1.0f/60,0);
    for(int j=0;j<WATER_BODIES;++j)assert(fabsf(s.bodies[j].angle)<0.06f);
    puts("PASS: tilted captions level themselves");
    water_physics_init(&s);
    /* A sloped water profile should turn only the surface caption toward it. */
    for(int i=0;i<96;++i)s.surface[i]=160+i*1.0f;
    s.bodies[0].x=240;
    s.bodies[0].y=201;
    s.bodies[0].angle=s.bodies[0].angular_velocity=0;
    water_physics_step(&s,1.0f/120,0);
    assert(s.bodies[0].angle>0&&s.bodies[0].angular_velocity>0);
    puts("PASS: surface caption follows the slope");
    init_scene();
    /* Keep the original strength-10 calibration independent of the user-
       requested strength-5 startup preference. */
    const int calibration_strength=10;s.energy=(float)calibration_strength;
    float drift_min[WATER_BODIES]={480,480,480},drift_max[WATER_BODIES]={0};
    float span_sum=0,span_peak=0,peak_y_step=0;
    int samples=0;
    for(int frame=0;frame<600;++frame){
        const float previous_y=s.bodies[0].y;
        water_physics_step(&s,1.0f/60,(float)calibration_strength);
        validate();
        if(frame<180)continue;
        peak_y_step=fmaxf(peak_y_step,fabsf(s.bodies[0].y-previous_y));
        for(int j=0;j<WATER_BODIES;++j){
            drift_min[j]=fminf(drift_min[j],s.bodies[j].x);
            drift_max[j]=fmaxf(drift_max[j],s.bodies[j].x);
        }
        float low=1000,high=-1000;
        for(int x=15;x<466;x+=5){const float y=water_height(&s,(float)x);low=fminf(low,y);high=fmaxf(high,y);}
        const float span=high-low;span_sum+=span;span_peak=fmaxf(span_peak,span);++samples;
    }
    printf("Calibration level %d: mean bulk-wave span %.1fpx, peak %.1fpx\n",calibration_strength,span_sum/samples,span_peak);
    printf("Surface caption peak per-frame vertical movement: %.2f px\n",peak_y_step);
    assert(peak_y_step<2.2f);
    assert(span_sum/samples>40&&span_peak>75);
    for(int j=0;j<WATER_BODIES;++j)assert(drift_max[j]-drift_min[j]>18);
    printf("PASS: caption horizontal travel %.0f/%.0f/%.0f px\n",
           drift_max[0]-drift_min[0],drift_max[1]-drift_min[1],drift_max[2]-drift_min[2]); /* Regressions must not restore the weak default swell. */
    init_scene();s.energy=0;
    float relative_depth[WATER_BODIES]={0},surface_immersed=0;
    for(int i=0;i<660;++i){
        water_physics_step(&s,1.0f/60,0);
        validate();
        if(i<540)continue;
        const WaterBody *caption=&s.bodies[0];
        const float fraction=(caption->y-water_height(&s,caption->x))/(2*caption->half_height*cosf(caption->angle));
        surface_immersed+=fminf(1,fmaxf(0,fraction))/120;
        for(int j=0;j<WATER_BODIES;++j){
            const WaterBody *body=&s.bodies[j];
            const float height=water_height(&s,body->x);
            const float center=body->y-body->half_height*cosf(body->angle);
            relative_depth[j]+=(center-height)/fmaxf(1,478-height)/120;
        }
    }
    printf("Caption depth: surface %.2f, middle %.2f, lower %.2f\n",
           relative_depth[0],relative_depth[1],relative_depth[2]);
    fflush(stdout);
    printf("Surface caption submerged fraction: %.2f\n",surface_immersed);
    assert(surface_immersed>0.35f&&surface_immersed<0.65f);
    assert(relative_depth[1]>0.32f&&relative_depth[1]<0.68f);
    assert(relative_depth[2]>relative_depth[1]+0.13f&&relative_depth[2]<0.84f);
    assert(s.bodies[2].y<455);

    init_scene();s.energy=0;
    water_physics_attract(&s,240,100);
    for(int i=0;i<240;++i){water_physics_step(&s,1.0f/60,0);validate();}
    float held_y=0,held_distance=0;
    for(int i=0;i<s.count;++i){const WaterParticle *p=&s.particles[i];held_y+=p->y/s.count;held_distance+=hypotf(p->x-240,p->y-100)/s.count;}
    printf("Held water: mean y %.1f, radius %.1f\n",held_y,held_distance);fflush(stdout);
    assert(held_y<150&&held_distance<135);
    water_physics_attract(&s,360,130);
    for(int i=0;i<120;++i){
        water_physics_step(&s,1.0f/60,5);validate();
        if(i==11){
            const unsigned oldest=(s.trail_head+1)%WATER_TRAIL_SAMPLES;
            assert(s.trail[s.trail_head].x==360&&s.trail[oldest].x==240);
        }
    }
    for(unsigned i=0;i<WATER_TRAIL_SAMPLES;++i)assert(s.trail[i].x==360);
    float moved_x=0;for(int i=0;i<s.count;++i)moved_x+=s.particles[i].x/s.count;
    assert(moved_x>310);
    const float before_vy=s.particles[0].vy;
    water_physics_stop_attract(&s);assert(!s.attracting&&s.particles[0].vy==before_vy);
    for(int i=0;i<90;++i){water_physics_step(&s,1.0f/60,0);validate();}
    float released_y=0;for(int i=0;i<s.count;++i)released_y+=s.particles[i].y/s.count;
    assert(released_y>held_y+100);
    for(int edge=0;edge<4;++edge){
        water_physics_attract(&s,(edge&1)?900:-100,(edge&2)?900:-100);
        for(int i=0;i<45;++i){water_physics_step(&s,1.0f/60,200);assert(s.energy<=WATER_WAVE_MAX);validate();}
        water_physics_stop_attract(&s);
    }
    puts("PASS: held water gathers, follows pointer, falls after release, stays bounded at corners");

    for(int direction=-1;direction<=1;direction+=2){
        const float current=circular_current(direction);
        printf("Circular gesture %d: angular momentum %.0f\n",direction,current);
        assert(direction*current>750);

        const float vx=s.particles[0].vx,vy=s.particles[0].vy;
        water_physics_stop_attract(&s);
        assert(s.stir_vx==0&&s.stir_vy==0&&vx==s.particles[0].vx&&vy==s.particles[0].vy);
    }
    puts("PASS: water follows circular swipes in both directions and release preserves momentum");
    /* Isolated impact: exchange normal velocity and separate both boxes. */
    water_physics_init(&s);s.count=0;
    WaterBody *a=&s.bodies[0],*b=&s.bodies[1];
    a->x=150;a->y=100;a->vx=100;
    b->x=a->x+a->half_width+b->half_width-1;b->y=100;b->vx=-100;
    s.bodies[2].x=360;s.bodies[2].y=350;s.bodies[2].vx=0;
    water_physics_step(&s,1.0f/120,0);
    assert(a->vx<0&&b->vx>-100&&b->vx>a->vx&&water_body_overlap(a,b)<0.1f);
    assert(fabsf(a->angular_velocity)<0.015f&&fabsf(b->angular_velocity)<0.015f);
    puts("PASS: rectangles exchange velocity and bounce on impact");

    init_scene();s.energy=0;
    /* This impact fixture needs fixed geometry, independent of the user's
       editable greeting (the live default is exercised by the checks above). */
    water_physics_set_text_width(&s,0,impact_caption.width+6);
    water_physics_set_text_contact(&s,0,impact_caption.contact,impact_caption.width,WATER_TEXT_HEIGHT);
    WaterBody *floater=&s.bodies[0],*sinker=&s.bodies[2];
    floater->x=155;floater->y=water_height(&s,155)+floater->half_height;
    sinker->x=floater->x+floater->half_width+sinker->half_width-16;
    sinker->y=floater->y-2*floater->half_height-4;
    sinker->vx=0;sinker->vy=85;
    s.bodies[1].x=236;s.bodies[1].y=420;
    const float start_y=sinker->y;
    float tilt=0;
    for(int i=0;i<100;++i){
        water_physics_step(&s,1.0f/120,0);
        tilt=fmaxf(tilt,sinker->angle);
        validate();
    }
    printf("End contact: peak tilt %.2f rad, drop %.0f px\n",tilt,sinker->y-start_y);
    assert(tilt>0.18f&&sinker->y>start_y+55);
    for(int i=0;i<160;++i)water_physics_step(&s,1.0f/120,0);
    assert(fabsf(sinker->angle)<0.12f&&fabsf(sinker->angular_velocity)<0.18f);
    puts("PASS: the lower-buoyancy caption tips off the floating end and levels out in water");

    init_scene();s.energy=0;
    sinker=&s.bodies[2];
    s.bodies[0].x=85;
    s.bodies[1].x=112;
    sinker->y=85;
    const float grip=sinker->x-sinker->half_width*0.83f;
    assert(water_physics_grab(&s,grip,sinker->y-sinker->half_height));
    assert(s.dragging==3);
    for(int i=0;i<35;++i)water_physics_step(&s,1.0f/120,0);
    assert(sinker->angle>0.04f&&sinker->angular_velocity>0.1f);
    const float release_angle=sinker->angle,release_y=sinker->y;
    water_physics_release(&s);
    for(int i=0;i<32;++i)water_physics_step(&s,1.0f/120,0);
    assert(sinker->rotating_drop&&sinker->angle>release_angle+0.05f&&sinker->y>release_y+4);
    for(int i=0;i<330;++i){water_physics_step(&s,1.0f/120,0);validate();}
    printf("Released caption: %.2f rad in air, %.2f rad after settling\n",release_angle,sinker->angle);
    assert(!sinker->rotating_drop&&fabsf(sinker->angle)<0.12f);
    puts("PASS: releasing an off-centre grip carries rotation into the fall and settles in water");
    for(int selected=0;selected<WATER_BODIES;++selected){
        water_physics_init(&s);
        WaterBody *body=&s.bodies[selected];
        assert(water_physics_grab(&s,body->x,body->y-body->half_height));
        assert(s.dragging==selected+1);
        for(int k=0;k<20;++k){
            water_physics_drag(&s,(k&1)?475:5,(k&2)?420:15);
            validate();water_physics_step(&s,1.0f/30,5);validate();
        }
        water_physics_release(&s);
        for(int k=0;k<120;++k){water_physics_step(&s,1.0f/60,5);validate();}
    }
    puts("PASS: all three texts drag, collide, separate at walls, and resume buoyancy");
    water_physics_init(&s);
    const float original_x=s.bodies[0].x;
    water_physics_set_particle_count(&s,763);
    assert(s.count==763&&s.bodies[0].x==original_x);
    water_physics_set_particle_count(&s,0);
    assert(s.count==WATER_PARTICLES_MIN);
    for(int i=0;i<180;++i){water_physics_step(&s,1.0f/60,5);validate();}
    water_physics_set_particle_count(&s,647);
    assert(s.count==647);
    water_physics_set_particle_count(&s,WATER_PARTICLES+1);
    assert(s.count==WATER_PARTICLES);
    for(int i=0;i<180;++i){water_physics_step(&s,1.0f/60,5);validate();}
    puts("PASS: live exact particle counts, clamps, and preserves body state");
    return 0;
}
