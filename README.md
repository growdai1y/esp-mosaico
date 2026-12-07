# ESP-Mosaico

A collection of applications for ESP-Mosaico.

## Sky Ripple

[Sky Ripple](mosaico_sky_ripple/README.md) displays weather information and animated water ripples.

## Mosaico Coco

[Coco](mosaico_coco/README.md) is a standalone voice and text assistant. It calls OpenAI directly from the device, without a PC conversation server.

- Voice: recording → transcription → Responses API → speech synthesis → speaker playback.
- Text: on-screen keyboard → Responses API → speech synthesis and History.
- English interface with character size, volume, latest conversation, and API key settings.
- API keys are provisioned through [USB Setup](mosaico_coco/setup/README.md) and kept in protected device storage for reuse after normal app replacement.
- Firmware installation uses the retained Vibe Mode update workflow.

Build outputs, execution logs, credentials, and personal settings are excluded from version control.
