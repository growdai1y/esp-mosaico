import struct

import pytest

from mosaico_voice_server.smoke import resample_24k_to_16k, read_input
from mosaico_voice_server.config import Settings


def test_live_test_input_resampling_preserves_duration_and_dc_level():
    pcm = struct.pack("<h", 1234) * 24000
    result = resample_24k_to_16k(pcm)
    assert len(result) == 32000
    assert set(struct.unpack("<16000h", result)) == {1234}


def test_input_rejects_non_wav_files(tmp_path):
    path = tmp_path / "invalid.wav"
    path.write_bytes(b"invalid")
    with pytest.raises(ValueError):
        read_input(path)


def test_spawn_seed_settings_keep_selected_tts_backend_and_voice(monkeypatch):
    monkeypatch.delenv("MOSAICO_DEVICE_TOKEN", raising=False)
    monkeypatch.setenv("MOSAICO_TTS_BACKEND", "openai")
    monkeypatch.setenv("MOSAICO_WINDOWS_VOICE", "Custom Korean Voice")
    settings = Settings.from_env(token="spawn-token")
    assert settings.token == "spawn-token"
    assert settings.tts_backend == "openai"
    assert settings.windows_voice == "Custom Korean Voice"
