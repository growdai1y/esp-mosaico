import asyncio
import json
import sys
import os

import pytest

from mosaico_voice_server.codex_runner import CodexRunner, ProviderError, parse_answer


def child(tmp_path, body):
    script = tmp_path / "cli.py"
    script.write_text(body, encoding="utf-8")
    return (sys.executable, str(script))


@pytest.mark.parametrize('profile', ['voice', 'standard'])
async def test_execution_profile_is_local_to_child_and_loads_live_instructions(tmp_path, profile):
    cmd = child(tmp_path, f'''import sys,json,pathlib
args=sys.argv
profile={profile!r}
overrides=[args[i+1] for i,arg in enumerate(args[:-1]) if arg=='-c']
instructions=[value for value in overrides if value.startswith('model_instructions_file=')]
if profile=='voice':
    assert 'model_reasoning_effort="low"' in overrides
    assert len(instructions)==1
    path=pathlib.Path(json.loads(instructions[0].split('=',1)[1]))
    assert path.is_file() and path.stat().st_size<4096
    assert 'Mosaico' in path.read_text(encoding='utf-8')
else:
    assert not instructions and not any(value.startswith('model_reasoning_effort=') for value in overrides)
assert 'web_search="live"' in overrides and 'read-only' in args
data=json.loads(sys.stdin.read().splitlines()[-1])
assert data['response_language']=='ko' and data['user']=='weather'
print(json.dumps({{'type':'item.completed','item':{{'type':'agent_message','text':json.dumps({{'answer_text':'answer','expression_hint':'warm'}})}}}}))
print(json.dumps({{'type':'turn.completed'}}))
''')
    assert (await CodexRunner(cmd, profile=profile).answer('weather', [], 'ko')).answer_text == 'answer'


def test_invalid_execution_profile_rejected_before_launch():
    with pytest.raises(ValueError):
        CodexRunner(profile='arbitrary')


@pytest.mark.skipif(os.name != 'nt', reason='Windows native exit status')
async def test_native_access_violation_retries_once_preserving_input_and_usage(tmp_path):
    marker = tmp_path / 'attempts.txt'
    cmd = child(tmp_path, f'''import sys,json,ctypes,pathlib
data=json.loads(sys.stdin.read().splitlines()[-1])
assert data['user']=='weather' and data['response_language']=='ko'
assert data['history']==[{{'user':'previous','assistant':'reply'}}]
marker=pathlib.Path({str(marker)!r})
attempt=int(marker.read_text())+1 if marker.exists() else 1
marker.write_text(str(attempt))
if attempt==1: ctypes.windll.kernel32.ExitProcess(0xC0000005)
print(json.dumps({{'type':'item.completed','item':{{'type':'agent_message','text':json.dumps({{'answer_text':'recovered','expression_hint':'warm'}})}}}}))
print(json.dumps({{'type':'turn.completed','usage':{{'input_tokens':10,'output_tokens':2}}}}))
''')
    runner = CodexRunner(cmd)
    calls = []
    runner.usage_sink = lambda *args: calls.append(args)
    result = await runner.answer('weather', [{'user':'previous','assistant':'reply'}], 'ko')
    assert result.answer_text == 'recovered'
    assert marker.read_text() == '2'
    assert len(calls) == 2 and calls[0][2] is None and calls[1][2]['input_tokens'] == 10
    assert calls[0][3] != calls[1][3]


@pytest.mark.skipif(os.name != 'nt', reason='Windows native exit status')
@pytest.mark.parametrize('code,completed,attempts', [(0xC0000005,False,2),(1,False,1),(0xC0000005,True,1)])
async def test_retry_is_bounded_and_only_for_incomplete_native_crash(tmp_path, code, completed, attempts):
    marker = tmp_path / 'attempts.txt'
    cmd = child(tmp_path, f'''import sys,json,ctypes,pathlib
sys.stdin.read()
marker=pathlib.Path({str(marker)!r})
marker.write_text(str(int(marker.read_text())+1 if marker.exists() else 1))
if {completed!r}: print(json.dumps({{'type':'turn.completed'}}),flush=True)
ctypes.windll.kernel32.ExitProcess({code})
''')
    with pytest.raises(ProviderError):
        await CodexRunner(cmd).answer('weather', [])
    assert marker.read_text() == str(attempts)


@pytest.mark.skipif(os.name != 'nt', reason='Windows native exit status')
async def test_crash_retry_shares_original_timeout_and_stops_second_process(tmp_path):
    marker, late = tmp_path / 'attempts.txt', tmp_path / 'late.txt'
    cmd = child(tmp_path, f'''import sys,ctypes,pathlib,time
sys.stdin.read()
marker=pathlib.Path({str(marker)!r})
attempt=int(marker.read_text())+1 if marker.exists() else 1
marker.write_text(str(attempt))
time.sleep(.3)
if attempt==1: ctypes.windll.kernel32.ExitProcess(0xC0000005)
pathlib.Path({str(late)!r}).write_text('must not finish')
''')
    with pytest.raises(ProviderError):
        await CodexRunner(cmd, timeout=.55).answer('weather', [])
    await asyncio.sleep(.4)
    assert marker.read_text() == '2'
    assert not late.exists()


def test_answer_rejects_invalid_emotion_and_oversize_text():
    for value in ({"answer_text": "", "expression_hint": "warm"},
                  {"answer_text": "ok", "expression_hint": "evil"},
                  {"answer_text": "x" * 2001, "expression_hint": "warm"}):
        with pytest.raises(ProviderError):
            parse_answer(json.dumps(value))


async def test_real_subprocess_drains_stderr_and_validates_final_answer(tmp_path):
    cmd = child(tmp_path, '''import sys,json
prompt=sys.stdin.read()
assert 'hello' in prompt
sys.stderr.write('x'*100000)
print(json.dumps({'type':'item.completed','item':{'type':'agent_message','text':json.dumps({'answer_text':'hello back','expression_hint':'warm'})}}))
print(json.dumps({'type':'turn.completed'}))
''')
    result = await asyncio.wait_for(CodexRunner(cmd).answer("hello", []), 5)
    assert result.answer_text == "hello back"


async def test_usage_is_captured_and_summary_disables_search(tmp_path):
    cmd = child(tmp_path, '''import sys,json
args=sys.argv
data=json.loads(sys.stdin.read().splitlines()[-1])
assert 'web_search="disabled"' in args
assert data['history'][0]['user']=='old question'
print(json.dumps({'type':'item.completed','item':{'type':'agent_message','text':json.dumps({'answer_text':'summary fact','expression_hint':'neutral'})}}))
print(json.dumps({'type':'turn.completed','usage':{'input_tokens':200,'cached_input_tokens':100,'output_tokens':20}}))
''')
    result = await CodexRunner(cmd).summarize([{'user':'old question','assistant':'old answer'}])
    assert result.answer_text == 'summary fact'
    assert result.usage == {'input_tokens':200,'cached_input_tokens':100,'output_tokens':20}


async def test_requested_detailed_answer_is_not_truncated_for_short_voice_policy(tmp_path):
    cmd = child(tmp_path, '''import sys,json
prompt=sys.stdin.read()
assert json.loads(prompt.splitlines()[-1])['user']=='Explain in detail'
answer='Detailed explanation. '*40
print(json.dumps({'type':'item.completed','item':{'type':'agent_message','text':json.dumps({'answer_text':answer,'expression_hint':'warm'})}}))
print(json.dumps({'type':'turn.completed'}))
''')
    assert (await CodexRunner(cmd).answer('Explain in detail', [])).answer_text == ('Detailed explanation. '*40).strip()


async def test_live_search_context_and_separate_sources(tmp_path):
    cmd = child(tmp_path, '''import sys,json
args=sys.argv
assert 'web_search="live"' in args
assert 'read-only' in args and 'shell_tool' in args
prompt=sys.stdin.read()
assert 'current_time' in prompt and 'timezone' in prompt
assert 'sources' in prompt
answer={'answer_text':'Weather verified','expression_hint':'warm','sources':[{'title':'Weather service','url':'https://example.org/weather'}]}
print(json.dumps({'type':'item.completed','item':{'type':'web_search','id':'search1'}}))
print(json.dumps({'type':'item.completed','item':{'type':'agent_message','text':json.dumps(answer)}}))
print(json.dumps({'type':'turn.completed'}))
''')
    result = await CodexRunner(cmd).answer('weather', [])
    assert result.sources == ({'title':'Weather service','url':'https://example.org/weather'},)
    assert result.web_searches == 1


@pytest.mark.parametrize('sources', [[{'title':'bad','url':'javascript:alert(1)'}], [{'title':'bad','url':'https://user:pass@example.org'}], ['bad'], [{}], [{}]*6,
    [{'title':'source','url':'https://example.org/'+'x'*1400}]*5])
def test_invalid_sources_rejected(sources):
    with pytest.raises(ProviderError):
        parse_answer(json.dumps({'answer_text':'ok','expression_hint':'warm','sources':sources}))


async def test_location_update_is_persisted_and_next_process_reads_it(tmp_path):
    profile = tmp_path/'user-profile.json'
    body = '''import sys,json
data=json.loads(sys.stdin.read().splitlines()[-1])
if data['user']=='save':
    assert data['saved_profile']=={}
    update='Suwon'
else:
    assert data['saved_profile']['location']=='Suwon'
    update=None
answer={'answer_text':'ok','expression_hint':'warm','sources':[],'location_update':update}
print(json.dumps({'type':'item.completed','item':{'type':'agent_message','text':json.dumps(answer)}}))
print(json.dumps({'type':'turn.completed'}))
'''
    command = child(tmp_path, body)
    await CodexRunner(command, profile_path=profile).answer('save', [])
    assert json.loads(profile.read_text())['location'] == 'Suwon'
    # New runner + no history: only the durable JSON file supplies the location.
    await CodexRunner(command, profile_path=profile).answer('one-off weather query', [])
    assert json.loads(profile.read_text())['location'] == 'Suwon'


@pytest.mark.parametrize("body", ["print('invalid json')", "raise SystemExit(2)",
    "print('{\"type\":\"turn.completed\"}')"])
async def test_cli_invalid_or_missing_output_fails(tmp_path, body):
    with pytest.raises(ProviderError):
        await CodexRunner(child(tmp_path, body)).answer("hello", [])


async def test_cli_cancellation_terminates_process(tmp_path):
    marker = tmp_path / "late.txt"
    body = f"import time,pathlib\ntime.sleep(1)\npathlib.Path({str(marker)!r}).write_text('bad')\ntime.sleep(10)"
    task = asyncio.create_task(CodexRunner(child(tmp_path, body)).answer("hello", []))
    await asyncio.sleep(0.15)
    task.cancel()
    with pytest.raises(asyncio.CancelledError):
        await task
    await asyncio.sleep(1.1)
    assert not marker.exists()


async def test_cli_descendants_stop_even_when_root_exits_first(tmp_path):
    marker = tmp_path / "orphan.txt"
    child_body = f"import time,pathlib;time.sleep(.7);pathlib.Path({str(marker)!r}).write_text('bad')"
    body = f"import subprocess,sys\nsys.stdin.read()\nsubprocess.Popen([sys.executable,'-c',{child_body!r}], cwd={str(tmp_path)!r}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)\n"
    with pytest.raises(ProviderError):
        await CodexRunner(child(tmp_path, body)).answer("hello", [])
    await asyncio.sleep(.9)
    assert not marker.exists()


async def test_cli_inherited_stderr_cannot_hang_cleanup(tmp_path):
    body = """import subprocess,sys,json
sys.stdin.read()
subprocess.Popen([sys.executable,'-c','import time;time.sleep(30)'],stdout=subprocess.DEVNULL)
print(json.dumps({'type':'item.completed','item':{'type':'agent_message','text':json.dumps({'answer_text':'ok','expression_hint':'warm'})}}))
print(json.dumps({'type':'turn.completed'}))
"""
    result = await asyncio.wait_for(CodexRunner(child(tmp_path, body)).answer("hello", []), 3)
    assert result.answer_text == "ok"
