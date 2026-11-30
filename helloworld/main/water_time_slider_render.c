#include "water_time_slider.h"
#include "water_settings.h"
#include <math.h>
#include <stdio.h>
static void pixel(uint16_t *frame,int x,int y,uint16_t color)
{
    if((unsigned)x<480&&(unsigned)y<480)frame[y*480+x]=color;
}
static void scale_label(uint16_t *frame,int center,const char *text)
{
    /* Keep small footer labels readable over both water and reflections. */
    const int x=center-30,y=462;
    water_text_draw_center(frame,x-1,y,60,text,16,0x0000);
    water_text_draw_center(frame,x+1,y,60,text,16,0x0000);
    water_text_draw_center(frame,x,y-1,60,text,16,0x0000);
    water_text_draw_center(frame,x,y+1,60,text,16,0x0000);
    water_text_draw_center(frame,x,y,60,text,16,0xffff);
}
void water_time_slider_render(uint16_t *frame,const WaterTimeSlider *s)
{
    const int thumb=(int)lroundf(water_time_slider_thumb_x(s)),cy=WATER_TIME_SLIDER_Y;
    for(int y=-4;y<=4;++y)for(int x=84;x<=396;++x)pixel(frame,x,cy+y,0x0863);
    for(int x=84;x<=396;++x){
        const bool selected=(x>=240&&x<=thumb)||(x<=240&&x>=thumb);
        for(int y=-1;y<=1;++y)pixel(frame,x,cy+y,selected?0x7dff:0x7bef);
    }
    for(int i=0;i<=4;++i){const int x=84+i*78;for(int y=-5;y<=5;++y)pixel(frame,x,cy+y,0x9cf3);}
    for(int y=-13;y<=13;++y)for(int x=-13;x<=13;++x){
        const int r=x*x+y*y;if(r>169)continue;
        pixel(frame,thumb+x,cy+y,r>121?0x192a:s->dragging?0xafff:0xffff);
    }
    char text[64];const int minutes=(int)lroundf(fabsf(s->offset_seconds)/60);
    if(!minutes)snprintf(text,sizeof text,"실시간");
    else snprintf(text,sizeof text,"미리보기 %c%d:%02d",s->offset_seconds<0?'-':'+',minutes/60,minutes%60);
    water_text_draw_center(frame,140,412,200,text,14,0xffff);
    scale_label(frame,84,"-12h");
    scale_label(frame,240,"0");
    scale_label(frame,396,"+12h");
}
