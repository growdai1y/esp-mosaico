# Coco USB setup

Install Coco firmware with USB key setup support first. Older firmware and Vibe Mode cannot handle the new key-saving command.

## User guide

1. Run the **Coco application** on the device. If no key is saved, it displays instructions to configure one over USB from a PC.
2. Connect Mosaico's application USB port to the PC using a data cable. It is normal for no drive to appear in Windows Explorer.
3. Open the [public USB setup page](https://growdai1y.github.io/coco-setup/) in desktop Chrome or Edge. No Python installation or local server is required. For a local development page only, run this command from the repository root:

   ```powershell
   powershell -ExecutionPolicy Bypass -File mosaico_coco/tools/start-usb-setup.ps1
   ```

4. Continue on the public page or the development localhost page. The default local address is `http://127.0.0.1:8790/`. Public-page sources are maintained in the [coco-setup repository](https://github.com/growdai1y/coco-setup). The local server serves static files only and does not relay OpenAI requests.
5. Click **Connect Mosaico via USB**. Select Mosaico's **console/control** port in the browser's port picker. COM numbers may change. Selecting the data port causes a timeout; reconnect using the other port.
6. Paste your OpenAI API key and click **Save to device**. Leading and trailing whitespace is trimmed. Embedded spaces and line breaks are rejected.
7. Wait for the saved confirmation, click **Disconnect**, and power-cycle Coco.
8. Reconnect and confirm that the page reports a saved key. Disconnect and unplug USB. Coco uses the existing Wi-Fi configuration.

Saving does not send an OpenAI request to validate the key. Send a real conversation request to verify authentication and account access. Replace a key using the same procedure. The USB page cannot retrieve an existing key; the device's Settings screen provides **View OpenAI key** and **Delete OpenAI key**.

## Telegram chat

On the same USB page, enter the bot token (`TELEGRAM_COCO_BOT_TOKEN`), the numeric chat ID (`TELEGRAM_CHAT_ID`), the incoming label (`TELEGRAM_CHAT_DISPLAY_NAME`, for example `아빠`), and the outgoing label (`MOSAICO_CHAT_DISPLAY_NAME`, for example `승재`). Select **Save Telegram settings**, disconnect, and restart Coco. The page reports **Settings saved** when connected to a device with a valid profile. Group chat IDs retain their minus sign. Each label fits up to 64 UTF-8 bytes.

The four values are stored together in `sysmeta/coco_chat/usb_profile_v1`. The shared settings partition survives normal Coco removal and reinstallation. A factory reset clears it.

## Connection troubleshooting

- **No port:** Check that the cable supports data, that it is connected to the application USB port, and that Coco is running.
- **Access denied or port in use:** Disconnect Iris Workbench/Gateway, serial monitors, and other setup tabs. The browser needs exclusive access to the port.
- **Response timeout:** Select the other Mosaico port. Install Coco firmware with USB setup support if the current firmware is older.
- **Vibe Mode message:** Switch the device to the Coco application.
- **Disconnected during saving:** Reconnect rather than assuming success. Key status indicates presence only. If a replacement result is uncertain, explicitly save the intended key again. Requests are not automatically replayed.
- **Wi-Fi not configured:** Complete Wi-Fi setup in Vibe Mode first.

## Development contract

- Uses one existing ESP-Iris 0.2 USB **control port**. It sends `iris hello`, completes HELLO_ACK/AUTH_RESULT, then issues bounded RPC requests. Shared SDK sources are unchanged.
- Service `0xc0c0`, method `0x10`: empty request -> one-byte key-presence response (`0` or `1`).
- Service `0xc0c0`, method `0x11`: 1-1024 bytes of printable ASCII without whitespace -> empty success response. Failures use standard Iris RPC errors. Existing methods `1` (text) and `2` (voice) are preserved.
- Method `0x12`: empty request -> one byte reporting whether a Telegram profile exists. Method `0x13`: token, chat ID, incoming label, outgoing label, each encoded as a one-byte length followed by UTF-8 bytes -> empty success response. The write is committed and read back as a single NVS blob before acknowledgement.
- Key storage uses NVS partition `sysmeta`, namespace `coco_keys`, key `openai_api_key`. Legacy `nvs/coco` keys are migrated and verified before their old copy is removed. UI state and shared Wi-Fi credentials are preserved. Success is returned only after writing, committing, reopening, and verifying the saved value.
- The firmware does not embed the key in build settings. Each STT/Responses/TTS turn uses one credential snapshot. The setup page does not send the key to external servers, URLs, logs, or localStorage.
- NVS encryption or resistance to physical extraction is not guaranteed. Keys embedded in earlier firmware or build artifacts are not retroactively removed by a new build.
- Web Serial secure contexts and user-initiated port selection follow the [MDN documentation](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API). OpenAI authentication uses Bearer headers as described in the [official API documentation](https://developers.openai.com/api/reference/overview/#authentication).

## Tests

Run from the repository root with Node.js 24 and a C11 host compiler:

```powershell
node --test mosaico_coco/setup/tests/*.test.mjs

gcc -std=c11 -Wall -Wextra -Werror -I mosaico_coco/tests/settings_stubs mosaico_coco/tests/test_settings.c mosaico_coco/main/coco_settings.c mosaico_coco/main/coco_settings_rpc.c -o mosaico_coco/build/test_settings.exe
& mosaico_coco/build/test_settings.exe
```

Browser-stream mocks and fake NVS tests do not replace real USB and power-cycle verification. On hardware, test saving, power cycling, checking key presence, disconnecting USB, and sending a conversation request.

Recorded verification on December 8, 2026: 17 JavaScript tests, C storage/RPC tests, the ESP-IDF build, and device installation passed. The page's JavaScript protocol was exercised over real USB through a raw serial stream adapter. Key persistence after saving and a software restart was confirmed. Device Responses and speech synthesis succeeded with the saved key. The actual browser port picker, physical cable removal, and physical power cycling were not automated.
