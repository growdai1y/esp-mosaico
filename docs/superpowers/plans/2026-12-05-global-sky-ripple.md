# Global Sky Ripple

## Authorized outcome

Replace the domestic map with a global city search. All product copy is English;
the search keyboard supports English and Korean. Selecting Seoul, Hwaseong,
New York or another city changes its displayed local time, weather and sky.
Do not publish to IDEA Center as part of this task.

## Design and implementation

- Use Open-Meteo global geocoding with English result language and bilingual
  queries. Results include city, administrative area, country and IANA timezone.
- Remove map UI. Show search results above a touch keyboard with EN/KO, Shift,
  Space, Backspace and Search controls. Keep Korean glyphs for query composition.
- Run network search off the render task. Tag requests; discard stale results.
  Distinguish busy, no results, offline and request failure. Preserve the applied
  city until the user selects a result. Persist full city metadata in versioned NVS.
- Keep synchronized absolute time and astronomical calculations independent of
  display timezone. Resolve IANA offsets, including DST and fractional offsets,
  using bundled timezone data for the supported clock years 2000-2099.
- Fetch weather by worldwide coordinates; preserve the existing generation
  checks that prevent old-city responses replacing new-city weather.
- Translate menus, condition names, clock controls and constellation catalogue.
- Verify bilingual search with live API fixtures, native parsing/keyboard/timezone
  tests, rendered UI previews and the pinned ESP-IDF firmware build.

## Boundaries

Work in the current checkout to reuse its SDK and simulator dependencies. Preserve
the existing unrelated voice projects and the user's board settings. No automatic
commit or push. Hardware-dependent live validation follows successful simulation;
do not interrupt a device owned by another project.

## Implemented and verified

- Replaced the domestic map with English global-city results and EN/KO touch
  keyboards. Added Korean composition/backspace, query invalidation, pagination,
  explicit loading/empty/offline/error states and retry after connectivity returns.
- Added Open-Meteo search off the render task, bounded Unicode JSON parsing,
  recognized-IANA validation, generation checks and versioned city persistence.
- Added 11,174 Korean aliases for 6,160 cities with pinned GeoNames provenance.
  Ten live Korean/English queries passed, including all requested city examples.
- Bundled 598 IANA identifiers, deduplicated to approximately 81 KB of timezone
  tables. Native boundary tests and 717,600 ZoneInfo differential cases passed;
  both city and timezone generators reproduce their checked-in data.
- Native keyboard/search/clock/IMU regression suite passes with warnings as errors.
  The old unsupported-zone acceptance was observed failing its new regression
  before catalog validation was added. Local-date tests include year rollover and
  the exact New York spring DST jump without changing the absolute clock.
- GSP native backend completed English New York and Korean Seoul/Hwaseong search
  and selection with live network data. Simulator captures were visually checked;
  selected-city callback evidence is asserted in the smoke runner. Windows preview
  weather is explicitly marked Sample; device weather remains live.
- Separate review found no important defect. Deferred minor: the legacy astronomy
  clock accepts nine UTC hours before the timezone table's 2000-01-01 lower bound;
  those out-of-table instants fall back to UTC. Current dates are covered.
- Pinned ESP-IDF package builds successfully. Existing generic app-size check
  also compares the application to the retained Vibe Mode partition and warns;
  the app targets ota_0, and official system-update performs compatibility checks.
- Global firmware booted normally on the same device, and an English Seoul
  header, UTC+09:00 and live rain/temperature/wind were captured on hardware.
  Final version stamp is 1.1.0 in both CMake and sdkconfig defaults.

Evidence: app-local `.codex-runs/global-ui/`, `global-device.json`,
`global-final-build.log`, `global-1.1-build.log`. Native scripts are under
`tools/quality/`, `tools/cities/` and `tools/timezones/`.
