/* Position-based SPH: double-density relaxation, uniform-grid neighbours.
 * Adapted from the equations in Clavet, Beaudoin & Poulin (SCA 2005).
 * The elastic/plastic springs of that paper are intentionally omitted for water.
 */
#include "water_physics.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#define RADIUS 18.5f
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
    for(int body=0;body<s->body_count;++body){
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
    s->body_count=WATER_BODIES;
    s->interaction_scale=1;
    s->inverse_radius=sqrtf(s->count/2048.0f)/RADIUS;
    s->resize_seed=1;
    s->pressure_scale=1;
    /* Fill the lower three fifths. Higher rows narrow toward the rim. */
    const int columns=50;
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
        p->y=186+287*depth+12*across*across*(1-depth)+((jitter>>24)&7)*0.12f-0.42f;
        p->density=REST_DENSITY;
    }
    const float widths[WATER_BODIES]=WATER_BODY_WIDTHS;
    const float densities[WATER_BODIES]={0.50f,1.0f,1.35f};
    const float x[WATER_BODIES]={240,116,364};
    const float y[WATER_BODIES]={121,177,177};
    const float vx[WATER_BODIES]={0,-12,18};
    for(int i=0;i<WATER_BODIES;++i){
        s->bodies[i]=(WaterBody){.x=x[i],.y=y[i],.vx=vx[i],.half_width=widths[i]/2,
                                 .half_height=WATER_BODY_HEIGHT/2,.relative_density=densities[i]};
    }
    surface(s,0);grid(s);
    s->caption_waterline=water_height(s,s->bodies[0].x);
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

typedef struct { float x,y; } ContactPoint;

static ContactPoint body_center(const WaterBody *b)
{
    return (ContactPoint){b->x+b->half_height*sinf(b->angle),b->y-b->half_height*cosf(b->angle)};
}

/* Project the leading edge onto the tangent. An oblique edge reduces to its
   leading corner, while parallel faces share the middle of their overlap. */
static void support_edge(const WaterBody *b,float nx,float ny,float side,
                         float *plane,float *lo,float *hi)
{
    const ContactPoint c=body_center(b);
    const float cs=cosf(b->angle),sn=sinf(b->angle);
    const float u=nx*cs+ny*sn,v=-nx*sn+ny*cs;
    const float tx=-ny*cs+nx*sn,ty=ny*sn+nx*cs;
    const float ux=fabsf(u)<0.005f?0:copysignf(b->half_width,side*u);
    const float vy=fabsf(v)<0.005f?0:copysignf(b->half_height,side*v);
    const float tangent=-ny*c.x+nx*c.y+tx*ux+ty*vy;
    const float range=(ux==0?fabsf(tx)*b->half_width:0)+(vy==0?fabsf(ty)*b->half_height:0);
    *plane=nx*c.x+ny*c.y+side*(fabsf(u)*b->half_width+fabsf(v)*b->half_height);
    *lo=tangent-range;*hi=tangent+range;
}

static void apply_contact(WaterBody *a,WaterBody *b,float nx,float ny,float ia,float ib)
{
    float an,al,ah,bn,bl,bh;
    support_edge(a,nx,ny,1,&an,&al,&ah);
    support_edge(b,nx,ny,-1,&bn,&bl,&bh);
    const float tangent=(fmaxf(al,bl)+fminf(ah,bh))*0.5f;
    const float plane=(an+bn)*0.5f;
    const ContactPoint point={nx*plane-ny*tangent,ny*plane+nx*tangent};
    const ContactPoint ca=body_center(a),cb=body_center(b);
    const ContactPoint ra={point.x-ca.x,point.y-ca.y},rb={point.x-cb.x,point.y-cb.y};
    const float normal_a=ra.x*ny-ra.y*nx,normal_b=rb.x*ny-rb.y*nx;
    const float ii_a=3*ia/(a->half_width*a->half_width+a->half_height*a->half_height);
    const float ii_b=3*ib/(b->half_width*b->half_width+b->half_height*b->half_height);
    const float closing=(b->vx-a->vx)*nx+(b->vy-a->vy)*ny+
                        b->angular_velocity*normal_b-a->angular_velocity*normal_a;
    if(closing>=0)return;
    const float restitution=closing<-35?0.58f:0;
    const float normal=-(1+restitution)*closing/
        (ia+ib+normal_a*normal_a*ii_a+normal_b*normal_b*ii_b);
    const float tangent_a=ra.x*nx+ra.y*ny,tangent_b=rb.x*nx+rb.y*ny;
    const float slide=(b->vy-a->vy)*nx-(b->vx-a->vx)*ny+
        (b->angular_velocity+normal*normal_b*ii_b)*tangent_b-
        (a->angular_velocity-normal*normal_a*ii_a)*tangent_a;
    const float friction=clamp(-slide/(ia+ib+tangent_a*tangent_a*ii_a+tangent_b*tangent_b*ii_b),
                               -0.30f*normal,0.30f*normal);
    const float ix=normal*nx-friction*ny,iy=normal*ny+friction*nx;
    const float spin_a=(normal*normal_a+friction*tangent_a)*ii_a;
    const float spin_b=(normal*normal_b+friction*tangent_b)*ii_b;
    a->vx-=ix*ia;a->vy-=iy*ia;
    b->vx+=ix*ib;b->vy+=iy*ib;
    a->angular_velocity=clamp(a->angular_velocity-spin_a,-4,4);
    b->angular_velocity=clamp(b->angular_velocity+spin_b,-4,4);
    if(fabsf(spin_a)>0.028f||fabsf(normal_a)*normal*ii_a>0.008f)a->impact_time=0.60f;
    if(fabsf(spin_b)>0.028f||fabsf(normal_b)*normal*ii_b>0.008f)b->impact_time=0.60f;
}

static void resolve_bodies(WaterBody bodies[WATER_BODIES],int count)
{
    /* Iteration also resolves chains against walls. Dragged bodies can be
       displaced when blocked, rather than crushing a neighbour into a wall. */
    for(int pass=0;pass<40;++pass){
        float largest=0;
        for(int i=0;i<count;++i)for(int j=i+1;j<count;++j){
            WaterBody *a=&bodies[i],*b=&bodies[j];float nx=0,ny=0;
            const float depth=contact(a,b,&nx,&ny);if(depth<=0)continue;
            largest=fmaxf(largest,depth);
            const float ia=1/(a->half_width*a->relative_density);
            const float ib=1/(b->half_width*b->relative_density);
            const float total=ia+ib;
            apply_contact(a,b,nx,ny,ia,ib);
            const float correction=depth+0.02f;
            a->x-=nx*correction*ia/total;a->y-=ny*correction*ia/total;
            b->x+=nx*correction*ib/total;b->y+=ny*correction*ib/total;
        }
        for(int i=0;i<count;++i)confine(&bodies[i]);
        if(largest<0.001f)break;
    }
}
void water_physics_set_text_width(WaterPhysics *s,int index,int width)
{
    s->bodies[index].half_width=width*0.5f;
    confine(&s->bodies[index]);
    resolve_bodies(s->bodies,s->body_count);
}
void water_physics_set_body_count(WaterPhysics *s,int count)
{
    if(count<0)count=0;
    if(count>WATER_BODIES)count=WATER_BODIES;
    if(s->dragging>count)water_physics_release(s);
    s->body_count=count;
    resolve_bodies(s->bodies,count);
}

void water_physics_build_text_contact(const uint8_t *alpha,int width,int height,uint8_t *contact)
{
    /* One byte stores the local displacement to the nearest clear pixel. */
    enum { SEARCH=7, SOLID_ALPHA=170 };
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const int index=y*width+x;
        if(alpha[index]<SOLID_ALPHA){
            contact[index]=0;
            continue;
        }
        int best_x=0,best_y=-SEARCH,best_distance=SEARCH*SEARCH+1;
        for(int dy=-SEARCH;dy<=SEARCH;++dy)for(int dx=-SEARCH;dx<=SEARCH;++dx){
            const int d2=dx*dx+dy*dy;
            if(d2>=best_distance)continue;
            const int u=x+dx,v=y+dy;
            if(u>=0&&u<width&&v>=0&&v<height&&alpha[v*width+u]>=SOLID_ALPHA)continue;
            best_distance=d2;
            best_x=dx;
            best_y=dy;
        }
        contact[index]=(uint8_t)(((best_x+8)<<4)|(best_y+8));
    }
}

void water_physics_set_text_contact(WaterPhysics *s,int index,const uint8_t *contact,int width,int height)
{
    s->ink[index].contact=contact;
    s->ink[index].width=width;
    s->ink[index].height=height;
}
int water_physics_grab(WaterPhysics *s,float x,float y)
{
    for(int i=s->body_count-1;i>=0;--i){
        WaterBody *b=&s->bodies[i];const float dx=x-b->x,dy=y-b->y;
        const float lx=dx*cosf(b->angle)+dy*sinf(b->angle),ly=-dx*sinf(b->angle)+dy*cosf(b->angle);
        if(fabsf(lx)>b->half_width||ly<-2*b->half_height||ly>0)continue;
        s->dragging=i+1;water_physics_stop_attract(s);
        if(i==0)s->caption_afloat=0;
        s->grab_x=x;s->grab_y=y;
        s->grab_local_x=lx;s->grab_local_y=ly+b->half_height;
        b->rotating_drop=0;
        b->vx=b->vy=b->angular_velocity=0;b->contacts=0;return 1;
    }
    return 0;
}
void water_physics_drag(WaterPhysics *s,float x,float y)
{
    if(!s->dragging)return;
    WaterBody *b=&s->bodies[s->dragging-1];
    x=clamp(x,1,479);y=clamp(y,1,478);
    const float cs=cosf(b->angle),sn=sinf(b->angle);
    const float grip_x=s->grab_local_x*cs-s->grab_local_y*sn;
    const float grip_y=s->grab_local_x*sn+s->grab_local_y*cs;
    const float inertia=(b->half_width*b->half_width+b->half_height*b->half_height)/3+
        grip_x*grip_x+grip_y*grip_y;
    const float spin=(grip_x*(y-s->grab_y)-grip_y*(x-s->grab_x))/inertia;
    b->angular_velocity=clamp(b->angular_velocity+0.8f*spin,-4,4);
    s->grab_x=x;s->grab_y=y;
    const float tx=x-grip_x-b->half_height*sn,ty=y-grip_y+b->half_height*cs;
    const float dx=tx-b->x,dy=ty-b->y;
    const int steps=(int)ceilf(fmaxf(fabsf(dx),fabsf(dy))/4)+1;
    /* Subdivide large pointer jumps to avoid tunnelling through other text. */
    for(int i=0;i<steps;++i){
        b->vx=clamp(dx*12,-300,300);b->vy=clamp(dy*12,-300,300);
        b->x+=dx/steps;b->y+=dy/steps;confine(b);resolve_bodies(s->bodies,s->body_count);
    }
    b->vx=b->vy=0;
}
void water_physics_release(WaterPhysics *s)
{
    if(s->dragging){
        WaterBody *b=&s->bodies[s->dragging-1];
        b->vx=b->vy=0;
        b->rotating_drop=fabsf(b->angular_velocity)>0.02f||fabsf(b->angle)>0.035f;
    }
    s->dragging=0;
}
static void start_trail(WaterPhysics *s,float x,float y)
{
    const unsigned last=WATER_TRAIL_SAMPLES-1;
    float min_squared=INFINITY,max_squared=0;
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        const float dx=p->x-x,dy=p->y-y;
        const float squared=dx*dx+dy*dy;
        min_squared=fminf(min_squared,squared);
        max_squared=fmaxf(max_squared,squared);
    }
    const float min_distance=sqrtf(min_squared);
    const float scale=last/fmaxf(1,sqrtf(max_squared)-min_distance);
    /* Nearby particles lead; the remaining particles take progressively older targets. */
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        const float dx=p->x-x,dy=p->y-y;
        const float distance=sqrtf(dx*dx+dy*dy);
        s->trail_delay[i]=(uint8_t)clamp((distance-min_distance)*scale+0.5f,0,(float)last);
    }
    for(unsigned i=0;i<WATER_TRAIL_SAMPLES;++i){
        s->trail[i].x=x;
        s->trail[i].y=y;
    }
    s->trail_head=0;
    s->trail_elapsed=0;
}

void water_physics_attract(WaterPhysics *s,float x,float y)
{
    if(s->dragging)return;
    x=clamp(x,4,476);y=clamp(y,4,474);
    if(s->attracting){
        s->stir_dx+=x-s->attract_x;
        s->stir_dy+=y-s->attract_y;
    }else{
        start_trail(s,x,y);
    }
    s->attracting=1;s->attract_x=x;s->attract_y=y;
}

static void record_trail(WaterPhysics *s,float dt)
{
    const float interval=1.0f/40;
    s->trail_elapsed+=dt;
    if(s->trail_elapsed<interval)return;
    s->trail_elapsed-=interval;
    s->trail_head=(s->trail_head+1)%WATER_TRAIL_SAMPLES;
    s->trail[s->trail_head].x=s->attract_x;
    s->trail[s->trail_head].y=s->attract_y;
}
void water_physics_stop_attract(WaterPhysics *s)
{
    s->attracting=0;
    s->stir_dx=s->stir_dy=s->stir_vx=s->stir_vy=0;
}

static void update_stir_velocity(WaterPhysics *s,float seconds)
{
    /* Use the whole frame's pointer movement regardless of how many events arrived. */
    const float max_speed=720;
    float vx=s->stir_dx/seconds,vy=s->stir_dy/seconds;
    const float speed2=vx*vx+vy*vy;
    if(speed2>max_speed*max_speed){
        const float scale=max_speed/sqrtf(speed2);
        vx*=scale;vy*=scale;
    }
    const float blend=1-expf(-seconds/0.065f);
    s->stir_vx+=(vx-s->stir_vx)*blend;
    s->stir_vy+=(vy-s->stir_vy)*blend;
    s->stir_dx=s->stir_dy=0;
}
static void particle_bounds(WaterParticle *p)
{
    p->x=clamp(p->x,4,476);p->y=clamp(p->y,4,474);
}
/* A short-range contact pass complements the longer-range fluid pressure.
   The cell width matches the rendered particle diameter. */
enum { CONTACT_PASSES=2 };
static const float particle_gap=8.5f;

static int contact_cell(float position)
{
    return (int)(position*(1.0f/8.5f));
}

static bool wall_blocks(const WaterParticle *p,float dx,float dy)
{
    return (p->x<=4.01f&&dx<0)||(p->x>=475.99f&&dx>0)||
           (p->y<=4.01f&&dy<0)||(p->y>=473.99f&&dy>0);
}

void water_physics_separate_particles(WaterPhysics *s)
{
    for(int pass=0;pass<CONTACT_PASSES;++pass){
        memset(s->contact_heads,0xff,sizeof s->contact_heads);
        for(int i=0;i<s->count;++i){
            const WaterParticle *p=&s->particles[i];
            const int cell=contact_cell(p->y)*WATER_CONTACT_CELLS+contact_cell(p->x);
            s->next[i]=s->contact_heads[cell];
            s->contact_heads[cell]=(int16_t)i;
        }
        bool touched=false;
        for(int i=0;i<s->count;++i){
            WaterParticle *a=&s->particles[i];
            const int cx=contact_cell(a->x),cy=contact_cell(a->y);
            const int left=cx>0?cx-1:0,right=cx+1<WATER_CONTACT_CELLS?cx+1:cx;
            const int top=cy>0?cy-1:0,bottom=cy+1<WATER_CONTACT_CELLS?cy+1:cy;
            for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x){
                for(int j=s->contact_heads[y*WATER_CONTACT_CELLS+x];j>=0;j=s->next[j]){
                    if(j<=i)continue;
                    WaterParticle *b=&s->particles[j];
                    const float dx=b->x-a->x,dy=b->y-a->y,d2=dx*dx+dy*dy;
                    if(d2>=particle_gap*particle_gap)continue;
                    touched=true;
                    const float d=sqrtf(d2);
                    const float nx=d>0.001f?dx/d:((i^j)&1?1:-1);
                    const float ny=d>0.001f?dy/d:0;
                    const bool pin_a=wall_blocks(a,-nx,-ny),pin_b=wall_blocks(b,nx,ny);
                    const float a_share=pin_a==pin_b?0.5f:pin_a?0:1;
                    const float move=particle_gap-d;
                    a->x-=nx*move*a_share;
                    a->y-=ny*move*a_share;
                    b->x+=nx*move*(1-a_share);
                    b->y+=ny*move*(1-a_share);
                    particle_bounds(a);
                    particle_bounds(b);
                }
            }
        }
        if(!touched)break;
    }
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
    water_physics_separate_particles(s);
}
static void particle_step(WaterPhysics *s,float dt,float gx,float gy,bool tilted)
{
    const float inverse_radius=s->inverse_radius;
    const float radius_squared=1/(inverse_radius*inverse_radius);
    const float attraction_drag=4.0f;
    const float follow=s->attracting?1-expf(-attraction_drag*dt):0;
    const float inverse_dt=1/dt;
    const float force=tilted?0:85*sqrtf(s->energy);
    const float left=sinf(s->time*1.53f)+0.30f*sinf(s->time*0.53f);
    const float right=sinf(s->time*1.17f+2.1f);
    const float drag=expf(-0.025f*dt);
    const bool stirring=s->stir_vx*s->stir_vx+s->stir_vy*s->stir_vy>4;
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];p->ox=p->x;p->oy=p->y;
        /* Broad horizontal paddles move the water mass, rather than firing
           the edge particles upward. Smooth falloff avoids a sharp shear seam. */
        const float l=clamp(1-p->x/160,0,1),r=clamp((p->x-320)/160,0,1);
        const float lw=l*l*(3-2*l),rw=r*r*(3-2*r);
        if(s->attracting){
            /* Softened inverse-square attraction: a = mu*r/(r^2+e^2)^(3/2).
               Outside the 60px core nearby water feels more acceleration;
               the core removes the singularity and SPH keeps a finite blob.
               Integrate linear drag analytically; release keeps momentum. */
            const unsigned delay=s->trail_delay[i];
            const unsigned sample=(s->trail_head+WATER_TRAIL_SAMPLES-delay)%WATER_TRAIL_SAMPLES;
            const float x=delay?s->trail[sample].x:s->attract_x;
            const float y=delay?s->trail[sample].y:s->attract_y;
            const float dx=x-p->x,dy=y-p->y;
            const float softened_squared=dx*dx+dy*dy+60.0f*60.0f;
            const float acceleration_scale=36000000.0f*clamp(s->interaction_scale,0,1)/
                (softened_squared*sqrtf(softened_squared));
            float tx=acceleration_scale*dx/attraction_drag;
            float ty=acceleration_scale*dy/attraction_drag;
            if(stirring&&delay<12){
                /* The front follows the swipe; the tail follows the recorded path. */
                const float radius=110;
                const float weight=fmaxf(0,1-(dx*dx+dy*dy)/(radius*radius));
                const float coupling=1.5f*weight*weight*(1-delay/12.0f)*clamp(s->interaction_scale,0,1);
                tx+=coupling*s->stir_vx;
                ty+=coupling*s->stir_vy;
            }
            p->vx+=(tx-p->vx)*follow;p->vy+=(ty-p->vy)*follow;
        }else{
            p->vx=(p->vx+(gx+force*(left*lw-right*rw))*dt)*drag;
            p->vy=(p->vy+(gy-force*0.08f*(left*lw+right*rw))*dt)*drag;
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
    struct {float sn,cs,x,y,ex,ey;} poses[WATER_BODIES];
    for(int j=0;j<s->body_count;++j){
        const WaterBody *b=&s->bodies[j];
        const float sn=sinf(b->angle),cs=cosf(b->angle);
        const float hw=s->ink[j].width*0.5f,hh=s->ink[j].height*0.5f;
        poses[j].sn=sn;poses[j].cs=cs;
        poses[j].x=b->x+b->half_height*sn;
        poses[j].y=b->y-b->half_height*cs;
        poses[j].ex=hw*fabsf(cs)+hh*fabsf(sn);
        poses[j].ey=hw*fabsf(sn)+hh*fabsf(cs);
    }
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];
        if(p->wake>0)p->wake=fmaxf(0,p->wake-2.6f*dt);
        for(int j=0;j<s->body_count;++j){
            if(!s->ink[j].contact)continue;
            const WaterBody *b=&s->bodies[j];
            const int width=s->ink[j].width,height=s->ink[j].height;
            const float dx=p->x-poses[j].x,dy=p->y-poses[j].y;
            if(fabsf(dx)>poses[j].ex||fabsf(dy)>poses[j].ey)continue;
            const float sn=poses[j].sn,cs=poses[j].cs;
            const float u=dx*cs+dy*sn+width*0.5f;
            const float v=-dx*sn+dy*cs+height*0.5f;
            if(u<0||u>=width||v<0||v>=height)continue;
            const uint8_t contact=s->ink[j].contact[(int)v*width+(int)u];
            if(!contact)continue;
            const float mx=(int)(contact>>4)-8,my=(int)(contact&15)-8;
            const float scale=fminf(1,155*dt/sqrtf(mx*mx+my*my));
            p->x+=(mx*cs-my*sn)*scale;
            p->y+=(mx*sn+my*cs)*scale;
            const float speed=fabsf(p->vx-b->vx)+fabsf(p->vy-b->vy);
            p->wake=fmaxf(p->wake,clamp((speed-20)/105,0,1));
        }
        particle_bounds(p);
    }
    water_physics_separate_particles(s);
    for(int i=0;i<s->count;++i){
        WaterParticle *p=&s->particles[i];
        p->vx=clamp((p->x-p->ox)*inverse_dt,-450,450);p->vy=clamp((p->y-p->oy)*inverse_dt,-450,450);
    }
    if(!tilted)surface(s,dt);
}
static void integrate_body(WaterBody *b,float dt,float angle_limit)
{
    const float previous=b->angle;
    b->angle+=b->angular_velocity*dt;
    if(fabsf(b->angle)>angle_limit){b->angle=copysignf(angle_limit,b->angle);b->angular_velocity=0;}
    b->x+=b->vx*dt+b->half_height*(sinf(previous)-sinf(b->angle));
    b->y+=b->vy*dt+b->half_height*(cosf(b->angle)-cosf(previous));
    confine(b);
}

static void body_step(WaterPhysics *s,int index,float dt)
{
    WaterBody *b=&s->bodies[index];
    if(s->dragging==index+1){
        /* While held, gravity acts at the centre about the off-centre grip. */
        const float sn=sinf(b->angle),cs=cosf(b->angle);
        const float arm=s->grab_local_x*cs-s->grab_local_y*sn;
        const float grip2=s->grab_local_x*s->grab_local_x+s->grab_local_y*s->grab_local_y;
        const float inertia=(b->half_width*b->half_width+b->half_height*b->half_height)/3+grip2;
        const float wet=clamp((b->y-water_height(s,b->x))/(2*b->half_height),0,1);
        const float gravity=150*(1-wet/b->relative_density);
        b->angular_velocity+=(-gravity*arm/inertia-(2+4*wet)*b->angular_velocity)*dt;
        const float next=b->angle+b->angular_velocity*dt;
        b->angle=clamp(next,-1.05f,1.05f);
        if(next!=b->angle)b->angular_velocity=0;
        const float ds=sinf(b->angle)-sn,dc=cosf(b->angle)-cs;
        b->x-=s->grab_local_x*dc-(s->grab_local_y-b->half_height)*ds;
        b->y-=s->grab_local_x*ds+(s->grab_local_y-b->half_height)*dc;
        confine(b);
        b->contacts=0;
        return;
    }
    float ax=0,ay=150,torque=0,submerged=0;b->contacts=0;
    const float cs=cosf(b->angle),sn=sinf(b->angle);
    const float lift_per_sample=150/(13*b->relative_density);
    const float water_drag=12.0f;
    for(int i=0;i<13;++i){
        const float offset=(i-6)*(b->half_width/6),px=b->x+offset*cs;
        const float bottom=b->y+offset*sn;
        const float fraction=clamp((bottom-water_height(s,px))/(2*b->half_height*cs),0,1);
        if(fraction<=0)continue;
        /* Lower density means more lift per unit mass at the same depth. */
        const float lift=lift_per_sample*fraction;
        const float relative=b->vy+offset*cs*b->angular_velocity-sample(s->surface_velocity,px);
        const float resistance=water_drag*fraction*relative/13;
        ay-=lift+resistance;torque-=(lift+resistance)*offset/((b->half_width*b->half_width+b->half_height*b->half_height)/3);
        submerged+=fraction/13;++b->contacts;
    }
    const float waterline=water_height(s,b->x);
    if(index==0){
        /* Follow a trimmed mean across the caption, so an isolated crest or
           trough cannot pull the whole caption up or down in one step. */
        const float span=b->half_width*0.65f;
        float sum=0,low=480,high=0;
        for(int i=-2;i<=2;++i){
            const float height=water_height(s,b->x+span*i*0.5f);
            sum+=height;
            low=fminf(low,height);
            high=fmaxf(high,height);
        }
        const float local=(sum-low-high)/3;
        const float slope_speed=clamp((local-s->caption_waterline)*10,-88,88);
        s->caption_waterline+=slope_speed*dt;
        if(submerged>0)s->caption_afloat=1;
        if(s->caption_afloat){
            const float target=fminf(470,s->caption_waterline+b->half_height*cs);
            const float target_vy=clamp((target-b->y)*8+0.65f*slope_speed,-96,96);
            ay=clamp((target_vy-b->vy)*12,-340,340);
        }
    }else if(submerged>0){
        const float depth=index==1?0.5f:0.77f;
        const float lowest_edge=index==2?438.0f:470.0f;
        const float target=fminf(lowest_edge,waterline+(478-waterline)*depth+b->half_height*cs);
        const float blend=fminf(1,submerged*2);
        const float track=clamp((target-b->y)*7.5f,-500,500)-5.5f*b->vy;
        ay+=(track-ay)*blend;
    }
    float current=0,current_weight=0;
    const float sample_y=index==0?waterline+22:b->y;
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        if(fabsf(p->x-b->x)<b->half_width+18&&fabsf(p->y-sample_y)<48&&p->density>1){
            current+=p->vx;
            current_weight+=1;
        }
    }
    if(current_weight>0)current/=current_weight;
    float target_angle=0,angle_limit=0.12f;
    float coupling=submerged;
    if(index==0){
        const float span=fmaxf(16,b->half_width*0.75f);
        const float left=fmaxf(0,b->x-span),right=fminf(479,b->x+span);
        const float left_height=(water_height(s,left)+water_height(s,(left+b->x)*0.5f))*0.5f;
        const float right_height=(water_height(s,right)+water_height(s,(right+b->x)*0.5f))*0.5f;
        coupling=clamp(1-(fminf(left_height,right_height)-b->y)/78,0,1);
        angle_limit=0.26f;
        target_angle=clamp(atan2f(right_height-left_height,(right-left)*0.75f),-angle_limit,angle_limit)*coupling;
    }
    const float sway=42*sqrtf(s->energy/10)*sinf(s->time*1.55f+0.9f*index);
    const float target_vx=clamp(current*0.75f+sway,-105,105);
    ax+=(target_vx-b->vx)*2.4f*coupling-b->vx*0.03f;
    /* After a contact, ease from a weak righting moment back to the usual
       buoyancy pose. Submersion damps the residual rotation. */
    if(b->rotating_drop&&submerged>0.08f){
        b->rotating_drop=0;
        b->impact_time=fmaxf(b->impact_time,0.60f);
    }
    const float impact=clamp(b->impact_time/0.30f,0,1);
    if(b->rotating_drop)torque-=0.4f*b->angular_velocity;
    else torque+=(target_angle-b->angle)*(85-77*impact)-
             b->angular_velocity*(16-13.5f*impact+4*submerged);
    b->impact_time=fmaxf(0,b->impact_time-dt);
    b->vx+=ax*dt;b->vy+=ay*dt;b->angular_velocity+=torque*dt;
    if(index==0&&s->caption_afloat)b->vy=clamp(b->vy,-108,108);
    if(impact>0||b->rotating_drop||fabsf(b->angle)>angle_limit)angle_limit=1.05f;
    integrate_body(b,dt,angle_limit);
}

static void tilted_body_step(WaterPhysics *s,WaterBody *b,float dt,float gx,float gy)
{
    /* Estimate immersion using the fluid beside the moving caption. During
       the flip the water has an arbitrary gravity direction. */
    const ContactPoint center=body_center(b);
    const float sn=sinf(b->angle),cs=cosf(b->angle);
    const float hw=b->half_width+12,hh=b->half_height+20;
    float count=0,flow_x=0,flow_y=0,offset_x=0,offset_y=0;
    for(int i=0;i<s->count;++i){
        const WaterParticle *p=&s->particles[i];
        const float dx=p->x-center.x,dy=p->y-center.y;
        if(fabsf(dx)>hw+hh||fabsf(dy)>hw+hh)continue;
        if(fabsf(dx*cs+dy*sn)>hw||fabsf(-dx*sn+dy*cs)>hh)continue;
        count+=1;
        flow_x+=p->vx;flow_y+=p->vy;offset_x+=dx;offset_y+=dy;
    }
    const float wet=count/fmaxf(1,4*hw*hh*s->count/(480*290.0f));
    const float displaced=fminf(1,wet);
    const float lift=0.44f*displaced/b->relative_density;
    const float flow=1/fmaxf(1,count);
    b->vx=clamp(b->vx+dt*(gx*(0.44f-lift)+(flow_x*flow-b->vx)*2.8f*displaced),-390,390);
    b->vy=clamp(b->vy+dt*(gy*(0.44f-lift)+(flow_y*flow-b->vy)*2.8f*displaced),-390,390);
    const float inertia=(b->half_width*b->half_width+b->half_height*b->half_height)/3;
    const float torque=(offset_y*gx-offset_x*gy)*lift*flow/inertia;
    b->angular_velocity=clamp(b->angular_velocity+dt*(torque-3*b->angular_velocity-1.8f*b->angle),-4,4);
    integrate_body(b,dt,1.05f);
}

static void advance(WaterPhysics *s,float seconds,float strength,float gx,float gy,bool tilted)
{
    strength=clamp(strength,0,WATER_WAVE_MAX);
    if(s->attracting&&seconds>0.000001f)update_stir_velocity(s,seconds);
    while(seconds>0.000001f){
        const float dt=fminf(seconds,1.0f/120);
        s->energy+=(strength-s->energy)*fminf(1,dt*3);
        s->amplitude=90*sqrtf(s->energy);
        s->phase+=dt;s->time+=dt;
        s->pressure_scale=fminf(1,s->pressure_scale+dt*0.8f);
        if(s->attracting)record_trail(s,dt);
        particle_step(s,dt,gx,gy,tilted);
        for(int i=0;i<s->body_count;++i){
            if(tilted)tilted_body_step(s,&s->bodies[i],dt,gx,gy);
            else body_step(s,i,dt);
        }
        resolve_bodies(s->bodies,s->body_count);
        seconds-=dt;
    }
}

void water_physics_step(WaterPhysics *s,float seconds,float strength)
{
    advance(s,seconds,strength,0,360,false);
}

void water_physics_step_tilt(WaterPhysics *s,float seconds,float gx,float gy)
{
    advance(s,seconds,0,gx,gy,true);
}

void water_physics_end_tilt(WaterPhysics *s)
{
    /* Rebuild the upright water line before deciding whether a caption is wet. */
    surface(s,0);
    memset(s->surface_velocity,0,sizeof s->surface_velocity);
    s->caption_afloat=0;
    s->caption_waterline=water_height(s,s->bodies[0].x);
    for(int i=0;i<s->body_count;++i){
        WaterBody *b=&s->bodies[i];
        b->rotating_drop=fabsf(b->angular_velocity)>0.02f||fabsf(b->angle)>0.035f;
    }
}
