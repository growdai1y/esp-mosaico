import asyncio
from pathlib import Path

import pytest

from mosaico_voice_server.local_stt import LocalSTT
from mosaico_voice_server.codex_runner import ProviderError
from mosaico_voice_server.windows_tts import WindowsTTS
from mosaico_voice_server.smoke import resample_24k_to_16k


async def test_missing_stt_model_does_not_download(tmp_path):
    with pytest.raises(ProviderError, match="LOCAL_STT_MODEL_MISSING"):
        await LocalSTT(model_dir=tmp_path).preflight()
    assert list(tmp_path.iterdir()) == []


@pytest.mark.parametrize("pcm", [b"1", b"12" * 480001])
async def test_invalid_input_is_rejected_before_worker(pcm):
    with pytest.raises(ProviderError, match="INVALID_STT_AUDIO"):
        await LocalSTT().transcribe(pcm)


async def test_silence_produces_no_transcript():
    assert await LocalSTT().transcribe(b"\0\0" * 16000) == ""


@pytest.mark.parametrize("question,expected", [
    ("대한민국의 수도는 어디인가요?", ("수도", "어디")),
    ("일 더하기 이는 얼마인가요?", ("더하기", "얼마")),
])
async def test_actual_korean_audio_is_transcribed(question, expected):
    # Independent local speech fixture, not a fixed transcript returned by a fake STT.
    pcm = resample_24k_to_16k(await WindowsTTS().synthesize(question))
    engine = LocalSTT()
    try:
        transcript = await engine.transcribe(pcm)
    finally:
        await engine.close()
    assert all(word in "".join(transcript.split()) for word in expected), transcript


@pytest.mark.parametrize("cancel", [True, False])
async def test_local_stt_interruption_removes_temporary_audio(tmp_path, monkeypatch, cancel):
    from mosaico_voice_server import local_stt
    original = local_stt.tempfile.TemporaryDirectory
    monkeypatch.setattr(local_stt.tempfile, "TemporaryDirectory",
                        lambda **kwargs: original(dir=tmp_path, **kwargs))
    engine = LocalSTT(timeout=30 if cancel else .02)
    task = asyncio.create_task(engine.transcribe(b"\1\0" * 16000))
    if cancel:
        await asyncio.sleep(.03)
        task.cancel()
        with pytest.raises(asyncio.CancelledError):
            await task
    else:
        with pytest.raises(ProviderError, match="LOCAL_STT_TIMEOUT"):
            await task
    assert list(tmp_path.iterdir()) == []
