#pragma once

#include <stdint.h>

static inline uint16_t water_control_rgb(unsigned r,unsigned g,unsigned b)
{
    return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));
}

static inline uint16_t water_control_blend(uint16_t under,uint16_t over,unsigned alpha)
{
    const unsigned inverse=255-alpha;
    const unsigned r=((under>>11)*inverse+(over>>11)*alpha+127)/255;
    const unsigned g=(((under>>5)&63)*inverse+((over>>5)&63)*alpha+127)/255;
    const unsigned b=((under&31)*inverse+(over&31)*alpha+127)/255;
    return (uint16_t)((r<<11)|(g<<5)|b);
}
