# Coco verification

Treat the real ESP-Mosaico device workflow as the target for every Coco change. Use the Windows native `esp32sim-s31.exe` with `--board mosaico` for interactive verification. Launch with `tools/run-native-esp32sim.ps1` and provide the simulator's built-in control URL so the user can test directly. Do not open an unrelated web page, ESP-GSP preview, or WASM preview as a substitute. Test on physical hardware only when requested.

The user's ESP-Mosaico is square. Render its 480 × 480 preview without circular clipping. The accepted simulator is the native Windows esp32sim Mosaico board profile on port 8800.
