"""Bounded, cancelable multilingual STT using only explicitly installed local weights."""
from dataclasses import dataclass
import re
import json
import logging
import time
import os
from pathlib import Path
import sys
import tempfile
import wave
from array import array
import math

from .codex_runner import ProviderError
from .protocol import MAX_INPUT, SUPPORTED_LANGUAGES
from .worker_process import WorkerProcess

log = logging.getLogger(__name__)

STT_MODEL_DIR = Path(__file__).resolve().parents[2] / ".runtime" / "faster-whisper-small"
MODEL_FILES = ("model.bin", "config.json", "tokenizer.json", "vocabulary.txt")
DEFAULT_STT_THREADS = min(12, os.cpu_count() or 4)


@dataclass(frozen=True)
class Transcript:
    text: str
    language: str | None = None
    language_probability: float | None = None


class LocalSTT:
    def __init__(self, model_dir=STT_MODEL_DIR, timeout=30, threads=DEFAULT_STT_THREADS):
        if type(threads) is not int or not 1 <= threads <= 16:
            raise ValueError("STT threads must be between 1 and 16")
        self.model_dir, self.timeout, self.threads = Path(model_dir).resolve(), timeout, threads
        self.worker = WorkerProcess((sys.executable, "-m", "mosaico_voice_server.stt_worker"), "LOCAL_STT")

    async def _run(self, input_path=None, output_path=None, language=None):
        if not all((self.model_dir / name).is_file() for name in MODEL_FILES):
            raise ProviderError("LOCAL_STT_MODEL_MISSING")
        if language is not None and language not in SUPPORTED_LANGUAGES:
            raise ProviderError("UNSUPPORTED_STT_LANGUAGE")
        request = dict(language=language, model_dir=str(self.model_dir), threads=self.threads,
                       input=str(input_path) if input_path else None,
                       output=str(output_path) if output_path else None)
        await self.worker.request(request, self.timeout)

    async def close(self):
        await self.worker.close()

    async def preflight(self):
        await self._run()

    async def transcribe(self, pcm):
        return (await self.transcribe_with_language(pcm)).text

    async def transcribe_with_language(self, pcm, language=None):
        if language is not None and language not in SUPPORTED_LANGUAGES:
            raise ProviderError("UNSUPPORTED_STT_LANGUAGE")
        if not isinstance(pcm, bytes) or len(pcm) % 2 or len(pcm) > MAX_INPUT:
            raise ProviderError("INVALID_STT_AUDIO")
        samples = array('h', pcm)
        if sys.byteorder != 'little':
            samples.byteswap()
        count = len(samples)
        mean = sum(samples) / count if count else 0
        rms = math.sqrt(sum(value * value for value in samples) / count) if count else 0
        log.info("stt_input duration_ms=%d peak=%d rms=%.2f dc=%.2f nonzero=%d",
                 len(pcm) // 32, max((abs(value) for value in samples), default=0),
                 rms, mean, sum(value != 0 for value in samples))
        del samples
        if not pcm or not any(pcm):
            return Transcript("")
        with tempfile.TemporaryDirectory(prefix="mosaico-stt-") as directory:
            source, result = Path(directory) / "input.wav", Path(directory) / "transcript.json"
            with wave.open(str(source), "wb") as stream:
                stream.setnchannels(1)
                stream.setsampwidth(2)
                stream.setframerate(16000)
                stream.writeframes(pcm)
            started = time.monotonic()
            if language is None:
                await self._run(source, result)
            else:
                await self._run(source, result, language=language)
            if not result.is_file() or result.stat().st_size > 32768:
                raise ProviderError("INVALID_STT_RESULT")
            try:
                value = json.loads(result.read_text(encoding="utf-8"))
                text = value["text"]
                language = value.get("language")
                probability = value.get("language_probability")
                if probability is not None and (type(probability) not in (int, float) or not 0 <= probability <= 1):
                    raise ValueError()
                if language is not None and (not isinstance(language, str) or not re.fullmatch(r"[a-z]{2,3}", language)):
                    raise ValueError()
                if not isinstance(text, str) or len(text) > 8000:
                    raise ValueError()
            except (ValueError, TypeError, KeyError):
                raise ProviderError("INVALID_STT_RESULT") from None
            log.info("stt_result language=%s probability=%.3f duration_ms=%d elapsed_ms=%d characters=%d",
                     language or "unknown", probability if probability is not None else -1,
                     len(pcm) // 32, int((time.monotonic() - started) * 1000), len(text.strip()))
            return Transcript(text.strip(), language, probability)
