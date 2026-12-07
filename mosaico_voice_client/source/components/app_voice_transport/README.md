# app_voice_transport

Single worker owns a WebSocket session, current turn, sequence
numbers, capture and playback. Start once after NVS. The callback runs on the
worker and must copy its strings before returning; main coalesces snapshots into
a separate face owner task. Public PTT calls only enqueue and return immediately.
The queue has eight bounded messages; assembly is at most 16 KiB. Overflow closes
the session and clears the turn rather than silently dropping audio.
Connection snapshots use the reserved `__net_*` callback stages independently of
voice/TTL state. Wi-Fi/WebSocket event tasks can emit these copied snapshots;
callbacks must be thread-safe and return promptly. Wi-Fi loss clears readiness
immediately, and only a valid current `session.ready` establishes voice readiness.

Hardware Wi-Fi uses `WIFI_PS_NONE` while this interactive app owns the station.
This trades radio power for low latency: the default modem sleep can hold incoming
data until a DTIM wake cycle, longer than the bounded playback ring. This setting
does not persist Wi-Fi credentials or alter Vibe Mode's power policy. The native
simulator has no RF sleep model and skips this physical-radio setting.

UART0 runtime protocol (one UTF-8 line per command):

- `VOICE CONFIG {"url":"ws://10.0.2.2:8765/v1/device","token":"runtime value"}`
- `VOICE PTT START`
- `VOICE PTT END`
- `VOICE PTT CANCEL`

Credentials are RAM-only, excluded from source/defaults/logs/browser URLs. CONFIG
can replace a connection. Its line is bounded to 767 bytes and token to 250 bytes.
Shared Vibe Mode Wi-Fi credentials are loaded through `app_config_load_wifi()`
and cleared after WIFI_STORAGE_RAM configuration. Missing or invalid hardware
configuration keeps UI/Recovery alive and leaves Wi-Fi unconfigured; provision
the shared information in Vibe Mode. Only `CONFIG_APP_VOICE_SIMULATOR=y` permits
the explicit open `mosaico-voice` test SSID. UART CONFIG waits at most 15 seconds
for an IP, uses an Authorization Bearer header, and reconnects after 2 seconds.
Every session.ready discards prior session/turn state.

Without UART CONFIG, the worker automatically queries `_mosaico-voice._tcp.local.`
after Wi-Fi obtains an address. It accepts the exact TXT profile `version=1`,
`path=/v1/device`, `auth=none`, `mode=home`, `transport=ws`, a nonzero TCP port,
and an RFC1918 IPv4 address. Duplicate/missing required TXT, binary/trailing TXT
bytes, IPv6-only and public-address records are rejected. Home uses the returned
actual port with WS and no Authorization header; it trusts the home LAN.

One asynchronous query at a time lasts at most 2 seconds and returns at most four
services. The worker polls without waiting, retries after 3 seconds offline and
refreshes after 15 seconds connected and idle. Active turns suppress queries and
endpoint replacement. A disconnect or local Wi-Fi address change invalidates
in-flight results and schedules discovery again. Client callback generations
prevent delayed messages from an old connection resetting a replacement session.
UART CONFIG explicitly switches to the existing authenticated manual mode until
reboot. Discovery state belongs solely to the worker; network callbacks only set
atomic connectivity/change flags. No private Vibe Mode NVS or persistent copy exists.

Safe stdout markers are CONFIG_READY (UART reader live), READY (server ready),
RECORDING (turn accepted and RX enabled), PLAYBACK_FINISHED bytes=N (DMA drained),
COMPLETE (server turn.completed) and ERROR reason, all prefixed `VOICE `.

Capture sends 640-byte chunks (20 ms), at most 960000 bytes/30 seconds, with
48-byte little-endian headers, UUID network byte order and one monotonic sequence
space shared by text and binary. END drains 40 ms of device DMA tail before
input.end. The independent audio reader absorbs a bounded 160 ms of network jitter;
END stops that producer and sends every accepted queued PCM chunk before input.end.
Cancellation discards its generation instead. No PCM is silently dropped on queue
exhaustion; the turn fails. Each completed/failed capture logs bounded nonprivate
counts, queue peak, maximum read gap/read duration and WebSocket send duration.
The simulator must first stop accepting live input and drain its input
queue, then submit END. CANCEL stops immediately. Stale session/turn frames are
ignored. A turn times out after 240 seconds.

Playback validates format, session, turn, sequence, chunk index, count and size.
The server gets at most 4096 bytes credit from actual free space in the bounded
PCM ring, with an acknowledged received chunk index. Credit is replenished as
the independent TX task drains; the server subtracts outstanding unacknowledged
chunks from the advertised capacity, bounding in-flight audio. playback.finished follows final
size validation and a full DMA ring drain. Browser playback completion is a
separate simulator signal. Input is disabled throughout inference/playback.

Dependencies: app_voice_audio, app_config, ESP-IDF Wi-Fi/netif/event/UART/timer,
cJSON, pinned mdns 1.12.0 and esp_websocket_client 1.6.1. `tests/test_voice_wire.c` is a native
C test of UUID/header layout and rejection of malformed chunks.
Native discovery tests exercise TXT/IP/port validation and the real query scheduler,
including pending polls, bounded parameters, stale-generation discard, retry
intervals and suppression during an active turn.

For bounded simulator performance diagnosis, UART VOICE FACE HOLD freezes face
updates and ticks through the composition callback; VOICE FACE RUN resumes them.
Acknowledgments are VOICE FACE HELD / VOICE FACE RUNNING. This diagnostic does
not change audio clocks, PCM queues, authentication, turn state or limits. Normal
startup always animates the face.

Language preferences use application-owned NVS `app_voice/language`, default
`ko`. The public task-context getter always fills a cached valid code when its
buffer fits, including on storage errors. The setter validates the installed
31-code table plus `auto`, commits before publishing an atomic immutable-table
index, and rejects changes during an active turn. PTT START snapshots that index
once into `turn.start.payload.language`; later settings apply to a later turn.
Missing/corrupt storage never publishes an invalid code. Storage rollback failure
remains observable through the getter. No private Vibe Mode NVS is accessed.

Official Iris application RPC service `0x4d56` method1 queues a text turn from raw
UTF-8 (not JSON), maximum2048bytes and1000 Unicode scalars. Malformed UTF-8, NUL,
blank input, insufficient reply capacity, disconnected/busy/pending turns, and
queue exhaustion fail before acknowledgement. `{"queued":true}` means the owner
queue owns its copied input; the voice worker rechecks readiness and creates the
turn ID. PTT START and text submission share a single pending reservation. Text
uses the selected language snapshot and exact `turn.start` text payload, enters
thinking after acceptance, and never starts microphone capture. Ordinary speaker
playback and completion checks remain unchanged.

Method2 takes an empty payload and returns bounded JSON status: ready/active/
pending, last explicit text turn ID/stage/error, response_text, response_truncated,
played_bytes/playback_finished, volume and language. Only explicitly submitted
text-turn responses are retained, at most256 UTF-8 bytes; no ordinary microphone
transcript/response is stored or logged. This keeps JSON below the public2048-byte
Iris RPC body limit even with worst-case string escaping. Last-result data is
protected by a mutex; no content is added to device console logs. A nonprivate
`VOICE TEXT_TURN_STARTED turn=<uuid>` marker identifies the accepted owner turn.
Use workspace `mosaico.py iris rpc 0x4d56 1 --payload-hex <UTF8HEX>` and method2
without a payload, with the existing selected/owned device. These RPCs use the
official Iris Gateway; no raw UART/USB endpoint is introduced.

Home WS uses caller-owned public TCP/WS transports, fixed discovered `/v1/device`
path and no authentication header. On CONNECTED the current-generation callback
sets TCP_NODELAY through public esp_transport_get_socket/setsockopt before the
session becomes ready; failure invalidates that connection. Client stop/destroy
joins its task before WS then TCP handles are destroyed, including reconnect and
partial-init failures. Authenticated manual WS/WSS keeps its existing transport
construction. This avoids Nagle/delayed-ACK stalls in the small credit feedback
loop without changing audio buffer/prefill budgets or managed sources. First eight
chunks report arrival gap, owner queue wait and credit-send duration; per-turn
maxima contain no audio/text content.
