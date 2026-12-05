// SPDX-License-Identifier: Apache-2.0
#include "water_places_parse.h"
#include "water_places_aliases.h"
#include "../components/app_water/water_timezone.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define JSMN_STATIC
#define JSMN_STRICT
#include "vendor/jsmn/jsmn.h"

bool water_places_accept(unsigned completed, unsigned latest)
{
    return completed == latest;
}
bool water_places_url(const char *query, char *url, size_t capacity)
{
    if (!query || !url || !capacity) {
        return false;
    }
    size_t n = strlen(query);
    if (!n || n >= WATER_CITY_QUERY_BYTES) {
        return false;
    }
    char clean[WATER_CITY_QUERY_BYTES];
    while (n && isspace((unsigned char)*query)) {
        query++;
        n--;
    }
    while (n && isspace((unsigned char)query[n - 1])) {
        n--;
    }
    if (!n) {
        return false;
    }
    memcpy(clean, query, n);
    clean[n] = 0;
    query = clean;
    for (size_t i = 0; i < WATER_PLACES_ALIAS_COUNT; ++i) {
        if (!strcmp(query, water_places_aliases[i].korean)) {
            query = water_places_aliases[i].english;
            break;
        }
    }
    if (strlen(query) >= WATER_CITY_QUERY_BYTES) {
        return false;
    }
    char encoded[WATER_CITY_QUERY_BYTES * 3];
    size_t pos = 0;
    for (const unsigned char *p = (const unsigned char *)query; *p; p++) {
        if (*p < 32 || *p == 127) {
            return false;
        }
        if ((isalnum(*p) && *p < 128) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            encoded[pos++] = (char) * p;
        } else {
            snprintf(encoded + pos, 4, "%%%02X", *p);
            pos += 3;
        }
    }
    encoded[pos] = 0;
    int size = snprintf(url, capacity, "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=6&language=en&format=json", encoded);
    return size > 0 && (size_t)size < capacity;
}
static int field(const char *j, jsmntok_t *t, int count, int obj, const char *key)
{
    if (obj < 0 || t[obj].type != JSMN_OBJECT) {
        return -1;
    }
    for (int i = obj + 1; i + 1 < count && t[i].start < t[obj].end;) {
        int k = i++;
        int val = i++;
        if (t[k].type != JSMN_STRING) {
            return -1;
        }
        if ((size_t)(t[k].end - t[k].start) == strlen(key) && !memcmp(j + t[k].start, key, strlen(key))) {
            return val;
        }
        while (i < count && t[i].start < t[val].end) {
            i++;
        }
    }
    return -1;
}
static int hex4(const char *p)
{
    int r = 0;
    for (int i = 0; i < 4; i++) {
        int c = (unsigned char)p[i];
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0) {
            return -1;
        }
        r = r * 16 + v;
    }
    return r;
}
static bool string(const char *j, jsmntok_t *t, int index, char *out, size_t cap)
{
    if (index < 0 || t[index].type != JSMN_STRING) {
        return false;
    }
    size_t o = 0;
    for (int p = t[index].start; p < t[index].end; p++) {
        unsigned c = (unsigned char)j[p];
        if (c == '\\') {
            if (++p >= t[index].end) {
                return false;
            }
            c = (unsigned char)j[p];
            if (c == 'u') {
                if (p + 4 >= t[index].end) {
                    return false;
                }
                int h = hex4(j + p + 1);
                if (h < 0) {
                    return false;
                }
                p += 4;
                c = (unsigned)h;
                if (c >= 0xd800 && c <= 0xdbff) {
                    if (p + 6 >= t[index].end || j[p + 1] != '\\' || j[p + 2] != 'u') {
                        return false;
                    }
                    int l = hex4(j + p + 3);
                    if (l < 0xdc00 || l > 0xdfff) {
                        return false;
                    }
                    c = 0x10000 + ((c - 0xd800) << 10) + (l - 0xdc00);
                    p += 6;
                } else if (c >= 0xdc00 && c <= 0xdfff) {
                    return false;
                }
            } else if (c == '"' || c == '\\' || c == '/') {} else {
                return false;
            }
        }
        if (c < 32) {
            return false;
        }
        unsigned char bytes[4];
        size_t n = 0;
        if (c < 128) {
            bytes[n++] = (unsigned char)c;
        } else if (c < 2048) {
            bytes[n++] = 0xc0 | (c >> 6);
            bytes[n++] = 0x80 | (c & 63);
        } else if (c < 65536) {
            bytes[n++] = 0xe0 | (c >> 12);
            bytes[n++] = 0x80 | ((c >> 6) & 63);
            bytes[n++] = 0x80 | (c & 63);
        } else {
            bytes[n++] = 0xf0 | (c >> 18);
            bytes[n++] = 0x80 | ((c >> 12) & 63);
            bytes[n++] = 0x80 | ((c >> 6) & 63);
            bytes[n++] = 0x80 | (c & 63);
        }
        /* Raw UTF-8 bytes are already encoded. */
        if ((unsigned char)j[p] >= 128 && c < 256) {
            bytes[0] = (unsigned char)c;
            n = 1;
        }
        if (o + n >= cap) {
            return false;
        }
        memcpy(out + o, bytes, n);
        o += n;
    }
    out[o] = 0;
    return o > 0;
}
static bool number(const char *j, jsmntok_t *t, int i, double min, double max, double *out)
{
    if (i < 0 || t[i].type != JSMN_PRIMITIVE) {
        return false;
    }
    char b[40];
    int n = t[i].end - t[i].start;
    if (n <= 0 || n >= (int)sizeof b) {
        return false;
    }
    memcpy(b, j + t[i].start, n);
    b[n] = 0;
    char *end;
    double x = strtod(b, &end);
    if (end != b + n || !isfinite(x) || x < min || x > max) {
        return false;
    }
    *out = x;
    return true;
}
bool water_places_valid(const water_city_t *c)
{
    if (!c || !memchr(c->name, 0, sizeof c->name) || !c->name[0] || !memchr(c->country, 0, sizeof c->country) || !memchr(c->admin, 0, sizeof c->admin) || !memchr(c->timezone, 0, sizeof c->timezone)) {
        return false;
    }
    if (c->location.lat < -900000 || c->location.lat > 900000 || c->location.lon < -1800000 || c->location.lon > 1800000) {
        return false;
    }
    int32_t offset;
    return water_timezone_offset(c->timezone, INT64_C(1767225600), &offset);
}
bool water_places_parse(const char *j, size_t length, water_city_search_t *out)
{
    if (!j || !out || !length || length >= 16384) {
        return false;
    }
    jsmn_parser p;
    jsmntok_t t[768];
    jsmn_init(&p);
    int count = jsmn_parse(&p, j, length, t, 768);
    if (count < 1 || t[0].type != JSMN_OBJECT) {
        return false;
    }
    for (size_t i = (size_t)t[0].end; i < length; i++)if (!isspace((unsigned char)j[i])) {
            return false;
        }
    out->count = 0;
    int array = field(j, t, count, 0, "results");
    if (array < 0) {
        return field(j, t, count, 0, "error") < 0;
    }
    if (t[array].type != JSMN_ARRAY) {
        return false;
    }
    for (int i = array + 1; i < count && t[i].start < t[array].end && out->count < WATER_CITY_RESULTS;) {
        int obj = i++;
        while (i < count && t[i].start < t[obj].end) {
            i++;
        }
        water_city_t c = {0};
        double lat, lon;
        if (!string(j, t, field(j, t, count, obj, "name"), c.name, sizeof c.name) || !string(j, t, field(j, t, count, obj, "timezone"), c.timezone, sizeof c.timezone) || !number(j, t, field(j, t, count, obj, "latitude"), -90, 90, &lat) || !number(j, t, field(j, t, count, obj, "longitude"), -180, 180, &lon)) {
            continue;
        }
        string(j, t, field(j, t, count, obj, "country"), c.country, sizeof c.country);
        string(j, t, field(j, t, count, obj, "admin1"), c.admin, sizeof c.admin);
        c.location = (water_location_t) {
            (int32_t)lround(lat * WATER_LOCATION_SCALE), (int32_t)lround(lon * WATER_LOCATION_SCALE)
        };
        /* The English API contains accented alternative names for Seoul. */
        if (!strcmp(c.name, "Séoul")) {
            snprintf(c.name, sizeof c.name, "Seoul");
        }
        if (water_places_valid(&c)) {
            out->cities[out->count++] = c;
        }
    }
    return true;
}
