# Sky Ripple Sky Visibility Implementation Plan

> Execute inline with executing-plans. User approved the proposed visibility improvements and requested esp32sim preview only.

**Goal:** Preserve the sky/water scene while improving sun/moon, weather and clock readability.
**Architecture:** Shared C rendering, no new raster assets. Enlarge celestial disk visually to27px radius while preserving astronomical coordinates and moon phase. Add restrained halo and weather visibility floor. Generalize multilingual glyph scaling for32px clock/28px temperature/24px city. Dark fading header, native weather icon, larger time rail and48px touch band. Deterministic host-only time/weather presets for repeatable simulator previews.
**Tech stack:** C/GSP1.5.1, Python preview automation.

## Constraints and review focus
- Preserve time, weather, city search, IMU/water physics and real moon phase semantics.
- R60 corners, long city/conditions, below-horizon disks, partial render bands.
- Keep sample weather marked in preview; no board write or Git push.

## Tasks
- [x] Add regression for the enlarged slider touch band, observe failure, implement and pass.
- [x] Improve celestial disk/halo, star distraction, home typography/contrast/icons.
- [x] Add host-only preview presets; capture clear day, moonlit night, rain and fog using shared native simulator.
- [x] Run full checks, inspect captures, request independent review and open interactive esp32sim.

## Design decisions
Keep the natural scene rather than replacing it with weather cards. Sun/moon center follows existing astronomy. Lower brightness floor only affects disks above horizon; moon phase stays accurate. Header fades out by150px. Weather summary stays English.

## User revision: keep sky unobscured
Approved upper city/time row, lower weather group above the rail, no dark header. Replace shade with glyph shadows; remove date/UTC from home and preserve accurate local time. Weather group tap opens weather settings; city/time row opens city search. Keep day/night/rain/fog simulator validation and interactive preview. Regression test proves sky pixel under old header stays unchanged.

User removed redundant weather icons: bottom text is Weather (temperature), then wind speed (direction). Native preview alone retains Sample suffix.

Independent review found a lower label repaint boundary (422 versus shadow through426). Added a full-vs-split-frame regression; observed failure, extended cutoff428 and reran suite. No other actionable issues. No board writes.

Verification: day/night/rain/fog native render and clean shutdown all PASS; global city interaction script PASS; native tests PASS. Independent review found wind-label partial repaint seam; a failing split422 regression reproduced it and cutoff428 fixes it. Interactive native preview restarted on127.0.0.1:3222 with current day scene. No device write.

## Constellation visibility revision
User requested constellation adjustment after sky layout preview. Daylight stars and guides currently grow brighter; change to dusk/night fading, larger main stars, subtle guides. Preserve catalogue coordinates, style settings and tap names/info. Hidden daylight/opaque-weather constellations have no invisible hit targets. Render regression: literal Orion endpoints show untouched daytime sky, larger major-star footprint at night, faint guide and full/banded repaint equivalence. Observed daytime test fail before implementation.

Constellation verification: native regression suite passes including day/no-lines, night/larger-star and full-vs8px-band repaint; all four simulator scenarios pass with error=0. Reviewed day/night captures. Interactive official preview launched with night preset, detached hidden runner PID536, log .codex-runs/sky-visibility/interactive-night.log.

## Date restoration and orbital audit
User explicitly requests date above time. Restore right-aligned date16px at y18, time32px at y44; city remains left. No panel. Extend header touch/exclusion to84px. Preview had been pinned to Dec25 midnight to show near-full Moon; restore live UTC after checking examples.
Independent JPL Horizons DE441 topocentric airless reference (Seoul37.5665N126.978E): Dec5 2026 03:00UT Sun altitude29.843748deg; app horizon-adjusted screen y182 maps to about29.89deg. Dec24 15:00UT Moon altitude71.448415deg illumination99.40244%; app y67 and moon_z63/64 agree within display rounding/approximation. This validates two samples, not the whole century. X projection intentionally normalizes hour angle between rise/transit/set edges and includes a below-horizon return arc; it is a stylized all-sky animation, not azimuth or camera orientation. Do not silently replace that projection without a design decision.
Reference source https://ssd-api.jpl.nasa.gov/doc/horizons.html; raw responses under ignored local .codex-runs/sky-visibility/jpl-*-reference.txt.

User exact date format: YY-MM-DD(DDD) above HH:MM, both right-aligned at x454. Weekday calculated from the selected city local calendar date (Gregorian). Final interactive preview returns to live UTC, with host sample weather still labeled.

Final date-format native suite and day/night/rain/fog scenarios PASS; inspected Dec5(SAT) day screenshot. Restarted official interactive preview with no preset, live system UTC; runner PID13640 and interactive-live.log.
