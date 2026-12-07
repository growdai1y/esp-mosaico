import json
import struct
from uuid import uuid4
from fastapi.testclient import TestClient
from mosaico_voice_server.app import create_app
from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import OfflineProviders
from mosaico_voice_server.codex_runner import Answer
from test_server import Device, connect

AUTH = {'Authorization':'Bearer test-token'}


def play(ws, question):
    d = Device(ws)
    return play_device(d, question)


def play_device(d, question):
    d.turn = str(uuid4())
    d.send('turn.start', {'input_format':'text','text':question,'language':'ko'})
    d.until('turn.accepted')
    answer = d.until('response.text')['payload']['text']
    total = d.until('audio.start')['payload']['total_bytes']
    d.send('playback.credit',dict(available_bytes=4096,received_chunk_index=-1))
    received = 0
    while True:
        event = d.ws.receive()
        if event.get('bytes'):
            fields = struct.unpack_from('<BBH16s16sIII', event['bytes'])
            received += fields[-1]
            d.send('playback.credit',dict(available_bytes=4096,received_chunk_index=fields[-2]))
        else:
            value = json.loads(event['text'])
            assert value['type'] != 'error'
            if value['type']=='ping': d.send('pong',value['payload'],turn=False)
            if value['type']=='audio.end': break
    assert received == total
    d.send('playback.started')
    d.send('playback.finished',dict(played_bytes=received))
    d.until('turn.completed')
    return answer


class Remembering(OfflineProviders):
    def __init__(self): self.contexts=[]
    async def answer(self,text,history):
        self.contexts.append(history)
        return Answer('응답 '+text,'warm',usage={'input_tokens':100,'cached_input_tokens':20,'output_tokens':10})


def test_mock_reconnect_restart_and_context_reset_preserve_chat(tmp_path):
    settings = Settings(token='test-token',history_path=str(tmp_path/'chat.db'))
    p=Remembering()
    with TestClient(create_app(settings,p)) as c:
        assert c.get('/api/dashboard').status_code==401
        with connect(c) as ws:
            d=Device(ws)
            play_device(d,'오늘 날씨')
            play_device(d,'내일은?')
        assert p.contexts[1][0]['user']=='오늘 날씨'
    p=Remembering()
    with TestClient(create_app(settings,p)) as c:
        with connect(c) as ws:
            d=Device(ws)
            play_device(d,'기억해?')
            assert len(p.contexts[-1])==2
            assert c.post('/api/context/reset',headers=AUTH).status_code==403
            assert c.post('/api/context/reset',headers={**AUTH,'X-Mosaico-Action':'reset'}).status_code==200
            play_device(d,'새 대화')
            assert p.contexts[-1]==[]
        data=c.get('/api/dashboard',headers=AUTH).json()
        assert data['usage']['input_tokens']==400
        assert data['context_percent']>0
        page=c.get('/api/history?limit=2',headers=AUTH).json()
        assert len(page['items'])==2 and page['next_before']
        assert len(c.get('/api/history?before='+str(page['next_before']),headers=AUTH).json()['items'])==2


def test_reset_busy_and_korean_dashboard():
    with TestClient(create_app(Settings(token='test-token'),OfflineProviders())) as c,connect(c) as ws:
        d=Device(ws)
        d.start()
        assert c.post('/api/context/reset',headers={**AUTH,'X-Mosaico-Action':'reset'}).status_code==409
        assert '컨텍스트 초기화' in c.get('/').text
        assert 'lang="ko"' in c.get('/').text
        d.send('turn.cancel')
        d.until('turn.cancelled')
        assert c.get('/api/history',headers=AUTH).json()['items'][0]['outcome']=='cancelled'


def test_home_dashboard_rejects_public_clients_and_cross_origin(tmp_path):
    class Advertisement:
        async def start(self): pass
        async def close(self): pass
    app=create_app(Settings(token='',home_lan=True,host='192.168.1.2'),OfflineProviders(),advertiser=Advertisement())
    with TestClient(app,client=('8.8.8.8',1234),base_url='http://192.168.1.2:8765') as c:
        assert c.get('/api/dashboard').status_code==401
    app=create_app(Settings(token='',home_lan=True,host='192.168.1.2'),OfflineProviders(),advertiser=Advertisement())
    with TestClient(app,client=('192.168.1.8',1234),base_url='http://192.168.1.2:8765') as c:
        assert c.get('/api/dashboard').status_code==200
        assert c.post('/api/context/reset',headers={'X-Mosaico-Action':'reset','Origin':'https://evil.example'}).status_code==403
        assert c.get('/api/history',headers={'Host':'evil.example'}).status_code==403
        assert c.post('/api/context/reset',headers={'Host':'evil.example','Origin':'http://evil.example','X-Mosaico-Action':'reset'}).status_code==403
