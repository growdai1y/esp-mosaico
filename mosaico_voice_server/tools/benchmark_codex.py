"""Compare real CLI execution profiles with identical questions and empty history.

Uses the saved region; makes real model calls. Does not insert synthetic tests into
the household transcript or mutate the running server. Reported usage is retained
in the requested report, not added to the production dashboard.
"""
import argparse
import asyncio
from dataclasses import asdict
from datetime import datetime
import json
import os
from pathlib import Path
import time
import tempfile

from mosaico_voice_server.codex_runner import CodexRunner
from mosaico_voice_server.profile_store import DEFAULT_PROFILE_PATH


async def run(args):
    source = Path(os.environ.get('MOSAICO_PROFILE_PATH', str(DEFAULT_PROFILE_PATH)))
    snapshot = source.read_bytes() if source.exists() else None
    report = {'created_at': datetime.now().astimezone().isoformat(),
              'note': 'Real sequential CLI calls; timing varies with network/search/cache. Empty history.',
              'samples': []}
    for question in args.question:
        for profile in args.profiles:
            started = time.monotonic()
            sample = {'question': question, 'profile': profile}
            try:
                # Both profiles start from the same snapshot. Even a location
                # update requested by a benchmark question cannot affect home data.
                with tempfile.TemporaryDirectory(prefix='mosaico-benchmark-') as directory:
                    isolated = Path(directory)/'profile.json'
                    if snapshot is not None:
                        isolated.write_bytes(snapshot)
                    runner = CodexRunner((os.environ.get('MOSAICO_CODEX', 'codex'),),
                        model=os.environ.get('MOSAICO_CODEX_MODEL'), timeout=args.timeout,
                        profile_path=isolated, profile=profile)
                    answer = await runner.answer(question, [], language='ko')
                sample.update(answer=asdict(answer), elapsed_ms=round((time.monotonic()-started)*1000))
            except Exception as error:
                sample.update(error=type(error).__name__, elapsed_ms=round((time.monotonic()-started)*1000))
            report['samples'].append(sample)
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
            print(json.dumps(sample, ensure_ascii=False), flush=True)
    if any('error' in sample for sample in report['samples']):
        raise SystemExit(1)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--question', action='append', required=True)
    parser.add_argument('--profiles', choices=['standard','voice'], nargs='+', default=['standard','voice'])
    parser.add_argument('--timeout', type=float, default=90)
    asyncio.run(run(parser.parse_args()))
