# Mosaico Coco

Coco sends recorded voice and on-screen text directly from ESP-Mosaico to the OpenAI API. No PC conversation gateway is required.

Fixed interface text is in English. AI replies continue to follow the language of the question. Additional animations numbered 31 and above, including tap and petting reactions, have been removed from the application.

- The home screen contains the character, a Settings button at the top right, and voice and text controls at the bottom. The text icon opens a large Korean/English keyboard. Shift applies to the next character only.
- Hold the microphone control or hardware AI button to speak, then release it to submit a recording of up to eight seconds. Icons indicate recording, sending, and answer playback, then return to the ready state.
- Settings provides character size adjustment (50-150%) and volume adjustment (0-100%, default 50%). History retains the latest question and answer, or the failed question and error details, across restarts. Settings and History use 24px text.
- Spoken answers use the `marin` voice with instructions for a calm, natural, gently cheerful delivery.
- The bottom voice control is a 288x68 rounded box with an icon on the left and a centered caption in the remaining space: `Hold to talk`, `Recording...`, `Sending...`, or `Answering...`. A separate 68x68 text button sits to its left. Use the checkmark to submit text and the close button to dismiss the editor. Text questions also receive spoken answers and are saved in History.
- On failure, the character keeps its error expression while the recording control immediately becomes available for retry. History stores the failed question and error cause. If speech synthesis fails, the generated text answer is preserved too.
- Voice processing follows recording -> transcription API -> Responses API -> speech synthesis API. Default models are `gpt-transcribe`, `gpt-5.4-mini`, and `gpt-4o-mini-tts`. Text input goes directly to the same Responses API.
- AI requests use only `api.openai.com` endpoints `audio/transcriptions`, `responses`, and `audio/speech`. HTTPS certificates are verified; NTP synchronizes the clock. Current information such as weather and news is retrieved through OpenAI's `web_search` tool. Returned sources appear below the answer.
- Up to four recent conversational turns are kept in RAM using transcribed questions and text answers. Context resets after 30 minutes without a request. Searches without an explicit location use the configured default location.

## Device setup

Wi-Fi credentials are read from Vibe Mode. An SSID configured under **Mosaico Coco** in `menuconfig` takes precedence for that build.

The OpenAI API key is not embedded in the firmware. Run Coco, connect through the PC USB setup page, paste your key, save it to the device, and restart. Follow the [USB setup guide](setup/README.md).

Keys are stored in the `coco_keys` namespace of the protected shared `sysmeta` NVS partition. They can be reused when Coco is reinstalled after normal Vibe application replacement. Keys of up to 1024 bytes are supported independently of the 256-byte limit for ordinary Shared information strings. On first startup, a legacy key in `nvs/coco` is copied, verified, and then removed from its old location.

**View OpenAI key** in Settings displays the saved value. Tap **Delete OpenAI key** twice to remove that key from both protected and legacy storage. After deletion, configure a new key over USB and restart. A factory reset also clears the key. Devices without a key still provide the USB setup screen.

## Building and installing through Vibe Mode

The pinned ESP-IDF revision is `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe`, targeting `esp32s31`. BSP and utility dependencies are under this repository's `vibe-workspace/submodule`. RTTI and exceptions are enabled to avoid an incomplete header variant in the Windows GCC 16 package.

Prepare the ESP-IDF environment, then run from the repository root:

```powershell
$env:IDF_TARGET = 'esp32s31'
$env:IDF_TOOLS_PATH = 'C:/dev/esp-mosaico-sdk/idf-tools'
# This Windows toolchain needs its normalized multilib header directory.
$env:CPLUS_INCLUDE_PATH = 'C:/dev/esp-mosaico-sdk/idf-tools/tools/riscv32-esp-elf/esp-16.1.0_20260609/riscv32-esp-elf/riscv32-esp-elf/include/c++/16.1.0/riscv32-esp-elf/rv32imafc_zicsr_zmmul_zaamo_zalrsc_zca_zcf/ilp32f'
python vibe-workspace/submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py --project mosaico_coco --idf-path C:/dev/esp-mosaico-sdk/idf doctor
python vibe-workspace/submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py --project mosaico_coco --idf-path C:/dev/esp-mosaico-sdk/idf build
python vibe-workspace/mosaico.py iris system-update --project mosaico_coco
```

This preserves retained Vibe Mode regions and device settings. The normal application does not perform OTA writes; USB Iris provides status, logs, and entry into Vibe Mode. A new image is marked healthy after display, audio, network-driver, and worker initialization succeeds. Setup-only startup is also marked healthy when USB setup and the display are available without an API key.

## Verification

The [protocol tests](tests/test_openai_protocol.c) cover WAV multipart encoding, Responses web-search requests, source and answer parsing, TTS requests, and rejection of invalid responses. To exercise the device text-input path:

```powershell
python vibe-workspace/mosaico.py iris rpc 0xc0c0 1 --payload "Reply only with OK" --project mosaico_coco
```

Development Iris RPC `0xc0c0/1` queues a UTF-8 text question. The answer is spoken and recorded in History. RPC `0xc0c0/2` records eight seconds through the normal microphone path and plays the OpenAI voice response.

Legacy `server.mjs`, `text.html`, and gateway tools are reference material for the earlier PC relay approach. `tools/run-native-esp32sim.ps1` boots the checked-in System Update bundle in the native Windows Mosaico simulator at `http://127.0.0.1:8800/run.html`. On this PC it uses the existing native simulator binary, bootloader and web assets under `build/native-esp32sim` and the ROM from the ESP-IDF tools directory. It reads `OPENAI_API_KEY` (or `OPEN_API_KEY`) from the project’s `.env` and loads it into the simulated settings partition with the virtual Wi-Fi credentials. The launcher removes the temporary settings image after startup. `-Check` captures the boot screen and exits. Validate Wi-Fi and the physical microphone and speaker on real hardware.

For OpenAI requests in native ESP32sim, use the simulator firmware profile. The simulator does not model the S31 ECC accelerator used during TLS by the device release. The simulator profile uses software cryptography and verifies server certificates with the same certificate bundle. Build it from the Coco directory with the ESP-IDF environment active, then start it with `-SimulatorFirmware`.

```powershell
$simBuild = 'build/native-esp32sim/firmware'
idf.py -B $simBuild "-DSDKCONFIG=$simBuild/sdkconfig" '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.sim.defaults' build
./tools/run-native-esp32sim.ps1 -Stop
./tools/run-native-esp32sim.ps1 -SimulatorFirmware
```

For SDK dependencies stored outside `vibe-workspace/submodule`, pass `-DMOSAICO_UTILS_ROOT=<path>` and `-DMOSAICO_BSP_ROOT=<path>` to `idf.py`.

### Telegram chat

Telegram is optional and starts unconfigured on a fresh device. The Chat icon appears once a valid profile is saved and Coco has restarted. To configure a physical Mosaico, open **Set up Telegram chat** on [Coco USB Setup](https://growdai1y.github.io/coco-setup/). Save the bot token, chat ID and display names for both directions, then restart Coco. These settings are retained in `sysmeta` through normal Coco removal and reinstallation. See the [USB setup guide](setup/README.md).

#### Native ESP32sim

Add `TELEGRAM_COCO_BOT_TOKEN` and `TELEGRAM_CHAT_ID` to the project’s `.env`. The launcher provisions them into the simulated device’s `sysmeta` settings. The ID identifies the permitted private Telegram conversation and sender. The launcher still accepts `TELEGRAM_DADDY_ID` when `TELEGRAM_CHAT_ID` is absent. The firmware uses the bot API directly over HTTPS. The simulator’s loopback microphone service only supplies PC microphone audio to the guest.

Set `TELEGRAM_CHAT_DISPLAY_NAME` for incoming messages and `MOSAICO_CHAT_DISPLAY_NAME` for messages sent from Coco. Each name uses a single line of up to 64 UTF-8 bytes. The defaults are `Telegram` for incoming messages and `Coco` for outgoing messages.

Tap the paper-plane icon at the top left to open **Chat**. Outside that screen, the device polls every 30 seconds and shows an unread count above the icon. It polls immediately when opening Chat and every 15 seconds while it is open. Native ESP32sim uses the host clock for these intervals. Chat retains yesterday and today in Korea Standard Time, up to 8 KiB of UTF-8 message text and 64 entries. It removes expired entries when opening and during regular polling, then drops the oldest entries when either limit is reached. Typed messages are sent verbatim. Holding and releasing the microphone records and transcribes speech with OpenAI, then requests one function call to send the original transcript to the permitted conversation.

Coco saves chat messages and the Telegram update position together in device NVS. Native ESP32sim mirrors this storage in its local Git-ignored build directory. A chat opens with its saved messages and fetches new updates immediately. Telegram only supplies pending updates, so messages that were already acknowledged without a saved copy cannot be recovered through the Bot API.

Under **Settings → City**, use the same English/Korean keyboard to search for a city such as `New York` or `화성시`. Scroll the matching locations and select one to save the city and time zone. Coco uses the saved city for weather and for converting its UTC clock to the local date and time. A city named in the question takes priority. Chat timestamps continue to use Korea Standard Time. [City search data by Open-Meteo](https://open-meteo.com/en/docs/geocoding-api).

The existing Speech API integration uses `gpt-4o-mini-tts`, whose documented retirement date is January 6, 2027. Migrate to the [recommended Realtime speech-synthesis path](https://developers.openai.com/api/docs/guides/text-to-speech) before that date.
