import importlib.util
import json
from pathlib import Path
from types import SimpleNamespace

from mosaico_voice_server.codex_runner import Answer


async def test_benchmark_isolates_profile_writes_and_resets_each_sample(tmp_path, monkeypatch):
    spec = importlib.util.spec_from_file_location('benchmark_tool', Path(__file__).parents[1]/'tools/benchmark_codex.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    source = tmp_path/'profile.json'
    original = json.dumps({'location':'original'}, ensure_ascii=False).encode('utf-8')
    source.write_bytes(original)
    monkeypatch.setenv('MOSAICO_PROFILE_PATH', str(source))
    seen = []

    class Runner:
        def __init__(self, *args, profile_path, **kwargs):
            self.path = Path(profile_path)

        async def answer(self, *args, **kwargs):
            seen.append(self.path.read_bytes())
            self.path.write_text('{"location":"changed"}', encoding='utf-8')
            return Answer('ok', 'warm')

    monkeypatch.setattr(module, 'CodexRunner', Runner)
    await module.run(SimpleNamespace(question=['change my region'], profiles=['standard','voice'],
                                    timeout=1, output=tmp_path/'report.json'))
    assert source.read_bytes() == original
    assert seen == [original, original]
