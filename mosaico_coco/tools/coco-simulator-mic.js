(() => {
  const pcmOnly = document.currentScript?.hasAttribute('data-pcm-only');
  const panelStatus = () => document.querySelector('#lcdstat');
  let serialTail = '';
  let ready = false;
  let held = false;
  let releasing = false;
  let capture;
  let editing = false;
  let settingsOpen = false;

  function simulatorGateway(path) {
    const url = new URL(path, location.href);
    url.port = '8789';
    return url;
  }

  async function monitorReply(ticket) {
    const path = `/sim/playback/${ticket}`;
    let received = false;
    let played = false;
    try {
      const response = await fetch(simulatorGateway(`${path}/audio`), { signal: AbortSignal.timeout(67000) });
      if (response.status !== 200) return;
      received = true;
      const pcm = new DataView(await response.arrayBuffer());
      if (audioCtx?.state !== 'running' || !pcm.byteLength || pcm.byteLength % 2) return;
      const sound = audioCtx.createBuffer(1, pcm.byteLength / 2, 24000);
      const mono = sound.getChannelData(0);
      for (let i = 0; i < mono.length; ++i) mono[i] = pcm.getInt16(i * 2, true) / 32768;
      const output = audioCtx.createBufferSource();
      output.buffer = sound;
      output.connect(audioCtx.destination);
      const ended = new Promise(resolve => output.addEventListener('ended', resolve, { once: true }));
      output.start();
      console.info(`Coco reply audio: playing one ${sound.duration.toFixed(2)}s buffer`);
      await ended;
      played = true;
    } catch (error) {
      console.warn('Coco reply audio:', error.name);
    } finally {
      if (received) {
        try {
          await fetch(simulatorGateway(`${path}/${played ? 'ended' : 'failed'}`), {
            method: 'POST', signal: AbortSignal.timeout(2500),
          });
        } catch (error) {
          console.warn('Coco playback notification:', error.name);
        }
      }
    }
  }

  async function upload(chunks) {
    const context = new AudioContext();
    try {
      const data = await new Blob(chunks).arrayBuffer();
      const audio = await context.decodeAudioData(data);
      const count = Math.min(192000, Math.floor(audio.duration * 24000));
      if (count < 6000) throw new Error('Hold a little longer and speak.');
      const offline = new OfflineAudioContext(1, count, 24000);
      const source = offline.createBufferSource();
      source.buffer = audio;
      source.connect(offline.destination);
      source.start();
      const samples = (await offline.startRendering()).getChannelData(0);
      const pcm = new DataView(new ArrayBuffer(samples.length * 2));
      let peak = 0;
      for (let i = 0; i < samples.length; ++i) {
        const sample = Math.round(Math.max(-1, Math.min(1, samples[i])) * 32767);
        peak = Math.max(peak, Math.abs(sample));
        pcm.setInt16(i * 2, sample, true);
      }
      if (peak <= 48) throw new Error('No speech detected. Check your Windows microphone input.');
      const result = await fetch(simulatorGateway('/sim/microphone'), { method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' }, body: pcm.buffer,
        signal: AbortSignal.timeout(2500) });
      if (!result.ok) throw new Error('Could not send the microphone audio.');
      if (pcmOnly) return;
      const ticket = (await result.text()).trim();
      if (/^[0-9a-f-]{36}$/.test(ticket)) {
        void monitorReply(ticket);
      }
    } finally {
      await context.close();
    }
  }

  async function startCapture(session) {
    let stream;
    try {
      stream = await navigator.mediaDevices.getUserMedia({ audio: { channelCount: { ideal: 1 } } });
      if (session.released) {
        stream.getTracks().forEach(track => track.stop());
        panelStatus().textContent = 'Microphone ready. Hold the microphone button and speak.';
        return;
      }
      const recorder = new MediaRecorder(stream);
      const chunks = [];
      recorder.addEventListener('dataavailable', event => chunks.push(event.data));
      session.finished = new Promise(resolve => {
        recorder.addEventListener('stop', async () => {
          clearTimeout(session.timer);
          stream.getTracks().forEach(track => track.stop());
          try {
            await upload(chunks);
            panelStatus().textContent = 'Mosaico Coco · 480 × 480 touchscreen';
          } catch (error) {
            panelStatus().textContent = error.message;
          } finally {
            resolve();
          }
        }, { once: true });
      });
      recorder.start();
      session.recorder = recorder;
      session.pressTouch?.();
      session.timer = setTimeout(() => finishCapture(session, session.releaseTouch), 7500);
      panelStatus().textContent = 'Recording from PC microphone';
    } catch (error) {
      stream?.getTracks().forEach(track => track.stop());
      console.warn('Coco microphone:', error.name);
      if (!navigator.mediaDevices) {
        panelStatus().textContent = 'Microphone is unavailable in this browser.';
      } else if (error.name === 'NotFoundError' || error.name === 'DevicesNotFoundError') {
        panelStatus().textContent = 'No microphone is available in this session.';
      } else if (error.name === 'NotAllowedError' || error.name === 'SecurityError') {
        panelStatus().textContent = 'Allow microphone access, then try again.';
      } else {
        panelStatus().textContent = 'Could not open the microphone. Check your Windows input device.';
      }
    }
  }

  function finishCapture(session, releaseTouch) {
    if (session.released) return;
    session.released = true;
    if (!session.recorder) {
      if (!pcmOnly) releaseTouch();
      return;
    }
    clearTimeout(session.timer);
    releasing = true;
    if (session.recorder.state !== 'inactive') session.recorder.stop();
    session.finished.finally(() => {
      releaseTouch();
      releasing = false;
    });
  }

  window.cocoSimulatorMic = {
    serial(message) {
      if (message.src !== 'uart0') return;
      for (const state of (serialTail + message.data).matchAll(/Mochi input: (ready|busy)\r?\n/g)) {
        ready = state[1] === 'ready';
      }
      for (const state of (serialTail + message.data).matchAll(/Coco editor: (open|closed)\r?\n/g)) {
        editing = state[1] === 'open';
      }
      for (const state of (serialTail + message.data).matchAll(/Coco settings: (open|closed)\r?\n/g)) {
        settingsOpen = state[1] === 'open';
      }
      serialTail = (serialTail + message.data).split('\n').at(-1).slice(-128);
    },

    touch(data, timing, send) {
      const point = JSON.parse(data);
      if (point.down) {
        if (releasing || capture?.released) return;
        const onMic = pcmOnly ? !editing && !settingsOpen && point.x >= 136 && point.x < 424 && point.y >= 398 && point.y < 466 : point.y >= 240;
        if (!held && ready && onMic) {
          capture = {
            released: false,
            pressTouch: pcmOnly ? () => send(data, timing) : undefined,
            releaseTouch: () => send(JSON.stringify({ ...point, down: 0 })),
          };
          document.querySelector('#audioBtn')?.click();
          startCapture(capture);
        }
        held = true;
        if (pcmOnly && capture && !capture.recorder) return;
      } else {
        held = false;
        if (capture) {
          const session = capture;
          capture = undefined;
          finishCapture(session, () => send(data, timing));
          return;
        }
        if (releasing) return;
      }
      send(data, timing);
    },
  };
})();
