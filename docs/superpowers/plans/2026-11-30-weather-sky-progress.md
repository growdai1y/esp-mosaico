# Progress — 2026-11-30-weather-sky

- Base: f761ccd; branch feat/weather-sky. Preserve existing uncommitted symbol-keyboard and Hello 승재 changes.
- Ruling: Use the current checkout on a feature branch so the installed simulator environment and prior pending edits remain available. Do not push or merge this feature during implementation.
- Pre-flight: Task 2 consumes validated WeatherSnapshot/WeatherLocation from Task 1; Task 3 consumes service snapshots and pure visuals. No interface conflicts.
- Task 1: complete. weather_check passed: arc endpoints/noon, midnight/night, wind, precipitation, Korean AM/PM date, malformed JSON, query escaping.
- Task 2: complete. weather_service_check passed: refresh/retry, last-good data, region generation race, persisted region, midnight. Real WinHTTP forecast received for Dongtan; ESP build verification ongoing.
- Task 3: complete. CTest 4/4 passed, live HTTPS valid, rendered day/rain/night/settings verified. Transparent date/AM-PM clock and right weather/wind/neighborhood HUD added. ESP32-S31 firmware built successfully, 3,461,968 bytes, 17% app partition headroom. No physical flash/runtime test performed.
- Ruling: Region search is domestic (countryCode=KR); Dongtan uses a curated station-area coordinate because the upstream geocoder does not index it. This avoids selecting overseas same-name towns. Cost: overseas region search is not offered.
- Ruling: The isolated caption impact regression now uses its original fixed greeting geometry; editable greeting geometry had changed its contact settling phase. Live-default wave and buoyancy checks still use Hello 승재!! and pass.
- Ruling: Added canonical Windows C++ system-header path after reproducing the compiler's MAX_PATH failure and proving the canonical include fixes the minimal charconv probe.
- Final review: independent reviewer request failed due account usage limit; perform explicit author review and report that limitation.
- Final: fixed persistent-region save failure being hidden by a subsequent successful weather fetch. Regression was observed failing, then passed with the persistence-error status retained. Whole CTest suite 4/4 green.
- Final: author review completed for JSON validation/depth, task lifetime, region races, secrets, clock/layering and startup failure. No known important findings remain; hardware operation still requires device validation.
- Final: browser host unavailable; visual verification used deterministic generated frames, and live simulator HTTP/backend readiness was verified separately.
- Ruling: Keep original dependency lock entries; the local installed BSP resolved different peripheral versions during verification. Restore only this build-generated lock change so unrelated dependency downgrades are not part of the feature.
- 2026-12-01 release review: independent review found partial Wi-Fi initialization was not cleaned up if handler registration/configuration/start failed. Track each successful acquisition separately and unregister callbacks/deinitialize the driver before releasing the event group, even when Wi-Fi never started. Normal weather, preview-time separation and solar-policy paths had no important findings. All nine automated checks and live HTTPS forecast validation passed before upload.
