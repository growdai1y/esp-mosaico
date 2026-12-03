# Weather Map Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** Download and display a detailed map, and select weather coordinates by tapping it.
**Architecture:** Shared C Web Mercator model and RGB565 rendering, with bounded PNG downloads and a persistent tile cache. The existing weather worker services tile requests off the UI thread; platform adapters handle HTTPS and storage.
**Tech Stack:** C, GSP 1.5.1, LodePNG, WinHTTP, ESP HTTP client and SPIFFS.
**Spec:** docs/superpowers/specs/2026-12-01-weather-map-design.md (approved by user).

## Global Constraints

- PC and ESP32-S31 share map interaction and rendering; retain existing search and weather persistence.
- HTTPS, visible OpenStreetMap attribution, identifiable User-Agent and at least seven days of tile caching; no prefetch.
- Keep NVS and existing app partition addresses; bounded binary and PNG decoding memory.
- Separate tap from drag and reject stale tile responses. Do not display unconfirmed local time.

## Review Focus

- HTTP truncation, corrupt PNG and extreme image dimensions must fail within bounds.
- Cache full with recent tiles must stop new downloads rather than evicting required cache entries.
- Closing/reopening or panning during a download must not install stale tiles.
- Weather location/timezone must remain correct after selection, fetch and restart.
- Tile coordinates wrap at the date line and clamp at Mercator latitude limits.

### Task 1: Projection and map interaction
**Files:** main/weather_map.h, main/weather_map.c, tools/check_weather_map.c (all under helloworld).
**Interfaces:** `WeatherMap`, `weather_map_init`, `weather_map_pointer`, `weather_map_zoom`, `weather_map_project`, `weather_map_unproject`; map viewport x=20,y=76,w=440,h=304, zoom 3..17.
- [x] Write and run failing tests for projection roundtrip, longitude wrapping, pole clamp, tap/drag distinction and zoom center.
- [x] Implement model, run tests to green.

### Task 2: Binary HTTPS and persistent cache
**Files:** main/weather_map_platform.h, main/weather_map_cache.c, pc/weather_map_platform_pc.c, main/weather_map_platform_esp.c, partitions.csv, tools/check_map_cache.c.
**Interfaces:** `weather_map_platform_init`, `weather_map_platform_http(url, &size)`, `weather_map_cache_read(z,x,y,&size)`, `weather_map_cache_write(z,x,y,data,size)`, `weather_map_cache_can_write`; returned allocations freed by caller. Max PNG bytes 262144; cache 6MiB minimum 7-day retention, using dedicated 8MiB SPIFFS partition and PC folder.
- [x] Write/run tests for cache reuse, expired cleanup, malformed files and full recent cache refusal.
- [x] Implement adapters and cache, then run tests.

### Task 3: Worker, PNG decoding and coordinate selection
**Files:** main/weather_map_service.h/.c, main/weather_service.h/.c, main/weather_json.c, third_party/lodepng/, tools/check_weather_service.c, tools/check_map_service.c.
**Interfaces:** `weather_map_service_open(location)`, `close()`, `view(map)`, `step()`, `copy_tile(z,x,y,out)` and `status(out,size)` use existing weather platform mutex. `weather_service_select_coordinates(double latitude,double longitude)` schedules location fetch/persistence; `weather_service_step` calls map worker.
- [x] Add failing tests for direct coordinates, invalid ranges, timezone persistence, stale download rejection and corrupt PNG.
- [x] Implement bounded decoder and worker with four visible tile slots, then run tests.

### Task 4: UI, build integration and validation
**Files:** main/water_ui.c, main/water_settings.c, main/CMakeLists.txt, pc/CMakeLists.txt, README.md, tools/check_weather_map_ui.c.
- [x] Add failing navigation/input checks for map button and pointer routing.
- [x] Add map screen, controls, pin, status and attribution; preserve search and settings behavior.
- [x] Build all PC targets, run CTest, build firmware, exercise actual map tile download and location selection in the simulator.
- [x] Review full change and fix important findings; leave implementation reviewable on feature branch, without automatic merge/push.

## Execution record

Ruling: Use the current checkout on a feature branch because the existing SDK/build artifacts and running simulator belong to this workspace. Preserve unrelated untracked .gitignore and avoid automatic commits/merges.

Task 1: complete ? projection/input tests observed RED?GREEN.
Task 2: complete ? cache/HTTP tests, actual tile download and ESP cross-compilation verified.
Task 3: complete ? coordinates, timezone persistence, stale response caching and storage failure tests RED?GREEN.
Task 4: complete ? UI navigation/text bounds/startup failure tests RED?GREEN; final CTest 13/13; firmware build complete.
Final review: one Important finding (map entry after weather startup failure), fixed with regression test and green full suite.
Live verification: latest map-verified backend displayed real OSM tiles, persisted eight tiles, selected 37.215673,127.150512 and saved confirmed timezone. Preview http://127.0.0.1:3223/.
Ruling: temporary generated dependency-lock changes from the local SDK fallback were restored; no dependency upgrades/downgrades retained. Hardware flashing/touch testing not performed.

## Follow-up execution (2026-12-01)

User requested map weather, place-name search as the weather-settings entry, clicked-coordinate nearby address, and periodic refresh on Wi-Fi. Implemented shared Photon search/reverse queue, UTF-8 address display, stale response guards, 8-entry address cache, and foreground address resolution on restored map opening. Existing weather worker keeps offline requests queued and refreshes every600s while connected (retry60s); connection revision captures reconnects inside blocking HTTP.

Verification: final PC suite13/13 at build-preview/weather-search; ESP32-S31 firmware build succeeded; headless real simulator searched seoul, opened map, selected37.575931,127.005757, resolved nearby address and fetched matching weather/timezone. Screenshot weather-map-selected.png visually inspected.

Review: fixed missing restored-map address lookup and reconnect event lost duringHTTP. Both fixes tested RED?GREEN. No remaining important findings. Physical board/Wi-Fi radio testing not performed.
