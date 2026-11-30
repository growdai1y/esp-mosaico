# Night Motion Policy

Final user requirements: startup wave 5 / viscosity 5; viscosity input range 0..10; every sunset force wave 0 / viscosity 10; night manual edits last only that night; sunrise restores the user's preceding daytime settings, never fixed 5/5 after a daytime edit. Night touch attraction, stir and reset are <=50% strength.

- [x] Add deterministic night_motion_check, observe missing implementation failure, implement solar-period policy and pass.
- [x] Apply once per night identifier across midnight/21:00/04:00. Preserve daytime preferences separately from temporary night edits. Reset every later sunset, including skipping a daytime poll.
- [x] Touch/stir force and reset gravity/rotation use 0.4 scale at night; timestep/pressure solver stay unchanged. Viscosity editor accepts 10, rejects 11. Daytime interaction scale is exactly 1.
- [x] Change startup wave default to 5, preserve the legacy strength-10 physical calibration by explicitly setting that fixture's input to 10. Full CTest 8/8 passes.
- [x] Real ESP32-S31 firmware built successfully. Update the same production scene exporter, snapshots and live preview. No device flashing performed.

Verification covers manual wave/viscosity values surviving repeated polls and midnight, restoration of custom daytime 12/2 after temporary nighttime 19/9, next sunset forcing 0/10 again, reduced actual isolated-particle acceleration during touch/reset, slower reset phase, missing solar data not overwriting settings, and viscosity input boundaries.

Scope: daytime preference backup follows the application's in-memory settings lifetime. This change does not add persistence for the existing wave/viscosity editor across power cycles. The existing weather-region NVS persistence is unchanged.
