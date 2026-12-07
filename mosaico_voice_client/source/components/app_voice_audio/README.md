# app_voice_audio

Owns I2S0 channels with public BSP MCLK/BCLK/WS/DIN/DOUT pins.
The voice worker owns lifecycle. Internal priority-6 RX and TX tasks isolate DMA
from network sends. The reader is the
only caller of driver RX while capture is running; it never calls networking.
Capture is mono signed PCM16 at 16 kHz;
playback is mono signed PCM16 at 24 kHz. Both channels stop before mode changes.
RX explicitly selects the ES8311 left slot. On the pinned S31 driver the MONO
configuration macro still enables BOTH slots; leaving that mask unchanged can
deliver two samples per frame to a protocol that expects one. TX retains its
existing duplicated mono output configuration. The native driver contract test
checks the RX slot independently from TX.
Four 160-frame DMA descriptors bound DMA buffering. Driver read/write calls wait
at most 25 ms. Finish waits for four TX DMA completion callbacks, at most 500 ms, before
stopping TX. Capture drains continuously into eight fixed 640-byte PCM slots
(5120 bytes / 160 ms), independent of WebSocket/control stalls. This is a bounded
jitter budget for the observed loss with the old ~30 ms unread DMA queue; it does
not increase DMA buffering or promise lossless capture through sustained network
congestion. DMA loss, a full PCM ring, odd PCM or a driver failure aborts the turn;
the producer never overwrites an unread PCM slot or masks the failure.
Stop invalidates the capture generation and discards cancelled PCM only after
the reader acknowledges stop. End joins the reader while preserving accepted
PCM; the transport drains it completely before `input.end`. Clock/codec changes
wait for the reader to stop, with a 100 ms acknowledgment deadline. Reads wait up
to 20 ms (two ticks at 100 Hz); capture driver reads retain their 25 ms timeout.
This is the device/DMA completion marker; browser WebAudio completion
must be observed separately. Stop invalidates capture/playback state.

Initialization runs once before worker creation and returns ESP-IDF failures;
partial channel/codec allocations roll back on failure. BSP owns the shared power
rails and I2C bus. This component creates public `esp_codec_dev` ES8311 ADC/DAC
interfaces on that bus; it does not call the BSP audio singleton because that
singleton hides the channel handles needed for bounded I/O and DMA callbacks.
No other component may initialize BSP audio or I2S0 while this component is live.
The worker restores both I2S clocks and the codec format on every mode change.
Capture enables ADC with 30 dB gain, while DAC/PA remain disabled. Playback enables
DAC at -12 dB; its codec interface owns the BSP amplifier GPIO. Stop disables the
codec before stopping clocks. Initialization supplies MCLK during codec setup.
Physical microphone quality, speaker level, rail timing and acoustic acceptance
still require the real board; no installation is performed by these build tools.

`CONFIG_APP_VOICE_SIMULATOR=y` is an explicit build boundary that skips physical
codec setup while retaining exactly the same bounded I2S path. The current S31
simulator models ES8311 registers and I2S PCM; this boundary does not claim physical
ADC/DAC/amp fidelity. Hardware builds default to the real codec path.
Dependencies: ESP-IDF I2S/timer, public Mosaico BSP and `esp_codec_dev` interfaces.

The native audio regression compiles this production source against fake I2S and
100 Hz FreeRTOS clock headers. It verifies that the completion wait advances
positive ticks, requires four DMA callbacks, times out at 500 ms and stops TX.
It also verifies ADC/DAC/PA lifecycle, both rate restorations, codec-error cleanup
and deletion of both channels after partial initialization failure. A real host
background thread exercises this production reader while the consumer is blocked,
then checks complete END drain, cancellation/new-generation isolation, explicit
ring overflow and driver-error cleanup. Per-turn atomic capture statistics expose
read counts/bytes, DMA/PCM overflow counts, queue peak and maximum read gap/duration.

Playback writes copy into a fixed 8192-byte SPSC ring (171 ms at 24 kHz), never
wait on I2S or networking. The TX task starts after 3840 bytes (80 ms) prefill;
END starts a shorter response immediately. It writes at most 640 bytes per driver
call, preserves PCM order, and fails explicitly if a started stream starves for
20 ms, a driver call fails, or a write exceeds current free space. Cancellation
joins the writer before clearing its generation. Successful finish requires every
accepted byte to have been written and four final DMA completions. Per-turn TX
statistics report accepted/written bytes, starvation count, peak ring use and
maximum gap between driver writes. These counters do not diagnose prior firmware.

Volume APIs run in task context. A common mutex serializes codec lifecycle and
volume changes; UI render callbacks must enqueue work instead. Application-owned
NVS `app_voice/volume` stores 0..100, default80. Zero uses the public codec mute
method and -96 dB; 1..100 maps to -60 +0.6*percentage dB, preserving80=-12 dB.
The setter commits before applying, rolls back storage and codec on failure, and
reports inconsistent rollback through get rather than claiming success. Get fills
the cached valid value even on a load/rollback error. Codec startup applies the
cached gain/mute again. No BSP/shared Wi-Fi NVS namespace is changed.
