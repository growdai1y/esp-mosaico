# Sky Ripple: IDEA Center submission kit

## Ready-to-paste listing

- **Title:** Sky Ripple
- **Version:** 1.1.1
- **Content type:** Software
- **Category:** Tools (current mosaico.ai category ID 30, fetched 2026-12-05)
- **Short summary:** A living sky and touch-responsive water, with city-local time and weather.
- **Tags:** Clock, Weather, Interactive, Water, Astronomy
- **Hardware:** ESP32-S31 ESP-Mosaico core; no camera/expansion module required.
- **App language:** English; city search accepts English and Korean.
- **Default listing language:** English. Both required device-locale containers intentionally use English copy, matching the author's language preference.
- **Source:** https://github.com/growdai1y/esp-mosaico/tree/feat/sky-ripple-global-ui/mosaico_sky_ripple

Use release/README.md as the full listing, release/CHANGELOG.md as the changelog,
and release/media/ images as covers. All screenshots are authentic native
simulator captures using illustrative weather presets. Icon is original vector artwork;
release/icon.svg and tools/release/generate_icon.py retain its source.

## Files ready now

- dist/sky-ripple-1.1.1-ideas.zip: complete upload ZIP, 24 regular files.
- dist/sky-ripple-1.1.1.irisfw: standalone firmware for the manual website form.
- dist/SHA256SUMS.txt: checksums of both immutable artifacts.
- dist/release-report.json: local provenance and verification status.
- release/QUICKSTART.md, NOTICES.md and license attachments: included in the ZIP.
- mosaico-ideas.json: reproducible author metadata input.

## Verified

- Pinned ESP-IDF 7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe; target esp32s31.
- Latest firmware built as 1.1.1 with normal application update packaging.
- CLI project package succeeds; independent project validate returns valid/ok.
- English and zh-CN display resources, glyph bounds, icon format and all hashes validated.
- Packaged firmware byte-identical to the standalone built bundle.
- Native tests: city input/selection/pagination, timezone/DST, parsing, IMU model,
  star visibility and partial-render equivalence.
- Native scenarios: day, night, rain and fog, plus English/Korean city selection.

## Remaining before public submission

1. Install and accept this exact 1.1.1 firmware on hardware: touch/tilt, Wi-Fi,
   saved city after reboot, local date/time, weather refresh and Vibe Mode return.
   The earlier 1.1.0 hardware result does not validate the latest candidate.
2. Review screenshots, product copy and data attribution.
3. Sign in to the author's mosaico.ai account. Decide new IDEA versus replacing
   an existing unsubmitted draft using its actual public_id.
4. Create/review a cloud draft, then submit it for review on the website.

No device write, account login, cloud draft creation or review submission has
been performed as part of this preparation task.

## Upload an approved candidate through the official CLI

Run from the consuming Vibe workspace using a Python environment with the SDK's
requirements-ideas.txt and ESP-Iris requirements installed:

```powershell
python mosaico.py project validate C:/dev/esp-mosaico-sky-ripple-publish/mosaico_sky_ripple/dist/sky-ripple-1.1.1-ideas.zip --json
python mosaico.py account login
# Create a new IDEA draft only after confirming that this is a new project:
python mosaico.py project upload C:/dev/esp-mosaico-sky-ripple-publish/mosaico_sky_ripple/dist/sky-ripple-1.1.1-ideas.zip --create --yes --json
# For an existing unsubmitted draft, use --update ACTUAL_PUBLIC_ID instead.
```

The CLI consumes the existing ZIP and does not build it. A successful upload is
only a draft; publishing/review happens separately. If a create response is lost,
inspect the account's drafts before repeating it. Do not invent an IDEA code or
put account identifiers in the package.

Manual website alternative: Publish > Software, paste the supplied listing,
upload the standalone .irisfw and supplied covers, then save a draft.

## Build and package again

Build system-update-bundle in the pinned SDK environment; do not use a flashing
command merely to build. Copy the resulting .irisfw to the configured dist path,
then run project package --project APP --output APP/dist/sky-ripple-1.1.1-ideas.zip
and project validate again. Changing any included byte requires a new ZIP/checksum.
Generated device text needs FreeType/libraqm on the publication host; this local
Windows preparation reused the existing MSYS2 runtime with a matching FreeType DLL.
No fonts or manifests were patched to bypass validation.

## External-service and content notes

Open-Meteo's free public API is for non-commercial use and has service limits:
https://open-meteo.com/en/terms . Commercial distribution must use an appropriate
service arrangement. Attribution remains in the listing and Notices attachment.
City query/coordinates go to the provider; no app login, analytics, audio or camera
collection is added. Time and weather depend on connectivity/provider availability.

Sky paths use calculated altitude and lunar phase with a stylized horizontal
rise/transit/set arc; do not market them as compass-accurate or AR tracking.
