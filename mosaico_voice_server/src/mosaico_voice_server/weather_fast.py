"""Narrow Korean weather replies from fresh model data; None means use Codex.

Owns one HTTP client, one geocode and one short-lived snapshot. No credentials,
raw audio or transcript are stored. Only fixed HTTPS endpoints may be fetched.
"""
import asyncio
from datetime import datetime, timedelta, timezone
import json
import logging
import math
import re
import time
from uuid import uuid4

import httpx

from .codex_runner import Answer
from .profile_store import ProfileStore

log = logging.getLogger(__name__)
KST = timezone(timedelta(hours=9))
GEO_URL = 'https://geocoding-api.open-meteo.com/v1/search'
FORECAST_URL = 'https://api.open-meteo.com/v1/forecast'
WEATHER = re.compile(r'(?:(?:그럼|그러면))?(?P<day>오늘|내일|지금|현재)?(?:은|는)?날씨(?:는|가|를|좀)?'
                     r'(?:어때|어때요|어떻니|어떻나요|어떨까|어떨까요|알려줘|알려주세요|알려줄래|뭐야|뭐예요|뭐지)?')
CONDITIONS = {0:'맑고',1:'대체로 맑고',2:'구름이 조금 있고',3:'흐리고',45:'안개가 끼고',48:'안개가 끼고',
    51:'이슬비가 내리고',53:'이슬비가 내리고',55:'이슬비가 내리고',56:'어는 이슬비가 내리고',57:'어는 이슬비가 내리고',
    61:'비가 내리고',63:'비가 내리고',65:'강한 비가 내리고',66:'어는 비가 내리고',67:'어는 비가 내리고',
    71:'눈이 내리고',73:'눈이 내리고',75:'많은 눈이 내리고',77:'싸락눈이 내리고',
    80:'소나기가 내리고',81:'소나기가 내리고',82:'강한 소나기가 내리고',85:'눈 소나기가 내리고',86:'눈 소나기가 내리고',
    95:'천둥과 번개가 치고',96:'우박을 동반한 뇌우가 있고',97:'강한 뇌우가 있고',99:'우박을 동반한 뇌우가 있고'}


def number(value, low, high):
    if type(value) not in (int,float) or not math.isfinite(value) or not low <= value <= high:
        raise ValueError('Invalid weather number')
    return value


def condition(code):
    if type(code) is not int or code not in CONDITIONS:
        raise ValueError('Unknown weather code')
    return CONDITIONS[code]


class WeatherFastPath:
    def __init__(self, profile_path, *, client=None, now=None, clock=time.monotonic):
        self.profile = ProfileStore(profile_path)
        self.client = client or httpx.AsyncClient(timeout=2, follow_redirects=False,
            limits=httpx.Limits(max_connections=2,max_keepalive_connections=2))
        self.now = now or (lambda:datetime.now(KST))
        self.clock = clock
        self.location = None
        self.point = None
        self.snapshot = None
        self.snapshot_at = 0
        self.snapshot_day = None
        self.retry_after = float('-inf')
        self.lock = asyncio.Lock()

    async def close(self):
        await self.client.aclose()

    async def _json(self, url, params):
        async with self.client.stream('GET',url,params=params) as response:
            response.raise_for_status()
            body = bytearray()
            async for chunk in response.aiter_bytes():
                body.extend(chunk)
                if len(body)>32768:
                    raise ValueError('Weather response too large')
            value = json.loads(body)
            if not isinstance(value,dict):
                raise ValueError('Weather response must be an object')
            return value, str(response.request.url)

    async def _point(self, city, province):
        value,_ = await self._json(GEO_URL,dict(name=city,countryCode='KR',language='ko',count=10))
        matches = [r for r in value.get('results',[]) if isinstance(r,dict) and r.get('name')==city
                   and r.get('country_code')=='KR' and r.get('timezone')=='Asia/Seoul'
                   and (not province or r.get('admin1')==province)]
        if len(matches)!=1:
            raise ValueError('Ambiguous saved region')
        point = matches[0]
        return number(point['latitude'],-90,90),number(point['longitude'],-180,180)

    def _validate(self, data, now):
        if data['timezone']!='Asia/Seoul' or data['utc_offset_seconds']!=32400:
            raise ValueError('Wrong weather timezone')
        if abs(number(data['latitude'],-90,90)-self.point[0])>.5 or abs(number(data['longitude'],-180,180)-self.point[1])>.5:
            raise ValueError('Wrong forecast point')
        current = data['current']
        stamp = datetime.fromisoformat(current['time'])
        stamp = stamp.replace(tzinfo=KST) if stamp.tzinfo is None else stamp.astimezone(KST)
        if not -300 <= (now-stamp).total_seconds() <= 1800:
            raise ValueError('Stale or future weather')
        if data['current_units']['temperature_2m']!='°C':
            raise ValueError('Wrong current units')
        number(current['temperature_2m'],-90,60)
        condition(current['weather_code'])
        daily = data['daily']
        dates = daily['time']
        if not isinstance(dates,list) or not 2 <= len(dates) <= 3 or dates[0]!=now.date().isoformat():
            raise ValueError('Wrong forecast dates')
        for field in ('weather_code','temperature_2m_min','temperature_2m_max'):
            if not isinstance(daily[field],list) or len(daily[field])!=len(dates):
                raise ValueError('Incomplete forecast')
        for index,day in enumerate(dates):
            if day!=(now.date()+timedelta(days=index)).isoformat():
                raise ValueError('Unordered forecast dates')
            condition(daily['weather_code'][index])
            low = number(daily['temperature_2m_min'][index],-90,60)
            high = number(daily['temperature_2m_max'][index],-90,60)
            if low>high: raise ValueError('Invalid forecast range')
        if any(data['daily_units'][key]!='°C' for key in ('temperature_2m_min','temperature_2m_max')):
            raise ValueError('Wrong forecast units')

    async def try_answer(self, text, history, language):
        if language not in (None,'ko') or not isinstance(text,str): return None
        match = WEATHER.fullmatch(re.sub(r'[\s?!.,~？！。]+','',text))
        if not match: return None
        started = self.clock()
        try:
            location = self.profile.read().get('location')
            parts = location.split() if location else []
            if not 1 <= len(parts) <= 2: return None
            city,province = parts[-1],parts[0] if len(parts)==2 else None
            if history or text.strip().startswith(('그럼','그러면')):
                previous = history[-1] if history else {}
                reply = previous.get('assistant','')
                prior_question = re.sub(r'[\s?!.,~！？。]+','',previous.get('user',''))
                if not WEATHER.fullmatch(prior_question) or not reply.startswith((f'{city} 날씨', f'{city} 내일 날씨', f'{city}는 ', f'{city}의 날씨')):
                    return None
            # An implicit follow-up about a different city still needs reasoning.
            for pair in reversed(history):
                if '날씨' in pair.get('user',''):
                    if city not in pair.get('assistant',''): return None
                    break
            async with asyncio.timeout(3):
                async with self.lock:
                    if location!=self.location:
                        self.location,self.point,self.snapshot = location,None,None
                        self.retry_after = float('-inf')
                    if self.clock()<self.retry_after: return None
                    now = self.now().astimezone(KST)
                    if self.point is None: self.point = await self._point(city,province)
                    cached = self.snapshot is not None and self.snapshot_day==now.date() and self.clock()-self.snapshot_at<30
                    if cached:
                        data,url = self.snapshot
                    else:
                        data,url = await self._json(FORECAST_URL,dict(latitude=self.point[0],longitude=self.point[1],
                            current='temperature_2m,weather_code',daily='weather_code,temperature_2m_max,temperature_2m_min',
                            timezone='Asia/Seoul',forecast_days=3))
                    self._validate(data,now)
                    self.snapshot,self.snapshot_at,self.snapshot_day = (data,url),self.clock() if not cached else self.snapshot_at,now.date()
                    if match['day']=='내일':
                        daily = data['daily']
                        answer = f"{city} 내일 날씨는 {condition(daily['weather_code'][1])} 최저 {daily['temperature_2m_min'][1]:g}도, 최고 {daily['temperature_2m_max'][1]:g}도예요."
                    else:
                        current = data['current']
                        answer = f"{city} 날씨는 지금 {condition(current['weather_code'])} 기온은 {current['temperature_2m']:g}도예요."
            log.info('weather_direct cached=%s elapsed_ms=%d',cached,int((self.clock()-started)*1000))
            return Answer(answer,'warm',sources=({'title':'Open-Meteo 기상 모델 예보','url':url},),
                response_language='ko',usage={'input_tokens':0,'cached_input_tokens':0,'output_tokens':0},
                usage_call_id=str(uuid4()),provider='weather_direct')
        except (httpx.HTTPError,TimeoutError,ValueError,TypeError,KeyError,AttributeError,OSError):
            self.retry_after = self.clock()+30
            log.info('weather_direct_fallback')
            return None
