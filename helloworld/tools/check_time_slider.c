#include "water_time_slider.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    WaterTimeSlider s={0};const int64_t real_now=1796007600;
    CHECK(water_time_slider_thumb_x(&s)==240&&water_time_slider_now(&s,real_now)==real_now);
    CHECK(!water_time_slider_pointer(&s,28,449,true,true));
    CHECK(!water_time_slider_pointer(&s,451,449,true,true));
    CHECK(!water_time_slider_pointer(&s,240,300,true,true));
    CHECK(!water_time_slider_pointer(&s,240,449,true,false)); /* No capture by an existing water drag. */
    CHECK(water_time_slider_pointer(&s,240,449,true,true)&&s.dragging);
    CHECK(water_time_slider_pointer(&s,84,449,true,false));
    CHECK(s.offset_seconds==-43200&&water_time_slider_thumb_x(&s)==84);
    CHECK(water_time_slider_now(&s,real_now)==real_now-43200);
    CHECK(water_time_slider_pointer(&s,-200,100,true,false)&&s.offset_seconds==-43200);
    CHECK(water_time_slider_pointer(&s,84,449,false,false));
    CHECK(!s.dragging&&s.returning&&s.offset_seconds==-43200); /* No immediate snap. */
    CHECK(fabsf(s.return_duration-2.3f)<0.001f);
    CHECK(water_time_slider_step(&s,1.15f));
    CHECK(fabsf(s.offset_seconds+21600)<0.01f&&fabsf(water_time_slider_thumb_x(&s)-162)<0.01f);
    CHECK(water_time_slider_now(&s,real_now)==real_now-21600);
    CHECK(water_time_slider_step(&s,1.15f)&&!s.returning&&s.offset_seconds==0);
    CHECK(s.center_flash==1);
    CHECK(!water_time_slider_step(&s,0.18f)&&s.center_flash>0&&s.center_flash<1);
    CHECK(!water_time_slider_step(&s,0.20f)&&s.center_flash==0);
    CHECK(water_time_slider_pointer(&s,396,449,true,true)&&s.offset_seconds==43200);
    CHECK(water_time_slider_now(&s,real_now)==real_now+43200);
    water_time_slider_pointer(&s,396,449,false,false);
    float previous=s.offset_seconds;
    for(int i=0;i<40;++i){
        water_time_slider_step(&s,0.02f);
        CHECK(s.offset_seconds>=0&&s.offset_seconds<=previous);
        const float from_thumb=(water_time_slider_thumb_x(&s)-240)/156*43200;
        CHECK(fabsf(from_thumb-s.offset_seconds)<0.05f);
        CHECK(llabs(water_time_slider_now(&s,real_now)-real_now-(int64_t)lroundf(from_thumb))<=1);
        previous=s.offset_seconds;
    }
    CHECK(water_time_slider_pointer(&s,300,449,true,true)&&!s.returning);
    const float held=s.offset_seconds;CHECK(!water_time_slider_step(&s,4)&&s.offset_seconds==held);
    water_time_slider_pointer(&s,300,449,false,false);
    CHECK(s.return_duration>1.0f&&s.return_duration<1.1f);
    water_time_slider_step(&s,4);
    CHECK(s.offset_seconds==0&&water_time_slider_thumb_x(&s)==240);
    CHECK(water_time_slider_pointer(&s,200,449,true,true));
    s.center_flash=0;
    CHECK(water_time_slider_pointer(&s,240,449,true,false)&&s.center_flash==1);
    WaterTimeSlider motion={0};
    CHECK(water_time_slider_pointer(&motion,195,449,true,true));
    water_time_slider_step(&motion,0.02f);
    CHECK(motion.thumb_speed==0);
    water_time_slider_pointer(&motion,199,449,true,false);
    water_time_slider_step(&motion,0.02f);
    const float slow=motion.thumb_speed;
    CHECK(slow>0);
    water_time_slider_pointer(&motion,269,449,true,false);
    water_time_slider_step(&motion,0.02f);
    CHECK(motion.thumb_speed>slow*3);
    water_time_slider_pointer(&motion,195,449,true,false);
    water_time_slider_step(&motion,0.08f);
    CHECK(motion.thumb_speed<0);
    const float pulled=fabsf(motion.thumb_speed);
    water_time_slider_step(&motion,0.08f);
    CHECK(fabsf(motion.thumb_speed)>pulled*0.45f&&fabsf(motion.thumb_speed)<pulled);
    water_time_slider_step(&motion,0.6f);
    CHECK(motion.thumb_speed==0);
    water_time_slider_pointer(&motion,195,449,false,false);
    CHECK(water_time_slider_step(&motion,0.15f)&&motion.thumb_speed>0);
    CHECK(water_time_slider_step(&motion,1)&&motion.offset_seconds==0);
    CHECK(!water_time_slider_step(&motion,0.7f)&&motion.thumb_speed==0);
    puts("PASS: slider capture/bounds, +/-12h, distance-based smooth return, re-grab, exact thumb-to-time mapping");return 0;
}
