"""Check real location understanding and file persistence using a temporary profile."""
import asyncio
from dataclasses import asdict
import json
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))
from mosaico_voice_server.codex_runner import CodexRunner
from mosaico_voice_server.profile_store import ProfileStore


async def main():
    with tempfile.TemporaryDirectory(prefix='mosaico-profile-check-') as directory:
        path = Path(directory)/'profile.json'
        for question in ('기본 지역을 수원시 영통구로 저장해줘.',
                         '오늘 날씨 알려줘.',
                         '부산 날씨를 한 번만 조회해줘.',
                         '저장된 기본 지역을 삭제해줘.'):
            # Recreate the runner and discard all history on every turn.
            answer = await CodexRunner(profile_path=path).answer(question, [])
            profile = ProfileStore(path).read()
            print(json.dumps({'question':question, **asdict(answer), 'file_profile':profile}, ensure_ascii=True), flush=True)
            if '삭제' in question:
                assert profile == {}
            else:
                assert '수원' in profile.get('location', '') and '영통' in profile['location']


if __name__ == '__main__':
    asyncio.run(main())
