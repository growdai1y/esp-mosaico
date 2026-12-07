// SPDX-License-Identifier: Apache-2.0
#include "water_clock.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
int main(void)
{
    water_clock_t clock = {0};
    /* 2026-01-01 00:30 UTC, previous calendar day in New York. */
    CHECK(water_clock_sync(&clock,1767227400,0));
    const int64_t instant=water_clock_now(&clock,0);
    int32_t offset;
    water_datetime_t seoul=water_clock_date_in_zone(instant,"Asia/Seoul",&offset);
    CHECK(seoul.year==2026 && seoul.month==1 && seoul.day==1 && seoul.hour==9 && seoul.minute==30 && offset==32400);
    water_datetime_t ny=water_clock_date_in_zone(instant,"America/New_York",&offset);
    CHECK(ny.year==2025 && ny.month==12 && ny.day==31 && ny.hour==19 && ny.minute==30 && offset==-18000);
    CHECK(water_clock_now(&clock,0)==instant); /* City changes must not alter absolute time. */
    CHECK(water_clock_sync(&clock,1772953199,0)); /* NY spring-forward, 2026-03-08. */
    ny=water_clock_date_in_zone(water_clock_now(&clock,0),"America/New_York",&offset);
    CHECK(ny.hour==1 && ny.minute==59 && ny.second==59);
    ny=water_clock_date_in_zone(water_clock_now(&clock,1000),"America/New_York",&offset);
    CHECK(ny.hour==3 && ny.minute==0 && ny.second==0 && offset==-14400);
    puts("PASS: city local dates, year rollover, exact DST jump, stable absolute clock");
}
