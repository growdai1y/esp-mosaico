"""Local fixed-voice Supertonic synthesis in a cancelable worker process."""
from pathlib import Path
import sys
import logging
import time
import tempfile

from .codex_runner import ProviderError
from .windows_tts import read_pcm_wav
from .worker_process import WorkerProcess

log = logging.getLogger(__name__)

MODEL_DIR = Path(__file__).resolve().parents[2] / ".runtime" / "supertonic-3"
VOICES = tuple(f"{gender}{number}" for gender in ("F", "M") for number in range(1, 6))


class NeuralTTS:
    def __init__(self, model_dir=MODEL_DIR, voice="F4", speed=1.0, timeout=45, pitch=1.5):
        if voice not in VOICES or not .8 <= speed <= 1.3 or not 0 <= pitch <= 8:
            raise ValueError("Unsupported local voice or speed")
        self.model_dir, self.voice, self.speed, self.timeout = Path(model_dir).resolve(), voice, speed, timeout
        self.pitch = pitch
        self.worker = WorkerProcess((sys.executable, "-m", "mosaico_voice_server.neural_worker"), "LOCAL_TTS")

    async def _run(self, text=None, output=None, language="ko"):
        if not (self.model_dir / "onnx/tts.json").is_file():
            raise ProviderError("LOCAL_MODEL_MISSING")
        payload = dict(model_dir=str(self.model_dir), voice=self.voice, speed=self.speed,
                       pitch=self.pitch, text=text, output=output, language=language)
        await self.worker.request(payload, self.timeout)

    async def close(self):
        await self.worker.close()

    async def preflight(self):
        await self._run()
        log.info("tts_ready voice=%s speed=%.3f pitch=%.3f sample_rate=24000",
                 self.voice, self.speed, self.pitch)

    async def synthesize(self, text, language="ko"):
        from supertonic.config import SUPPORTED_LANGUAGES
        if language not in SUPPORTED_LANGUAGES:
            raise ProviderError("UNSUPPORTED_TTS_LANGUAGE")
        if not isinstance(text, str) or not text.strip() or len(text) > 2000:
            raise ProviderError("INVALID_TTS_TEXT")
        with tempfile.TemporaryDirectory(prefix="mosaico-neural-tts-") as directory:
            path = Path(directory) / "response.wav"
            started = time.monotonic()
            await self._run(text, str(path), language=language)
            pcm = read_pcm_wav(path)
            log.info("tts_result voice=%s speed=%.3f pitch=%.3f language=%s sample_rate=24000 duration_ms=%d elapsed_ms=%d",
                     self.voice, self.speed, self.pitch, language, len(pcm) // 48,
                     int((time.monotonic() - started) * 1000))
            return pcm
