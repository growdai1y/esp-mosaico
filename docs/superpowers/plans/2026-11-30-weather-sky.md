# Weather Sky Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Render Dongtan weather, a sunrise-to-sunset semicircle, wind-driven clouds, background rain and a small Korean date/clock.
**Architecture:** A pure C weather model validates Open-Meteo JSON and calculates visuals. A background platform service owns network/persistence; a separate sky renderer uses immutable snapshots, shared by PC and ESP-IDF.
**Tech Stack:** C11, cJSON (pinned MIT source), WinHTTP/Windows threads, ESP-IDF HTTPS/NVS/SNTP/FreeRTOS, existing RGB565 canvas.
**Spec:** `docs/superpowers/specs/2026-11-30-weather-sky-design.md`

## Global Constraints
- 480×480; sun centres (30,240), (240,30), (450,240).
- Location defaults to 경기도 화성시 동탄; editable and persisted.
- Clock is small, top-left, topmost, with date/weekday and 오전/오후.
- Rain behind all content; clouds in front of sun; retain physics and existing pending changes.
- Async network; update every 10 minutes and on date/location change; retain last good data on failure.
- No credentials in Git; board networking must be configurable and verified limitations reported.

## Review Focus
- Out-of-order location responses must never display the previous region's forecast.
- Midnight and malformed/missing/polar sunrise data must not fabricate a sun.
- UTF-8 location names and query escaping must not truncate or overflow.
- Settings/clock must remain responsive during network failure and worker shutdown.
- Settings header and location search must not be covered by the topmost clock.

### Task 1: Weather model and deterministic checks
**Files:** `helloworld/main/weather.h`, `weather.c`, `weather_json.c`; `helloworld/tools/check_weather.c`; `helloworld/third_party/cjson/*`; PC CMake.
**Interfaces:** `weather_visual(snapshot, now, visual)`, `weather_clock(now, offset, date, date_size, clock, clock_size)`, `weather_parse_forecast(json, snapshot)`, `weather_parse_locations(json, locations, capacity)`.
- [x] Write checks for sun boundaries, no-data/night, wind directions, rainy codes, date/AM-PM, malformed JSON and UTF-8 location candidates. Run and observe failure.
- [x] Implement model, validation and parsing with pinned cJSON. Build/run weather check, then full existing physics check.

### Task 2: Background weather service and location persistence
**Files:** `helloworld/main/weather_service.h`, `weather_service.c`, `weather_platform.h`; `helloworld/pc/weather_platform_pc.c`; `helloworld/main/weather_platform_esp.c`, `Kconfig.projbuild`; PC/ESP CMake.
**Interfaces:** init/shutdown, `weather_service_get`, `weather_service_search`, `weather_service_select`, `weather_service_refresh`; platform worker, lock, HTTPS, clock and persistence functions.
- [x] Add deterministic service checks using a fake transport for failure/retry, old-region response rejection, region persistence and midnight refresh. Observe failure.
- [x] Implement WinHTTP worker and ESP-IDF worker/HTTPS/NVS/SNTP/Wi-Fi config. Confirm real Dongtan lookup and forecast; keep failure isolated from render loop.

### Task 3: Sky, clock and settings integration
**Files:** `helloworld/main/weather_render.h`, `weather_render.c`, `water_ui.c`, `water_settings.c`, `water_settings.h`; build scripts/CMake, README; `helloworld/tools/render_weather_check.c`.
**Interfaces:** `weather_render_sky(frame, snapshot, now, elapsed)` before particles; `weather_render_clock(frame, snapshot, now)` after all other content; weather settings subpage consumes service state.
- [x] Add render/settings regression checks for date/header overlap, location selection, symbol input and weather layers. Observe failure.
- [x] Draw weather effects/clock, add region search with candidate selection and status; poll snapshots without blocking physics; keep clock updated while settings open.
- [x] Build and run all checks, generate deterministic day/rain/night/settings PNGs and visually inspect; run live simulator. Request independent code review, resolve important findings and report any unverified hardware behavior.
