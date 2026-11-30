# Sunrise and sunset particle reflection

- Add warm sunlight to the existing particle lighting renderer, following the displayed sun position.
- Use gold at sunrise and orange at sunset. Limit the effect to the first/last 45 minutes of daylight, with a smooth five-minute horizon fade.
- Reuse the moon reflection ripple, distance, depth, and cloud attenuation; retain the exact midday palette.
- Use the slider's displayed timestamp so preview position and reflection remain synchronized.

Implemented in `water_light.c`. Regression checks cover sunrise/sunset direction, warm colour, depth/cloud attenuation, unchanged daytime colours, and second-by-second continuity at both solar boundaries.

Validation: all nine CTest checks passed; ESP32-S31 firmware build passed. Production-renderer sunrise/sunset captures regenerated and inspected. Device flashing was not performed. Independent review was unavailable because the reviewer account reached its usage limit; implementation and regression results were reviewed locally.
