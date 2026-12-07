"""Real native-I2S integration: two voice turns with a cancellation between them."""
import argparse
import asyncio
import json
from pathlib import Path
import secrets
import struct
import time
import wave

import websockets

import run_voice_sim as launcher


class Evidence(launcher.Console):
    def __init__(self):
        super().__init__()
        self.pcm = bytearray()
        self.frame = None

    async def read(self, ws):
        try:
            async for raw in ws:
                async with self.condition:
                    if isinstance(raw, bytes):
                        if raw and raw[0] == 2:
                            if struct.unpack_from('<I', raw, 1)[0] == 24000:
                                if len(self.pcm) + len(raw) - 5 > 5760000:
                                    raise RuntimeError('I2S evidence exceeds response limit')
                                self.pcm.extend(raw[5:])
                        elif raw and raw[0] == 1:
                            self.frame = bytes(raw)
                    else:
                        event = json.loads(raw)
                        if event.get('t') == 'serial':
                            self.serial(event.get('data', ''))
                        elif event.get('t') == 'mic' and event.get('state') == 'error':
                            self.error = event.get('message', 'Microphone error')
                    self.condition.notify_all()
        except Exception as exc:
            self.error = str(exc)
        finally:
            async with self.condition:
                self.error = self.error or 'Simulator disconnected'
                self.condition.notify_all()

    async def occurrence(self, marker, count, timeout=180):
        async with asyncio.timeout(timeout):
            async with self.condition:
                await self.condition.wait_for(lambda: self.text.count(marker) >= count or self.error)
                if self.text.count(marker) < count:
                    raise RuntimeError(self.error)


async def main_async(args):
    pcm = launcher.read_test_wav(args.input)
    root = launcher.CLIENT / '.runtime'
    existing = set(root.glob('sim-*')) if root.exists() else set()
    owned = asyncio.create_task(launcher.run(argparse.Namespace(check_wav=None,
        build_dir=args.build_dir, helper=args.helper, open=False)))
    reader = None
    try:
        async with asyncio.timeout(180):
            while True:
                if owned.done():
                    await owned
                    raise RuntimeError('Launcher stopped before readiness')
                paths = sorted(set(root.glob('sim-*')) - existing, key=lambda p:p.stat().st_mtime)
                if paths and (paths[-1]/'session.json').is_file():
                    info = json.loads((paths[-1]/'session.json').read_text())
                    if info.get('status') == 'ready':
                        output = paths[-1]
                        break
                await asyncio.sleep(.2)
        ws_url = info['url'].replace('http://', 'ws://')
        async with websockets.connect(ws_url, max_size=2*1024*1024) as ws:
            evidence = Evidence()
            reader = asyncio.create_task(evidence.read(ws))
            await evidence.wait('VOICE READY')
            results = []
            for turn in range(2):
                if turn:
                    # A cancelled utterance must not poison the next real turn.
                    ready = evidence.text.count('VOICE READY')
                    recording = evidence.text.count('VOICE RECORDING')
                    session = secrets.randbelow(0xfffffffe)+1
                    await ws.send(launcher.mic_packet(0, session))
                    await evidence.occurrence('VOICE RECORDING', recording+1)
                    for offset in range(0, min(6400, len(pcm)), 640):
                        await ws.send(launcher.mic_packet(1, session, pcm[offset:offset+640]))
                        await asyncio.sleep(.02)
                    await ws.send(launcher.mic_packet(3, session))
                    await evidence.occurrence('VOICE READY', ready+1)
                recording = evidence.text.count('VOICE RECORDING')
                complete = evidence.text.count('VOICE COMPLETE')
                session = secrets.randbelow(0xfffffffe)+1
                evidence.pcm.clear()
                started = time.monotonic()
                await ws.send(launcher.mic_packet(0, session))
                await evidence.occurrence('VOICE RECORDING', recording+1)
                capture = time.monotonic()
                for index, offset in enumerate(range(0,len(pcm),640)):
                    if evidence.error:
                        raise RuntimeError(evidence.error)
                    await ws.send(launcher.mic_packet(1,session,pcm[offset:offset+640]))
                    await asyncio.sleep(max(0,capture+(index+1)*.02-time.monotonic()))
                await ws.send(launcher.mic_packet(2,session))
                await evidence.occurrence('VOICE COMPLETE',complete+1)
                await asyncio.sleep(.5)  # The native audio push may trail the UART marker.
                target=output/f'web-i2s-response-{turn+1}.wav'
                with wave.open(str(target),'wb') as stream:
                    stream.setnchannels(1);stream.setsampwidth(2);stream.setframerate(24000)
                    stream.writeframes(evidence.pcm)
                frames,rate=launcher.validate_output_wav(target)
                result=dict(turn=turn+1,seconds=round(time.monotonic()-started,3),frames=frames,rate=rate)
                results.append(result)
                print(json.dumps(result),flush=True)
            if evidence.frame:
                from PIL import Image
                w,h=struct.unpack_from('<HH',evidence.frame,1)
                raw=evidence.frame[5:]
                if len(raw)==w*h*2:
                    rgb=bytearray()
                    for (value,) in struct.iter_unpack('<H',raw):
                        rgb.extend((((value>>11)&31)*255//31,((value>>5)&63)*255//63,(value&31)*255//31))
                    Image.frombytes('RGB',(w,h),bytes(rgb)).save(output/'display.png')
            report=dict(success=True,cancellation_recovered=True,turns=results,run=str(output))
            (output/'integration.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
            print(json.dumps(report),flush=True)
    finally:
        if reader:
            reader.cancel();await asyncio.gather(reader,return_exceptions=True)
        owned.cancel()
        await asyncio.gather(owned,return_exceptions=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input',required=True,type=Path)
    parser.add_argument('--build-dir',default='build-sim-home')
    parser.add_argument('--helper',type=Path,default=Path('C:/Users/yhyun/.codex/skills/mosaico-windows-sim/scripts/run_sim.py'))
    asyncio.run(main_async(parser.parse_args()))
