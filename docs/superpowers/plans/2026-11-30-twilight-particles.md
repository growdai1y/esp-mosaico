# Smooth Twilight Particle Colours

User request: remove abrupt day/night particle palette swaps, including when scrubbing the time slider.

- [x] Add failing regression comparing consecutive seconds around both sunrise/sunset, including particles near either end of the moon path and core/edge colours.
- [x] Compute a deterministic smoothstep daylight weight over sunrise +/-45 minutes and sunset +/-45 minutes. Fully daytime retains the exact original palette. Unknown solar data preserves the original fallback.
- [x] Blend core, edge and wake palettes in RGB before RGB565 packing, using the displayed preview timestamp. Do not add a wall-clock animation that lags behind the slider.
- [x] Fade moon reflection to zero at the night-arc horizon so moon appearance/disappearance does not introduce another palette discontinuity.
- [x] CTest 9/9 green, ESP32-S31 firmware build complete, captures refreshed and simulator restarted.

This request supersedes the earlier abrupt sunrise restoration: at the precise sunrise/sunset instant, particle colours are halfway between night/day. Outside the 90-minute transition windows, the original day or dark night palette is used. Caption and physical setting schedules remain at the actual solar boundary.
