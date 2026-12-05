#include <stdlib.h>
#define assert(condition) do { if (!(condition)) { fprintf(stderr, "Failed: %s at line %d\n", #condition, __LINE__); exit(1); } } while (0)
#include <stdio.h>
#include <string.h>
#include "water_places_parse.h"
int main(int argc, char **argv)
{
    char url[512];
    water_city_search_t r = {0};
    if (argc == 3 && !strcmp(argv[1], "--urlfile")) {
        char q[128] = {0};
        FILE *f = fopen(argv[2], "rb");
        if (!f) {
            return 1;
        }
        fread(q, 1, sizeof(q) - 1, f);
        fclose(f);
        if (!water_places_url(q, url, sizeof url)) {
            return 1;
        }
        puts(url);
        return 0;
    }
    assert(water_places_url("New York", url, sizeof url));
    assert(strstr(url, "New%20York"));
    assert(water_places_url("서울시", url, sizeof url));
    assert(strstr(url, "name=Seoul%2CSouth%20Korea&"));
    assert(water_places_url("뉴욕", url, sizeof url));
    assert(strstr(url, "New%20York"));
    assert(water_places_url("도쿄", url, sizeof url));
    assert(strstr(url, "Tokyo%2CJapan"));
    assert(!water_places_url("", url, sizeof url));
    assert(!water_places_url("abc", url, 4));
    const char *j = "{\"results\":[{\"name\":\"New York\",\"latitude\":40.71427,\"longitude\":-74.00597,\"country\":\"United States\",\"admin1\":\"New York\",\"timezone\":\"America/New_York\"},{\"name\":\"S\\u00e9oul\",\"latitude\":1,\"longitude\":2,\"timezone\":\"Europe/Paris\"}]}";
    assert(water_places_parse(j, strlen(j), &r));
    assert(r.count == 2);
    assert(r.cities[0].location.lon == -740060);
    assert(!strcmp(r.cities[1].name, "Seoul"));
    assert(!water_places_parse("{", 1, &r));
    j = "{\"results\":[{\"name\":\"Bad\",\"latitude\":91,\"longitude\":0,\"timezone\":\"Etc/UTC\"}]}";
    assert(water_places_parse(j, strlen(j), &r));
    assert(!r.count);
    j = "{\"results\":[{\"name\":\"Bad number\",\"latitude\":+1,\"longitude\":0,\"timezone\":\"Etc/UTC\"}]}";
    assert(!water_places_parse(j, strlen(j), &r));
    water_city_t invalid = {.location = {0, 0}, .name = "Invalid", .timezone = "/"};
    assert(!water_places_valid(&invalid));
    strcpy(invalid.timezone, "Europe//Paris");
    assert(!water_places_valid(&invalid));
    strcpy(invalid.timezone, "America/Unknown_City");
    assert(!water_places_valid(&invalid));
    strcpy(invalid.timezone, "UTC");
    assert(water_places_valid(&invalid));
    assert(water_places_accept(3, 3));
    assert(!water_places_accept(2, 3));
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        assert(f);
        char b[16384];
        size_t n = fread(b, 1, sizeof b, f);
        fclose(f);
        assert(n < sizeof b);
        assert(water_places_parse(b, n, &r));
        assert(r.count);
        assert(r.cities[0].timezone[0]);
    }
    puts("places parser tests passed");
    return 0;
}
