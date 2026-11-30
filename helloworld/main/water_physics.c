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
static int cell_x(float x,float scale){return (int)clamp(x*scale,0,WATER_GRID_W-1);}
static int cell_y(float y,float scale){return (int)clamp(y*scale,0,WATER_GRID_H-1);}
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
        const int c=cell_y(s->particles[i].y,s->inverse_radius)*WATER_GRID_W+cell_x(s->particles[i].x,s->inverse_radius);
        s->next[i]=s->heads[c];s->heads[c]=(int16_t)i;
    }
}
static void surface(WaterPhysics *s,float dt)
{
    static uint8_t wet[96][60];
    float raw[96];
    const int coverage=s->count<900?1:2;
    memset(wet,0,sizeof(wet));
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        if(p->density<0.8f)continue;
        const int b=(int)clamp(p->x/5,0,95),y=(int)clamp(p->y/8,0,59);
        for(int j=-2;j<=2;++j){const int k=(int)clamp(b+j,0,95);if(wet[k][y]<255)++wet[k][y];}
    }
    for(int b=0;b<96;++b){
        int empty=0,layers=0;raw[b]=474;
        /* Only the water column connected to the tank supports buoyancy.
           Flying drops and detached sheets cannot become a fictitious surface. */
        for(int y=59;y>=0;--y){
            if(wet[b][y]>=coverage){raw[b]=y*8.0f;empty=0;++layers;}
            else if(++empty>2)break;
        }
        if(layers<4)raw[b]=474;
    }
    /* The solid displaces particles. Estimate the undisturbed water across its
       footprint from the two neighbouring columns, rather than mistaking the
       body's own exclusion cavity for a downward-moving free surface. */
    for(int body=0;body<WATER_BODIES;++body){
        const WaterBody *a=&s->bodies[body];
        const float extent=a->half_width+20;
        const int left=(int)clamp((a->x-extent)/5,0,95),right=(int)clamp((a->x+extent)/5,0,95);
        if(right<=left)continue;
        for(int b=left+1;b<right;++b){
            const float alpha=(float)(b-left)/(right-left);
            raw[b]=fminf(raw[b],raw[left]+alpha*(raw[right]-raw[left]));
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
    memset(s,0,sizeof(*s));s->count=WATER_PARTICLES_DEFAULT;s->energy=WATER_WAVE_DEFAULT;s->damping=WATER_VISCOSITY_DEFAULT;
    s->inverse_radius=sqrtf(s->count/2048.0f)/RADIUS;
    s->resize_seed=1;
    s->pressure_scale=1;
    /* Start with a shallow pool. Higher rows narrow toward its rim. */
    const int columns=75;
    const int rows=(s->count+columns-1)/columns;
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];
        const int row=i/columns,col=i%columns;
        const int row_count=row==rows-1?s->count-row*columns:columns;
        const float across=(col+0.5f)/row_count*2-1;
        const float depth=(float)row/(rows-1);
        const float half_span=211+23*depth;
        const uint32_t jitter=1664525u*(uint32_t)i+1013904223u;
        p->x=240+across*half_span+((jitter>>16)&7)*0.18f-0.63f;
        p->y=339+134*depth+14*across*across*(1-depth)+((jitter>>24)&7)*0.12f-0.42f;
        p->density=REST_DENSITY;
    }
    const float widths[WATER_BODIES]=WATER_BODY_WIDTHS;
    const float initial_x[WATER_BODIES]={240,116,364};
    const float initial_y[WATER_BODIES]={121,177,177};
    for(int i=0;i<WATER_BODIES;++i){
        WaterBody *b=&s->bodies[i];b->half_width=widths[i]/2;b->half_height=WATER_BODY_HEIGHT/2;
        b->x=initial_x[i];b->y=initial_y[i];b->vx=i==0?0:i==1?-12:18;
    }
    surface(s,0);grid(s);
}
static void confine(WaterBody *b)
{
    const float sn=sinf(b->angle),cs=cosf(b->angle);
    const float ex=b->half_width*fabsf(cs)+b->half_height*fabsf(sn);
    const float ey=b->half_width*fabsf(sn)+b->half_height*fabsf(cs);
    const float cx=b->x+b->half_height*sn,cy=b->y-b->half_height*cs;
    if(cx-ex<1){b->x+=1-(cx-ex);b->vx=fabsf(b->vx)*0.85f;++b->wall_hits;}
    else if(cx+ex>479){b->x-=cx+ex-479;b->vx=-fabsf(b->vx)*0.85f;++b->wall_hits;}
    if(cy-ey<1){b->y+=1-(cy-ey);b->vy=fabsf(b->vy)*0.75f;++b->wall_hits;}
    else if(cy+ey>478){b->y-=cy+ey-478;b->vy=-fabsf(b->vy)*0.75f;++b->wall_hits;}
}
/* Separating-axis test for the two local axes of each oriented rectangle. */
static float contact(const WaterBody *a,const WaterBody *b,float *nx,float *ny)
{
    const float ac=cosf(a->angle),as=sinf(a->angle),bc=cosf(b->angle),bs=sinf(b->angle);
    const float dx=b->x+b->half_height*bs-a->x-a->half_height*as;
    const float dy=b->y-b->half_height*bc-a->y+a->half_height*ac;
    const float axes[4][2]={{ac,as},{-as,ac},{bc,bs},{-bs,bc}};
    float best=10000;
    for(int k=0;k<4;++k){
        const float x=axes[k][0],y=axes[k][1],d=dx*x+dy*y;
        const float ra=a->half_width*fabsf(ac*x+as*y)+a->half_height*fabsf(-as*x+ac*y);
        const float rb=b->half_width*fabsf(bc*x+bs*y)+b->half_height*fabsf(-bs*x+bc*y);
        const float depth=ra+rb-fabsf(d);
        if(depth<=0)return 0;
        if(depth<best){best=depth;const float sign=d<0?-1:1;*nx=x*sign;*ny=y*sign;}
    }
    return best;
}
float water_body_overlap(const WaterBody *a,const WaterBody *b)
{
    float nx=0,ny=0;return contact(a,b,&nx,&ny);
}
static void resolve_bodies(WaterPhysics *s)
{
    /* Iteration also resolves chains against walls. Dragged bodies can be
       displaced when blocked, rather than crushing a neighbour into a wall. */
    for(int pass=0;pass<40;++pass){
        float largest=0;
        for(int i=0;i<WATER_BODIES;++i)for(int j=i+1;j<WATER_BODIES;++j){
            WaterBody *a=&s->bodies[i],*b=&s->bodies[j];float nx=0,ny=0;
            const float depth=contact(a,b,&nx,&ny);if(depth<=0)continue;
            largest=fmaxf(largest,depth);
            const float ia=1/a->half_width,ib=1/b->half_width,total=ia+ib;
            const float correction=depth+0.02f;
            a->x-=nx*correction*ia/total;a->y-=ny*correction*ia/total;
            b->x+=nx*correction*ib/total;b->y+=ny*correction*ib/total;
            const float closing=(b->vx-a->vx)*nx+(b->vy-a->vy)*ny;
            if(closing<0){
                const float impulse=-(1.0f+0.65f)*closing/total;
                a->vx-=impulse*ia*nx;a->vy-=impulse*ia*ny;
                b->vx+=impulse*ib*nx;b->vy+=impulse*ib*ny;
            }
        }
        for(int i=0;i<WATER_BODIES;++i)confine(&s->bodies[i]);
        if(largest<0.001f)break;
    }
}
void water_physics_set_text_width(WaterPhysics *s,int index,int width)
{
    s->bodies[index].half_width=width*0.5f;
    confine(&s->bodies[index]);
    resolve_bodies(s);
}
int water_physics_grab(WaterPhysics *s,float x,float y)
{
    for(int i=WATER_BODIES-1;i>=0;--i){
        WaterBody *b=&s->bodies[i];const float dx=x-b->x,dy=y-b->y;
        const float lx=dx*cosf(b->angle)+dy*sinf(b->angle),ly=-dx*sinf(b->angle)+dy*cosf(b->angle);
        if(fabsf(lx)>b->half_width||ly<-2*b->half_height||ly>0)continue;
        s->dragging=i+1;s->attracting=0;s->grab_dx=b->x-x;s->grab_dy=b->y-y;
        b->vx=b->vy=b->angular_velocity=0;b->contacts=0;return 1;
    }
    return 0;
}
void water_physics_drag(WaterPhysics *s,float x,float y)
{
    if(!s->dragging)return;
    WaterBody *b=&s->bodies[s->dragging-1];
    const float tx=clamp(x+s->grab_dx,1,479),ty=clamp(y+s->grab_dy,1,478);
    const float dx=tx-b->x,dy=ty-b->y;
    const int steps=(int)ceilf(fmaxf(fabsf(dx),fabsf(dy))/4)+1;
    /* Subdivide large pointer jumps to avoid tunnelling through other text. */
    for(int i=0;i<steps;++i){
        b->vx=clamp(dx*12,-300,300);b->vy=clamp(dy*12,-300,300);
        b->x+=dx/steps;b->y+=dy/steps;confine(b);resolve_bodies(s);
    }
    b->vx=b->vy=b->angular_velocity=0;
}
void water_physics_release(WaterPhysics *s)
{
    if(s->dragging){WaterBody *b=&s->bodies[s->dragging-1];b->vx=b->vy=b->angular_velocity=0;}
    s->dragging=0;
}
void water_physics_attract(WaterPhysics *s,float x,float y)
{
    if(s->dragging)return;
    s->attracting=1;s->attract_x=clamp(x,4,476);s->attract_y=clamp(y,4,474);
}
void water_physics_stop_attract(WaterPhysics *s){s->attracting=0;}
static void particle_bounds(WaterParticle *p)
{
    p->x=clamp(p->x,4,476);p->y=clamp(p->y,4,474);
}
void water_physics_set_particle_count(WaterPhysics *s,int count)
{
    if(count<WATER_PARTICLES_MIN)count=WATER_PARTICLES_MIN;
    if(count>WATER_PARTICLES)count=WATER_PARTICLES;
    if(count==s->count)return;

    /* Distribute changes across the fluid without resetting the scene. */
    while(s->count>count){
        s->resize_seed=1664525u*s->resize_seed+1013904223u;
        const unsigned index=(s->resize_seed>>8)%(unsigned)s->count;
        s->particles[index]=s->particles[--s->count];
    }
    while(s->count<count){
        s->resize_seed=1664525u*s->resize_seed+1013904223u;
        const unsigned index=(s->resize_seed>>8)%(unsigned)s->count;
        WaterParticle *copy=&s->particles[s->count++];
        *copy=s->particles[index];
        copy->x+=(s->resize_seed&1)?4:-4;
        copy->y+=(s->resize_seed&2)?4:-4;
        particle_bounds(copy);
    }
    s->inverse_radius=sqrtf(s->count/2048.0f)/RADIUS;
}
static void particle_step(WaterPhysics *s,float dt)
{
    const float inverse_radius=s->inverse_radius;
    const float radius_squared=1/(inverse_radius*inverse_radius);
    const float follow=s->attracting?1-expf(-9*dt):0;
    const float inverse_dt=1/dt;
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
            const float tx=clamp(4.5f*(s->attract_x-p->x),-380,380);
            const float ty=clamp(4.5f*(s->attract_y-p->y),-380,380);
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
        const int cx=cell_x(p->x,s->inverse_radius),cy=cell_y(p->y,s->inverse_radius);
        for(int gy=cy-1;gy<=cy+1;++gy)for(int gx=cx-1;gx<=cx+1;++gx){
            if(gx<0||gy<0||gx>=WATER_GRID_W||gy>=WATER_GRID_H)continue;
            for(int j=s->heads[gy*WATER_GRID_W+gx];j>=0;j=s->next[j]){
                if(j==i)continue;
                const float dx=s->particles[j].x-p->x,dy=s->particles[j].y-p->y,d2=dx*dx+dy*dy;
                if(d2>=radius_squared)continue;
                const float q=1-sqrtf(d2)*inverse_radius;rho+=q*q;near+=q*q*q;
            }
        }
        p->density=rho;
        p->pressure=12000*fmaxf(-0.10f,rho-REST_DENSITY);
        p->near_pressure=1500*near;
    }
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];const int cx=cell_x(p->x,s->inverse_radius),cy=cell_y(p->y,s->inverse_radius);
        for(int gy=cy-1;gy<=cy+1;++gy)for(int gx=cx-1;gx<=cx+1;++gx){
            if(gx<0||gy<0||gx>=WATER_GRID_W||gy>=WATER_GRID_H)continue;
            for(int j=s->heads[gy*WATER_GRID_W+gx];j>=0;j=s->next[j]){
                if(j<=i)continue;
                WaterParticle *other=&s->particles[j];
                const float dx=other->x-p->x,dy=other->y-p->y,d2=dx*dx+dy*dy;
                if(d2>=radius_squared||d2<0.0001f)continue;
                const float distance=sqrtf(d2),q=1-distance*inverse_radius;
                const float move=s->pressure_scale*clamp(0.25f*dt*dt*((p->pressure+other->pressure)*q+(p->near_pressure+other->near_pressure)*q*q),-0.22f,1.5f);
                const float scale=move/distance;
                const float mx=scale*dx,my=scale*dy;
                p->x-=mx;p->y-=my;other->x+=mx;other->y+=my;
                /* Symmetric XSPH-style viscosity damps relative motion. */
                const float mix=fminf(0.12f,s->damping*dt*q);
                const float vx=mix*(other->vx-p->vx)*dt,vy=mix*(other->vy-p->vy)*dt;
                p->x+=vx;p->y+=vy;other->x-=vx;other->y-=vy;
            }
        }
    }
    float sn[WATER_BODIES],cs[WATER_BODIES];
    for(int b=0;b<WATER_BODIES;++b){sn[b]=sinf(s->bodies[b].angle);cs[b]=cosf(s->bodies[b].angle);}
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];
        for(int j=0;j<WATER_BODIES;++j){
            const WaterBody *b=&s->bodies[j];
            const float dx=p->x-b->x,dy=p->y-b->y,lx=dx*cs[j]+dy*sn[j],ly=-dx*sn[j]+dy*cs[j];
            const float side=b->half_width+2-fabsf(lx),top=ly+2*b->half_height+2,bottom=3-ly;
            if(side>0&&top>0&&bottom>0){
                float mx=0,my=0;const float max_move=70*dt;
                if(side<fminf(top,bottom))mx=copysignf(fminf(side*0.25f,max_move),lx);
                else my=top<bottom?-fminf(top*0.25f,max_move):fminf(bottom*0.25f,max_move);
                p->x+=mx*cs[j]-my*sn[j];p->y+=mx*sn[j]+my*cs[j];
            }
        }
        particle_bounds(p);
        p->vx=clamp((p->x-p->ox)*inverse_dt,-450,450);p->vy=clamp((p->y-p->oy)*inverse_dt,-450,450);
    }
    surface(s,dt);
}
static void body_step(WaterPhysics *s,int index,float dt)
{
    WaterBody *b=&s->bodies[index];
    if(s->dragging==index+1){b->contacts=0;return;}
    float ax=0,ay=150,torque=0,submerged=0;b->contacts=0;
    const float cs=cosf(b->angle),sn=sinf(b->angle);
    for(int i=0;i<13;++i){
        const float offset=(i-6)*(b->half_width/6),px=b->x+offset*cs;
        const float bottom=b->y+offset*sn;
        const float fraction=clamp((bottom-water_height(s,px))/(2*b->half_height*cs),0,1);
        if(fraction<=0)continue;
        /* Archimedes, per unit thickness: the body has 45% water density.
           At rest about 45% of its rectangle area is submerged. */
        const float lift=(150/0.45f)*fraction/13;
        const float relative=b->vy+offset*cs*b->angular_velocity-sample(s->surface_velocity,px);
        const float resistance=12.0f*fraction*relative/13;
        ay-=lift+resistance;torque-=(lift+resistance)*offset/((b->half_width*b->half_width+b->half_height*b->half_height)/3);
        submerged+=fraction/13;++b->contacts;
    }
    float current=0,current_weight=0;
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        if(fabsf(p->x-b->x)<b->half_width+5&&fabsf(p->y-b->y)<35&&p->density>1){current+=p->vx;current_weight+=1;}
    }
    if(current_weight>0)current/=current_weight;
    ax+=(current-b->vx)*2.0f*submerged-b->vx*0.03f;
    torque-=b->angular_velocity*(0.4f+4*submerged);
    b->vx+=ax*dt;b->vy+=ay*dt;b->angular_velocity+=torque*dt;
    b->x+=b->vx*dt;b->y+=b->vy*dt;b->angle+=b->angular_velocity*dt;
    if(fabsf(b->angle)>0.65f){b->angle=copysignf(0.65f,b->angle);b->angular_velocity*=-0.2f;}
    confine(b);
}
void water_physics_step(WaterPhysics *s,float seconds,float strength)
{
    strength=clamp(strength,0,WATER_WAVE_MAX);
    while(seconds>0.000001f){
        const float dt=fminf(seconds,1.0f/120);
        s->energy+=(strength-s->energy)*fminf(1,dt*3);
        s->amplitude=90*sqrtf(s->energy);
        s->phase+=dt;s->time+=dt;
        s->pressure_scale=fminf(1,s->pressure_scale+dt*0.8f);
        particle_step(s,dt);
        for(int i=0;i<WATER_BODIES;++i)body_step(s,i,dt);
        resolve_bodies(s);seconds-=dt;
    }
}
