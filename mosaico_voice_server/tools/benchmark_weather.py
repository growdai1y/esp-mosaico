"""Measure real saved-region weather API cold/warm latency without model calls."""
import asyncio
from dataclasses import asdict
from datetime import datetime
import json
from pathlib import Path
import time

from mosaico_voice_server.profile_store import DEFAULT_PROFILE_PATH
from mosaico_voice_server.weather_fast import WeatherFastPath


async def main():
    engine=WeatherFastPath(DEFAULT_PROFILE_PATH)
    report={'created_at':datetime.now().astimezone().isoformat(),'samples':[]}
    history=[]
    try:
        for text in ('오늘 날씨 알려줘','그럼 내일 날씨는 뭐야?','오늘 날씨 알려줘'):
            started=time.monotonic()
            answer=await engine.try_answer(text,history,'ko')
            sample={'question':text,'elapsed_ms':round((time.monotonic()-started)*1000),
                    'answer':asdict(answer) if answer else None}
            report['samples'].append(sample)
            print(json.dumps(sample,ensure_ascii=False),flush=True)
            if answer: history.append({'user':text,'assistant':answer.answer_text})
    finally: await engine.close()
    output=Path(__file__).resolve().parents[1]/'artifacts/direct-weather-benchmark.json'
    output.parent.mkdir(parents=True,exist_ok=True)
    output.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    if any(sample['answer'] is None for sample in report['samples']): raise SystemExit(1)


if __name__=='__main__': asyncio.run(main())
