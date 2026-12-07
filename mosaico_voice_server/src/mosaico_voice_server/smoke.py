"""Hardware-free WebSocket device; optionally starts/stops its own loopback server."""
import argparse
import asyncio
from collections import Counter
from contextlib import suppress
import json
import os
from pathlib import Path
import secrets
import socket
import struct
import subprocess
import sys
import time
from uuid import UUID, uuid4
import wave

import httpx
import websockets

from .config import Settings
from .protocol import AudioChunk
from .providers import LiveProviders


def resample_24k_to_16k(pcm):
    samples = struct.unpack(f"<{len(pcm) // 2}h", pcm)
    output = bytearray()
    for index in range(len(samples) * 2 // 3):
        position = index * 3
        base, half = divmod(position, 2)
        value = samples[base] if not half else (samples[base] + samples[min(base + 1, len(samples) - 1)]) // 2
        output.extend(struct.pack("<h", value))
    return bytes(output)


def read_input(path):
    try:
        with wave.open(str(path), "rb") as source:
            if (source.getframerate(), source.getnchannels(), source.getsampwidth(), source.getcomptype()) != (16000, 1, 2, "NONE"):
                raise ValueError("Input must be uncompressed mono PCM16 WAV at 16000Hz")
            pcm = source.readframes(480001)
            if not pcm or len(pcm) > 960000:
                raise ValueError("Input must contain 0–30 seconds of audio")
            return pcm
    except (wave.Error, EOFError) as exc:
        raise ValueError("Input must be a valid WAV file") from exc


async def exercise(url, token, pcm, output):
    started = time.monotonic()
    stages, interactions, response = Counter(), [], ""
    async with websockets.connect(url, additional_headers={"Authorization": "Bearer " + token} if token else {},
                                  max_size=16384, open_timeout=10) as ws:
        ready = json.loads(await ws.recv())
        session, turn, seq = UUID(ready["session_id"]), uuid4(), 0
        server_seq, audio, chunks = ready["seq"], bytearray(), 0
        expected_size, playback_started = None, False

        async def send(kind, payload=None, is_turn=True):
            nonlocal seq
            seq += 1
            event = dict(v=1, type=kind, session_id=str(session), seq=seq, payload=payload or {})
            if is_turn:
                event["turn_id"] = str(turn)
            await ws.send(json.dumps(event))

        await send("turn.start", dict(input_format="pcm_s16le", sample_rate=16000, channels=1))
        async with asyncio.timeout(250):
            while True:
                raw = await ws.recv()
                if isinstance(raw, bytes):
                    chunk = AudioChunk.decode(raw)
                    if chunk.seq <= server_seq or chunk.index != chunks or chunk.turn_id != turn or chunk.session_id != session or chunk.kind != 2:
                        raise RuntimeError("Invalid output audio ordering")
                    server_seq = chunk.seq
                    audio.extend(chunk.pcm)
                    chunks += 1
                    if not playback_started:
                        await send("playback.started")
                        playback_started = True
                    # The simulated DAC consumes immediately; credit still tests in-flight reservation.
                    await send("playback.credit", dict(available_bytes=4096, received_chunk_index=chunk.index))
                    continue
                event = json.loads(raw)
                if event["seq"] <= server_seq:
                    raise RuntimeError("Non-monotonic output sequence")
                server_seq = event["seq"]
                kind, payload = event["type"], event["payload"]
                if kind == "ping":
                    await send("pong", payload, is_turn=False)
                elif kind == "turn.accepted":
                    for index, offset in enumerate(range(0, len(pcm), 640)):
                        seq += 1
                        await ws.send(AudioChunk(1, session, turn, seq, index, pcm[offset:offset + 640]).encode())
                    await send("input.end", dict(chunks=(len(pcm) + 639) // 640, total_bytes=len(pcm)))
                elif kind == "interaction":
                    stages[payload["stage"]] += 1
                    interactions.append(time.monotonic() - started)
                elif kind == "response.text":
                    response = payload["text"]
                elif kind == "audio.start":
                    expected_size = payload["total_bytes"]
                    await send("playback.credit", dict(available_bytes=4096, received_chunk_index=-1))
                elif kind == "audio.end":
                    if not audio or len(audio) != expected_size or payload["chunks"] != chunks:
                        raise RuntimeError("Incomplete output audio")
                    await send("playback.finished", dict(played_bytes=len(audio)))
                elif kind == "error":
                    raise RuntimeError("Server failed: " + payload["code"])
                elif kind == "turn.completed":
                    break
    if not response or not audio or not stages["thinking"]:
        raise RuntimeError("Missing response or interaction")
    output.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(output), "wb") as target:
        target.setnchannels(1)
        target.setsampwidth(2)
        target.setframerate(24000)
        target.writeframes(audio)
    return {"success": True, "elapsed_s": round(time.monotonic() - started, 3),
            "interaction_counts": dict(stages), "audio_bytes": len(audio),
            "audio_seconds": round(len(audio) / 48000, 3), "output": str(output.resolve()),
            "answer": response, "first_interaction_s": round(interactions[0], 3),
            "max_interaction_gap_s": round(max((b-a for a,b in zip(interactions, interactions[1:])), default=0), 3)}


async def main_async(args):
    token = os.environ.get("MOSAICO_DEVICE_TOKEN") or (secrets.token_urlsafe(32) if args.spawn else "")
    if not token:
        raise ValueError("Set MOSAICO_DEVICE_TOKEN or use --spawn")
    process = None
    url = args.url
    try:
        if args.spawn:
            with socket.socket() as reservation:
                reservation.bind(("127.0.0.1", 0))
                port = reservation.getsockname()[1]
            env = dict(os.environ, MOSAICO_DEVICE_TOKEN=token, MOSAICO_HOST="127.0.0.1",
                       MOSAICO_PORT=str(port), MOSAICO_MODE=args.mode, PYTHONUTF8="1")
            process = await asyncio.create_subprocess_exec(sys.executable, "-m", "mosaico_voice_server", env=env,
                **({"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}))
            url = f"ws://127.0.0.1:{port}/v1/device"
            async with httpx.AsyncClient(trust_env=False) as client:
                for _ in range(100):
                    if process.returncode is not None:
                        raise RuntimeError("Server exited before startup")
                    try:
                        check = await client.get(f"http://127.0.0.1:{port}/healthz", timeout=1)
                        if check.status_code == 200:
                            break
                    except httpx.HTTPError:
                        pass
                    await asyncio.sleep(.2)
                else:
                    raise RuntimeError("Server failed readiness check")
        if args.input:
            pcm = read_input(args.input)
        elif args.mode == "live":
            providers = LiveProviders(Settings.from_env(token=token))
            try:
                seed = await asyncio.wait_for(providers.synthesize("안녕하세요. 힘이 나는 한마디를 짧게 말해 주세요."), 45)
                pcm = resample_24k_to_16k(seed)
            finally:
                await providers.close()
        else:
            pcm = b"\1\0" * 1600
        result = await exercise(url, token, pcm, args.output)
        print(json.dumps(result, ensure_ascii=False, indent=2))
    finally:
        if process and process.returncode is None:
            process.terminate()
            with suppress(asyncio.TimeoutError):
                await asyncio.wait_for(process.wait(), 5)
            if process.returncode is None:
                process.kill()
                await process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spawn", action="store_true", help="Start/stop a private loopback server")
    parser.add_argument("--mode", choices=("offline", "live", "local-demo"), default="offline")
    parser.add_argument("--url", default="ws://127.0.0.1:8765/v1/device")
    parser.add_argument("--input", type=Path, help="Mono 16kHz PCM16 WAV; live mode otherwise synthesizes a question")
    parser.add_argument("--output", type=Path, default=Path("artifacts/smoke-response.wav"))
    try:
        asyncio.run(main_async(parser.parse_args()))
    except Exception as exc:
        # SDK error strings can echo credentials; report only the exception class.
        print(f"Smoke test failed ({type(exc).__name__}); check server readiness and provider credentials.", file=sys.stderr)
        raise SystemExit(1) from None


if __name__ == "__main__":
    main()
