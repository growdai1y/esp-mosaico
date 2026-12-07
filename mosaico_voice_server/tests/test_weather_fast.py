from datetime import datetime, timedelta, timezone

import httpx
import pytest

from mosaico_voice_server.profile_store import ProfileStore
from mosaico_voice_server.weather_fast import WeatherFastPath
from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import LiveProviders
from mosaico_voice_server.codex_runner import Answer

KST = timezone(timedelta(hours=9))
NOW = datetime(2026,12,5,18,48,tzinfo=KST)


def forecast():
    return {'latitude':37.2,'longitude':126.8125,'timezone':'Asia/Seoul','utc_offset_seconds':32400,
            'current_units':{'temperature_2m':'°C'},
            'current':{'time':'2026-12-05T18:45','temperature_2m':8.4,'weather_code':63},
            'daily_units':{'temperature_2m_min':'°C','temperature_2m_max':'°C'},
            'daily':{'time':['2026-12-05','2026-12-06'], 'weather_code':[63,3],
                     'temperature_2m_min':[3.1,9.3], 'temperature_2m_max':[9.3,11.3]}}


def fixture(tmp_path, *, payload=None, geo=None):
    path=tmp_path/'profile.json'
    ProfileStore(path).update_location('경기도 화성시')
    requests=[]
    clock=[0.0]
    def handle(request):
        requests.append(request)
        if request.url.host.startswith('geocoding'):
            value=geo if geo is not None else {'results':[{'name':'화성시','admin1':'경기도',
                'country_code':'KR','latitude':37.20682,'longitude':126.8169,'timezone':'Asia/Seoul'}]}
        else:
            value=payload if payload is not None else forecast()
        return httpx.Response(200,json=value)
    client=httpx.AsyncClient(transport=httpx.MockTransport(handle))
    engine=WeatherFastPath(path, client=client, now=lambda:NOW, clock=lambda:clock[0])
    return engine,path,requests,clock


async def test_today_then_tomorrow_use_fresh_snapshot_without_model_tokens(tmp_path):
    engine,path,requests,clock=fixture(tmp_path)
    try:
        today=await engine.try_answer('오늘 날씨 알려줘', [], 'ko')
        tomorrow=await engine.try_answer('그럼 내일 날씨는 뭐야?', [{'user':'오늘 날씨 알려줘','assistant':today.answer_text}], 'ko')
        assert '화성시' in today.answer_text and '8.4도' in today.answer_text and '비' in today.answer_text
        assert '내일' in tomorrow.answer_text and '9.3도' in tomorrow.answer_text and '11.3도' in tomorrow.answer_text
        assert today.provider=='weather_direct' and today.response_language=='ko'
        assert today.usage=={'input_tokens':0,'cached_input_tokens':0,'output_tokens':0}
        assert today.sources[0]['url'].startswith('https://api.open-meteo.com/v1/forecast?')
        assert len(requests)==2
    finally:
        await engine.close()


@pytest.mark.parametrize('text,language', [('서울 내일 날씨 알려줘','ko'),('오늘 날씨와 미세먼지 알려줘','ko'),
    ('내일 비 와?','ko'),('오늘 날씨 알려줘','en'),('오늘 날씨 알려줘. 지역을 부산으로 바꿔줘','ko')])
async def test_unrecognized_or_complex_request_does_not_fetch(tmp_path,text,language):
    engine,path,requests,clock=fixture(tmp_path)
    try:
        assert await engine.try_answer(text, [], language) is None
        assert not requests
    finally: await engine.close()


@pytest.mark.parametrize('change', ['old','future','fahrenheit','nan','unknown_code','date','wrong_zone'])
async def test_unverified_data_is_never_spoken(tmp_path,change):
    value=forecast()
    if change=='old':value['current']['time']='2026-12-05T17:00'
    if change=='future':value['current']['time']='2026-12-05T19:30'
    if change=='fahrenheit':value['current_units']['temperature_2m']='°F'
    if change=='nan':value['current']['temperature_2m']=None
    if change=='unknown_code':value['current']['weather_code']=999
    if change=='date':value['daily']['time']=['2026-12-04','2026-12-05']
    if change=='wrong_zone':value['timezone']='UTC'
    engine,path,requests,clock=fixture(tmp_path,payload=value)
    try: assert await engine.try_answer('오늘 날씨 알려줘', [], 'ko') is None
    finally: await engine.close()


async def test_wrong_province_does_not_fetch_forecast(tmp_path):
    engine,path,requests,clock=fixture(tmp_path,geo={'results':[{'name':'화성시','admin1':'다른도',
        'country_code':'KR','latitude':37.2,'longitude':126.8,'timezone':'Asia/Seoul'}]})
    try:
        assert await engine.try_answer('오늘 날씨 알려줘', [], 'ko') is None
        assert len(requests)==1
    finally: await engine.close()


async def test_expiry_refetches_and_changed_file_invalidates_location(tmp_path):
    engine,path,requests,clock=fixture(tmp_path)
    try:
        assert await engine.try_answer('오늘 날씨 알려줘', [], 'ko')
        clock[0]=31
        assert await engine.try_answer('오늘 날씨 알려줘', [], 'ko')
        assert len(requests)==3
        ProfileStore(path).update_location('경기도 수원시')
        assert await engine.try_answer('오늘 날씨 알려줘', [], 'ko') is None
        assert len(requests)==4
    finally: await engine.close()


async def test_other_location_in_prior_weather_context_defers_to_codex(tmp_path):
    engine,path,requests,clock=fixture(tmp_path)
    try:
        assert await engine.try_answer('내일 날씨 어때?', [{'user':'부산 날씨는?','assistant':'부산은 맑아요.'}], 'ko') is None
        assert not requests
    finally: await engine.close()


async def test_live_provider_uses_direct_answer_and_falls_back_to_codex(tmp_path):
    engine,path,requests,clock=fixture(tmp_path)
    provider=LiveProviders(Settings(token='test',profile_path=str(path)))
    await provider.weather.close()
    provider.weather=engine
    calls=[]
    async def fallback(text,history,language=None):
        calls.append((text,language))
        return Answer('fallback','warm')
    provider.runner.answer=fallback
    try:
        assert (await provider.answer_in_language('오늘 날씨 알려줘',[],'ko')).provider=='weather_direct'
        assert not calls
        assert (await provider.answer_in_language('부산 날씨 알려줘',[],'ko')).answer_text=='fallback'
        assert calls==[('부산 날씨 알려줘','ko')]
    finally: await provider.close()


async def test_fetch_failure_cools_down_without_serving_expired_snapshot(tmp_path):
    engine,path,requests,clock=fixture(tmp_path)
    try:
        assert await engine.try_answer('오늘 날씨 알려줘',[],'ko')
        clock[0]=31
        async def failure(*args,**kwargs): raise httpx.ConnectError('offline')
        engine._json=failure
        assert await engine.try_answer('오늘 날씨 알려줘',[],'ko') is None
        assert await engine.try_answer('내일 날씨 알려줘',[],'ko') is None
        assert engine.retry_after==61
    finally: await engine.close()


async def test_cancellation_propagates_instead_of_starting_codex(tmp_path):
    import asyncio
    engine,path,requests,clock=fixture(tmp_path)
    async def cancelled(*args,**kwargs): raise asyncio.CancelledError()
    engine._json=cancelled
    try:
        with pytest.raises(asyncio.CancelledError):
            await engine.try_answer('오늘 날씨 알려줘',[],'ko')
    finally: await engine.close()


async def test_direct_answer_is_kept_in_history_with_known_zero_usage(tmp_path):
    from mosaico_voice_server.history_store import HistoryStore
    engine,path,requests,clock=fixture(tmp_path)
    store=HistoryStore(tmp_path/'h.db')
    try:
        answer=await engine.try_answer('오늘 날씨 알려줘',[],'ko')
        store.start('weather','voice')
        store.user('weather','오늘 날씨 알려줘','ko')
        store.answer('weather',answer)
        item=store.page()['items'][0]
        assert item['calls'][0]['kind']=='weather_direct'
        assert store.status()['usage']=={'input_tokens':0,'cached_input_tokens':0,'output_tokens':0}
        assert store.status()['unknown_usage_calls']==0
        assert (await store.context(None))[0]['assistant']==answer.answer_text
    finally:
        store.close()
        await engine.close()


async def test_total_http_budget_cancels_stalled_fetch(tmp_path):
    import asyncio
    engine,path,requests,clock=fixture(tmp_path)
    cancelled=asyncio.Event()
    async def slow(*args,**kwargs):
        try: await asyncio.sleep(10)
        finally: cancelled.set()
    engine._json=slow
    try:
        assert await asyncio.wait_for(engine.try_answer('오늘 날씨 알려줘',[],'ko'),3.5) is None
        assert cancelled.is_set()
    finally: await engine.close()


@pytest.mark.parametrize('value,expected', [('0',False),('1',True),('bad',None)])
def test_fast_weather_configuration_is_explicit(monkeypatch,value,expected):
    monkeypatch.setenv('MOSAICO_DEVICE_TOKEN','test')
    monkeypatch.setenv('MOSAICO_FAST_WEATHER',value)
    if expected is None:
        with pytest.raises(ValueError): Settings.from_env()
    else:
        assert Settings.from_env().fast_weather is expected


@pytest.mark.parametrize('history', [
    [{'user':'부산은 비 와?', 'assistant':'부산은 지금 비가 와요.'}],
    [{'user':'대화 요약', 'assistant':'현재 부산 여행 중이며 부산의 날씨를 묻고 있음.'}],
    []])
@pytest.mark.parametrize('text', ['그럼 내일 날씨는?', '내일 날씨는?'])
async def test_unproven_followup_city_defers_without_fetch(tmp_path,history,text):
    engine,path,requests,clock=fixture(tmp_path)
    try:
        if not history and not text.startswith('그럼'): return
        assert await engine.try_answer(text,history,'ko') is None
        assert not requests
    finally: await engine.close()
