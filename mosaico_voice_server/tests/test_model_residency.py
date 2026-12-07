from mosaico_voice_server.local_stt import LocalSTT
from mosaico_voice_server.neural_tts import NeuralTTS
from mosaico_voice_server.smoke import resample_24k_to_16k
from mosaico_voice_server.windows_tts import WindowsTTS


async def test_stt_preflight_model_is_reused_for_recognition():
    engine = LocalSTT()
    try:
        await engine.preflight()
        process = engine.worker.process
        pcm = resample_24k_to_16k(await WindowsTTS().synthesize('일 더하기 이는 얼마인가요?'))
        assert await engine.transcribe(pcm)
        assert engine.worker.process is process and process.returncode is None
    finally:
        await engine.close()
    assert process.returncode is not None


async def test_tts_preflight_model_is_reused_for_synthesis():
    engine = NeuralTTS()
    try:
        await engine.preflight()
        process = engine.worker.process
        assert len(await engine.synthesize('안녕하세요.')) > 4800
        assert len(await engine.synthesize('반가워요.')) > 4800
        assert engine.worker.process is process and process.returncode is None
    finally:
        await engine.close()
    assert process.returncode is not None
