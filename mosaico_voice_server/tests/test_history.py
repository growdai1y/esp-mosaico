import pytest
from mosaico_voice_server.history_store import HistoryStore, estimate_tokens
from mosaico_voice_server.codex_runner import Answer


def add(store, n, text='안녕하세요'):
    store.start(str(n), 'text')
    store.user(str(n), text, 'ko')
    store.answer(str(n), Answer('답변 '+text, 'warm', usage={'input_tokens': 100, 'cached_input_tokens': 30, 'output_tokens': 20}))
    store.finish(str(n), 'completed', played_bytes=48)


async def test_restart_reset_keeps_archive_and_usage(tmp_path):
    path = tmp_path/'history.db'
    store = HistoryStore(path, 6000)
    add(store, 1)
    restored = HistoryStore(path, 6000)
    assert (await restored.context(None))[0]['user'] == '안녕하세요'
    restored.reset()
    assert await restored.context(None) == []
    assert len(restored.page()['items']) == 1
    assert restored.status()['usage']['input_tokens'] == 100
    add(restored, 2, '새 질문')
    assert [x['user'] for x in await restored.context(None)] == ['새 질문']


async def test_compaction_checkpoint_preserves_recent_turns_and_full_archive(tmp_path):
    store = HistoryStore(tmp_path/'h.db', 1000)
    for n in range(9): add(store, n, '정보'*20)
    class Provider:
        calls = 0
        async def summarize(self, history):
            self.calls += 1
            assert len(history) == 5
            return Answer('요약된 사실', 'neutral', usage={'input_tokens': 200, 'output_tokens': 15})
    p = Provider()
    context = await store.context(p)
    assert p.calls == 1 and len(context) == 5
    assert context[0]['summary'] == '요약된 사실'
    assert len(store.page()['items']) == 9
    assert store.status()['compactions'] == 1
    assert store.status()['usage']['output_tokens'] == 195
    assert await HistoryStore(store.path, 1000).context(p) == context
    assert p.calls == 1


async def test_compaction_failure_keeps_checkpoint_and_bounds_fallback(tmp_path):
    store = HistoryStore(tmp_path/'h.db', 1000)
    for n in range(9): add(store, n, '정보'*90)
    class Broken:
        async def summarize(self, history): raise RuntimeError('private content')
    context = await store.context(Broken())
    assert estimate_tokens(context) <= 1000
    assert len(store.page()['items']) == 9
    assert store.status()['compactions'] == 0
    assert store.status()['context_warning'] == 'COMPACTION_FAILED'


def test_unknown_usage_and_incomplete_turn_survive_restart(tmp_path):
    path = tmp_path/'h.db'
    store = HistoryStore(path, 6000)
    store.start('lost', 'voice')
    store.user('lost', '질문', 'ko')
    store.answer('lost', Answer('답', 'warm'))
    store.recover()
    assert store.page()['items'][0]['outcome'] == 'interrupted'
    assert store.status()['usage']['input_tokens'] is None
    assert store.status()['unknown_usage_calls'] == 1


async def test_repeated_compaction_failures_never_grow_summary_input(tmp_path):
    store=HistoryStore(tmp_path/'h.db',1000)
    sizes=[]
    class Broken:
        async def summarize(self,history):
            sizes.append(estimate_tokens(history))
            raise RuntimeError('failure')
    for n in range(30):
        add(store,n,'정보'*90)
        await store.context(Broken())
    assert sizes and max(sizes)<=1000
    assert len(store.page(limit=100)['items'])==30
    assert store.status()['compactions']==0
