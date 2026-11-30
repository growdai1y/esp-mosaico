# Underwater background

Approved direction: replace the daytime black horizon/tank with a subdued blue underwater gradient, retain blue particles, blend warm dawn/dusk near the surface, retain dark nights.

1. Add render checks for a non-black blue daytime tank, depth falloff, continuous horizon, and unchanged black night background; run to confirm failure.
2. Replace the black fade in `weather_render.c` with a horizon-to-water blend and depth gradient. Fade daylight water smoothly at solar boundaries. Keep calculation per row for the physical device.
3. Run renderer and full regression checks, regenerate production-renderer captures, inspect noon/dawn/dusk/night, build firmware and restart local simulator.

Completed: the new render check failed against the black background, then passed after the gradient change. All nine CTest checks passed. Inspected regenerated noon, sunrise, sunset and night captures; local simulator rebuilt and returned HTTP 200. ESP-IDF reported project build complete and generated the updated device binary; the surrounding PowerShell launcher returned status 1 after IDF completion, as in the preceding builds. No device flashing performed.
