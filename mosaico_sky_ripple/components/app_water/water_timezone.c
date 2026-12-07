/* SPDX-License-Identifier: Apache-2.0 */
#include "water_timezone.h"
#include <stddef.h>
#include <string.h>

typedef struct {
    uint32_t first;
    uint16_t count;
    uint8_t initial_offset;
} timezone_table_t;

typedef struct {
    const char *name;
    uint16_t table;
} timezone_name_t;

#include "water_timezone_data.inc"

bool water_timezone_offset(const char *iana, int64_t unix_seconds, int32_t *offset_seconds)
{
    const int64_t start = INT64_C(946684800);
    const int64_t end = INT64_C(4102444800);
    if (!iana || !offset_seconds || unix_seconds < start || unix_seconds >= end) {
        return false;
    }
    size_t lo = 0, hi = sizeof(timezone_names) / sizeof(timezone_names[0]);
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int comparison = strcmp(iana, timezone_names[mid].name);
        if (comparison < 0) {
            hi = mid;
        } else if (comparison > 0) {
            lo = mid + 1;
        } else {
            const timezone_table_t *table = &timezone_tables[timezone_names[mid].table];
            const uint32_t since_start = (uint32_t)(unix_seconds - start);
            size_t first = 0, last = table->count;
            /* Upper bound: the new offset applies at the transition second. */
            while (first < last) {
                const size_t pivot = first + (last - first) / 2;
                if (timezone_transitions[table->first + pivot] <= since_start) {
                    first = pivot + 1;
                } else {
                    last = pivot;
                }
            }
            const uint8_t index = first == 0 ? table->initial_offset :
                                  timezone_transition_offsets[table->first + first - 1];
            *offset_seconds = timezone_offsets[index];
            return true;
        }
    }
    return false;
}
