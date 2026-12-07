# Mosaico native voice client

ESP-IDF firmware for ESP32-S31 Mosaico hardware and its native simulator. It records I2S0
mono PCM16 at 16 kHz during push-to-talk, connects to a PC WebSocket session,
and plays the server's mono PCM16 response at 24 kHz. MOCHI face updates remain
independent of network/audio work. Retained Recovery, immutable partitions, Iris
screen mirroring and the official system-update bundle remain integrated.

The canonical source is this independent SDK application repository. The root
ESP-Mosaico voice project links to it and owns the PC server/simulator launcher.
No physical board flashing is part of this workflow.

Activate the pinned SDK environment with the workspace's documented PowerShell
setup, then run `python tools/build_voice.py`. The script verifies the exact IDF
SHA, uses the pinned low-noise runner, and builds the official
`build/mosaico_voice_client-system-update.irisfw`. Windows builds apply the
established `-no-canonical-prefixes` toolchain workaround. Build logs stay under
`.codex-runs/idf-low-noise-build/`. The shared retained bootloader is consumed by
the official bundle target; the application does not replace its partition prefix.

Hardware uses Vibe Mode's public shared Wi-Fi configuration and automatically
discovers a PC advertising `_mosaico-voice._tcp.local.` on a trusted home LAN.
The strict home profile uses WS without a token; the PC must explicitly enable
home mode. Missing Wi-Fi/service configuration leaves MOCHI and Recovery available.
ES8311 ADC/DAC and amplifier lifecycle use public BSP/codec APIs; acoustic hardware
acceptance remains to be performed on a physical board.

Build the explicit simulator platform separately:

```powershell
python tools/build_voice.py --sim --build-dir build-sim-home
```

Run the root project's `mosaico_voice_client/tools/run_voice_sim.py` with
`--build-dir build-sim-home`. The simulator uses `--chip s31 --board mosaico --net nat`
and open SSID `mosaico-voice`. Its loopback PC-server gateway is `10.0.2.2`.
Runtime UART CONFIG supplies URL and token after `VOICE CONFIG_READY`; credentials
are never embedded in firmware defaults or browser URLs. See the transport README
for exact markers, resource limits and PTT ordering.

Components:

- [app_voice_transport](components/app_voice_transport/README.md): session/turn
  protocol, bounded queues, WebSocket, UART and Wi-Fi lifecycle.
- [app_voice_audio](components/app_voice_audio/README.md): I2S channels and ES8311 codec,
  half duplex rates and DMA completion.
- [app_voice_face](components/app_voice_face/README.md): all thirty original MOCHI
  assets and their animation lifecycle, GSP rendering and pointer PTT.
- [main](main/README.md): initialization and dependency wiring.

Host checks compile `tests/test_voice_wire.c` and `tests/test_voice_frame.c`
with a native C compiler and `-Wall -Wextra -Werror`. Face component tests validate
animation lifecycle and every original composited GIF frame. End-to-end acceptance
requires the real PC STT/Codex/TTS providers and native I2S output capture; browser
microphone permission and audible playback remain explicit user interactions.

Run all native transport/audio/discovery tests with:

```powershell
python tools/test_voice.py --cc C:/dev/esp-mosaico-sdk/w64devkit/bin/gcc.exe
```

The audio regression compiles the real production audio source against a fake
100 Hz RTOS clock and DMA callbacks. It requires four completions before success,
checks the absolute 500 ms timeout, and rejects zero-tick waits. The earlier
5 ms wait truncated to zero ticks at 100 Hz; the real simulator reproduced that
failure before the monotonic deadline fix.
