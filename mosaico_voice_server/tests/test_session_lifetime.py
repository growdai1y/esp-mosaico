import asyncio
from contextlib import suppress
from uuid import uuid4

from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import OfflineProviders
from mosaico_voice_server.session import Session, Turn


async def test_cancellation_during_connection_cleanup_still_cancels_turn():
    class DisconnectedSocket:
        async def send_json(self, value):
            pass
        async def receive(self):
            await asyncio.sleep(0)
            return {"type": "websocket.disconnect"}

    cleanup_started, turn_stopped = asyncio.Event(), asyncio.Event()

    async def slow_ticker():
        try:
            await asyncio.sleep(30)
        finally:
            cleanup_started.set()
            await asyncio.sleep(.05)

    async def active_turn():
        try:
            await asyncio.sleep(30)
        finally:
            turn_stopped.set()

    session = Session(DisconnectedSocket(), Settings(token="test"), OfflineProviders())
    session.ticker = slow_ticker
    turn_task = asyncio.create_task(active_turn())
    session.turn = Turn(uuid4(), task=turn_task)
    runner = asyncio.create_task(session.run())
    try:
        # Let the turn task start, then interrupt while connection cleanup awaits ticker.
        await asyncio.wait_for(cleanup_started.wait(), 2)
        runner.cancel()
        with suppress(asyncio.CancelledError):
            await runner
        assert turn_stopped.is_set()
    finally:
        turn_task.cancel()
        await asyncio.gather(turn_task, return_exceptions=True)
