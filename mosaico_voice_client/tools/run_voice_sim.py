"""Own a real PC voice server and native ESP32-S31 voice-client simulation.

Run with the voice server's Python environment. No physical device is accessed.
"""
import argparse
import asyncio
import importlib.util
import json
import os
import re
from pathlib import Path
import secrets
import socket
import struct
import subprocess
import sys
import time
import wave

import httpx
import websockets

ROOT = Path(__file__).resolve().parents[2]
CLIENT = ROOT / 'mosaico_voice_client'
SERVER = ROOT / 'mosaico_voice_server'
SDK = Path(os.environ.get('MOSAICO_SDK', 'C:/dev/esp-mosaico-sdk'))


def read_test_wav(path):
    with wave.open(str(path), 'rb') as source:
        if (source.getframerate(), source.getnchannels(), source.getsampwidth(), source.getcomptype()) != (16000, 1, 2, 'NONE'):
            raise ValueError('Test input must be 16kHz mono PCM16 WAV')
        pcm = source.readframes(480001)
    if not pcm or len(pcm) > 960000 or len(pcm) % 2:
        raise ValueError('Test input must contain at most 30 seconds')
    return pcm


def validate_output_wav(path):
    with wave.open(str(path), 'rb') as audio:
        if (audio.getframerate(), audio.getnchannels(), audio.getsampwidth(), audio.getcomptype()) != (24000, 1, 2, 'NONE'):
            raise ValueError('I2S response must be 24kHz mono PCM16')
        count = audio.getnframes()
        samples = audio.readframes(count)
    if count < 2400 or len(samples) != count * 2 or not any(samples):
        raise ValueError('No complete non-silent I2S response was captured')
    return count, 24000


def write_public_record(directory, value):
    safe = {key: value[key] for key in ('url', 'pid', 'server_pid', 'project', 'run', 'status') if key in value}
    path = Path(directory) / 'session.json'
    temporary = path.with_suffix('.tmp')
    temporary.write_text(json.dumps(safe, indent=2), encoding='utf-8')
    temporary.replace(path)
    return path


def free_port():
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        return listener.getsockname()[1]


def official_helper(path):
    if not path.is_file():
        raise FileNotFoundError(f'Official native simulator helper missing: {path}')
    spec = importlib.util.spec_from_file_location('mosaico_native_launcher', path)
    helper = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helper)
    return helper


class Console:
    def __init__(self):
        self.text = ''
        self.condition = asyncio.Condition()
        self.audio_bytes = 0
        self.frame_count = 0
        self.error = None
        self.mic_events = []
        self.stats = []

    def serial(self, data):
        self.text = (self.text + data)[-131072:]
        for failure in re.findall(r'(?:^|\n)VOICE ERROR ([^\r\n]+)[\r\n]', self.text):
            if failure != 'CANCELLED':
                self.error = self.error or 'Firmware: ' + failure

    async def read(self, ws):
        try:
            async for raw in ws:
                async with self.condition:
                    if isinstance(raw, bytes):
                        if raw and raw[0] == 2:
                            self.audio_bytes += max(0, len(raw) - 5)
                        elif raw and raw[0] == 1:
                            self.frame_count += 1
                    else:
                        event = json.loads(raw)
                        if event.get('t') == 'serial':
                            self.serial(event.get('data', ''))
                        elif event.get('t') == 'mic':
                            if len(self.mic_events) < 64:
                                self.mic_events.append(event)
                            if event.get('state') == 'error':
                                self.error = self.error or 'Simulator microphone: ' + event.get('message', 'failed')
                        elif event.get('t') == 'stat':
                            self.stats.append(event)
                            self.stats = self.stats[-100:]
                    self.condition.notify_all()
        except Exception as exc:
            self.error = self.error or type(exc).__name__
        finally:
            async with self.condition:
                self.error = self.error or 'Simulator connection closed'
                self.condition.notify_all()

    async def wait(self, marker, timeout=90):
        async with asyncio.timeout(timeout):
            async with self.condition:
                await self.condition.wait_for(lambda: marker in self.text or self.error is not None)
                if marker not in self.text:
                    raise RuntimeError(self.error)


def mic_packet(op, session, pcm=b''):
    return struct.pack('<BBBBHI', 4, op, 0, 1, 16000, session) + pcm


async def wait_http(url, process, timeout=90):
    deadline = time.monotonic() + timeout
    async with httpx.AsyncClient(trust_env=False) as client:
        while time.monotonic() < deadline:
            if process.poll() is not None:
                raise RuntimeError('Owned process exited during startup; inspect run logs')
            try:
                response = await client.get(url, timeout=1)
                if response.status_code == 200:
                    return
            except httpx.HTTPError:
                pass
            await asyncio.sleep(.2)
    raise TimeoutError('Startup timed out; inspect run logs')


async def run(args):
    pcm = read_test_wav(args.check_wav) if args.check_wav else None
    helper = official_helper(args.helper)
    project = SDK / 'vibe-workspace/projects/mosaico_voice_client'
    build, name, bundle = helper.locate_build(project.resolve(), args.build_dir)
    native = SDK / 'esp32sim-native/target/release/esp32sim.exe'
    rom = SDK / 'esp32sim-web/wasm/fw/esp32s31_rev0_rom.elf'
    if not native.is_file() or not rom.is_file():
        raise FileNotFoundError('Native simulator or ESP32-S31 ROM is missing')
    output = CLIENT / '.runtime' / ('sim-' + secrets.token_hex(6))
    output.mkdir(parents=True)
    image = output / 'flash.bin'
    image.write_bytes(helper.make_flash(build, name, bundle))
    server_port, sim_port = free_port(), free_port()
    token = secrets.token_urlsafe(32)
    url = f'http://127.0.0.1:{sim_port}/?audio_gain=1'
    env = dict(os.environ, PYTHONUTF8='1', MOSAICO_DEVICE_TOKEN=token,
        MOSAICO_HOST='127.0.0.1', MOSAICO_PORT=str(server_port), MOSAICO_MODE='live')
    processes, streams, jobs = [], [], []

    def launch(command, cwd, log, environment=None):
        stream = log.open('wb')
        streams.append(stream)
        options = {}
        job = None
        if os.name == 'nt':
            sys.path.insert(0, str(SERVER / 'src'))
            from mosaico_voice_server.process_tree import WindowsJob
            job = WindowsJob()
            options['creationflags'] = subprocess.CREATE_NO_WINDOW | 0x4
        process = subprocess.Popen(command, cwd=cwd, env=environment,
            stdin=subprocess.DEVNULL, stdout=stream, stderr=subprocess.STDOUT, **options)
        processes.append(process)
        if job:
            jobs.append(job)
            job.attach_and_resume(process.pid)
        return process

    reader = None
    console = None
    try:
        server = launch([sys.executable, '-m', 'mosaico_voice_server'], SERVER, output / 'server.log', env)
        await wait_http(f'http://127.0.0.1:{server_port}/healthz', server)
        command = [str(native), '--chip', 's31', '--board', 'mosaico', '--boot', 'rom',
            '--rom', str(rom), '--flash-image', str(image), '--flash-mb', '16', '--console', 'uart0',
            '--wifi', 'ssid=mosaico-voice,chan=6', '--net', 'nat', '--web', str(sim_port),
            '--web-dir', str(SDK / 'esp32sim-native/web')]
        if pcm:
            command += ['--exit-on', 'VOICE COMPLETE', '--timeout', '300s',
                '--wav', str(output / 'response.wav'), '--tft-png', str(output / 'display.png')]
        sim = launch(command, SDK / 'esp32sim-native', output / 'sim.log')
        await wait_http(url, sim)
        write_public_record(output, dict(url=url, pid=sim.pid, server_pid=server.pid,
            project=str(project), run=str(output), status='starting'))
        async with websockets.connect(f'ws://127.0.0.1:{sim_port}/', max_size=2*1024*1024) as ws:
            console = Console()
            reader = asyncio.create_task(console.read(ws))
            # UART commands are sent only after firmware enables its command reader.
            await console.wait('VOICE CONFIG_READY')
            config = json.dumps(dict(url=f'ws://10.0.2.2:{server_port}/v1/device', token=token))
            await ws.send(json.dumps(dict(t='serial', src='uart0', line='VOICE CONFIG ' + config)))
            await console.wait('VOICE READY')
            write_public_record(output, dict(url=url, pid=sim.pid, server_pid=server.pid,
                project=str(project), run=str(output), status='ready'))
            print(json.dumps(dict(ready=True, url=url, run=str(output)), ensure_ascii=True), flush=True)
            if pcm:
                session = secrets.randbelow(0xfffffffe) + 1
                await ws.send(mic_packet(0, session))
                await console.wait('VOICE RECORDING')
                started = time.monotonic()
                for index, offset in enumerate(range(0, len(pcm), 640)):
                    if console.error:
                        raise RuntimeError(console.error)
                    await ws.send(mic_packet(1, session, pcm[offset:offset+640]))
                    await asyncio.sleep(max(0, started + (index+1)*.02 - time.monotonic()))
                await ws.send(mic_packet(2, session))
                await console.wait('VOICE COMPLETE', timeout=240)
                await asyncio.to_thread(sim.wait, 15)
                response = output / 'response.wav'
                count, rate = validate_output_wav(response)
                if 'VOICE PLAYBACK_FINISHED' not in console.text:
                    raise RuntimeError('Missing firmware playback completion marker')
                result = dict(success=True, input_bytes=len(pcm), output_frames=count, output_rate=rate,
                    websocket_audio_bytes=console.audio_bytes, display_frames=console.frame_count,
                    elapsed_seconds=round(time.monotonic()-started, 3), run=str(output))
                (output / 'result.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
                print(json.dumps(result), flush=True)
            else:
                if args.open:
                    import webbrowser
                    webbrowser.open(url)
                while sim.poll() is None and server.poll() is None:
                    await asyncio.sleep(.5)
    finally:
        try:
            if console is not None:
                (output / 'diagnostics.json').write_text(json.dumps(dict(microphone=console.mic_events[:5],
                    stats=console.stats[-10:], error=console.error), indent=2), encoding='utf-8')
        finally:
            if reader:
                reader.cancel()
                await asyncio.gather(reader, return_exceptions=True)
            for job in reversed(jobs):
                job.close()
            for process in reversed(processes):
                if process.poll() is None:
                    process.terminate()
                await asyncio.to_thread(process.wait, 10)
            for stream in streams:
                stream.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-wav', type=Path, help='Automatically feed real I2S microphone input and verify response')
    parser.add_argument('--build-dir', default='build-sim-home')
    parser.add_argument('--open', action='store_true', help='Open the native simulator UI in the default browser')
    parser.add_argument('--helper', type=Path, default=Path('C:/Users/yhyun/.codex/skills/mosaico-windows-sim/scripts/run_sim.py'))
    args = parser.parse_args()
    try:
        asyncio.run(run(args))
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
