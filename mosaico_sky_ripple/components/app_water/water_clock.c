// SPDX-License-Identifier: Apache-2.0
#include "water_clock.h"
#include "water_timezone.h"

#include <string.h>

#include <math.h>
#include <stddef.h>

enum {
    MINUTE = 60,
    HOUR = 3600,
    DAY = 86400,
    UTC_OFFSET = 9 * HOUR,
    KST_EPOCH_UNIX_SECONDS = 946684800 - UTC_OFFSET,
};

static bool leap_year(int year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static int water_clock_month_days(int year, int month)
{
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 0;
    }
    return days[month - 1] + (month == 2 && leap_year(year));
}

bool water_clock_set(water_clock_t *clock, water_datetime_t date, uint64_t now_ms)
{
    if (date.year < WATER_CLOCK_FIRST_YEAR || date.year > WATER_CLOCK_LAST_YEAR ||
            date.day < 1 || date.day > water_clock_month_days(date.year, date.month) ||
            date.hour < 0 || date.hour > 23 || date.minute < 0 || date.minute > 59 ||
            date.second < 0 || date.second > 59) {
        return false;
    }
    int day = date.day - 1;
    for (int year = WATER_CLOCK_FIRST_YEAR; year < date.year; ++year) {
        day += 365 + leap_year(year);
    }
    for (int month = 1; month < date.month; ++month) {
        day += water_clock_month_days(date.year, month);
    }
    clock->local_seconds = (int64_t)day * DAY + date.hour * HOUR + date.minute * MINUTE + date.second;
    clock->started_ms = now_ms;
    return true;
}

int64_t water_clock_now(const water_clock_t *clock, uint64_t now_ms)
{
    return clock->local_seconds + (int64_t)((now_ms - clock->started_ms) / 1000);
}

static water_datetime_t date_from_day(int day)
{
    water_datetime_t date = {.year = WATER_CLOCK_FIRST_YEAR, .month = 1};
    while (day < 0) {
        day += 365 + leap_year(--date.year);
    }
    while (day >= 365 + leap_year(date.year)) {
        day -= 365 + leap_year(date.year++);
    }
    int days;
    while (day >= (days = water_clock_month_days(date.year, date.month))) {
        day -= days;
        ++date.month;
    }
    date.day = day + 1;
    return date;
}

static int local_day(int64_t seconds, int *time_of_day)
{
    const int day = (int)(seconds / DAY);
    const int remainder = (int)(seconds % DAY);
    *time_of_day = remainder < 0 ? remainder + DAY : remainder;
    return day - (remainder < 0);
}

water_datetime_t water_clock_date(int64_t local_seconds)
{
    int seconds;
    water_datetime_t date = date_from_day(local_day(local_seconds, &seconds));
    date.hour = seconds / HOUR;
    date.minute = seconds / MINUTE % MINUTE;
    date.second = seconds % MINUTE;
    return date;
}

bool water_clock_sync(water_clock_t *clock, int64_t unix_seconds, uint64_t now_ms)
{
    const int64_t start = KST_EPOCH_UNIX_SECONDS;
    if (unix_seconds < start || unix_seconds >= start + INT64_C(36525) * DAY) {
        return false;
    }
    clock->local_seconds = unix_seconds - start;
    clock->started_ms = now_ms;
    return true;
}

water_datetime_t water_clock_date_in_zone(int64_t reference_seconds, const char *timezone, int32_t *utc_offset)
{
    int32_t offset = 0;
    water_timezone_offset(timezone, reference_seconds + KST_EPOCH_UNIX_SECONDS, &offset);
    if (utc_offset) *utc_offset = offset;
    return water_clock_date(reference_seconds + offset - UTC_OFFSET);
}

/* Low-precision solar and lunar elements of date, Paul Schlyter.
 * https://stjarnhimlen.se/comp/ppcomp.html */
#define PI 3.14159265358979323846
#define DEG (PI / 180.0)
#define SUN_HORIZON (-0.833 * DEG)
#define HORIZON_REFRACTION (34.0 / 60.0 * DEG)

enum {
    SKY_CENTER_X = 240,
    SKY_ARC_HALF_SPAN = 220,
    SKY_ORBIT_BOTTOM_Y = 420,
    STAR_VIEW_SCALE = 192,
};

typedef struct {
    double east, north, up;
    double hour_angle, horizon_angle, altitude;
} horizontal_t;

static double clamp(double x, double low, double high)
{
    return x < low ? low : x > high ? high : x;
}

static double local_sidereal(double days, water_location_t where)
{
    return (280.46061837 + 360.98564736629 * (days - 1.5) + (double)where.lon / WATER_LOCATION_SCALE) * DEG;
}

/* The return arc goes from the setting edge to the rising edge via lower transit. */
static int sky_x(double hour_angle, double horizon_angle)
{
    const double absolute_hour = fabs(hour_angle);
    const double progress = absolute_hour <= horizon_angle
        ? absolute_hour / fmax(horizon_angle, 1e-9)
        : (PI - absolute_hour) / fmax(PI - horizon_angle, 1e-9);
    return SKY_CENTER_X + (int)lround(copysign(SKY_ARC_HALF_SPAN * progress, hour_angle));
}

static double horizon_angle(double declination_sin, double horizon_sin,
                            double latitude_sin, double latitude_cos)
{
    const double declination_cos = sqrt(fmax(0, 1 - declination_sin * declination_sin));
    const double latitude_term = latitude_sin * declination_sin;
    const double arc_term = latitude_cos * declination_cos;
    return acos(clamp((horizon_sin - latitude_term) / fmax(arc_term, 1e-12), -1, 1));
}

static double sky_y(double altitude)
{
    const int range = altitude < 0 ? SKY_ORBIT_BOTTOM_Y - WATER_HORIZON_Y
                                   : WATER_HORIZON_Y - WATER_BODY_RADIUS;
    return WATER_HORIZON_Y - range * clamp(altitude / 90.0, -1, 1);
}

enum {
    BETELGEUSE, BELLATRIX, MINTAKA, ALNILAM, ALNITAK, RIGEL, SAIPH, MEISSA,
    ALDEBARAN, AIN, HYADUMI, HYADUMII, ELNATH, TIANGUAN,
    REGULUS, ALGIEBA, ADHAFERA, RASALAS, EPSILONLEO, ZOSMA, CHERTAN, DENEBOLA,
    ANTARES, DSCHUBBA, ACRAB, PISCO, TAUSCO, EPSILONSCO, MUSCO, ZETASCO, ETASCO, SARGAS, IOTASCO, SHAULA, LESATH,
    DENEB, SADR, GIENAHCYG, DELTACYG, ALBIREO,
    MARKAB, SCHEAT, ALGENIB, ALPHERATZ,
    VEGA, ALTAIR, SIRIUS, PROCYON, FOMALHAUT, SPICA, ARCTURUS, CAPELLA,
    STAR_COUNT,
};
_Static_assert((int)STAR_COUNT == WATER_STAR_COUNT, "Update the size of the projected star array");

/* Bright Star Catalogue, fifth edition, J2000 coordinates rounded to 0.01 degrees.
 * https://www-kpno.kpno.noirlab.edu/Info/Caches/Catalogs/BSC5/bsc5.html */
static const struct {
    double ra, dec;
    uint8_t size;
} constellation_stars[WATER_STAR_COUNT] = {
    [BETELGEUSE] = {88.79, 7.41, 2},
    [BELLATRIX] = {81.28, 6.35, 2},
    [MINTAKA] = {83.00, -0.30, 2},
    [ALNILAM] = {84.05, -1.20, 2},
    [ALNITAK] = {85.19, -1.94, 2},
    [RIGEL] = {78.63, -8.20, 3},
    [SAIPH] = {86.94, -9.67, 2},
    [MEISSA] = {83.78, 9.93, 1},
    [ALDEBARAN] = {68.98, 16.51, 3},
    [AIN] = {67.15, 19.18, 1},
    [HYADUMI] = {64.95, 15.63, 1},
    [HYADUMII] = {65.73, 17.54, 1},
    [ELNATH] = {81.57, 28.61, 2},
    [TIANGUAN] = {84.41, 21.14, 1},
    [REGULUS] = {152.09, 11.97, 3},
    [ALGIEBA] = {154.99, 19.84, 2},
    [ADHAFERA] = {154.17, 23.42, 1},
    [RASALAS] = {148.19, 26.01, 1},
    [EPSILONLEO] = {146.46, 23.77, 1},
    [ZOSMA] = {168.53, 20.52, 2},
    [CHERTAN] = {168.56, 15.43, 1},
    [DENEBOLA] = {177.26, 14.57, 2},
    [ANTARES] = {247.35, -26.43, 3},
    [DSCHUBBA] = {240.08, -22.62, 2},
    [ACRAB] = {241.36, -19.81, 2},
    [PISCO] = {239.71, -26.11, 2},
    [TAUSCO] = {248.97, -28.22, 1},
    [EPSILONSCO] = {252.54, -34.29, 2},
    [MUSCO] = {252.97, -38.05, 1},
    [ZETASCO] = {253.65, -42.36, 1},
    [ETASCO] = {258.04, -43.24, 1},
    [SARGAS] = {264.33, -43.00, 2},
    [IOTASCO] = {266.90, -40.13, 1},
    [SHAULA] = {263.40, -37.10, 2},
    [LESATH] = {262.69, -37.30, 1},
    [DENEB] = {310.36, 45.28, 3},
    [SADR] = {305.56, 40.26, 2},
    [GIENAHCYG] = {311.55, 33.97, 2},
    [DELTACYG] = {296.24, 45.13, 2},
    [ALBIREO] = {292.68, 27.96, 1},
    [MARKAB] = {346.19, 15.21, 2},
    [SCHEAT] = {345.94, 28.08, 2},
    [ALGENIB] = {3.31, 15.18, 2},
    [ALPHERATZ] = {2.10, 29.09, 2},
    [VEGA] = {279.23, 38.78, 3},
    [ALTAIR] = {297.70, 8.87, 3},
    [SIRIUS] = {101.29, -16.72, 3},
    [PROCYON] = {114.83, 5.22, 3},
    [FOMALHAUT] = {344.41, -29.62, 3},
    [SPICA] = {201.30, -11.16, 3},
    [ARCTURUS] = {213.92, 19.18, 3},
    [CAPELLA] = {79.17, 46.00, 3},
};

const water_star_link_t water_star_links[] = {
    {MEISSA, BETELGEUSE, WATER_CONSTELLATION_ORION}, {BETELGEUSE, ALNITAK, WATER_CONSTELLATION_ORION}, {ALNITAK, SAIPH, WATER_CONSTELLATION_ORION},
    {SAIPH, RIGEL, WATER_CONSTELLATION_ORION}, {RIGEL, MINTAKA, WATER_CONSTELLATION_ORION}, {MINTAKA, BELLATRIX, WATER_CONSTELLATION_ORION},
    {BELLATRIX, MEISSA, WATER_CONSTELLATION_ORION},
    {BETELGEUSE, BELLATRIX, WATER_CONSTELLATION_ORION},
    {MINTAKA, ALNILAM, WATER_CONSTELLATION_ORION}, {ALNILAM, ALNITAK, WATER_CONSTELLATION_ORION},
    {ELNATH, AIN, WATER_CONSTELLATION_TAURUS}, {AIN, HYADUMII, WATER_CONSTELLATION_TAURUS}, {HYADUMII, HYADUMI, WATER_CONSTELLATION_TAURUS},
    {HYADUMI, ALDEBARAN, WATER_CONSTELLATION_TAURUS}, {ALDEBARAN, TIANGUAN, WATER_CONSTELLATION_TAURUS},
    {EPSILONLEO, RASALAS, WATER_CONSTELLATION_LEO}, {RASALAS, ADHAFERA, WATER_CONSTELLATION_LEO}, {ADHAFERA, ALGIEBA, WATER_CONSTELLATION_LEO},
    {ALGIEBA, REGULUS, WATER_CONSTELLATION_LEO}, {REGULUS, CHERTAN, WATER_CONSTELLATION_LEO}, {CHERTAN, ZOSMA, WATER_CONSTELLATION_LEO},
    {ZOSMA, ALGIEBA, WATER_CONSTELLATION_LEO},
    {CHERTAN, DENEBOLA, WATER_CONSTELLATION_LEO}, {DENEBOLA, ZOSMA, WATER_CONSTELLATION_LEO},
    {ACRAB, DSCHUBBA, WATER_CONSTELLATION_SCORPIUS}, {DSCHUBBA, PISCO, WATER_CONSTELLATION_SCORPIUS},
    {DSCHUBBA, ANTARES, WATER_CONSTELLATION_SCORPIUS}, {ANTARES, TAUSCO, WATER_CONSTELLATION_SCORPIUS}, {TAUSCO, EPSILONSCO, WATER_CONSTELLATION_SCORPIUS},
    {EPSILONSCO, MUSCO, WATER_CONSTELLATION_SCORPIUS}, {MUSCO, ZETASCO, WATER_CONSTELLATION_SCORPIUS}, {ZETASCO, ETASCO, WATER_CONSTELLATION_SCORPIUS},
    {ETASCO, SARGAS, WATER_CONSTELLATION_SCORPIUS}, {SARGAS, IOTASCO, WATER_CONSTELLATION_SCORPIUS}, {IOTASCO, SHAULA, WATER_CONSTELLATION_SCORPIUS},
    {SHAULA, LESATH, WATER_CONSTELLATION_SCORPIUS},
    {DENEB, SADR, WATER_CONSTELLATION_CYGNUS}, {SADR, ALBIREO, WATER_CONSTELLATION_CYGNUS},
    {DELTACYG, SADR, WATER_CONSTELLATION_CYGNUS}, {SADR, GIENAHCYG, WATER_CONSTELLATION_CYGNUS},
    {MARKAB, SCHEAT, WATER_CONSTELLATION_PEGASUS}, {SCHEAT, ALPHERATZ, WATER_CONSTELLATION_PEGASUS}, {ALPHERATZ, ALGENIB, WATER_CONSTELLATION_PEGASUS},
    {ALGENIB, MARKAB, WATER_CONSTELLATION_PEGASUS},
};
const unsigned water_star_link_count = sizeof(water_star_links) / sizeof(water_star_links[0]);

int water_clock_constellation_at(const water_star_t stars[WATER_STAR_COUNT], int x, int y)
{
    int nearest = -1;
    double nearest_sq = 18 * 18;
    for (unsigned i = 0; i < water_star_link_count; ++i) {
        const water_star_link_t link = water_star_links[i];
        water_star_t a = stars[link.start];
        water_star_t b = stars[link.end];
        if (!a.size && !b.size) {
            continue;
        }
        if (!a.size) {
            a = b;
        }
        if (!b.size) {
            b = a;
        }
        const int dx = b.x - a.x;
        const int dy = b.y - a.y;
        const int length_sq = dx * dx + dy * dy;
        const int dot = (x - a.x) * dx + (y - a.y) * dy;
        const double fraction = length_sq ? clamp((double)dot / length_sq, 0, 1) : 0;
        const double off_x = x - a.x - fraction * dx;
        const double off_y = y - a.y - fraction * dy;
        const double distance_sq = off_x * off_x + off_y * off_y;
        if (distance_sq < nearest_sq) {
            nearest_sq = distance_sq;
            nearest = link.constellation;
        }
    }
    return nearest;
}

void water_clock_constellation_diagram(int id, const water_star_t sky[WATER_STAR_COUNT],
                                       water_star_t diagram[WATER_STAR_COUNT],
                                       int center_x, int center_y, int width, int height)
{
    bool members[WATER_STAR_COUNT] = {false};
    bool has_visible_link = false;
    for (unsigned i = 0; i < water_star_link_count; ++i) {
        const water_star_link_t link = water_star_links[i];
        if (link.constellation == id) {
            members[link.start] = members[link.end] = true;
            has_visible_link |= sky[link.start].size && sky[link.end].size;
        }
    }
    memset(diagram, 0, WATER_STAR_COUNT * sizeof(*diagram));
    int left = 32767, right = -32768, top = 32767, bottom = -32768;
    int anchor = -1;
    for (unsigned i = 0; i < WATER_STAR_COUNT; ++i) {
        if (!members[i] || (has_visible_link && !sky[i].size)) continue;
        if (has_visible_link) {
            diagram[i] = sky[i];
        } else {
            if (anchor < 0) anchor = i;
            const double delta = remainder(constellation_stars[i].ra - constellation_stars[anchor].ra, 360.0);
            const double compression = cos(constellation_stars[anchor].dec * DEG);
            diagram[i] = (water_star_t){
                .x = (int)(-100 * delta * compression),
                .y = (int)(-100 * constellation_stars[i].dec),
                .size = constellation_stars[i].size,
            };
        }
        const water_star_t star = diagram[i];
        if (star.x < left) left = star.x;
        if (star.x > right) right = star.x;
        if (star.y < top) top = star.y;
        if (star.y > bottom) bottom = star.y;
    }
    if (left > right) return;
    const double scale_x = (double)width / (right > left ? right - left : 1);
    const double scale_y = (double)height / (bottom > top ? bottom - top : 1);
    const double scale = scale_x < scale_y ? scale_x : scale_y;
    for (unsigned i = 0; i < WATER_STAR_COUNT; ++i) {
        if (!diagram[i].size) continue;
        diagram[i].x = center_x + (int)lround((diagram[i].x - (left + right) / 2.0) * scale);
        diagram[i].y = center_y + (int)lround((diagram[i].y - (top + bottom) / 2.0) * scale);
    }
}

void water_clock_stars(int64_t local_seconds, water_location_t where, water_star_t stars[WATER_STAR_COUNT])
{
    const double days = 1.0 + (double)(local_seconds - UTC_OFFSET) / DAY;
    const double sidereal = remainder(local_sidereal(days, where), 2 * PI);
    const double latitude = where.lat * DEG / WATER_LOCATION_SCALE;
    const double lat_sin = sin(latitude);
    const double lat_cos = cos(latitude);
    const double minimum_altitude = sin(5 * DEG);
    /* IAU 1976 precession from J2000 to the mean equator of the selected date. */
    const double t = (days - 1.5) / 36525.0;
    const double arcsec = DEG / 3600.0;
    const double zeta = t * (2306.2181 + t * (0.30188 + t * 0.017998)) * arcsec;
    const double z = t * (2306.2181 + t * (1.09468 + t * 0.018203)) * arcsec;
    const double theta = t * (2004.3109 - t * (0.42665 + t * 0.041833)) * arcsec;
    const double theta_sin = sin(theta);
    const double theta_cos = cos(theta);
    const double meridian = sidereal - z;
    const double meridian_sin = sin(meridian);
    const double meridian_cos = cos(meridian);
    for (unsigned i = 0; i < WATER_STAR_COUNT; ++i) {
        const double ra = constellation_stars[i].ra * DEG + zeta;
        const double dec = constellation_stars[i].dec * DEG;
        const double dec_sin = sin(dec);
        const double dec_cos = cos(dec);
        const double along = cos(ra) * dec_cos;
        const double across = sin(ra) * dec_cos;
        const double equatorial_x = theta_cos * along - theta_sin * dec_sin;
        const double equatorial_z = theta_sin * along + theta_cos * dec_sin;
        const double meridianward = meridian_cos * equatorial_x + meridian_sin * across;
        const double up = meridianward * lat_cos + equatorial_z * lat_sin;
        stars[i] = (water_star_t){0};
        if (up >= minimum_altitude) {
            const double east = meridian_cos * across - meridian_sin * equatorial_x;
            const double north = equatorial_z * lat_cos - meridianward * lat_sin;
            /* Stereographic projection centered on the southern horizon. */
            const double scale = STAR_VIEW_SCALE / (1 - north);
            const int x = (int)lround(SKY_CENTER_X - east * scale);
            const int y = (int)lround(WATER_HORIZON_Y - up * scale);
            if (x >= 0 && x < 2 * SKY_CENTER_X && y >= 0) {
                stars[i] = (water_star_t){
                    .x = (int16_t)x,
                    .y = (int16_t)y,
                    .size = constellation_stars[i].size,
                };
            }
        }
    }
}

static horizontal_t horizontal(double lon, double lat, double distance, double obliquity,
                               double sidereal, double latitude, double horizon)
{
    const double y = sin(lon) * cos(lat);
    const double z = sin(lat);
    const double x = cos(lon) * cos(lat);
    const double eq_y = y * cos(obliquity) - z * sin(obliquity);
    const double eq_z = y * sin(obliquity) + z * cos(obliquity);
    const double dec = asin(eq_z);
    const double hour = remainder(sidereal - atan2(eq_y, x), 360.0 * DEG);
    const double parallel = cos(dec) * cos(hour);
    const double lat_sin = sin(latitude);
    const double lat_cos = cos(latitude);
    const double up = parallel * lat_cos + eq_z * lat_sin;
    const double north = eq_z * lat_cos - parallel * lat_sin;
    const double east = -cos(dec) * sin(hour);
    const double parallax = 1.0 / distance;
    const double topocentric_up = up - parallax;
    const double flat = hypot(east, north);
    const double length = hypot(flat, topocentric_up);
    /* Invert the topocentric elevation at the rise/set threshold to get geocentric up. */
    const double horizon_cos = cos(horizon);
    const double parallax_cos = parallax * horizon_cos;
    const double horizon_sin = sin(horizon) * sqrt(1 - parallax_cos * parallax_cos) +
                               parallax * horizon_cos * horizon_cos;
    return (horizontal_t){
        .east = east / length, .north = north / length, .up = topocentric_up / length,
        .hour_angle = hour,
        .horizon_angle = horizon_angle(eq_z, horizon_sin, lat_sin, lat_cos),
        .altitude = (atan2(topocentric_up, flat) - horizon) / DEG,
    };
}

static water_body_t project(horizontal_t body, int brightness)
{
    return (water_body_t){
        .x = sky_x(body.hour_angle, body.horizon_angle),
        .y = (int)lround(sky_y(body.altitude)),
        .visibility = (int)lround(brightness * clamp(body.altitude / 9.0, 0, 1)),
    };
}

water_sky_t water_clock_sky(int64_t local_seconds, water_location_t where)
{
    /* Schlyter's low-precision orbital elements, including lunar perturbations.
     * https://stjarnhimlen.se/comp/ppcomp.html
     * The elements use 1999-12-31 00:00 UT as day zero. */
    const double d = 1.0 + (double)(local_seconds - UTC_OFFSET) / DAY;
    const double ms = fmod(356.0470 + 0.9856002585 * d, 360.0) * DEG;
    const double ws = (282.9404 + 0.0000470935 * d) * DEG;
    const double eccentricity = 0.016709 - 1.151e-9 * d;
    const double es = ms + eccentricity * sin(ms) * (1.0 + eccentricity * cos(ms));
    const double sun_lon = atan2(sqrt(1.0 - eccentricity * eccentricity) * sin(es),
                                 cos(es) - eccentricity) + ws;
    const double obliquity = (23.4393 - 3.563e-7 * d) * DEG;
    const double sidereal = local_sidereal(d, where);
    const double latitude = where.lat * DEG / WATER_LOCATION_SCALE;
    const horizontal_t sun = horizontal(sun_lon, 0.0, 23455.0, obliquity, sidereal, latitude, SUN_HORIZON);

    const double node = fmod(125.1228 - 0.0529538083 * d, 360.0) * DEG;
    const double perigee = fmod(318.0634 + 0.1643573223 * d, 360.0) * DEG;
    const double mm = fmod(115.3654 + 13.0649929509 * d, 360.0) * DEG;
    const double e = 0.054900;
    const double em = mm + e * sin(mm) * (1.0 + e * cos(mm));
    const double anomaly = atan2(sqrt(1.0 - e * e) * sin(em), cos(em) - e) + perigee;
    const double inclination = 5.1454 * DEG;
    const double mean_elongation = node + perigee + mm - ws - ms;
    const double argument_lat = perigee + mm;
    const double moon_lon = node + atan2(cos(inclination) * sin(anomaly), cos(anomaly)) +
        DEG * (-1.274 * sin(mm - 2.0 * mean_elongation) + 0.658 * sin(2.0 * mean_elongation) -
               0.186 * sin(ms) - 0.059 * sin(2.0 * mm - 2.0 * mean_elongation) -
               0.057 * sin(mm - 2.0 * mean_elongation + ms) + 0.053 * sin(mm + 2.0 * mean_elongation) +
               0.046 * sin(2.0 * mean_elongation - ms) + 0.041 * sin(mm - ms) -
               0.035 * sin(mean_elongation) - 0.031 * sin(mm + ms) -
               0.015 * sin(2.0 * argument_lat - 2.0 * mean_elongation) +
               0.011 * sin(mm - 4.0 * mean_elongation));
    const double moon_lat = asin(sin(inclination) * sin(anomaly)) +
        DEG * (-0.173 * sin(argument_lat - 2.0 * mean_elongation) -
               0.055 * sin(mm - argument_lat - 2.0 * mean_elongation) -
               0.046 * sin(mm + argument_lat - 2.0 * mean_elongation) +
               0.033 * sin(argument_lat + 2.0 * mean_elongation) +
               0.017 * sin(2.0 * mm + argument_lat));
    const double distance = 60.2666 * (1.0 - e * cos(em)) -
                            0.58 * cos(mm - 2.0 * mean_elongation) - 0.46 * cos(2.0 * mean_elongation);
    /* The upper limb reaches the apparent horizon first. Distance is in Earth radii. */
    const double moon_horizon = -HORIZON_REFRACTION - asin(0.2725 / distance);
    const horizontal_t moon = horizontal(moon_lon, moon_lat, distance, obliquity, sidereal, latitude, moon_horizon);

    /* Project the Sun onto the Moon's local horizontal and vertical axes. */
    const double flat = fmax(hypot(moon.east, moon.north), 1e-12);
    const double right = (moon.north * sun.east - moon.east * sun.north) / flat;
    const double down = moon.up * (moon.east * sun.east + moon.north * sun.north) / flat -
                        flat * sun.up;
    const double phase = -cos(moon_lat) * cos(moon_lon - sun_lon);
    const double limb = sqrt(clamp(1.0 - phase * phase, 0.0, 1.0));
    const double axis = hypot(right, down);
    const double scale = axis > 0.000001 ? WATER_LIGHT_DAY * limb / axis : 0.0;
    const double twilight = clamp((sun.altitude + 9.0) / 18.0, 0, 1);
    const double daylight = twilight * twilight * (3.0 - 2.0 * twilight);
    const int light = (int)lround(WATER_LIGHT_DAY * daylight);
    const int moon_brightness = (int)lround((WATER_LIGHT_DAY - light / 2) * (1.0 + phase) / 2.0);
    return (water_sky_t){
        .sun = project(sun, WATER_LIGHT_DAY),
        .moon = project(moon, moon_brightness),
        .light = light,
        .moon_x = (int)lround(right * scale),
        .moon_y = (int)lround(down * scale),
        .moon_z = (int)lround(phase * WATER_LIGHT_DAY),
        .dawn = sun.hour_angle < 0,
    };
}
