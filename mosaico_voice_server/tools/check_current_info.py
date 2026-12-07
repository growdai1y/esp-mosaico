"""Exercise the actual Codex live-search adapter with public test questions."""
import asyncio
from dataclasses import asdict
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
from mosaico_voice_server.codex_runner import CodexRunner


async def main():
    runner = CodexRunner()
    for question in ("서울의 오늘 날씨를 확인해서 짧게 알려줘.",
                     "Python 공식 사이트를 확인해서 현재 최신 안정 버전과 출시 날짜를 알려줘.",
                     "오늘 날씨 알려줘."):
        result = await runner.answer(question, [])
        print(json.dumps({"question": question, **asdict(result)}, ensure_ascii=True), flush=True)


if __name__ == "__main__":
    asyncio.run(main())
