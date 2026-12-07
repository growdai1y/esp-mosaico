(() => {
  const panelStatus = () => document.querySelector('#lcdstat');
  let serialTail = '';
  let ready = false;
  let held = false;
  let releasing = false;
  let capture;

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
      if (count < 6000) throw new Error('조금 더 길게 누르고 말해 주세요.');
      const offline = new OfflineAudioContext(1, count, 24000);
      const source = offline.createBufferSource();
      source.buffer = audio;
      source.connect(offline.destination);
      source.start();
      const samples = (await offline.startRendering()).getChannelData(0);
      const pcm = new DataView(new ArrayBuffer(samples.length * 2));
      for (let i = 0; i < samples.length; ++i) {
        pcm.setInt16(i * 2, Math.round(Math.max(-1, Math.min(1, samples[i])) * 32767), true);
      }
      const result = await fetch(simulatorGateway('/sim/microphone'), { method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' }, body: pcm.buffer,
        signal: AbortSignal.timeout(2500) });
      if (!result.ok) throw new Error('마이크 음성을 전달하지 못했어요.');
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
      stream = await navigator.mediaDevices.getUserMedia({ audio: true });
      if (session.released) {
        stream.getTracks().forEach(track => track.stop());
        panelStatus().textContent = '마이크 준비됨. 화면 아래를 다시 누르고 말하세요.';
        return;
      }
      const recorder = new MediaRecorder(stream);
      const chunks = [];
      session.recorder = recorder;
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
      session.timer = setTimeout(() => recorder.stop(), 7500);
      panelStatus().textContent = 'PC 마이크 녹음 중';
    } catch (error) {
      stream?.getTracks().forEach(track => track.stop());
      console.warn('Coco microphone:', error.name);
      if (!navigator.mediaDevices) {
        panelStatus().textContent = '이 브라우저에서 마이크를 사용할 수 없어요.';
      } else if (error.name === 'NotFoundError' || error.name === 'DevicesNotFoundError') {
        panelStatus().textContent = '이 세션에 마이크 입력 장치가 없어요.';
      } else if (error.name === 'NotAllowedError' || error.name === 'SecurityError') {
        panelStatus().textContent = '브라우저 마이크 권한을 허용한 뒤 다시 누르세요.';
      } else {
        panelStatus().textContent = '마이크를 열지 못했어요. Windows 입력 장치를 확인하세요.';
      }
    }
  }

  window.cocoSimulatorMic = {
    serial(message) {
      if (message.src !== 'uart0') return;
      for (const state of (serialTail + message.data).matchAll(/Mochi input: (ready|busy)\r?\n/g)) {
        ready = state[1] === 'ready';
      }
      serialTail = (serialTail + message.data).split('\n').at(-1).slice(-128);
    },

    touch(data, timing, send) {
      if (releasing) return;
      const point = JSON.parse(data);
      if (point.down) {
        if (!held && ready && point.y >= 240) {
          capture = { released: false };
          document.querySelector('#audioBtn')?.click();
          startCapture(capture);
        }
        held = true;
      } else {
        held = false;
        if (capture) {
          const session = capture;
          capture = undefined;
          session.released = true;
          if (session.recorder) {
            clearTimeout(session.timer);
            if (session.recorder.state !== 'inactive') session.recorder.stop();
            releasing = true;
            session.finished.finally(() => {
              send(data, timing);
              releasing = false;
            });
            return;
          }
        }
      }
      send(data, timing);
    },
  };
})();
