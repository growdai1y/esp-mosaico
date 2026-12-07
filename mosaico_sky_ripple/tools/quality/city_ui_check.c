// SPDX-License-Identifier: Apache-2.0
#include "water_region_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)

static void tap(water_region_ui_t *view, int x, int y)
{
    water_city_t selected;
    water_region_ui_pointer(view,x,y,true,true,&selected);
    water_region_ui_pointer(view,x,y,false,false,&selected);
}

static void type(water_region_ui_t *view, const char *text)
{
    static const char *rows[] = {"qwertyuiop","asdfghjkl","zxcvbnm"};
    for (;*text;++text) {
        if (*text==' ') { tap(view,190,420); continue; }
        for (int r=0;r<3;++r) {
            const char *at=strchr(rows[r],*text);
            if (at) tap(view,16+22*(10-(int)strlen(rows[r]))+45*(int)(at-rows[r])+20,228+62*r);
        }
    }
}

static water_city_search_t provider;
static void read_search(water_city_search_t *out) { *out=provider; }

int main(void)
{
    water_region_ui_t view = {0};
    water_city_t current={.name="Seoul",.timezone="Asia/Seoul"}, selected;
    char query[WATER_CITY_QUERY_BYTES];
    /* Home text must not cover the sky with a panel or dark gradient. */
    static uint16_t frame[480*480];
    for (unsigned i=0;i<480*480;++i) frame[i]=0x5b9f;
    esp_gsp_canvas_surface_t surface={.pixels=frame,.width=480,.height=480,.stride_bytes=960};
    water_region_ui_draw_home((water_datetime_t){.year=2026,.month=12,.day=5,.hour=12},
        &current,32400,NULL,false,false,&surface);
    CHECK(frame[100*480+200]==0x5b9f);
    CHECK(frame[250*480+200]==0x5b9f);
    /* Partial repaint boundaries must reproduce the complete home overlay. */
    static uint16_t split[480*480];
    for (unsigned i=0;i<480*480;++i) frame[i]=split[i]=0x5b9f;
    const water_weather_t weather={.code=0,.temperature_tenths=123,.wind_tenths=32,.wind_degrees=270};
    const water_datetime_t date={.year=2026,.month=12,.day=5,.hour=12};
    water_region_ui_draw_home(date,&current,32400,&weather,false,true,&surface);
    esp_gsp_canvas_surface_t upper=surface,lower=surface;
    upper.pixels=split; upper.height=422;
    lower.pixels=split+422*480;lower.y=422;lower.height=58;
    water_region_ui_draw_home(date,&current,32400,&weather,false,true,&upper);
    water_region_ui_draw_home(date,&current,32400,&weather,false,true,&lower);
    CHECK(!memcmp(frame,split,sizeof frame));
    water_region_ui_open(&view,&current);
    /* Search results must never share the editable keyboard screen. */
    type(&view,"new york");
    water_region_ui_query(&view,query);
    CHECK(!strcmp(query,"new york"));
    tap(&view,380,420);
    CHECK(view.submit && view.response.state==WATER_SEARCH_BUSY);
    /* Returning from results edits the same query instead of dismissing. */
    tap(&view,48,42);
    CHECK(view.open);
    water_region_ui_query(&view,query);
    CHECK(!strcmp(query,"new york"));
    tap(&view,380,420);
    CHECK(view.submit && view.response.state==WATER_SEARCH_BUSY);
    view.submit=false; /* Request already dispatched to the external provider. */
    app_water_weather_options_t options={.search_read=read_search};
    provider=(water_city_search_t){.request=view.request-1,.state=WATER_SEARCH_READY};
    water_region_ui_poll(&view,&options);
    CHECK(view.response.state==WATER_SEARCH_BUSY); /* Ignore old-query reply. */
    provider=(water_city_search_t){.request=view.request,.state=WATER_SEARCH_OFFLINE};
    water_region_ui_poll(&view,&options);
    CHECK(view.response.state==WATER_SEARCH_OFFLINE);
    provider=(water_city_search_t){.request=view.request,.state=WATER_SEARCH_READY,.count=1,
        .cities={{.name="New York",.country="United States",.timezone="America/New_York",.location={407128,-740060}}}};
    water_region_ui_poll(&view,&options);
    CHECK(view.response.state==WATER_SEARCH_READY && view.response.count==1);
    CHECK(water_region_ui_pointer(&view,100,210,true,true,&selected));
    CHECK(!view.open && !strcmp(selected.name,"New York") && selected.location.lon<0);
    water_region_ui_open(&view,&current);
    type(&view,"york");
    tap(&view,380,420);
    view.submit=false;
    provider=(water_city_search_t){.request=view.request,.state=WATER_SEARCH_READY,.count=3,
        .cities={{.name="York A"},{.name="York B"},{.name="York C"}}};
    water_region_ui_poll(&view,&options);
    /* The gap between result cards must not select a city. */
    CHECK(!water_region_ui_pointer(&view,100,258,true,true,&selected));
    CHECK(view.open);
    tap(&view,380,420); /* Second page, containing only the third city. */
    CHECK(!water_region_ui_pointer(&view,100,320,true,true,&selected));
    CHECK(view.open);
    CHECK(water_region_ui_pointer(&view,100,210,true,true,&selected));
    CHECK(!strcmp(selected.name,"York C"));
    water_region_ui_open(&view,&current);
    tap(&view,40,420); /* KO keyboard. */
    type(&view,"tjdnftl");
    water_region_ui_query(&view,query);
    CHECK(!strcmp(query,"서울시"));
    tap(&view,285,420); /* Delete the final jamo. */
    water_region_ui_query(&view,query);
    CHECK(!strcmp(query,"서울ㅅ"));
    tap(&view,40,420); /* Commit Korean before changing to English. */
    type(&view," city");
    water_region_ui_query(&view,query);
    CHECK(!strcmp(query,"서울ㅅ city"));
    tap(&view,48,42);
    CHECK(!view.open && !strcmp(current.name,"Seoul"));
    puts("PASS: English/Korean keyboard, composition/backspace, city selection, pagination, card gaps, edit/back, cancel");
}
