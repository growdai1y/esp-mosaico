"""One authenticated device, one bounded turn, independent interaction and liveness tasks."""
import asyncio
from contextlib import suppress
from dataclasses import dataclass, field
import json
import logging
import time
from uuid import UUID, uuid4
import anyio

from fastapi import WebSocketDisconnect

from .codex_runner import ProviderError, usage_turn
from .protocol import AudioChunk, Credit, HEADER, MAX_INPUT, MAX_OUTPUT, ProtocolError, integer, SUPPORTED_LANGUAGES

log = logging.getLogger(__name__)
STAGES = {"listening": ("attentive", "listen_pulse"),
          "transcribing": ("curious", "ponder_loop"), "thinking": ("curious", "ponder_loop"),
          "synthesizing": ("neutral", "prepare_voice"), "speaking": ("warm", "speak_pulse")}


@dataclass
class Turn:
    id: UUID
    stage: str = "listening"
    language: str | None = None
    text_input: str | None = None
    pcm: bytearray = field(default_factory=bytearray)
    chunks: int = 0
    input_done: asyncio.Event = field(default_factory=asyncio.Event)
    changed: asyncio.Event = field(default_factory=asyncio.Event)
    played: asyncio.Event = field(default_factory=asyncio.Event)
    credit: Credit = field(default_factory=Credit)
    sent_sizes: list = field(default_factory=list)
    audio_size: int = 0
    audio_announced: bool = False
    audio_announced_at: float = 0.0
    credit_trace_count: int = 0
    audio_ended: bool = False
    started: bool = False
    expression: str = "warm"
    task: asyncio.Task | None = None


class Session:
    def __init__(self, ws, settings, providers, store=None):
        self.ws, self.settings, self.providers = ws, settings, providers
        self.id = uuid4()
        self.seq = 0
        self.peer_seq = -1
        self.send_lock = asyncio.Lock()
        self.turn = None
        self.seen = set()
        self.history = []
        self.store = store
        self.last_pong = time.monotonic()
        self.ping_nonce = None

    async def send(self, kind, payload=None, turn=None):
        async with self.send_lock:
            value = dict(v=1, type=kind, session_id=str(self.id), seq=self.seq, payload=payload or {})
            if turn:
                value["turn_id"] = str(turn.id if isinstance(turn, Turn) else turn)
            self.seq += 1
            await asyncio.wait_for(self.ws.send_json(value), 5)

    async def send_audio(self, turn, index, pcm):
        async with self.send_lock:
            chunk = AudioChunk(2, self.id, turn.id, self.seq, index, pcm)
            self.seq += 1
            turn.sent_sizes.append(len(pcm))
            await asyncio.wait_for(self.ws.send_bytes(chunk.encode()), 5)
            if turn.text_input is not None and index < 8:
                log.info("text_audio_sent index=%d bytes=%d elapsed_ms=%d", index, len(pcm),
                         int((time.monotonic() - turn.audio_announced_at) * 1000))

    async def interaction(self, turn):
        expression, animation = STAGES[turn.stage]
        await self.send("interaction", dict(stage=turn.stage,
            expression=turn.expression if turn.stage == "speaking" else expression,
            animation=animation, intensity=.4, ttl_ms=3000, source="state"), turn)

    async def stage(self, turn, stage):
        turn.stage = stage
        await self.interaction(turn)

    async def ticker(self):
        while True:
            await asyncio.sleep(self.settings.interaction_interval)
            if self.turn:
                await self.interaction(self.turn)

    async def heartbeat(self):
        while True:
            await asyncio.sleep(self.settings.ping_interval)
            if time.monotonic() - self.last_pong > self.settings.peer_timeout:
                await self.ws.close(code=1001)
                return
            self.ping_nonce = str(uuid4())
            await self.send("ping", {"nonce": self.ping_nonce})

    async def run(self):
        await self.send("session.ready", dict(device_id="mosaico", max_input_ms=30000,
            interaction_interval_ms=int(self.settings.interaction_interval * 1000),
            input_format={"format": "pcm_s16le", "sample_rate": 16000, "channels": 1},
            output_format={"format": "pcm_s16le", "sample_rate": 24000, "channels": 1}))
        ticker = asyncio.create_task(self.ticker())
        heartbeat = asyncio.create_task(self.heartbeat())
        try:
            while True:
                message = await self.ws.receive()
                if message["type"] == "websocket.disconnect":
                    break
                if message.get("bytes") is not None:
                    await self.binary(message["bytes"])
                else:
                    await self.control(message.get("text", ""))
        except (WebSocketDisconnect, RuntimeError, asyncio.TimeoutError, asyncio.CancelledError):
            pass
        finally:
            tasks = [ticker, heartbeat]
            if self.turn and self.turn.task:
                tasks.append(self.turn.task)
            # Cancel every owned task before the first await, even on connection shutdown.
            for task in tasks:
                task.cancel()
            with anyio.CancelScope(shield=True):
                cleanup = asyncio.gather(*tasks, return_exceptions=True)
                try:
                    await asyncio.shield(cleanup)
                except asyncio.CancelledError:
                    # A second cancellation must not interrupt subprocess kill/wait cleanup.
                    await asyncio.shield(cleanup)
            self.history.clear()
            if self.store and self.turn:
                self.store.finish(str(self.turn.id), 'interrupted', 'DISCONNECTED')

    async def terminate(self, code, cancelled=False):
        turn = self.turn
        if not turn:
            return
        if self.store:
            self.store.finish(str(turn.id), 'cancelled' if cancelled else 'error', code)
        if turn.task and turn.task is not asyncio.current_task():
            turn.task.cancel()
            await asyncio.gather(turn.task, return_exceptions=True)
        # Keep the turn occupied until its terminal event has been transmitted.
        await self.send("turn.cancelled" if cancelled else "error",
            {"reason": code} if cancelled else {"code": code, "retryable": True, "message": code}, turn)
        if self.turn is turn:
            self.turn = None
        turn.pcm.clear()

    async def control(self, raw):
        try:
            if len(raw.encode("utf-8")) > 16384:
                raise ProtocolError("message too large")
            value = json.loads(raw)
            if not isinstance(value, dict) or value.get("v") != 1:
                raise ProtocolError("invalid envelope")
            if not isinstance(value.get("session_id"), str):
                raise ProtocolError("invalid session UUID")
            session = UUID(value["session_id"])
            if session != self.id:
                return
            seq = integer(value["seq"])
            if seq <= self.peer_seq:
                return
            self.peer_seq = seq
            kind = value["type"]
            turn_id = None
            if kind not in ("ping", "pong"):
                if not isinstance(value.get("turn_id"), str):
                    raise ProtocolError("invalid turn UUID")
                turn_id = UUID(value["turn_id"])
                if kind != "turn.start" and (not self.turn or self.turn.id != turn_id):
                    return
            payload = value["payload"]
            if not isinstance(payload, dict):
                raise ProtocolError("invalid payload")
            if kind == "ping":
                await self.send("pong", {"nonce": payload.get("nonce")})
                return
            if kind == "pong":
                if payload.get("nonce") == self.ping_nonce:
                    self.last_pong = time.monotonic()
                return
            if kind == "turn.start":
                if self.turn or turn_id in self.seen:
                    code = "BUSY" if self.turn else "TURN_REPLAY"
                    await self.send("error", {"code": code, "retryable": True, "message": code}, turn_id)
                    return
                if len(self.seen) >= 256:
                    await self.ws.close(code=1000)
                    return
                selected = payload.get("language", "auto")
                if not isinstance(selected, str) or selected not in (*SUPPORTED_LANGUAGES, "auto"):
                    await self.send("error", {"code": "UNSUPPORTED_LANGUAGE", "retryable": False,
                                             "message": "Select a supported language or auto"}, turn_id)
                    return
                text_input = None
                if payload.get("input_format") == "text":
                    text = payload.get("text")
                    valid = (set(payload) <= {"input_format", "text", "language"}
                             and isinstance(text, str) and bool(text.strip())
                             and len(text) <= 1000 and len(text.encode("utf-8")) <= 4096)
                    if not valid:
                        await self.send("error", {"code": "INVALID_TEXT_INPUT", "retryable": False,
                                                 "message": "Expected text of 1..1000 characters and at most 4096 UTF-8 bytes"}, turn_id)
                        return
                    text_input = text.strip()
                else:
                    audio_format = {key: value for key, value in payload.items() if key != "language"}
                    if audio_format != dict(input_format="pcm_s16le", sample_rate=16000, channels=1):
                        await self.send("error", {"code": "UNSUPPORTED_FORMAT", "retryable": False,
                                                 "message": "Expected mono PCM16 at 16000Hz"}, turn_id)
                        return
                turn = self.turn = Turn(turn_id, language=None if selected == "auto" else selected,
                                        text_input=text_input)
                if self.store:
                    self.store.start(str(turn.id), 'text' if text_input is not None else 'voice')
                if text_input is not None:
                    turn.stage = "thinking"
                    turn.input_done.set()
                self.seen.add(turn_id)
                await self.send("turn.accepted", {}, turn)
                await self.interaction(turn)
                turn.task = asyncio.create_task(self.pipeline(turn))
                return
            turn = self.turn
            if not turn or turn.id != turn_id:
                return
            if kind == "turn.cancel":
                await self.terminate("DEVICE_CANCELLED", cancelled=True)
            elif kind == "input.end":
                if turn.text_input is not None or turn.input_done.is_set() or payload.get("chunks") != turn.chunks or payload.get("total_bytes") != len(turn.pcm):
                    await self.terminate("INVALID_INPUT")
                elif not turn.pcm:
                    await self.terminate("NO_SPEECH")
                else:
                    turn.input_done.set()
            elif kind == "playback.credit":
                try:
                    if not turn.audio_announced:
                        raise ProtocolError("early credit")
                    turn.credit.update(payload.get("available_bytes"), payload.get("received_chunk_index"), turn.sent_sizes)
                    turn.changed.set()
                    if turn.text_input is not None and turn.credit_trace_count < 8:
                        turn.credit_trace_count += 1
                        log.info("text_audio_credit received=%d available=%d allowance=%d elapsed_ms=%d",
                                 turn.credit.received, turn.credit.available, turn.credit.allowance(turn.sent_sizes),
                                 int((time.monotonic() - turn.audio_announced_at) * 1000))
                except ProtocolError:
                    await self.terminate("INVALID_CREDIT")
            elif kind == "playback.started":
                if not turn.sent_sizes or turn.started:
                    await self.terminate("INVALID_PLAYBACK")
                else:
                    turn.started = True
                    await self.stage(turn, "speaking")
            elif kind == "playback.finished":
                if not turn.started or not turn.audio_ended or payload.get("played_bytes") != turn.audio_size:
                    await self.terminate("INVALID_PLAYBACK")
                else:
                    turn.played.set()
            else:
                await self.terminate("UNKNOWN_EVENT")
        except (ValueError, TypeError, KeyError):
            if self.turn:
                await self.terminate("INVALID_MESSAGE")
            else:
                await self.ws.close(code=1008)

    async def binary(self, raw):
        if len(raw) < HEADER.size:
            await self.ws.close(code=1008)
            return
        # Filter old turns before validating their PCM; stale damage must not affect a new turn.
        fields = HEADER.unpack_from(raw)
        turn = self.turn
        if fields[3] != self.id.bytes or not turn or fields[4] != turn.id.bytes:
            return
        try:
            chunk = AudioChunk.decode(raw)
            if chunk.seq <= self.peer_seq:
                return
            self.peer_seq = chunk.seq
            if chunk.kind != 1 or turn.input_done.is_set() or chunk.index != turn.chunks:
                raise ProtocolError("audio order")
            if len(turn.pcm) + len(chunk.pcm) > MAX_INPUT:
                await self.terminate("INPUT_OVERFLOW")
                return
            turn.pcm.extend(chunk.pcm)
            turn.chunks += 1
        except ProtocolError:
            await self.terminate("INVALID_AUDIO")

    async def pipeline(self, turn):
        started = time.monotonic()
        usage_token = usage_turn.set(str(turn.id))
        timeout_code = "INPUT_TIMEOUT"
        try:
            async with asyncio.timeout(self.settings.turn_timeout):
                await asyncio.wait_for(turn.input_done.wait(), self.settings.input_timeout)
                processing_started = time.monotonic()
                language = turn.language
                if turn.text_input is not None:
                    text = turn.text_input
                else:
                    await self.stage(turn, "transcribing")
                    timeout_code = "STT_TIMEOUT"
                    if language and hasattr(self.providers, "transcribe_in_language"):
                        transcript = await asyncio.wait_for(self.providers.transcribe_in_language(bytes(turn.pcm), language), self.settings.stt_timeout)
                        text = transcript.text
                    elif hasattr(self.providers, "transcribe_with_language"):
                        transcript = await asyncio.wait_for(self.providers.transcribe_with_language(bytes(turn.pcm)), self.settings.stt_timeout)
                        text, language = transcript.text, turn.language or transcript.language
                    else:
                        text = await asyncio.wait_for(self.providers.transcribe(bytes(turn.pcm)), self.settings.stt_timeout)
                turn.pcm.clear()
                if not isinstance(text, str) or not text.strip():
                    await self.terminate("NO_SPEECH")
                    return
                if len(text) > 8000:
                    await self.terminate("TRANSCRIPT_TOO_LONG")
                    return
                if self.store:
                    self.store.user(str(turn.id), text, language)
                    self.history = await self.store.context(self.providers)
                await self.stage(turn, "thinking")
                timeout_code = "CODEX_TIMEOUT"
                answer_started = time.monotonic()
                answer_call = (self.providers.answer_in_language(text, list(self.history), language)
                               if hasattr(self.providers, "answer_in_language") else self.providers.answer(text, list(self.history)))
                answer = await asyncio.wait_for(answer_call, self.settings.codex_timeout)
                if self.store:
                    self.store.answer(str(turn.id), answer)
                answer_ms = int((time.monotonic() - answer_started) * 1000)
                log.info("reply_language stt=%s answer=%s synthesis=%s", language or "unknown",
                         answer.response_language or "unknown", language or answer.response_language or "unknown")
                turn.expression = answer.expression_hint
                await self.send("response.text", {"text": answer.answer_text, "sources": list(answer.sources)}, turn)
                await self.stage(turn, "synthesizing")
                timeout_code = "TTS_TIMEOUT"
                tts_started = time.monotonic()
                synthesis = (self.providers.synthesize_in_language(answer.answer_text, language or answer.response_language)
                             if hasattr(self.providers, "synthesize_in_language") else self.providers.synthesize(answer.answer_text))
                pcm = await asyncio.wait_for(synthesis, self.settings.tts_timeout)
                if not pcm or len(pcm) % 2 or len(pcm) > MAX_OUTPUT:
                    await self.terminate("INVALID_OUTPUT_AUDIO")
                    return
                turn.audio_size = len(pcm)
                log.info("turn_audio_ready input=%s codex_ms=%d tts_ms=%d processing_ms=%d audio_ms=%d web_searches=%d answer_ms=%d answer_source=%s",
                         "text" if turn.text_input is not None else "voice", answer_ms if answer.provider=='codex' else 0,
                         int((time.monotonic() - tts_started) * 1000),
                         int((time.monotonic() - processing_started) * 1000),
                         len(pcm) // 48, answer.web_searches, answer_ms, answer.provider)
                turn.audio_announced = True
                turn.audio_announced_at = time.monotonic()
                await self.send("audio.start", dict(format="pcm_s16le", sample_rate=24000,
                    channels=1, total_bytes=len(pcm)), turn)
                timeout_code = "OUTPUT_STALLED"
                for offset in range(0, len(pcm), 1920):
                    chunk = pcm[offset:offset + 1920]
                    deadline = time.monotonic() + self.settings.credit_timeout
                    while turn.credit.allowance(turn.sent_sizes) < len(chunk):
                        turn.changed.clear()
                        await asyncio.wait_for(turn.changed.wait(), max(.001, deadline - time.monotonic()))
                    await self.send_audio(turn, len(turn.sent_sizes), chunk)
                turn.audio_ended = True
                await self.send("audio.end", {"chunks": len(turn.sent_sizes), "total_bytes": len(pcm)}, turn)
                timeout_code = "PLAYBACK_TIMEOUT"
                await asyncio.wait_for(turn.played.wait(), len(pcm) / 48000 + 10)
                if self.store:
                    self.store.finish(str(turn.id), 'completed', played_bytes=turn.audio_size)
                else:
                    self.history.append({"user": text, "assistant": answer.answer_text})
                    while len(self.history) > 8 or sum(len(v) for pair in self.history for v in pair.values()) > 12000:
                        self.history.pop(0)
                await self.send("turn.completed", {}, turn)
                if self.turn is turn:
                    self.turn = None
        except asyncio.CancelledError:
            raise
        except TimeoutError:
            code = "TURN_TIMEOUT" if time.monotonic() - started >= self.settings.turn_timeout else timeout_code
            await self.terminate(code)
        except ProviderError as exc:
            safe_codes = {"CODEX_FAILED", "INVALID_CODEX_ANSWER", "CODEX_OUTPUT_LIMIT", "INVALID_CODEX_EVENT",
                          "LOCAL_STT_FAILED", "LOCAL_STT_TIMEOUT", "INVALID_STT_RESULT",
                          "LOCAL_TTS_FAILED", "LOCAL_TTS_TIMEOUT", "INVALID_LOCAL_TTS_AUDIO",
                          "INVALID_LOCAL_TTS_FORMAT", "INVALID_TTS_TEXT", "UNSUPPORTED_TTS_LANGUAGE", "PROFILE_READ_FAILED", "PROFILE_WRITE_FAILED"}
            reason = str(exc) if str(exc) in safe_codes else "UNCLASSIFIED"
            log.warning("provider_failed stage=%s reason=%s", timeout_code.removesuffix("_TIMEOUT"), reason)
            await self.terminate(reason if reason == "UNSUPPORTED_TTS_LANGUAGE" else "PROVIDER_FAILED")
        except Exception:
            # Never include exception text: SDK/CLI exceptions can embed audio/transcripts/secrets.
            await self.terminate("INTERNAL_ERROR")
        finally:
            usage_turn.reset(usage_token)
            turn.pcm.clear()
            log.info("turn_finished duration_ms=%d", int((time.monotonic() - started) * 1000))
