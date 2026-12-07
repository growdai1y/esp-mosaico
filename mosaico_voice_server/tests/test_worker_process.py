import asyncio
import sys

import pytest

from mosaico_voice_server.worker_process import WorkerProcess
from mosaico_voice_server.codex_runner import ProviderError


SCRIPT = '''import sys,json,time,os
for line in sys.stdin.buffer:
 r=json.loads(line)
 if r['payload'].get('die'): sys.exit(1)
 time.sleep(r['payload'].get('delay',0))
 print(json.dumps(dict(id=r['id'],ok=True,pid=os.getpid())),flush=True)
'''


def worker():
    return WorkerProcess((sys.executable, '-u', '-c', SCRIPT), 'TEST')


async def test_reuses_process_and_serializes_concurrent_requests():
    engine = worker()
    try:
        replies = await asyncio.gather(*(engine.request({}, 3) for _ in range(4)))
        assert len({r['pid'] for r in replies}) == 1
        process = engine.process
    finally:
        await engine.close()
    assert process.returncode is not None


@pytest.mark.parametrize('cancel', [True, False])
async def test_interruption_reaps_and_next_request_recovers(cancel):
    engine = worker()
    try:
        await engine.request({}, 3)
        old = engine.process
        task = asyncio.create_task(engine.request({'delay': 5}, 3 if cancel else .05))
        if cancel:
            await asyncio.sleep(.05)
            task.cancel()
            with pytest.raises(asyncio.CancelledError):
                await task
        else:
            with pytest.raises(ProviderError, match='TEST_TIMEOUT'):
                await task
        assert old.returncode is not None
        assert (await engine.request({}, 3))['pid'] != old.pid
    finally:
        await engine.close()


async def test_worker_death_does_not_poison_next_request():
    engine = worker()
    try:
        with pytest.raises(ProviderError, match='TEST_FAILED'):
            await engine.request({'die': True}, 3)
        assert (await engine.request({}, 3))['ok']
    finally:
        await engine.close()


async def test_shutdown_rejects_queued_and_future_requests():
    engine = worker()
    await engine.request({}, 3)
    process = engine.process
    active = asyncio.create_task(engine.request({'delay': .1}, 3))
    await asyncio.sleep(.02)
    closing = asyncio.create_task(engine.close())
    queued = asyncio.create_task(engine.request({}, 3))
    await active
    await closing
    try:
        with pytest.raises(ProviderError, match='TEST_CLOSED'):
            await queued
    finally:
        await engine.close()
    assert process.returncode is not None


async def test_close_finishes_reaping_even_when_repeatedly_cancelled(monkeypatch):
    engine = worker()
    await engine.request({}, 3)
    process = engine.process
    original = process.wait
    entered = asyncio.Event()
    release = asyncio.Event()
    async def delayed_wait():
        entered.set()
        await release.wait()
        return await original()
    monkeypatch.setattr(process, 'wait', delayed_wait)
    closing = asyncio.create_task(engine.close())
    await entered.wait()
    closing.cancel()
    await asyncio.sleep(.01)
    closing.cancel()
    await asyncio.sleep(.01)
    try:
        assert not closing.done()
    finally:
        release.set()
        await asyncio.gather(closing, return_exceptions=True)
        await original()
    assert process.returncode is not None


async def test_repeated_cancel_during_spawn_retains_and_reaps_process(monkeypatch):
    engine = worker()
    original = asyncio.create_subprocess_exec
    entered, release = asyncio.Event(), asyncio.Event()
    created = []
    async def delayed_spawn(*args, **kwargs):
        process = await original(*args, **kwargs)
        created.append(process)
        entered.set()
        await release.wait()
        return process
    monkeypatch.setattr(asyncio, 'create_subprocess_exec', delayed_spawn)
    task = asyncio.create_task(engine.request({}, 3))
    await entered.wait()
    task.cancel()
    await asyncio.sleep(.01)
    task.cancel()
    await asyncio.sleep(.01)
    try:
        assert not task.done()
    finally:
        release.set()
        await asyncio.gather(task, return_exceptions=True)
        await engine.close()
    assert created[0].returncode is not None
