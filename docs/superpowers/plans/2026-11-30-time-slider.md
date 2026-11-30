# Time Preview Slider

Final requirements: footer slider shares y=449 with reset/settings, default thumb x=240, bounds -12h/+12h. On release return smoothly to centre with duration proportional to travel, not a fixed four seconds. The displayed effects must follow the thumb's current position throughout the return.

- [x] Pure control model + failing initial build, then tests for hit capture, avoiding other buttons and existing water gestures, offset bounds, displayed time, smooth monotonic return, distance-based duration and interrupted return/re-grab.
- [x] Track x=84..396, centre=240, thumb radius13; labels -12h/0/+12h and preview offset. Return duration = 1.5s * abs(offset)/12h, minimum 0.15s; smoothstep easing. No immediate snap after release.
- [x] A single offset drives both rendered thumb and preview timestamp. Render solar/lunar arc, sky colours, water lighting and captions using that timestamp; clock also follows preview time.
- [x] Keep actual OS/device time, weather-service clock and solar setting policy on real time. Preview must not permanently change wave/viscosity preferences or refetch the weather for another hour.
- [x] Thread-safe UI state; touch capture prevents stirring water or triggering reset/settings while dragging. Main and settings clocks update while the thumb returns.
- [x] CTest 9/9 passed; ESP32-S31 firmware built successfully. Captures at -12h, real time, +12h and halfway return +6h generated from production renderer. Live simulator restarted with updated controls.

Visual output: `helloworld/docs/day-cycle/time-slider.png`. The captured fixture's real reference time is 2026-12-01 00:00 KST and weather is fixed; the day data spans yesterday through upcoming days. Independent reviewer remained unavailable under the earlier usage limit; author checked bounds, snapshot locking, input priority, monotonic timing, release/re-grab, and strict separation of real/preview time.
