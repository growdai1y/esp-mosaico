# Sky Ripple Readable UI Implementation Plan

> Execute inline with executing-plans. User requested proceeding with the previously proposed UI improvements.

**Goal:** Make the 480x480 city UI readable and easier to touch.
**Architecture:** Preserve the shared C renderer and city service. Separate editing and results states, with two large result cards and persistent query when returning to edit.
**Tech Stack:** C, GSP native simulator, ESP-IDF.

## Design and constraints
- No map; English UI with English/Korean query input.
- Primary text 24px (1.5x existing masks), secondary text 16px.
- Keyboard targets 44x56px, bottom actions 60px high; preserve R60 visible area.
- Search opens results, back returns to editing without losing query, edit back closes.
- Two 104px result cards per page; country/admin context, no long IANA labels.
- Home: larger time/city/temperature, grouped supplementary date/UTC/wind.
- Press feedback remains visible until release.
- Keep existing project/build dependencies and unrelated work intact. No automatic commit/push.

## Review focus
Stale replies after returning to edit; pagination selecting wrong city; Korean composition after back; rounded corners; long city/weather text overlap.

## Tasks
- [x] Add behavioral regression coverage for results/edit navigation, large result-card selection and pagination. Observe fail.
- [x] Implement screen state and enlarged renderer/control layout; preserve existing input/search tests.
- [x] Run check-global.ps1; native simulator live search flows and inspect screenshots.
- [ ] Build firmware, install through official CLI, inspect actual device capture and status.

## Ledger
User explicitly said proceed after concrete layout proposal. Routine dimensions and implementation are builder decisions. Continue in place to preserve uncommitted global-city implementation and SDK junctions.

- User steering: test esp32sim first; do not deploy this revision yet.
- Native suite passed: English/Korean composition, edit/back, stale responses, offline recovery, card gaps, pagination, city application, clock/DST, places, timezone and IMU.
- Live simulator passed New York, Seoul-si and Hwaseong-si flows, result pagination, preserved query and weather settings; native backend exits with error=0.
- Independent review identified a literal ?C introduced by shell encoding; replaced with ASCII-safe UTF-8 octal escapes and visually verified degrees in simulator.
- Reviewed R60 footer clearance; attribution moved up and weather actions inset 32px.
