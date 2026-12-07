import asyncio
import io
import math
import os
import struct
import wave

from .codex_runner import Answer, CodexRunner, ProviderError
from .protocol import MAX_OUTPUT
from .windows_tts import WindowsTTS
from .neural_tts import NeuralTTS
from .local_stt import LocalSTT, Transcript
from .weather_fast import WeatherFastPath


def local_tts(settings):
    if settings.tts_backend == "supertonic":
        return NeuralTTS(settings.local_model_dir, settings.local_voice, settings.local_speed,
                         settings.tts_timeout, pitch=settings.local_pitch)
    if settings.tts_backend == "windows":
        return WindowsTTS(settings.windows_voice, settings.tts_timeout)
    return None


def pcm_to_wav(pcm: bytes, rate=16000) -> bytes:
    output = io.BytesIO()
    with wave.open(output, "wb") as stream:
        stream.setnchannels(1)
        stream.setsampwidth(2)
        stream.setframerate(rate)
        stream.writeframes(pcm)
    return output.getvalue()


class OfflineProviders:
    """Explicit simulator: fixed transcript/answer and an audible test tone, no speech AI."""
    def __init__(self, delay=2.2):
        self.delay = delay

    async def preflight(self):
        pass

    async def transcribe(self, pcm):
        return "서버 단독 테스트입니다."

    async def answer(self, text, history):
        await asyncio.sleep(self.delay)
        return Answer("네, 음성 대화 서버가 정상적으로 응답하고 있어요.", "warm")

    async def synthesize(self, text):
        return b"".join(struct.pack("<h", int(2000 * math.sin(2 * math.pi * 440 * i / 24000)))
                        for i in range(12000))

    async def close(self):
        pass


class LiveProviders:
    async def summarize(self, history):
        return await self.runner.summarize(history)

    def __init__(self, settings):
        self.settings = settings
        self.weather = WeatherFastPath(settings.profile_path) if settings.fast_weather else None
        self.runner = CodexRunner((settings.codex,), settings.model, settings.codex_timeout, settings.profile_path,
                                  profile=settings.codex_profile)
        self.tts = local_tts(settings)
        self.stt = (LocalSTT(settings.local_stt_model_dir, settings.stt_timeout, settings.stt_threads)
                    if settings.stt_backend == "local" else None)
        self.client = None
        if self.stt is None or self.tts is None:
            from openai import AsyncOpenAI
            self.client = AsyncOpenAI(max_retries=0)

    async def preflight(self):
        if self.client and not os.environ.get("OPENAI_API_KEY"):
            raise ProviderError("AUDIO_KEY_MISSING")
        await self.runner.preflight()
        try:
            # Metadata requests validate credentials/model access without generating speech.
            models = [] if self.stt else [self.settings.stt_model]
            if self.tts is None:
                models.append(self.settings.tts_model)
            for model in models:
                await asyncio.wait_for(self.client.models.retrieve(model), 10)
        except Exception:
            raise ProviderError("AUDIO_NOT_READY") from None
        tasks = [asyncio.create_task(engine.preflight()) for engine in (self.stt, self.tts) if engine]
        try:
            await asyncio.gather(*tasks)
        except BaseException:
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            await self.close()
            raise

    async def transcribe(self, pcm):
        if self.stt:
            return await self.stt.transcribe(pcm)
        response = await self.client.audio.transcriptions.create(
            model=self.settings.stt_model, file=("input.wav", pcm_to_wav(pcm), "audio/wav"),
            )
        return response.text.strip()

    async def transcribe_in_language(self, pcm, language):
        if self.stt:
            return await self.stt.transcribe_with_language(pcm, language=language)
        response = await self.client.audio.transcriptions.create(
            model=self.settings.stt_model, file=("input.wav", pcm_to_wav(pcm), "audio/wav"), language=language)
        return Transcript(response.text.strip(), language)

    async def transcribe_with_language(self, pcm):
        if self.stt:
            return await self.stt.transcribe_with_language(pcm)
        return Transcript(await self.transcribe(pcm))

    async def answer_in_language(self, text, history, language):
        if self.weather is not None:
            answer = await self.weather.try_answer(text,history,language)
            if answer is not None: return answer
        return await self.runner.answer(text, history, language=language)

    async def synthesize_in_language(self, text, language):
        if isinstance(self.tts, NeuralTTS):
            if language is None:
                raise ProviderError("UNSUPPORTED_TTS_LANGUAGE")
            return await self.tts.synthesize(text, language=language)
        if isinstance(self.tts, WindowsTTS) and language != "ko":
            raise ProviderError("UNSUPPORTED_TTS_LANGUAGE")
        return await self.synthesize(text)

    async def answer(self, text, history):
        return await self.answer_in_language(text,history,None)

    async def synthesize(self, text):
        if self.tts:
            return await self.tts.synthesize(text)
        result = bytearray()
        async with self.client.audio.speech.with_streaming_response.create(
            model=self.settings.tts_model, voice=self.settings.voice,
            input=text, response_format="pcm") as response:
            async for chunk in response.iter_bytes(chunk_size=8192):
                result.extend(chunk)
                if len(result) > MAX_OUTPUT:
                    raise ProviderError("RESPONSE_TOO_LONG")
        return bytes(result)

    async def close(self):
        operations = [engine.close() for engine in (self.stt, self.tts, self.client, self.weather)
                      if engine is not None and hasattr(engine, 'close')]
        await asyncio.gather(*operations)


class LocalDemoProviders:
    """Real Codex + offline Korean TTS; input STT is explicitly simulated."""
    async def summarize(self, history):
        return await self.runner.summarize(history)

    def __init__(self, settings):
        self.runner = CodexRunner((settings.codex,), settings.model, settings.codex_timeout, settings.profile_path,
                                  profile=settings.codex_profile)
        self.tts = local_tts(settings)
        if self.tts is None:
            raise ValueError("local-demo requires a local TTS backend")

    async def preflight(self):
        await self.runner.preflight()
        await self.tts.preflight()

    async def transcribe(self, pcm):
        return "안녕하세요. 힘이 나는 한마디를 짧게 말해 주세요."

    async def answer(self, text, history):
        return await self.runner.answer(text, history)

    async def synthesize(self, text):
        return await self.tts.synthesize(text)

    async def close(self):
        if hasattr(self.tts, "close"):
            await self.tts.close()
