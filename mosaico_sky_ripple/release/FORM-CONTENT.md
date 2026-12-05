# Sky Ripple

A small window onto another sky, with water you can touch.

Sky Ripple turns ESP-Mosaico into a living sky above an interactive water surface. Choose a city anywhere in the world, follow its local date, time and weather, and watch the scene move between daylight and night.

## Features

- Search cities in English or Korean, including Seoul, Hwaseong and New York. The interface is entirely English, and no map is required.
- Display the selected city's local date and time, with timezone and daylight-saving support.
- Show weather conditions and temperature, plus wind speed and direction.
- See the Sun, Moon, clouds, rain, snow and fog within the sky itself.
- Explore stars and constellation guides at night.
- Touch or drag the water to create ripples and spray. Tilt the device to move the water using its built-in IMU.
- Drag the bottom time rail to preview up to 12 hours before or after the current time.

## Hardware

ESP32-S31 ESP-Mosaico with its 480 x 480 touchscreen and built-in BMI270 IMU. No camera or expansion module is required. Configure Wi-Fi in Vibe Mode before launching the app. Wi-Fi is used for city search, time synchronization and weather updates.

## How to use

1. Tap the city/date/time area at the top to open city search.
2. Enter a city using the EN/KO keyboard, tap Search, then select a result.
3. Touch the water or tilt the device to interact with it.
4. Tap the weather information to open manual weather settings. Choose Use automatic weather to return to automatic updates.
5. Drag the bottom time rail to explore a different time; tap it to resume the current time.

## About the preview

The uploaded images are actual esp32sim captures of the native application, using illustrative weather presets. They are simulator screenshots, not photographs of a physical device. Manual weather is a visual preview. Real weather depends on connectivity and provider availability.

Sun/Moon altitude and lunar phase are calculated for the selected location and time. Horizontal movement uses a stylized rise/transit/set arc. This is an ambient display rather than a compass-aligned sky map or navigation instrument. Bundled timezone rules cover 2000-2099.

## Data and privacy

Weather and geocoding: [Open-Meteo](https://open-meteo.com/), with place data from [GeoNames](https://www.geonames.org/). Attribution and applicable CC BY 4.0 notices are included with the project. This build uses Open-Meteo's public non-commercial API, subject to its [terms and service limits](https://open-meteo.com/en/terms).

City queries and selected coordinates are sent to the provider. The app adds no analytics, advertising, account login, microphone or camera collection. City preferences are stored on the device.

Timezone data: IANA tzdata. Fonts: Noto Sans KR and DejaVu Sans. Application source uses Apache-2.0; third-party assets retain their respective licenses.

## Source and release

[Source code and build instructions](https://github.com/growdai1y/esp-mosaico/tree/feat/sky-ripple-global-ui/mosaico_sky_ripple)

Version 1.1.1 is a release candidate. The latest firmware still requires acceptance on a physical device before public release.
