import io
import wave

import httpx2
from openai import AsyncOpenAI
import pytest

from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import LiveProviders, LocalDemoProviders
from mosaico_voice_server.codex_runner import ProviderError

from mosaico_voice_server.providers import pcm_to_wav, OfflineProviders


def test_stt_input_is_16khz_mono_wav():
    with wave.open(io.BytesIO(pcm_to_wav(b"\1\0" * 160)), "rb") as stream:
        assert (stream.getframerate(), stream.getnchannels(), stream.getsampwidth()) == (16000, 1, 2)
        assert stream.readframes(160) == b"\1\0" * 160


async def test_offline_pipeline_produces_valid_pcm_without_network():
    providers = OfflineProviders(delay=0)
    text = await providers.transcribe(b"\1\0" * 160)
    answer = await providers.answer(text, [])
    audio = await providers.synthesize(answer.answer_text)
    assert text and answer.answer_text
    assert len(audio) == 24000 and len(audio) % 2 == 0


async def test_live_audio_adapter_uses_wav_upload_and_returns_raw_pcm(monkeypatch):
    monkeypatch.setenv("OPENAI_API_KEY", "not-a-real-key")
    requests = []

    def respond(request):
        requests.append(request)
        if request.url.path.endswith("/transcriptions"):
            assert b"RIFF" in request.content and b"input.wav" in request.content
            return httpx2.Response(200, json={"text": "안녕하세요"})
        assert request.url.path.endswith("/speech")
        import json
        payload = json.loads(request.content)
        assert payload["response_format"] == "pcm" and payload["input"] == "안녕하세요"
        return httpx2.Response(200, content=b"\1\0" * 100, headers={"content-type": "audio/pcm"})

    provider = LiveProviders(Settings(token="test", stt_backend="openai", tts_backend="openai"))
    await provider.client.close()
    provider.client = AsyncOpenAI(api_key="not-a-real-key", max_retries=0,
        http_client=httpx2.AsyncClient(transport=httpx2.MockTransport(respond)))
    try:
        assert await provider.transcribe(b"\1\0" * 160) == "안녕하세요"
        assert await provider.synthesize("안녕하세요") == b"\1\0" * 100
        assert len(requests) == 2
    finally:
        await provider.close()


async def test_live_preflight_rejects_bad_audio_credentials(monkeypatch):
    monkeypatch.setenv("OPENAI_API_KEY", "not-a-real-key")
    async def codex_ready():
        pass
    provider = LiveProviders(Settings(token="test", stt_backend="openai"))
    await provider.client.close()
    provider.runner.preflight = codex_ready
    provider.client = AsyncOpenAI(api_key="not-a-real-key", max_retries=0,
        http_client=httpx2.AsyncClient(transport=httpx2.MockTransport(
            lambda request: httpx2.Response(401, json={"error": {"message": "invalid", "type": "invalid_request_error"}}))))
    try:
        with pytest.raises(ProviderError, match="AUDIO_NOT_READY"):
            await provider.preflight()
    finally:
        await provider.close()


async def test_local_tts_never_calls_cloud_speech(monkeypatch):
    monkeypatch.setenv("OPENAI_API_KEY", "not-a-real-key")
    provider = LiveProviders(Settings(token="test", stt_backend="openai", tts_backend="windows"))
    await provider.client.close()
    provider.client = AsyncOpenAI(api_key="not-a-real-key", max_retries=0,
        http_client=httpx2.AsyncClient(transport=httpx2.MockTransport(
            lambda request: (_ for _ in ()).throw(AssertionError("No cloud request for local TTS")))))
    try:
        audio = await provider.synthesize("로컬 음성 합성입니다.")
        assert len(audio) > 4800
    finally:
        await provider.close()


def test_local_demo_needs_no_audio_api_key(monkeypatch):
    monkeypatch.delenv("OPENAI_API_KEY", raising=False)
    provider = LocalDemoProviders(Settings(token="test", mode="local-demo"))
    assert provider.runner is not None and provider.tts is not None


async def test_live_local_input_needs_no_api_key_or_cloud_client(monkeypatch):
    monkeypatch.delenv("OPENAI_API_KEY", raising=False)
    provider = LiveProviders(Settings(token="test", mode="live"))
    try:
        assert provider.client is None
        assert await provider.transcribe(b"\0\0" * 16000) == ""
        assert provider.stt is not None
    finally:
        await provider.close()


async def test_local_models_prepare_concurrently_and_close():
    import asyncio
    provider = LiveProviders(Settings(token='test'))
    arrived = set()
    both = asyncio.Event()
    closed = set()

    class Model:
        def __init__(self, name):
            self.name = name
        async def preflight(self):
            arrived.add(self.name)
            if len(arrived) == 2:
                both.set()
            await asyncio.wait_for(both.wait(), .5)
        async def close(self):
            closed.add(self.name)

    async def ready():
        pass
    provider.runner.preflight = ready
    provider.stt, provider.tts = Model('stt'), Model('tts')
    try:
        await provider.preflight()
    finally:
        await provider.close()
    assert closed == {'stt', 'tts'}
