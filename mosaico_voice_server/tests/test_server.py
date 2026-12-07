import json
import struct
import time
from uuid import uuid4

from fastapi.testclient import TestClient
import pytest
from starlette.websockets import WebSocketDisconnect

from mosaico_voice_server.app import create_app
from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import OfflineProviders
from mosaico_voice_server.codex_runner import Answer, ProviderError


class Device:
    def __init__(self, ws):
        self.ws = ws
        self.session = ws.receive_json()["session_id"]
        self.turn = str(uuid4())
        self.seq = 0

    def send(self, kind, payload=None, turn=True):
        self.seq += 1
        value = dict(v=1, type=kind, session_id=self.session, seq=self.seq, payload=payload or {})
        if turn:
            value["turn_id"] = self.turn
        self.ws.send_json(value)

    def until(self, kind):
        for _ in range(200):
            event = self.ws.receive_json()
            if event["type"] == "ping":
                self.send("pong", event["payload"], turn=False)
            if event["type"] == "error" and kind != "error":
                raise AssertionError(event)
            if event["type"] == kind:
                return event
        raise AssertionError(f"missing {kind}")

    def start(self):
        self.send("turn.start", dict(input_format="pcm_s16le", sample_rate=16000, channels=1))
        return self.until("turn.accepted")

    def audio(self, pcm=b"\1\0" * 320, index=0, turn=None):
        self.seq += 1
        self.ws.send_bytes(struct.pack("<BBH16s16sIII", 1, 1, 0,
            __import__('uuid').UUID(self.session).bytes,
            __import__('uuid').UUID(turn or self.turn).bytes, self.seq, index, len(pcm)) + pcm)

    def submit(self):
        self.start()
        self.audio()
        self.send("input.end", dict(chunks=1, total_bytes=640))


def client(**overrides):
    settings = Settings(token="test-token", interaction_interval=.03, ping_interval=30,
                        **overrides)
    return TestClient(create_app(settings, OfflineProviders(delay=.12)))


def connect(c):
    return c.websocket_connect("/v1/device", headers={"Authorization": "Bearer test-token"})


@pytest.mark.parametrize('reason,expected', [('CODEX_FAILED', 'CODEX_FAILED'), ('private transcript secret', 'UNCLASSIFIED')])
def test_provider_failure_logs_safe_stage_and_code(caplog, reason, expected):
    class Broken(OfflineProviders):
        async def answer(self, text, history):
            raise ProviderError(reason)
    with TestClient(create_app(Settings(token='test-token'), Broken())) as c, connect(c) as ws:
        device = Device(ws)
        device.submit()
        assert device.until('error')['payload']['code'] == 'PROVIDER_FAILED'
    assert f'provider_failed stage=CODEX reason={expected}' in caplog.text
    assert 'private transcript secret' not in caplog.text


def test_sources_are_sent_as_metadata_and_not_spoken():
    spoken = []
    sources = ({'title':'Forecast','url':'https://example.org/weather'},)
    class Sourced(OfflineProviders):
        async def answer(self, text, history):
            return Answer('Weather summary', 'warm', sources)
        async def synthesize(self, text):
            spoken.append(text)
            return await super().synthesize(text)
    with TestClient(create_app(Settings(token='test-token'), Sourced())) as c, connect(c) as ws:
        device = Device(ws)
        device.submit()
        assert device.until('response.text')['payload'] == {'text':'Weather summary','sources':list(sources)}
        device.until('audio.start')
    assert spoken == ['Weather summary']


def test_health_and_authentication():
    with client() as c:
        assert c.get("/healthz").json() == {"ready": True, "mode": "offline"}
        with pytest.raises(WebSocketDisconnect):
            with c.websocket_connect("/v1/device"):
                pass


def test_full_roundtrip_has_repeated_thinking_and_waits_for_playback_ack():
    with client() as c, connect(c) as ws:
        d = Device(ws)
        d.submit()
        thinking, sequences = 0, []
        while True:
            event = ws.receive_json()
            sequences.append(event["seq"])
            if event["type"] == "interaction" and event["payload"]["stage"] == "thinking":
                thinking += 1
            if event["type"] == "audio.start":
                total = event["payload"]["total_bytes"]
                break
        assert thinking >= 3
        d.send("playback.credit", dict(available_bytes=4096, received_chunk_index=-1))
        received, indices = 0, []
        while True:
            message = ws.receive()
            if "bytes" in message:
                raw = message["bytes"]
                _, kind, _, _, _, seq, index, size = struct.unpack_from("<BBH16s16sIII", raw)
                assert kind == 2 and len(raw) == 48 + size
                received += size
                indices.append(index)
                sequences.append(seq)
                d.send("playback.credit", dict(available_bytes=4096, received_chunk_index=index))
            else:
                event = json.loads(message["text"])
                sequences.append(event["seq"])
                if event["type"] == "audio.end":
                    break
                assert event["type"] != "turn.completed"
        assert received == total == 24000
        assert indices == list(range(len(indices)))
        assert sequences == sorted(set(sequences))
        d.send("ping", {"nonce": "not-finished"}, turn=False)
        assert d.until("pong")["payload"]["nonce"] == "not-finished"
        d.send("playback.started")
        d.send("playback.finished", {"played_bytes": received})
        assert d.until("turn.completed")["turn_id"] == d.turn


def test_cancel_prevents_late_audio_and_allows_new_turn():
    with client() as c, connect(c) as ws:
        d = Device(ws)
        d.submit()
        d.until("interaction")
        old = d.turn
        d.send("turn.cancel", {"reason": "button"})
        d.until("turn.cancelled")
        time.sleep(.15)
        d.turn = str(uuid4())
        d.start()
        d.audio(turn=old)
        d.audio()
        d.send("input.end", dict(chunks=1, total_bytes=640))
        assert d.until("audio.start")["turn_id"] == d.turn


@pytest.mark.parametrize("case,code", [("bad-count", "INVALID_INPUT"),
    ("bad-pcm", "INVALID_AUDIO"), ("early-ack", "INVALID_PLAYBACK"),
    ("bad-credit", "INVALID_CREDIT")])
def test_invalid_device_data_ends_only_current_turn(case, code):
    with client() as c, connect(c) as ws:
        d = Device(ws)
        d.start()
        if case == "bad-count":
            d.audio()
            d.send("input.end", dict(chunks=2, total_bytes=640))
        elif case == "bad-pcm":
            d.audio(b"123")
        elif case == "early-ack":
            d.send("playback.finished", {"played_bytes": 0})
        else:
            d.send("playback.credit", dict(available_bytes=65536, received_chunk_index=99))
        assert d.until("error")["payload"]["code"] == code


def test_input_deadline_and_credit_stall():
    with client(input_timeout=.08, credit_timeout=.08) as c, connect(c) as ws:
        d = Device(ws)
        d.start()
        assert d.until("error")["payload"]["code"] == "INPUT_TIMEOUT"
        d.turn = str(uuid4())
        d.submit()
        d.until("audio.start")
        assert d.until("error")["payload"]["code"] == "OUTPUT_STALLED"


def test_busy_does_not_replace_current_turn_and_replay_is_rejected():
    with client() as c, connect(c) as ws:
        d = Device(ws)
        d.start()
        original = d.turn
        d.turn = str(uuid4())
        d.send("turn.start", dict(input_format="pcm_s16le", sample_rate=16000, channels=1))
        assert d.until("error")["payload"]["code"] == "BUSY"
        d.turn = original
        d.send("turn.cancel")
        d.until("turn.cancelled")
        d.send("turn.start", dict(input_format="pcm_s16le", sample_rate=16000, channels=1))
        assert d.until("error")["payload"]["code"] == "TURN_REPLAY"


def test_reconnect_gets_new_session():
    with client() as c:
        with connect(c) as ws:
            first = Device(ws).session
        with connect(c) as ws:
            assert Device(ws).session != first


def test_repeated_disconnect_during_audio_wait_cleans_up_turn():
    with client() as c:
        for _ in range(20):
            with connect(c) as ws:
                d = Device(ws)
                d.submit()
                d.until("audio.start")


def test_stale_malformed_control_cannot_cancel_new_turn():
    with client() as c, connect(c) as ws:
        d = Device(ws)
        d.start()
        old = d.turn
        d.send("turn.cancel")
        d.until("turn.cancelled")
        d.turn = str(uuid4())
        d.start()
        d.seq += 1
        ws.send_json(dict(v=1, type="input.end", session_id=d.session, seq=d.seq, turn_id=old, payload=[]))
        d.audio()
        d.send("input.end", dict(chunks=1, total_bytes=640))
        assert d.until("response.text")["turn_id"] == d.turn


@pytest.mark.parametrize("field", ["session_id", "turn_id"])
def test_malformed_uuid_types_produce_safe_error(field):
    with client() as c, connect(c) as ws:
        d = Device(ws)
        d.start()
        d.seq += 1
        event = dict(v=1, type="input.end", session_id=d.session, turn_id=d.turn, seq=d.seq, payload={})
        event[field] = 123
        ws.send_json(event)
        assert d.until("error")["payload"]["code"] == "INVALID_MESSAGE"


def test_bad_provider_preflight_fails_health_and_rejects_devices():
    class NotReady(OfflineProviders):
        async def preflight(self):
            raise ProviderError("not ready")
    with TestClient(create_app(Settings(token="test-token"), NotReady())) as c:
        assert c.get("/healthz").status_code == 503
        with pytest.raises(WebSocketDisconnect):
            with connect(c):
                pass


def test_input_byte_limit_is_enforced():
    with client() as c, connect(c) as ws:
        d = Device(ws)
        d.start()
        for index in range(235):
            d.audio(b"\1\0" * 2048, index=index)
        assert d.until("error")["payload"]["code"] == "INPUT_OVERFLOW"


@pytest.mark.parametrize("audio", [b"", b"123", b"\0" * 5760002])
def test_invalid_provider_output_is_never_announced_as_audio(audio):
    class InvalidOutput(OfflineProviders):
        async def synthesize(self, text):
            return audio
    with TestClient(create_app(Settings(token="test-token"), InvalidOutput(delay=0))) as c, connect(c) as ws:
        d = Device(ws)
        d.submit()
        assert d.until("error")["payload"]["code"] == "INVALID_OUTPUT_AUDIO"


def test_provider_timeout_does_not_stop_interaction_timer():
    class SlowSTT(OfflineProviders):
        async def transcribe(self, pcm):
            import asyncio
            await asyncio.sleep(10)
    settings = Settings(token="test-token", interaction_interval=.02, stt_timeout=.1)
    with TestClient(create_app(settings, SlowSTT())) as c, connect(c) as ws:
        d = Device(ws)
        d.submit()
        count = 0
        while True:
            event = ws.receive_json()
            if event["type"] == "interaction" and event["payload"]["stage"] == "transcribing":
                count += 1
            if event["type"] == "error":
                assert event["payload"]["code"] == "STT_TIMEOUT"
                break
        assert count >= 3


def test_empty_transcript_never_reaches_codex():
    class NoSpeech(OfflineProviders):
        async def transcribe(self, pcm):
            return "   "
        async def answer(self, text, history):
            raise AssertionError("empty speech must not reach Codex")
    with TestClient(create_app(Settings(token="test-token"), NoSpeech())) as c, connect(c) as ws:
        d = Device(ws)
        d.submit()
        assert d.until("error")["payload"]["code"] == "NO_SPEECH"
