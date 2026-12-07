# MOCHI face

Owns the GSP voice scene, original MOCHI animation timing, expression selection,
TTL expiry and the hold-to-talk touch target. Depends only on `esp-gsp`.
The application owns networking/audio and supplies copied events to this component.

## Integration and ownership

Load this component's generated `ui_bundle`, configure/start GSP, then call
`app_voice_face_create(ui, &face)`. Include `app_voice_face.h`. Replace the
template `app_hello` dependency with `app_voice_face`; both export a UI bundle,
so do not link both scene owners into the application.

One application UI task owns `app_voice_face_update`, `app_voice_face_tick` and
destruction. Queue transport events into that task and copy the strings into the
queue; do not retain pointers to temporary JSON. Pass monotonic milliseconds
and call `tick` every 20 ms. It catches up to the actual elapsed frame time;
there is no per-frame allocation or unbounded animation queue.

Set the PTT callback before enabling input. It runs on the GSP render task and
must only enqueue a press/release message to the application. Never call a
blocking network/audio operation or a GSP mutator from it. Press starts inside
the button; release or dragging outside ends it. Starting elsewhere and dragging
inside does not start recording. Registration/context remain valid until
dispatch stops and `destroy` succeeds. Transport decides whether recording is
currently allowed (connection ready and half-duplex policy).

`create` clears the output first. If it fails after installing the canvas,
it returns the retained handle for cleanup; never discard a non-NULL handle.
Stop application dispatch, then call `destroy` while GSP still runs. Destruction
stops the canvas and flushes in-flight callbacks before freeing context. On any
failure retain the handle/UI and retry. GSP and the embedded assets outlive face.
The frame pointer shared with the UI task is atomic; the UI task flushes the
prior repaint before publishing a new generation. The render task exclusively
owns a 1,440-byte word-aligned scanline cache. It expands nonzero RLE spans using
paired RGB565 stores (RGB888 uses repeated-prefix copies), clears black spans
with memset, and copies repeated rows. There is no per-output-pixel division.

## Appearance and lifetime

The actual composited 320x240 GIF frames are converted losslessly to the display's
RGB565 colors. The 3:2 scale paints 480x360 at y=24, preserving 4:3 aspect ratio
on black. The eyes remain well inside the display's R60 physical corner mask.
The PTT target is x=88..391, y=402..455, with its complete area clear of corners.
It is a native GSP container and text label; the face is a native opaque GSP
canvas. No replacement face geometry or first-frame-only substitute is used.

All 30 manifest IDs and all 911 actual GIF frames are embedded. Row dictionaries
deduplicate repeated RGB565 rows across frames: 3,603,092 bytes of RLE plus
878,204 bytes of row indices (911 x 241 x 4), descriptors and a roughly 364 KiB
scene. Rendering reads mapped flash directly into GSP's supplied region, with no
decoded full-frame allocation. Frame durations come from the GIF, not a fixed FPS.

The manifest overrides GIF looping: `loop` repeats; `once` returns to the stage
default; `hold` retains the last frame. TTL expiry, a new expression, cancellation
or disconnect event can replace a held frame. Zero TTL means no expiry. Repeated
expression/animation events refresh TTL without restarting, including a completed
`once` animation. Unknown IDs/values fall back to idle.

Stages listening, transcribing/thinking, speaking, complete and error select their
matching local animations. For speaking/idle, server expressions map as follows:

| Server expression | MOCHI |
|---|---|
| neutral | current stage default |
| attentive | focus |
| curious | curious |
| warm | affection |
| happy | happy |
| concerned | worried |

The server's six expression enums remain unchanged. There is no network extension
for choosing all 30 IDs. The internal model supports all manifest IDs for tests
and later explicitly authorized mappings.

## Assets and verification

`tools/convert_assets.py <original-mochi-directory>` regenerates the embedded
stream, row indices and metadata using Pillow. `assets/metadata.json` records
source GIF hashes, frame counts, durations and modes. Asset conversion is a
development step, not a CMake dependency or a runtime Python dependency.

Run `python tests/run_tests.py --cc <host-gcc> --source <original-mochi-directory>`
to compile/run the portable C animation tests and validate the generated rows
against every original composited GIF frame. The source argument is optional.
The GSP scene is also compiled by the regular application build.

Native firmware simulator and real display validation belong to the consuming
application; host logic/asset checks alone do not establish device acceptance.

## Persistent connection and capture feedback

Call `app_voice_face_set_connection` on the UI owner for the six internal
`__net_*` stages. Connection text/color persists independently of animation TTL.
The top line is x=64..415, y=8..31, within the R60 mask. All copy is English
and uses the existing DejaVu font. The 911 animation frames remain unchanged.

PTT remains x=88..391, y=402..455. Starts are ignored until session ready and
while busy; releases still reach transport after a previously accepted press.
Actual listening turns the button pink with `LISTENING - RELEASE TO SEND`;
transcribing/thinking/synthesizing shows `THINKING...`, playback `SPEAKING...`.
Only actual transport stages change this feedback, not a speculative press.
The render task reads an atomic start gate; status remains UI-task-owned.
Main uses a separate coalescing connection queue, independent of voice events
and the animation hold channel. Host status tests run with `tests/run_tests.py`.

GSP setter/flush failures retain a dirty status snapshot; `tick` retries it.
The atomic PTT gate stays disabled until all status setters and the render flush
succeed. Voice model updates are retained for a later tick even when status
rendering fails. Main starts transport only after both queues and the UI worker
exist; allocation/task failure logs an error and preserves the display and Iris
services. Host tests exercise startup allocation/task failures.

## Settings

The English SETTINGS entry at x=352..447, y=48..87 opens a separate native page
while idle. It remains disabled during capture/thinking/playback. BACK returns
to MOCHI; the persistent connection line stays visible on both pages. PTT is
disabled on settings, and its queued-open gate closes before another press.

Large minus/plus controls change requested volume by 5%, clamped to 0..100.
The UI displays only the audio owner's reread actual percentage, with MUTED at
zero, LOAD FAILED - RETRY for a load/consistency error, and SAVE FAILED - RETRY
if setting/persistence fails. The audio getter always returns its cached actual
percentage even on failure, and the UI displays that value. Render callbacks
only enqueue commands. Main's UI worker calls the public audio get/set API;
codec/NVS calls never run on the render task. The audio component owns gain
and application-owned persistence; no shared Vibe settings are written.

PTT acceptance immediately closes both entry gates until voice acknowledgement,
error or connection loss. Enqueue failures post a copied error event to the UI
owner, which restores the gate. Settings command return values describe model
acceptance independently of render errors, so an accepted OPEN always loads
the actual cached volume even when its first repaint must be retried.

The LANGUAGE row opens a six-button paged picker for 31 supported languages
plus Auto. Korean is the default; Korean/English/Japanese/Auto appear first,
followed by the remaining English names alphabetically. PREV/NEXT reach all
six pages, and an asterisk marks the actual selection. BACK returns without
changing language. Main persists selection through the transport API, rereads
the actual cached code, and returns to SETTINGS only after success; failure
keeps the picker with LOAD FAILED or SAVE FAILED feedback. The interface stays
English. Language affects the next turn and cannot change during a busy turn.

Settings model changes and actual volume/language reads form one snapshot,
rendered by the next tick. This avoids briefly exposing default values before
the application reads persisted settings. Coalesced busy acknowledgements and
terminal idle clear the pending PTT gate even if listening was not rendered.

At startup the pointer observer is registered before the status command burst.
Only an initial GSP timeout is deferred: create succeeds with dirty state and
all input gated, then the UI worker tick retries until the repaint flush succeeds.
Invalid bindings and observer failures remain initialization errors. Logs identify
canvas/observer registration, status setters versus flush, individual queue
allocation, and UI task creation failures.
