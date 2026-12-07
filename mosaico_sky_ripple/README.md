# Sky Ripple - Global cities

Sky Ripple is a 480 × 480 interactive sky and water app for ESP32-S31 Mosaico.
Touch creates ripples and spray; the IMU keeps the water aligned with gravity.
The sky follows the selected city's position and absolute time, with live local
weather, the Sun, Moon and constellations.

## Choose a city

Tap the city/date/time area at the top to open **Search city**. Type a city, press **Search**,
then tap a result. There is no map. Results show the city, administrative area,
and country so similarly named places can be distinguished.

- **EN / KO** switches the touch keyboard between English and Korean input.
- Korean composition and backspace are supported. Search for `서울시`, `화성시`,
  `뉴욕`, or English names such as `Seoul`, `Hwaseong` and `New York`.
- The interface, result language, menus, weather and constellation text are English.
  Korean characters remain available for search queries; city names can retain
  their usual Latin accents.
- Search needs Wi-Fi. Loading, empty, offline and failed searches have separate
  messages. A failed or cancelled search keeps the current city.
- The selected city and timezone survive a restart. Existing saved Korean
  coordinates are preserved as **Saved location** until another city is chosen.

Time synchronizes with SNTP as UTC. The clock displays the selected city's date,
local time, including daylight saving and fractional offsets.
Bundled IANA data covers 2000–2099 and works offline under its published rules.
The astronomy clock remains absolute: choosing a timezone changes the displayed
calendar, not the instant used to calculate the sky. Weather is requested for the
selected coordinates and refreshed every 15 minutes. An old city's late weather
response cannot replace the new city's weather.

Wi-Fi settings come from retained Vibe Mode preferences. At startup the app waits
up to 12 seconds for time synchronization. If no trusted time is available, the
existing offline reference starts at 2027-01-01 12:00 KST and is displayed in the
selected timezone until synchronization succeeds.

## Controls

- Touch or drag the water for ripples and spray, including while tilted.
- Tap the top city/date/time area to search. Tap bottom weather/wind text for weather settings; holding either area for 650 ms also opens them.
- The bottom rail previews ±12 hours; tap it to return to the running clock.
- Tap a constellation to show its name; tap its visible name again for details.
  Hold a constellation to change star and line styling.

## Build a Vibe Mode update

Use ESP-IDF exactly `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe` (6.2), target
`esp32s31`, ESP-GSP 1.5.1 and GSPC 0.6.1. The app references the public Mosaico BSP
and utils through the sibling workspace. The current local layout is:

```text
C:/dev/esp-mosaico/
  mosaico_sky_ripple/
  vibe-workspace/                 # workspace link
C:/dev/esp-mosaico-sdk/
  idf/
  idf-tools/
  iris-host/
```

Activate the installed IDF environment, then build:

```powershell
$app = 'C:/dev/esp-mosaico/mosaico_sky_ripple'
$sdk = 'C:/dev/esp-mosaico-sdk'
$env:IDF_TOOLS_PATH = "$sdk/idf-tools"
$env:PYTHONUTF8 = '1'
. "$sdk/idf/export.ps1"
idf.py -C $app -B "$app/build-iris" -D IDF_TARGET=esp32s31 `
    -D "ESP_IRIS_PYTHON=$sdk/iris-host/Scripts/python.exe" system-update-bundle
```

Install `build-iris/mosaico_sky_ripple-system-update.irisfw` through the workspace's
`mosaico.py iris system-update` workflow. Preserve the board identity, retained
Vibe Mode, credentials and user data. Do not use raw flash commands.

The Windows GCC 16.1.0 workaround, when needed, is to set `CPLUS_INCLUDE_PATH` to
its `include/c++/16.1.0/riscv32-esp-elf/rv32imafc_zicsr_zmmul_zaamo_zalrsc_zca_zcf/ilp32f/no-rtti`
directory before building. Build outputs, component downloads and local logs are
not source assets and are ignored by Git.

## Readable city UI preview

The city search editor and results are separate screens. Primary labels use
24px text, keyboard targets are 44x56px, and search/navigation actions are 60px
high. Results show two large city cards per page. Back from results preserves
the query for editing; Back from the editor returns home. Home city, time and
temperature labels are enlarged. English UI and English/Korean input remain.

This UI revision is verified in the native simulator first; device delivery
is pending review of the preview. Simulator weather is sample data.

The home sky preview keeps city at the top left and right-aligned
`YY-MM-DD(DDD)` above `HH:MM` at the top right, with two transparent text
lines above the lower rail: weather (temperature) and wind speed (direction).
There is no weather icon or dark header. Stars and constellation guides fade out
in daylight and opaque weather. At night, main stars are larger and guides
remain subtle; invisible daytime constellations have no touch targets. Sun/moon disks are enlarged with
stronger contrast, and time-rail touch height is 49px. Simulator presets use
`WATER_PREVIEW_SCENE=day`, `night`, `rain` or `fog`; omit it for live system UTC.
All host weather remains explicitly Sample. `tools/quality/sky_sim_check.py`
captures these four scenarios with the shared native backend.

## Verify and preview

```powershell
./tools/quality/check-global.ps1 -Live
python ../vibe-workspace/mosaico.py project sim --project . --headless --duration 3
```

Run the simulator command from the workspace if its configuration cannot be
resolved from the application. The Windows native preview uses live city search
and system UTC, with weather explicitly marked **Sample**. Other host platforms
provide offline search and sample weather. The device uses live weather.
`tools/quality/global_sim_check.py` drives English/Korean searches and city
selection through the real native UI; captures are saved under `.codex-runs/`.
IMU and physical display behavior require the board.

## Data and attribution

City search and weather use [Open-Meteo](https://open-meteo.com/). Location data and
Korean aliases are based on [GeoNames](https://www.geonames.org/), licensed under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Search is worldwide;
Korean aliases supplement the provider's multilingual coverage for 6,160 cities.
See [city data provenance](tools/cities/README.md) for coverage, ambiguity handling
and reproducible generation. Provider terms and network availability apply.

Timezone tables use IANA 2026f via pinned tzdata 2026.6. See
[timezone data and verification](tools/timezones/README.md) for licenses, supported
dates and regeneration. Future offsets follow those published rules; regenerate
when timezone legislation changes.

Search text uses Noto Sans KR masks, including modern Hangul, and additional
Latin city-name masks from the bundled DejaVu font. Their licenses are retained
under [tools/region](tools/region/) and [UI fonts](components/app_water/ui/fonts/).
Legacy domestic geometry is no longer compiled or displayed.
