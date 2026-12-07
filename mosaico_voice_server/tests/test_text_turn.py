import json
import struct
import asyncio
import pytest
from fastapi.testclient import TestClient
from mosaico_voice_server.app import create_app
from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import OfflineProviders
from mosaico_voice_server.codex_runner import Answer
from test_server import Device, connect

class TextProvider(OfflineProviders):
    async def transcribe(self, pcm):
        raise AssertionError('text turns must bypass STT')
    async def answer_in_language(self,text,history,language):
        assert text=='question' and language=='ko'
        await asyncio.sleep(.02)
        return Answer('answer','warm')


def test_text_turn_uses_response_and_normal_credit_playback(caplog):
    import logging
    caplog.set_level(logging.INFO)
    with TestClient(create_app(Settings(token='test-token'),TextProvider())) as client,connect(client) as ws:
        d=Device(ws)
        d.send('turn.start',dict(input_format='text',text=' question ',language='ko'))
        d.until('turn.accepted')
        assert d.until('response.text')['payload']['text']=='answer'
        total=d.until('audio.start')['payload']['total_bytes']
        d.send('playback.credit',dict(available_bytes=4096,received_chunk_index=-1))
        received=0
        while True:
            message=ws.receive()
            if message.get('bytes'):
                fields=struct.unpack_from('<BBH16s16sIII',message['bytes'])
                received+=fields[-1]
                d.send('playback.credit',dict(available_bytes=4096,received_chunk_index=fields[-2]))
            else:
                event=json.loads(message['text'])
                assert event['type']!='error'
                if event['type']=='audio.end': break
        assert received==total
        d.send('playback.started')
        d.send('playback.finished',dict(played_bytes=received))
        d.until('turn.completed')
    sent=[record.message for record in caplog.records if record.message.startswith('text_audio_sent ')]
    credit=[record.message for record in caplog.records if record.message.startswith('text_audio_credit ')]
    assert len(sent)==8
    assert 1 <= len(credit) <= 8
    assert all('elapsed_ms=' in message for message in sent+credit)
    assert 'index=0 bytes=1920' in sent[0]
    assert 'received=-1 available=4096' in credit[0]
    assert 'question' not in caplog.text


@pytest.mark.parametrize('payload',[
 {'text':''},{'text':' '},{'text':42},{'text':'x'*1001}, {'text':'question','channels':1},
 {'text':'question','sample_rate':16000}, {'text':'question','extra':True}, {},
])
def test_invalid_text_input_rejected_before_acceptance(payload):
    with TestClient(create_app(Settings(token='test-token'),TextProvider())) as client,connect(client) as ws:
        d=Device(ws)
        d.send('turn.start',dict(input_format='text',language='ko',**payload))
        assert d.until('error')['payload']['code']=='INVALID_TEXT_INPUT'

@pytest.mark.parametrize('binary',[True,False])
def test_text_turn_rejects_audio_input_and_input_end(binary):
    with TestClient(create_app(Settings(token='test-token'),TextProvider())) as client,connect(client) as ws:
        d=Device(ws)
        d.send('turn.start',dict(input_format='text',text='question',language='ko'))
        d.until('turn.accepted')
        if binary: d.audio()
        else: d.send('input.end',dict(chunks=0,total_bytes=0))
        assert d.until('error')['payload']['code']==('INVALID_AUDIO' if binary else 'INVALID_INPUT')
