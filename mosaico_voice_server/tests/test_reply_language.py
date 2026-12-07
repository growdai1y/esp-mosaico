import pytest
from mosaico_voice_server.neural_tts import NeuralTTS
from mosaico_voice_server.codex_runner import ProviderError

async def test_neural_language_is_sent_to_resident_worker(monkeypatch):
    engine = NeuralTTS()
    requests = []
    async def request(payload, timeout):
        requests.append(payload)
    monkeypatch.setattr(engine.worker, 'request', request)
    await engine._run('Hello', 'unused.wav', language='en')
    assert requests[0]['language'] == 'en'
    assert requests[0]['voice'] == 'F4'
    assert requests[0]['speed'] == 1.0
    assert requests[0]['pitch'] == 1.5

async def test_unsupported_language_never_generates_audio():
    with pytest.raises(ProviderError, match='UNSUPPORTED_TTS_LANGUAGE'):
        await NeuralTTS().synthesize('Hello', language='xx')

async def test_local_stt_preserves_detected_language(monkeypatch):
    import json
    from mosaico_voice_server.local_stt import LocalSTT
    engine = LocalSTT()
    async def run(source, result):
        result.write_text(json.dumps({'text': 'Hello there', 'language': 'en'}))
    monkeypatch.setattr(engine, '_run', run)
    transcript = await engine.transcribe_with_language(b'\1\0' * 100)
    assert transcript.text == 'Hello there'
    assert transcript.language == 'en'

@pytest.mark.parametrize('language', ['en', 'ko', 'fr', 'es', 'ja'])
def test_turn_language_reaches_answer_and_audio(language):
    from fastapi.testclient import TestClient
    from mosaico_voice_server.app import create_app
    from mosaico_voice_server.config import Settings
    from mosaico_voice_server.providers import OfflineProviders
    from mosaico_voice_server.local_stt import Transcript
    from mosaico_voice_server.codex_runner import Answer
    from test_server import Device, connect
    calls = []
    class Multilingual(OfflineProviders):
        async def transcribe_with_language(self, pcm):
            return Transcript('utterance', language)
        async def answer_in_language(self, text, history, detected):
            calls.append(('answer', detected))
            return Answer('reply', 'warm', response_language='de')
        async def synthesize_in_language(self, text, detected):
            calls.append(('audio', detected))
            return await super().synthesize(text)
    with TestClient(create_app(Settings(token='test-token'), Multilingual())) as client, connect(client) as ws:
        device = Device(ws)
        device.submit()
        device.until('audio.start')
    assert calls == [('answer', language), ('audio', language)]

def test_unsupported_tts_language_is_reported_explicitly():
    from fastapi.testclient import TestClient
    from mosaico_voice_server.app import create_app
    from mosaico_voice_server.config import Settings
    from mosaico_voice_server.providers import OfflineProviders
    from test_server import Device, connect
    class Unsupported(OfflineProviders):
        async def synthesize(self, text):
            raise ProviderError('UNSUPPORTED_TTS_LANGUAGE')
    with TestClient(create_app(Settings(token='test-token'), Unsupported(delay=0))) as client, connect(client) as ws:
        device = Device(ws)
        device.submit()
        assert device.until('error')['payload']['code'] == 'UNSUPPORTED_TTS_LANGUAGE'

@pytest.mark.parametrize('language,text', [('en', 'Hello, what is the capital city of France?'), ('ko', '\uc548\ub155\ud558\uc138\uc694. \ub300\ud55c\ubbfc\uad6d\uc758 \uc218\ub3c4\ub294 \uc5b4\ub514\uc778\uac00\uc694?')])
@pytest.mark.parametrize('forced', [False, True])
async def test_actual_local_audio_detects_utterance_language(language, text, forced):
    from mosaico_voice_server.local_stt import LocalSTT
    from mosaico_voice_server.smoke import resample_24k_to_16k
    tts, stt = NeuralTTS(), LocalSTT()
    try:
        audio = await tts.synthesize(text, language=language)
        transcript = await stt.transcribe_with_language(resample_24k_to_16k(audio), language=language if forced else None)
        assert transcript.text
        assert transcript.language == language, transcript
    finally:
        await tts.close()
        await stt.close()

@pytest.mark.parametrize('language,backend', [('en','supertonic'), ('ko','supertonic'), ('ko','windows')])
def test_text_only_openai_stt_routes_answer_language_to_local_tts(monkeypatch, language, backend):
    import httpx2
    from openai import AsyncOpenAI
    from fastapi.testclient import TestClient
    from mosaico_voice_server.app import create_app
    from mosaico_voice_server.config import Settings
    from mosaico_voice_server.providers import LiveProviders
    from mosaico_voice_server.codex_runner import parse_answer
    from test_server import Device, connect
    monkeypatch.setenv('OPENAI_API_KEY', 'test')
    settings = Settings(token='test-token', stt_backend='openai', tts_backend=backend)
    provider = LiveProviders(settings)
    calls = []
    async def preflight():
        pass
    async def answer(text, history, language=None):
        import json
        assert language is None
        return parse_answer(json.dumps({'answer_text':'reply', 'expression_hint':'warm', 'response_language': detected}))
    async def synthesize(text, language=None):
        calls.append(language if backend == 'supertonic' else 'ko')
        return b'\1\0' * 100
    detected = language
    provider.preflight = preflight
    provider.runner.answer = answer
    provider.tts.synthesize = synthesize
    # No network is used; response deliberately has text only, like mini-transcribe.
    provider.client = AsyncOpenAI(api_key='test', http_client=httpx2.AsyncClient(transport=httpx2.MockTransport(
        lambda request: httpx2.Response(200,json={'text':'utterance'}))))
    with TestClient(create_app(settings, provider)) as client, connect(client) as ws:
        device = Device(ws)
        device.submit()
        device.until('audio.start')
    assert calls == [language]

@pytest.mark.parametrize('language', ['EN', 'english', '', 'en-us', 42])
def test_answer_rejects_invalid_response_language(language):
    import json
    from mosaico_voice_server.codex_runner import parse_answer
    with pytest.raises(ProviderError, match='INVALID_CODEX_ANSWER'):
        parse_answer(json.dumps({'answer_text':'reply','expression_hint':'warm','response_language':language}))

async def test_language_diagnostics_include_confidence_without_transcript(monkeypatch, caplog):
    import json, logging
    from mosaico_voice_server.local_stt import LocalSTT
    engine = LocalSTT()
    async def run(source, result):
        result.write_text(json.dumps({'text':'private utterance', 'language':'ko', 'language_probability':0.97}))
    monkeypatch.setattr(engine, '_run', run)
    with caplog.at_level(logging.INFO):
        transcript = await engine.transcribe_with_language(b'\1\0' * 16000)
    assert transcript.language_probability == 0.97
    assert 'language=ko' in caplog.text
    assert 'probability=0.970' in caplog.text
    assert 'duration_ms=1000' in caplog.text
    assert 'private utterance' not in caplog.text

async def test_tts_diagnostics_report_applied_preset_without_text(monkeypatch, caplog):
    import logging
    from mosaico_voice_server import neural_tts
    engine = NeuralTTS()
    async def run(text, output, language='ko'):
        pass
    monkeypatch.setattr(engine, '_run', run)
    monkeypatch.setattr(neural_tts, 'read_pcm_wav', lambda path: b'\1\0' * 100)
    with caplog.at_level(logging.INFO):
        await engine.synthesize('private answer', language='ko')
    assert 'voice=F4 speed=1.000 pitch=1.500 language=ko' in caplog.text
    assert 'private answer' not in caplog.text

async def test_tts_ready_reports_effective_preset_only_after_worker_ready(monkeypatch, caplog):
    import logging
    engine = NeuralTTS(voice='F3', speed=1.1, pitch=2.0)
    async def ready():
        assert 'tts_ready' not in caplog.text
    monkeypatch.setattr(engine, '_run', ready)
    with caplog.at_level(logging.INFO):
        await engine.preflight()
    assert 'tts_ready voice=F3 speed=1.100 pitch=2.000 sample_rate=24000' in caplog.text

async def test_failed_tts_preflight_never_logs_ready(monkeypatch, caplog):
    import logging
    engine = NeuralTTS()
    async def fail():
        raise ProviderError('LOCAL_MODEL_MISSING')
    monkeypatch.setattr(engine, '_run', fail)
    with caplog.at_level(logging.INFO), pytest.raises(ProviderError):
        await engine.preflight()
    assert 'tts_ready' not in caplog.text

@pytest.mark.parametrize('selected,expected', [('ko','ko'),('en','en'),('auto','fr'),(None,'fr')])
def test_turn_selected_language_overrides_detection(monkeypatch, selected, expected):
    from fastapi.testclient import TestClient
    from mosaico_voice_server.app import create_app
    from mosaico_voice_server.config import Settings
    from mosaico_voice_server.providers import OfflineProviders
    from mosaico_voice_server.local_stt import Transcript
    from mosaico_voice_server.codex_runner import Answer
    from test_server import Device, connect
    calls=[]
    class Provider(OfflineProviders):
        async def transcribe_in_language(self, pcm, language):
            calls.append(('forced',language))
            return Transcript('utterance','fr')
        async def transcribe_with_language(self, pcm):
            return Transcript('utterance','fr')
        async def answer_in_language(self,text,history,language):
            calls.append(('answer',language))
            return Answer('reply','warm')
        async def synthesize_in_language(self,text,language):
            calls.append(('tts',language))
            return await super().synthesize(text)
    with TestClient(create_app(Settings(token='test-token'),Provider())) as client,connect(client) as ws:
        d=Device(ws)
        payload=dict(input_format='pcm_s16le',sample_rate=16000,channels=1)
        if selected is not None: payload['language']=selected
        d.send('turn.start',payload)
        d.until('turn.accepted')
        d.audio()
        d.send('input.end',dict(chunks=1,total_bytes=640))
        d.until('audio.start')
    assert calls == ([('forced',selected)] if selected in ('ko','en') else [])+[('answer',expected),('tts',expected)]

@pytest.mark.parametrize('language',['xx','EN','',None,42,[],{}])
def test_turn_rejects_unsupported_language_before_capture(language):
    from test_server import Device,connect,client
    with client() as c,connect(c) as ws:
        d=Device(ws)
        d.send('turn.start',dict(input_format='pcm_s16le',sample_rate=16000,channels=1,language=language))
        assert d.until('error')['payload']['code']=='UNSUPPORTED_LANGUAGE'

async def test_forced_local_language_is_sent_to_worker(monkeypatch):
    from mosaico_voice_server.local_stt import LocalSTT
    engine=LocalSTT()
    requests=[]
    async def request(payload,timeout): requests.append(payload)
    monkeypatch.setattr(engine.worker,'request',request)
    await engine._run(language='ko')
    assert requests[0]['language']=='ko'


def test_wire_language_allowlist_matches_installed_model():
    from supertonic.config import SUPPORTED_LANGUAGES as installed
    from mosaico_voice_server.protocol import SUPPORTED_LANGUAGES
    assert set(SUPPORTED_LANGUAGES) == set(installed)
    assert len(SUPPORTED_LANGUAGES) == 31

async def test_live_provider_forces_local_stt_language(monkeypatch):
    from mosaico_voice_server.providers import LiveProviders
    from mosaico_voice_server.config import Settings
    from mosaico_voice_server.local_stt import Transcript
    provider=LiveProviders(Settings(token='test'))
    calls=[]
    async def transcribe(pcm, language=None):
        calls.append(language)
        return Transcript('utterance',language)
    monkeypatch.setattr(provider.stt,'transcribe_with_language',transcribe)
    try:
        assert (await provider.transcribe_in_language(b'12','ko')).language=='ko'
        assert calls==['ko']
    finally:
        await provider.close()
