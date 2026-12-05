/* SPDX-License-Identifier: Apache-2.0 */
#include "water_timezone.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static void expect(const char *zone, int64_t when, int32_t expected)
{
    int32_t offset = INT32_MIN;
    if (!water_timezone_offset(zone, when, &offset) || offset != expected) {
        fprintf(stderr, "FAIL %s at %" PRId64 ": got %" PRId32 ", want %" PRId32 "\n",
                zone, when, offset, expected);
        exit(1);
    }
}

static void reject(const char *zone, int64_t when)
{
    int32_t offset = 123;
    if (water_timezone_offset(zone, when, &offset) || offset != 123) {
        fprintf(stderr, "FAIL invalid timezone/date accepted or output changed\n");
        exit(1);
    }
}

int main(void)
{
    /* A constant-offset implementation fails winter/summer and exact boundaries. */
    expect("America/New_York", INT64_C(1704067200), -18000); /* 2024-01-01 UTC */
    expect("America/New_York", INT64_C(1719792000), -14400); /* 2024-07-01 UTC */
    expect("America/New_York", INT64_C(1710053999), -18000);
    expect("America/New_York", INT64_C(1710054000), -14400); /* spring forward */
    expect("America/New_York", INT64_C(1730613599), -14400);
    expect("America/New_York", INT64_C(1730613600), -18000); /* fall back */
    expect("Asia/Seoul", INT64_C(1704067200), 32400);
    expect("Asia/Kathmandu", INT64_C(1704067200), 20700);
    expect("Australia/Adelaide", INT64_C(1704067200), 37800);
    expect("Australia/Adelaide", INT64_C(1719792000), 34200);
    expect("Australia/Lord_Howe", INT64_C(1704067200), 39600);
    expect("Australia/Lord_Howe", INT64_C(1719792000), 37800);
    expect("Pacific/Chatham", INT64_C(1704067200), 49500);
    expect("Etc/GMT+5", INT64_C(1704067200), -18000);
    expect("US/Eastern", INT64_C(1719792000), -14400); /* legacy IANA alias */
    expect("UTC", INT64_C(946684800), 0); /* supported lower bound */
    expect("Etc/UTC", INT64_C(4102444799), 0); /* 2099-12-31 23:59:59 */
    expect("America/New_York", INT64_C(4099766400), -18000); /* 2099-12-01 */
    reject("UTC", -1);
    reject("UTC", INT64_C(946684799));
    reject("UTC", INT64_C(4102444800));
    reject("UTC", INT64_MAX);
    reject("No/Such_Zone", INT64_C(1704067200));
    reject("", INT64_C(1704067200));
    reject(NULL, INT64_C(1704067200));
    if (water_timezone_offset("UTC", INT64_C(1704067200), NULL)) return 1;
    puts("PASS: global timezone offsets, DST boundaries, fractional offsets, aliases and date bounds");
    return 0;
}
