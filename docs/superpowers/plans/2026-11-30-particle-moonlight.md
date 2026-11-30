# Particle Moonlight

Requested behavior: dark blue night particles, a moving moonlit reflection below the moon, exact original daytime colours from sunrise through sunset. Existing HUD, sky, text and physical simulation stay intact.

- [x] Write `water_light_check` covering exact original dense/spray/wake RGB565 colours, dark night, moving band, depth falloff, lunar illumination, cloud attenuation, sunrise restore, missing-data fallback. Observe missing implementation failure, implement and pass.
- [x] Separate lighting from particle physics. Precompute wave offsets per frame; share the production scene renderer and exporter. Use the existing water surface estimate for reflection depth.
- [x] Render and visually inspect day, current phase at night and synthetic full-moon captures. CTest 7/7 green. Verify ESP32-S31 firmware and live preview.

The reflection is a lightweight visual effect, not optical ray tracing. It widens and fades with depth, shifts with the moon, ripples with time and weakens with clouds, low lunar elevation and smaller illuminated fraction. Unknown solar data retains the original daytime palette. No change to particle positions or velocities.

Independent review is still unavailable due the previously reported usage limit. Author checked sunrise/sunset boundaries, RGB565 packing, edge/wake colours, bounded reflection factors, array indexing and embedded computation cost.
