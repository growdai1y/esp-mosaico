# Coco - Voice & Text AI Companion

Turn ESP-Mosaico into a small, expressive AI companion. Hold to speak, or type a question on the touchscreen, and Coco answers aloud using OpenAI's **marin** voice.

## What Coco can do

- **Voice conversations:** hold the microphone control or AI button, speak for up to eight seconds, and release to send.
- **Text conversations:** tap the text icon to open the large English/Korean keyboard. Shift applies to one character at a time. Text questions also receive spoken answers.
- **Expressive character:** animated expressions show listening, thinking, answering, and errors.
- **Current information:** requests can use OpenAI web search; available source links are shown with the answer in History. Specify your location when asking about weather or local information.
- **Personal settings:** adjust character size and speaker volume. The default volume is 50%.
- **Latest exchange:** History keeps the most recent question and answer, or the error details, across restarts.

The interface is in English. Coco does not force AI answers into English: answers follow the language of your question. The on-screen keyboard supports English and Korean.

## Before you start

You need an ESP-Mosaico with Vibe Mode, a Wi-Fi connection with internet access, a USB data cable, and your own OpenAI API key with access to the required APIs and available billing credit. OpenAI API usage is billed separately from ChatGPT subscriptions.

## Install and set up

1. Configure Wi-Fi in **Vibe Mode**, then install Coco from ESP-Mosaico Ideas Center.
2. Start Coco and connect ESP-Mosaico to your computer with a **USB data cable**.
3. Open **[Coco USB Setup](https://growdai1y.github.io/coco-setup/)** in desktop Chrome or Edge.
4. Click **Connect**, select the ESP-Mosaico USB device, enter your **OpenAI API key**, and click **Save**. Keep Coco running during setup.
5. Restart Coco after saving. Once it connects to Wi-Fi, hold **Hold to talk** to ask your first question, or tap the text icon.

**Coco USB Setup is the required key-configuration page.** Installing the software package alone does not configure your OpenAI API key. No PC conversation server is needed after setup: ESP-Mosaico calls OpenAI directly.

## Everyday use

Hold the voice control to record and release to send. The caption changes from **Recording...** to **Sending...**, then **Answering...** while Coco speaks. When the answer finishes, the control is ready for another question.

Tap the gear at the top right for **Settings** and **History**. On an error, the character shows an error expression, History records the cause, and the microphone control becomes available again so you can retry.

## Saved API key

Coco stores the key locally in the device's protected shared settings. Normal Vibe application replacement preserves it, so reinstalling Coco can reuse the saved key. A factory reset or erasing shared storage can remove it.

Settings includes **View OpenAI key** and **Delete OpenAI key**. Tap Delete twice to confirm removal, then use [Coco USB Setup](https://growdai1y.github.io/coco-setup/) to save a new key and restart Coco. Keep the key private and avoid showing the key-view screen in screenshots or recordings.

## How requests are processed

Voice: recording -> OpenAI transcription -> OpenAI Responses API -> OpenAI speech synthesis.

Text: touchscreen keyboard -> OpenAI Responses API -> OpenAI speech synthesis.

Recorded audio and submitted text are sent to OpenAI to process your request. The firmware package contains no OpenAI API key or Wi-Fi password. A working network connection and valid API key are required for AI answers.

## Troubleshooting

- **USB device not listed:** use desktop Chrome or Edge and a data-capable USB cable; close other software using the device's USB port.
- **Setup notice after installation:** save your key through [Coco USB Setup](https://growdai1y.github.io/coco-setup/) and restart Coco.
- **No network:** check the Wi-Fi configuration in Vibe Mode.
- **Request failed:** open History for the error. Check API access, billing, connectivity, and the saved key, then retry.

## Source

[Source code and developer documentation](https://github.com/growdai1y/esp-mosaico/tree/main/mosaico_coco)

Version 1.0.0. Target: ESP-Mosaico / ESP32-S31.
