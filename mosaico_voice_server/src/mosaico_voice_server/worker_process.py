"""Serialized persistent worker with bounded control messages and cancel/reap semantics."""
import asyncio
import json
import os
import subprocess

from .codex_runner import ProviderError


async def finish_cleanup(task):
    """Retain ownership until cleanup completes, even across repeated cancellation."""
    cancelled = False
    while not task.done():
        try:
            await asyncio.shield(task)
        except asyncio.CancelledError:
            cancelled = True
    task.result()
    return cancelled


class WorkerProcess:
    def __init__(self, command, error_prefix):
        self.command, self.error_prefix = command, error_prefix
        self.process = None
        self.lock = asyncio.Lock()
        self.sequence = 0
        self.closed = False

    async def _stop(self):
        process = self.process
        if process is not None:
            if process.returncode is None:
                try:
                    process.kill()
                except ProcessLookupError:
                    pass
            await process.wait()
            self.process = None

    async def close(self):
        self.closed = True
        async with self.lock:
            if await finish_cleanup(asyncio.create_task(self._stop())):
                raise asyncio.CancelledError

    async def request(self, payload, timeout):
        async with self.lock:
            if self.closed:
                raise ProviderError(self.error_prefix + '_CLOSED')
            async def exchange():
                if self.process is None or self.process.returncode is not None:
                    await self._stop()
                    spawning = asyncio.create_task(asyncio.create_subprocess_exec(*self.command,
                        stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
                        stderr=subprocess.DEVNULL, limit=65536,
                        env=dict(os.environ, HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1'),
                        **({'creationflags': subprocess.CREATE_NO_WINDOW} if os.name == 'nt' else {})))
                    try:
                        self.process = await asyncio.shield(spawning)
                    except asyncio.CancelledError:
                        await finish_cleanup(spawning)
                        self.process = spawning.result()
                        raise
                self.sequence += 1
                data = json.dumps(dict(id=self.sequence, payload=payload), ensure_ascii=False).encode('utf-8')
                if len(data) > 32768:
                    raise ValueError('Worker request too large')
                self.process.stdin.write(data + b'\n')
                await self.process.stdin.drain()
                raw = await self.process.stdout.readline()
                if not raw or len(raw) > 32768:
                    raise ValueError('Invalid worker response')
                reply = json.loads(raw)
                if not isinstance(reply, dict) or reply.get('id') != self.sequence or reply.get('ok') is not True:
                    raise ValueError('Invalid worker response')
                return reply
            try:
                return await asyncio.wait_for(exchange(), timeout)
            except BaseException as exc:
                # Reap before the caller's temporary input/output files are removed.
                cleanup = asyncio.create_task(self._stop())
                await finish_cleanup(cleanup)
                if isinstance(exc, asyncio.CancelledError):
                    raise
                if isinstance(exc, TimeoutError):
                    raise ProviderError(self.error_prefix + '_TIMEOUT') from None
                if isinstance(exc, (OSError, ValueError, RuntimeError)):
                    raise ProviderError(self.error_prefix + '_FAILED') from None
                raise
