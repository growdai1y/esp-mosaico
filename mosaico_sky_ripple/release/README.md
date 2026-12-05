# Sky Ripple

A living sky above water that responds to your touch and the way you hold ESP-Mosaico.
Choose a city, watch its local time and weather, and send ripples across the surface.

![Sky Ripple daytime preview](media/day.png)

## A small window onto another sky

Sky Ripple combines a local clock, weather scene and interactive water surface on the
480 x 480 display. Search for a city anywhere in the world: Seoul, Hwaseong, New York
and more. The interface is English; the on-screen keyboard accepts English and Korean.

- City-local date and time, including daylight saving and fractional UTC offsets.
- Weather conditions, temperature, wind speed and wind direction for the chosen city.
- A changing sky with the Sun, Moon, clouds, rain, snow and fog.
- Stars and subtle constellation guides at night; tap to explore their names and details.
- Touch-driven ripples and spray, plus water that responds to the built-in IMU.
- A bottom time rail for exploring up to 12 hours before or after the current time.
- Saved city and constellation preferences between sessions.

![Night preview](media/night.png)

## Start using it

1. Configure Wi-Fi in Vibe Mode before launching Sky Ripple.
2. Tap the city at the top to open Search city.
3. Enter a name with the EN/KO keyboard and press Search.
4. Choose a result; your clock, sky location and weather follow that city.
5. Touch or drag the water. Tilt the device to see the water respond.

![Korean city-name input](media/search-ko.png)

| Control | Action |
| --- | --- |
| City/date/time at the top | Tap to search for a city |
| Weather/wind at the bottom | Tap to preview manual weather settings |
| Long-press either information area | Open weather settings |
| Bottom rail | Drag to hold a time preview; tap to resume the live clock |
| Visible constellation | Tap for its name; tap again for details; hold for styling |

Manual weather is a visual preview and is marked Manual. Choose Use automatic weather
in weather settings to return to the selected city's weather.

## Hardware and connectivity

Designed for the ESP32-S31 ESP-Mosaico with its 480 x 480 touchscreen and built-in
BMI270 IMU. No camera or expansion module is required. Wi-Fi is needed for city
search, initial internet time synchronization and weather updates. The app reuses
Wi-Fi preferences from Vibe Mode; no API key or app account is required for this
non-commercial build. Firmware installs as an ordinary IDEA alongside Vibe Mode.

## What the sky represents

The Sun/Moon calculation uses absolute time and the selected coordinates. Altitude,
lunar phase and day/night lighting are calculated; the horizontal travel is a
stylized rise/transit/set arc, not a compass or an augmented-reality star map.
The screen is not a navigation or astronomical measurement instrument.

Bundled timezone rules cover 2000-2099. If internet time is unavailable at startup,
the app can use its built-in reference until synchronization succeeds; offline
startup is not proof that the displayed time is current. Weather refreshes about
every 15 minutes and may be unavailable or delayed during network/API outages.

## Preview images and release status

The images on this page are captures of the shared native simulator implementation.
The simulator uses illustrative weather presets; the hardware build fetches city weather.
These captures demonstrate rendering, not physical IMU or touch acceptance.
Version 1.1.1 is a release candidate; latest physical-device acceptance is still pending.

![Rain preview](media/rain.png)
![Fog preview](media/fog.png)

## Data, privacy and credits

City searches send the typed city query to Open-Meteo; weather requests send the
selected coordinates. Standard network metadata is handled by the provider.
The app has no added analytics, advertising, account login, microphone or camera use.
The city selection is stored on the device.

Weather and geocoding: [Open-Meteo](https://open-meteo.com/), with city data from
[GeoNames](https://www.geonames.org/), under CC BY 4.0. This build uses the public
non-commercial API; commercial reuse and service limits follow
[Open-Meteo's terms](https://open-meteo.com/en/terms).

Timezone data: IANA 2026f via tzdata 2026.6. Font assets: Noto Sans KR and DejaVu Sans.
See the included Notices attachment and source repository for attribution and licenses.
Original application source carries Apache-2.0 SPDX headers; third-party materials
retain their own licenses.

[Source code and build instructions](https://github.com/growdai1y/esp-mosaico/tree/feat/sky-ripple-global-ui/mosaico_sky_ripple)
