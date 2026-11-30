/* Position-based SPH: double-density relaxation, uniform-grid neighbours.
 * Adapted from the equations in Clavet, Beaudoin & Poulin (SCA 2005).
 * The elastic/plastic springs of that paper are intentionally omitted for water.
 */
#include "water_physics.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#define RADIUS 16.0f
#define REST_DENSITY 2.2f
static float clamp(float v,float lo,float hi){return fmaxf(lo,fminf(hi,v));}
static int cell_x(float x){return (int)clamp(x/16,0,WATER_GRID_W-1);}
static int cell_y(float y){return (int)clamp(y/16,0,WATER_GRID_H-1);}
static float sample(const float *v,float x)
{
    const float f=clamp(x/5,0,95);const int i=(int)f,j=i<95?i+1:i;
    return v[i]+(v[j]-v[i])*(f-i);
}
float water_height(const WaterPhysics *s,float x){return sample(s->surface,x);}
static void grid(WaterPhysics *s)
{
    memset(s->heads,0xff,sizeof(s->heads));
    for(int i=0;i<s->count;++i){
        const int c=cell_y(s->particles[i].y)*WATER_GRID_W+cell_x(s->particles[i].x);
        s->next[i]=s->heads[c];s->heads[c]=(int16_t)i;
    }
}
static void surface(WaterPhysics *s,float dt)
{
    static uint8_t wet[96][54];
    float raw[96];
    memset(wet,0,sizeof(wet));
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        if(p->density<0.8f)continue;
        const int b=(int)clamp(p->x/5,0,95),y=(int)clamp(p->y/8,0,53);
        for(int j=-2;j<=2;++j){const int k=(int)clamp(b+j,0,95);if(wet[k][y]<255)++wet[k][y];}
    }
    for(int b=0;b<96;++b){
        int empty=0,layers=0;raw[b]=426;
        /* Only the water column connected to the tank supports buoyancy.
           Flying drops and detached sheets cannot become a fictitious surface. */
        for(int y=53;y>=0;--y){
            if(wet[b][y]>=2){raw[b]=y*8.0f;empty=0;++layers;}
            else if(++empty>2)break;
        }
        if(layers<4)raw[b]=426;
    }
    /* The solid displaces particles. Estimate the undisturbed water across its
       footprint from the two neighbouring columns, rather than mistaking the
       body's own exclusion cavity for a downward-moving free surface. */
    const int left=(int)clamp((s->x-90)/5,0,95),right=(int)clamp((s->x+90)/5,0,95);
    if(right>left){
        for(int b=left+1;b<right;++b){
            if(fabsf(b*5-s->x)>75)continue;
            const float alpha=(float)(b-left)/(right-left);
            const float ambient=raw[left]+alpha*(raw[right]-raw[left]);
            raw[b]=fminf(raw[b],ambient);
        }
    }
    for(int b=0;b<96;++b){
        float y=0,w=0;
        for(int j=-2;j<=2;++j){const int k=(int)clamp(b+j,0,95);const float a=3-abs(j);y+=a*raw[k];w+=a;}
        const float target=y/w;
        const float previous=s->surface[b];
        s->surface[b]=dt>0?previous+fminf(1,dt*18)*(target-previous):target;
        /* Interface motion, not noisy particle settling, drives vertical drag. */
        const float speed=dt>0?clamp((s->surface[b]-previous)/dt,-120,120):0;
        s->surface_velocity[b]+=fminf(1,dt*3)*(speed-s->surface_velocity[b]);
    }
}
void water_physics_init(WaterPhysics *s)
{
    memset(s,0,sizeof(*s));s->count=WATER_PARTICLES;s->energy=5;s->damping=0.25f;
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];
        p->x=15+(i%64)*7.1f+((i/64)%2)*0.25f;
        p->y=209+(i/64)*7.0f;
        p->density=REST_DENSITY;
    }
    surface(s,0);grid(s);s->x=240;s->y=water_height(s,240);s->vx=18;
}
static void confine(WaterPhysics *s)
{
    const float sn=sinf(s->angle),cs=cosf(s->angle);
    const float ex=65*fabsf(cs)+12*fabsf(sn),ey=65*fabsf(sn)+12*fabsf(cs);
    const float cx=s->x+12*sn,cy=s->y-12*cs;
    if(cx-ex<1){s->x+=1-(cx-ex);s->vx=fabsf(s->vx)*0.85f;++s->wall_hits;}
    else if(cx+ex>479){s->x-=cx+ex-479;s->vx=-fabsf(s->vx)*0.85f;++s->wall_hits;}
    if(cy-ey<1){s->y+=1-(cy-ey);s->vy=fabsf(s->vy)*0.75f;++s->wall_hits;}
    else if(cy+ey>430){s->y-=cy+ey-430;s->vy=-fabsf(s->vy)*0.75f;++s->wall_hits;}
}
int water_physics_grab(WaterPhysics *s,float x,float y)
{
    const float dx=x-s->x,dy=y-s->y;
    const float lx=dx*cosf(s->angle)+dy*sinf(s->angle),ly=-dx*sinf(s->angle)+dy*cosf(s->angle);
    if(fabsf(lx)>77||ly<-36||ly>12)return 0;
    s->dragging=1;s->grab_dx=s->x-x;s->grab_dy=s->y-y;
    s->vx=s->vy=s->angular_velocity=0;s->contacts=0;return 1;
}
void water_physics_drag(WaterPhysics *s,float x,float y)
{
    if(!s->dragging)return;
    s->x=x+s->grab_dx;s->y=y+s->grab_dy;
    s->vx=s->vy=s->angular_velocity=0;confine(s);
}
void water_physics_release(WaterPhysics *s){s->dragging=0;s->vx=s->vy=s->angular_velocity=0;}
void water_physics_attract(WaterPhysics *s,float x,float y)
{
    if(s->dragging)return;
    s->attracting=1;s->attract_x=clamp(x,4,476);s->attract_y=clamp(y,4,426);
}
void water_physics_stop_attract(WaterPhysics *s){s->attracting=0;}
static void particle_bounds(WaterParticle *p)
{
    p->x=clamp(p->x,4,476);p->y=clamp(p->y,4,426);
}
static void particle_step(WaterPhysics *s,float dt)
{
    const float force=85*sqrtf(s->energy);
    const float left=sinf(s->time*1.53f)+0.30f*sinf(s->time*0.53f);
    const float right=sinf(s->time*1.17f+2.1f);
    const float drag=expf(-0.025f*dt);
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];p->ox=p->x;p->oy=p->y;
        /* Broad horizontal paddles move the water mass, rather than firing
           the edge particles upward. Smooth falloff avoids a sharp shear seam. */
        const float l=clamp(1-p->x/160,0,1),r=clamp((p->x-320)/160,0,1);
        const float lw=l*l*(3-2*l),rw=r*r*(3-2*r);
        if(s->attracting){
            /* Damped attraction keeps a finite blob through SPH pressure.
               Release preserves momentum and restores gravity/paddles. */
            const float follow=1-expf(-9*dt);
            const float tx=clamp(4*(s->attract_x-p->x),-380,380);
            const float ty=clamp(4*(s->attract_y-p->y),-380,380);
            p->vx+=(tx-p->vx)*follow;p->vy+=(ty-p->vy)*follow;
        }else{
            p->vx=(p->vx+force*(left*lw-right*rw)*dt)*drag;
            p->vy=(p->vy+(360-force*0.08f*(left*lw+right*rw))*dt)*drag;
        }
        p->x+=p->vx*dt;p->y+=p->vy*dt;particle_bounds(p);
    }
    grid(s);
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];float rho=0,near=0;
        const int cx=cell_x(p->x),cy=cell_y(p->y);
        for(int gy=cy-1;gy<=cy+1;++gy)for(int gx=cx-1;gx<=cx+1;++gx){
            if(gx<0||gy<0||gx>=WATER_GRID_W||gy>=WATER_GRID_H)continue;
            for(int j=s->heads[gy*WATER_GRID_W+gx];j>=0;j=s->next[j]){
                if(j==i)continue;
                const float dx=s->particles[j].x-p->x,dy=s->particles[j].y-p->y,d2=dx*dx+dy*dy;
                if(d2>=RADIUS*RADIUS)continue;
                const float q=1-sqrtf(d2)/RADIUS;rho+=q*q;near+=q*q*q;
            }
        }
        p->density=rho;p->near_density=near;
    }
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];const int cx=cell_x(p->x),cy=cell_y(p->y);
        const float pressure=12000*fmaxf(-0.10f,p->density-REST_DENSITY),near=1500*p->near_density;
        for(int gy=cy-1;gy<=cy+1;++gy)for(int gx=cx-1;gx<=cx+1;++gx){
            if(gx<0||gy<0||gx>=WATER_GRID_W||gy>=WATER_GRID_H)continue;
            for(int j=s->heads[gy*WATER_GRID_W+gx];j>=0;j=s->next[j]){
                if(j<=i)continue;
                WaterParticle *other=&s->particles[j];
                const float dx=other->x-p->x,dy=other->y-p->y,d2=dx*dx+dy*dy;
                if(d2>=RADIUS*RADIUS||d2<0.0001f)continue;
                const float distance=sqrtf(d2),q=1-distance/RADIUS;
                const float pressure_j=12000*fmaxf(-0.10f,other->density-REST_DENSITY);
                const float near_j=1500*other->near_density;
                const float move=clamp(0.25f*dt*dt*((pressure+pressure_j)*q+(near+near_j)*q*q),-0.22f,1.5f);
                const float mx=move*dx/distance,my=move*dy/distance;
                p->x-=mx;p->y-=my;other->x+=mx;other->y+=my;
                /* Symmetric XSPH-style viscosity damps relative motion. */
                const float mix=fminf(0.12f,s->damping*dt*q);
                const float vx=mix*(other->vx-p->vx)*dt,vy=mix*(other->vy-p->vy)*dt;
                p->x+=vx;p->y+=vy;other->x-=vx;other->y-=vy;
            }
        }
    }
    const float sn=sinf(s->angle),cs=cosf(s->angle);
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];
        const float dx=p->x-s->x,dy=p->y-s->y,lx=dx*cs+dy*sn,ly=-dx*sn+dy*cs;
        if(fabsf(lx)<67&&ly>-26&&ly<3){
            float mx=0,my=0;
            const float side=67-fabsf(lx),top=ly+26,bottom=3-ly;
            /* Resolve a soft contact over time. A full overlap correction in
               one substep would turn penetration into an explosive velocity. */
            const float max_move=70*dt;
            if(side<fminf(top,bottom))mx=copysignf(fminf(side*0.25f,max_move),lx);
            else my=top<bottom?-fminf(top*0.25f,max_move):fminf(bottom*0.25f,max_move);
            p->x+=mx*cs-my*sn;p->y+=mx*sn+my*cs;
        }
        particle_bounds(p);
        p->vx=clamp((p->x-p->ox)/dt,-450,450);
        p->vy=clamp((p->y-p->oy)/dt,-450,450);
    }
    surface(s,dt);
}
static void body_step(WaterPhysics *s,float dt)
{
    if(s->dragging){s->contacts=0;return;}
    float ax=0,ay=150,torque=0,submerged=0;s->contacts=0;
    const float cs=cosf(s->angle),sn=sinf(s->angle);
    for(int i=0;i<13;++i){
        const float offset=(i-6)*10.0f,px=s->x+offset*cs;
        const float bottom=s->y+offset*sn;
        const float fraction=clamp((bottom-water_height(s,px))/(24*cs),0,1);
        if(fraction<=0)continue;
        /* Archimedes, per unit thickness: the body has 45% water density.
           At rest about 45% of its 130x24 area is submerged. */
        const float lift=(150/0.45f)*fraction/13;
        const float relative=s->vy+offset*cs*s->angular_velocity-sample(s->surface_velocity,px);
        const float resistance=12.0f*fraction*relative/13;
        ay-=lift+resistance;torque-=(lift+resistance)*offset/1500;
        submerged+=fraction/13;++s->contacts;
    }
    float current=0,current_weight=0;
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        if(fabsf(p->x-s->x)<70&&fabsf(p->y-s->y)<35&&p->density>1){current+=p->vx;current_weight+=1;}
    }
    if(current_weight>0)current/=current_weight;
    ax+=(current-s->vx)*2.0f*submerged-s->vx*0.03f;
    torque-=s->angular_velocity*(0.4f+4*submerged);
    s->vx+=ax*dt;s->vy+=ay*dt;s->angular_velocity+=torque*dt;
    s->x+=s->vx*dt;s->y+=s->vy*dt;s->angle+=s->angular_velocity*dt;
    if(fabsf(s->angle)>0.65f){s->angle=copysignf(0.65f,s->angle);s->angular_velocity*=-0.2f;}
    confine(s);
}
void water_physics_step(WaterPhysics *s,float seconds,float strength)
{
    strength=fmaxf(0,strength);
    while(seconds>0.000001f){
        const float dt=fminf(seconds,1.0f/120);
        s->energy+=(strength-s->energy)*fminf(1,dt*3);
        s->amplitude=90*sqrtf(s->energy);
        s->phase+=dt;s->time+=dt;
        particle_step(s,dt);body_step(s,dt);seconds-=dt;
    }
}
