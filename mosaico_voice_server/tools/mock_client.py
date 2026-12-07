"""Mock Mosaico: real WebSocket text turns, flow control and simulated playback ACK.

Does not play physical audio or validate a microphone. Use a separate mock server
while a physical device is connected to the household server.
"""
import argparse
import asyncio
import json
import os
from pathlib import Path
import wave
from uuid import uuid4
import websockets
from mosaico_voice_server.protocol import AudioChunk


async def exercise(url, questions, token='', reconnect=False, output=None):
    results=[]
    ws=None
    seq=0
    session=None
    async def send(kind,payload,turn=None):
        nonlocal seq
        seq+=1
        value=dict(v=1,type=kind,session_id=session,seq=seq,payload=payload)
        if turn: value['turn_id']=turn
        await ws.send(json.dumps(value,ensure_ascii=False))
    try:
        for index,question in enumerate(questions):
            if ws is None:
                ws=await websockets.connect(url,additional_headers={'Authorization':'Bearer '+token} if token else None,proxy=None,max_size=16384)
                ready=json.loads(await ws.recv())
                if ready.get('type')!='session.ready': raise RuntimeError('Missing session.ready')
                session=ready['session_id'];seq=0
            turn=str(uuid4());pcm=bytearray();response=None;announced=None;chunk_index=0;started=False
            await send('turn.start',dict(input_format='text',text=question,language='ko'),turn)
            while True:
                raw=await asyncio.wait_for(ws.recv(),180)
                if isinstance(raw,bytes):
                    chunk=AudioChunk.decode(raw)
                    if chunk.kind!=2 or str(chunk.session_id)!=session or str(chunk.turn_id)!=turn or chunk.index!=chunk_index:
                        raise RuntimeError('Invalid output audio ordering')
                    chunk_index+=1;pcm.extend(chunk.pcm)
                    if not started:
                        await send('playback.started',{},turn);started=True
                    await send('playback.credit',dict(available_bytes=4096,received_chunk_index=chunk.index),turn)
                    continue
                event=json.loads(raw);kind=event['type'];payload=event['payload']
                if kind=='ping': await send('pong',payload)
                elif kind=='error': raise RuntimeError(payload['code'])
                elif kind=='response.text': response=payload['text']
                elif kind=='audio.start':
                    announced=payload['total_bytes']
                    await send('playback.credit',dict(available_bytes=4096,received_chunk_index=-1),turn)
                elif kind=='audio.end':
                    if not started or len(pcm)!=announced or payload['total_bytes']!=len(pcm) or payload['chunks']!=chunk_index:
                        raise RuntimeError('Incomplete audio')
                    await send('playback.finished',dict(played_bytes=len(pcm)),turn)
                elif kind=='turn.completed':
                    if not response or not pcm: raise RuntimeError('Incomplete answer')
                    result=dict(question=question,response=response,played_bytes=len(pcm),playback='simulated')
                    results.append(result)
                    if output:
                        output.mkdir(parents=True,exist_ok=True)
                        with wave.open(str(output/f'response-{index+1:03}.wav'),'wb') as audio:
                            audio.setnchannels(1);audio.setsampwidth(2);audio.setframerate(24000);audio.writeframes(pcm)
                        (output/'results.json').write_text(json.dumps(results,ensure_ascii=False,indent=2),encoding='utf-8')
                    break
            if reconnect:
                await ws.close();ws=None
    finally:
        if ws: await ws.close()
    return results


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--url',default='ws://127.0.0.1:8877/v1/device')
    p.add_argument('--question',action='append')
    p.add_argument('--questions-file',type=Path,help='UTF-8 JSON array of questions')
    p.add_argument('--reconnect',action='store_true')
    p.add_argument('--output',type=Path)
    args=p.parse_args()
    questions=json.loads(args.questions_file.read_text(encoding='utf-8')) if args.questions_file else args.question or ['오늘 날씨 어때?','내일 날씨는 뭐야?']
    if not isinstance(questions,list) or not questions or any(not isinstance(q,str) or not q.strip() or len(q)>1000 for q in questions):
        p.error('Expected a nonempty list of questions of 1..1000 characters')
    results=asyncio.run(exercise(args.url,questions,os.environ.get('MOSAICO_DEVICE_TOKEN','mock-local'),args.reconnect,args.output))
    print(json.dumps(results,ensure_ascii=False,indent=2))


if __name__=='__main__': main()
