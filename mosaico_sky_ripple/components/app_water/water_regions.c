// SPDX-License-Identifier: Apache-2.0
#include "water_regions.h"

#include "water_regions_data.inc"

const unsigned water_regions_count = sizeof(water_regions) / sizeof(water_regions[0]);
const unsigned water_region_rings_count = sizeof(water_region_rings) / sizeof(water_region_rings[0]);

static int limit(int x, int low, int high)
{
    return x < low ? low : x > high ? high : x;
}

void water_location_clamp(water_location_t *location)
{
    location->lon = limit(location->lon, WATER_LON_MIN, WATER_LON_MAX);
    location->lat = limit(location->lat, WATER_LAT_MIN, WATER_LAT_MAX);
}

static bool contains(const water_region_ring_t *ring, int x, int y)
{
    if (x < ring->west * 10 || x > ring->east * 10 ||
            y < ring->south * 10 || y > ring->north * 10) {
        return false;
    }
    const water_region_point_t *points = water_region_points + ring->start;
    bool inside = false;
    for (unsigned i = 0, j = ring->count - 1; i < ring->count; j = i++) {
        const int x1 = points[j].lon * 10, y1 = points[j].lat * 10;
        const int x2 = points[i].lon * 10, y2 = points[i].lat * 10;
        if ((y1 > y) != (y2 > y)) {
            const int64_t cross = (int64_t)(x2 - x1) * (y - y1) - (int64_t)(x - x1) * (y2 - y1);
            if ((cross > 0) == (y2 > y1)) {
                inside = !inside;
            }
        }
    }
    return inside;
}

const water_region_t *water_region_at(water_location_t location)
{
    const int x = location.lon - 124 * WATER_LOCATION_SCALE;
    const int y = location.lat - 32 * WATER_LOCATION_SCALE;
    for (unsigned i = 0; i < water_regions_count; ++i) {
        const water_region_t *region = &water_regions[i];
        for (unsigned j = 0; j < region->ring_count; ++j) {
            if (contains(&water_region_rings[region->first_ring + j], x, y)) {
                return region;
            }
        }
    }
    return NULL;
}
