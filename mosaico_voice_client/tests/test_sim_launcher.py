import importlib.util
from pathlib import Path

import pytest


def load():
    path = Path(__file__).parents[1] / 'tools/run_voice_sim.py'
    spec = importlib.util.spec_from_file_location('voice_sim_launcher', path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_microphone_recording_rejects_bad_wav_before_launch(tmp_path):
    import wave
    path = tmp_path / 'bad.wav'
    with wave.open(str(path), 'wb') as out:
        out.setnchannels(2)
        out.setsampwidth(2)
        out.setframerate(16000)
        out.writeframes(b'\0' * 40)
    with pytest.raises(ValueError):
        load().read_test_wav(path)


def test_runtime_record_does_not_contain_credentials(tmp_path):
    module = load()
    record = module.write_public_record(tmp_path, {'url': 'http://127.0.0.1:1234/', 'pid': 42,
        'token': 'private-token', 'server_token': 'also-private', 'command': ['secret']})
    text = record.read_text()
    assert 'private' not in text and 'secret' not in text
    assert '1234' in text


def test_i2s_response_rejects_wrong_sample_rate(tmp_path):
    import wave
    path = tmp_path / 'response.wav'
    with wave.open(str(path), 'wb') as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(16000)
        out.writeframes(b'\1\1' * 4000)
    with pytest.raises(ValueError):
        load().validate_output_wav(path)


@pytest.mark.asyncio
async def test_firmware_error_is_reported_without_waiting_for_timeout():
    import json
    class Serial:
        def __aiter__(self):
            return self.events()
        async def events(self):
            for part in ('VOICE ERROR INVA', 'LID_PROTOCOL\r\n'):
                yield json.dumps({'t': 'serial', 'data': part})
    console = load().Console()
    await console.read(Serial())
    with pytest.raises(RuntimeError, match='Firmware: INVALID_PROTOCOL'):
        await console.wait('VOICE COMPLETE', timeout=.1)


@pytest.mark.asyncio
async def test_diagnostic_disk_failure_still_closes_owned_jobs(tmp_path, monkeypatch):
    import asyncio
    import os
    from types import SimpleNamespace
    if os.name != 'nt':
        pytest.skip('Windows job ownership')
    import mosaico_voice_server.process_tree as trees
    module = load()
    monkeypatch.setattr(module, 'SDK', tmp_path)
    monkeypatch.setattr(module, 'CLIENT', tmp_path)
    for file in ('esp32sim-native/target/release/esp32sim.exe', 'esp32sim-web/wasm/fw/esp32s31_rev0_rom.elf'):
        path = tmp_path/file
        path.parent.mkdir(parents=True, exist_ok=True)
        path.touch()
    monkeypatch.setattr(module, 'official_helper', lambda _: SimpleNamespace(locate_build=lambda *_: (tmp_path,'app',tmp_path), make_flash=lambda *_: b'flash'))
    closed = []
    class Job:
        def attach_and_resume(self, pid): pass
        def close(self): closed.append(True)
    monkeypatch.setattr(trees, 'WindowsJob', Job)
    monkeypatch.setattr(module.subprocess, 'Popen', lambda *a, **kw: SimpleNamespace(pid=1,poll=lambda:0,wait=lambda *_:0))
    async def ready(*_): pass
    monkeypatch.setattr(module, 'wait_http', ready)
    class Socket:
        async def __aenter__(self): return self
        async def __aexit__(self, *_): pass
        async def send(self, _): pass
    monkeypatch.setattr(module.websockets, 'connect', lambda *a, **kw: Socket())
    class Console:
        mic_events=[]; stats=[]; error=None
        async def wait(self, *_): pass
        async def read(self, *_): await asyncio.sleep(100)
    monkeypatch.setattr(module, 'Console', Console)
    original = Path.write_text
    def write(path, *a, **kw):
        if path.name == 'diagnostics.json': raise OSError('disk full')
        return original(path, *a, **kw)
    monkeypatch.setattr(Path, 'write_text', write)
    with pytest.raises(OSError, match='disk full'):
        await module.run(SimpleNamespace(check_wav=None, helper=None, build_dir='build', open=False))
    assert len(closed) == 2
