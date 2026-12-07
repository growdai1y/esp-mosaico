import os
import struct
import asyncio

import pytest

from mosaico_voice_server.codex_runner import ProviderError
from mosaico_voice_server.windows_tts import WindowsTTS


@pytest.mark.skipif(os.name != "nt", reason="Windows local speech engine")
async def test_real_korean_voice_returns_non_silent_24khz_pcm():
    engine = WindowsTTS()
    await engine.preflight()
    audio = await engine.synthesize("안녕하세요. 지금도 잘하고 있어요.")
    assert 4800 < len(audio) <= 5760000 and len(audio) % 2 == 0
    samples = struct.unpack(f"<{len(audio)//2}h", audio)
    assert max(abs(sample) for sample in samples) > 100


@pytest.mark.skipif(os.name != "nt", reason="Windows local speech engine")
async def test_missing_voice_fails_instead_of_using_english_fallback():
    with pytest.raises(ProviderError, match="LOCAL_TTS_FAILED"):
        await WindowsTTS(voice="No Such Voice").preflight()


async def test_blank_or_oversized_text_rejected_before_launch():
    for text in ("", "  ", "x"*2001):
        with pytest.raises(ProviderError, match="INVALID_TTS_TEXT"):
            await WindowsTTS().synthesize(text)


@pytest.mark.skipif(os.name != "nt", reason="Windows local speech engine")
async def test_cancelled_synthesis_removes_temporary_audio(tmp_path, monkeypatch):
    from mosaico_voice_server import windows_tts
    original = windows_tts.tempfile.TemporaryDirectory
    monkeypatch.setattr(windows_tts.tempfile, "TemporaryDirectory",
                        lambda **kwargs: original(dir=tmp_path, **kwargs))
    task = asyncio.create_task(WindowsTTS().synthesize("안녕하세요." * 100))
    await asyncio.sleep(.03)
    task.cancel()
    with pytest.raises(asyncio.CancelledError):
        await task
    assert list(tmp_path.iterdir()) == []


@pytest.mark.skipif(os.name != "nt", reason="Windows local speech engine")
async def test_shell_syntax_is_spoken_as_data(tmp_path):
    marker = tmp_path / "must-not-exist.txt"
    text = f"안녕하세요. $(New-Item -ItemType File -Path '{marker}')"
    pcm = await WindowsTTS().synthesize(text)
    assert pcm and not marker.exists()
