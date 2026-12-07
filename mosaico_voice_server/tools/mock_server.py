"""Loopback-only test server. No real STT, Codex, or TTS: audio is a test tone."""
import argparse
from pathlib import Path
import uvicorn
from mosaico_voice_server.app import create_app
from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import OfflineProviders
from mosaico_voice_server.codex_runner import Answer


class MockProviders(OfflineProviders):
    async def answer(self,text,history):
        previous=next((pair['user'] for pair in reversed(history) if 'user' in pair),None)
        return Answer(('이전 질문을 기억하고 있어요. ' if previous else '새 대화를 시작할게요. ')+text[:90],'warm')

    async def summarize(self,history):
        facts=' / '.join((pair.get('summary') or pair.get('user',''))[:60] for pair in history)
        return Answer('테스트 요약: '+facts[:180],'neutral')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',type=int,default=8877)
    p.add_argument('--database',type=Path,default=Path('.runtime/mock-chat.sqlite3'))
    p.add_argument('--context-tokens',type=int,default=1000)
    args=p.parse_args()
    settings=Settings(token='mock-local',port=args.port,history_path=str(args.database),context_threshold=args.context_tokens)
    uvicorn.run(create_app(settings,MockProviders()),host='127.0.0.1',port=args.port,proxy_headers=False,access_log=False)
