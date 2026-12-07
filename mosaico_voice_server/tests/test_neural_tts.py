from pathlib import Path
import struct
import asyncio
import wave

import pytest

from mosaico_voice_server.neural_tts import NeuralTTS
from mosaico_voice_server.codex_runner import ProviderError
from mosaico_voice_server.config import Settings
from mosaico_voice_server.windows_tts import read_pcm_wav


async def test_selected_female_voice_generates_device_format_locally():
    engine = NeuralTTS()
    try:
        await engine.preflight()
        audio = await engine.synthesize("안녕! 만나서 반가워. 오늘도 같이 놀자!")
    finally:
        await engine.close()
    assert 4800 < len(audio) < 5760000 and len(audio) % 2 == 0
    assert max(abs(x) for x in struct.unpack(f"<{len(audio)//2}h", audio)) > 100


async def test_missing_model_fails_without_automatic_download(tmp_path):
    with pytest.raises(ProviderError, match="LOCAL_MODEL_MISSING"):
        await NeuralTTS(model_dir=tmp_path).preflight()
    assert not list(tmp_path.iterdir())


def test_default_selects_female_f4_and_rejects_arbitrary_style_paths():
    settings = Settings(token="test")
    assert settings.tts_backend == "supertonic"
    assert settings.local_voice == "F4"
    with pytest.raises(ValueError):
        Settings(token="test", local_voice="../../outside")


@pytest.mark.parametrize("cancel", [True, False])
async def test_neural_interruption_removes_worker_audio(tmp_path, monkeypatch, cancel):
    from mosaico_voice_server import neural_tts
    original = neural_tts.tempfile.TemporaryDirectory
    monkeypatch.setattr(neural_tts.tempfile, "TemporaryDirectory",
                        lambda **kwargs: original(dir=tmp_path, **kwargs))
    engine = NeuralTTS(timeout=45 if cancel else .02)
    task = asyncio.create_task(engine.synthesize("안녕하세요. 반가워요."))
    if cancel:
        await asyncio.sleep(.03)
        task.cancel()
        with pytest.raises(asyncio.CancelledError):
            await task
    else:
        with pytest.raises(ProviderError, match="LOCAL_TTS_TIMEOUT"):
            await task
    assert list(tmp_path.iterdir()) == []


@pytest.mark.parametrize("kind", ["odd", "truncated"])
def test_local_wav_reader_rejects_damaged_samples(tmp_path, kind):
    path = tmp_path / "bad.wav"
    with wave.open(str(path), "wb") as output:
        output.setnchannels(1);output.setsampwidth(2);output.setframerate(24000)
        output.writeframes(b"\1" if kind == "odd" else b"\1\0" * 10)
    if kind == "truncated":
        path.write_bytes(path.read_bytes()[:-2])
    with pytest.raises(ProviderError, match="INVALID_LOCAL_TTS_AUDIO"):
        read_pcm_wav(path)
