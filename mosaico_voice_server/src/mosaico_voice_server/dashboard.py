"""Korean, same-origin household dashboard; transcript text is never HTML."""
import hmac
from fastapi import Request, HTTPException, Query
from fastapi.responses import HTMLResponse
from .discovery import is_home_ipv4


def install_dashboard(app, settings):
    def authorize(request):
        if settings.home_lan:
            if request.url.hostname not in {settings.host, '127.0.0.1', 'localhost', '::1'}:
                raise HTTPException(403, 'PC의 로컬 IP 주소로 접속해 주세요.')
            host = request.client.host if request.client else ''
            allowed = is_home_ipv4(host) or host in {'127.0.0.1', '::1'}
        else:
            allowed = hmac.compare_digest(request.headers.get('authorization', '').encode(), ('Bearer '+settings.token).encode())
        if not allowed: raise HTTPException(401, '접근 권한이 없습니다.')

    @app.middleware('http')
    async def no_cache(request, call_next):
        response = await call_next(request)
        if request.url.path == '/' or request.url.path.startswith('/api/'):
            response.headers['Cache-Control'] = 'no-store'
            response.headers['X-Content-Type-Options'] = 'nosniff'
            response.headers['Content-Security-Policy'] = "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'"
            response.headers['Referrer-Policy'] = 'no-referrer'
        return response

    @app.get('/', response_class=HTMLResponse)
    async def index(request: Request):
        if settings.home_lan: authorize(request)
        return HTMLResponse(PAGE)

    @app.get('/api/dashboard')
    async def dashboard(request: Request):
        authorize(request)
        session = app.state.session
        turn = session.turn if session else None
        return {**app.state.store.status(), 'ready':app.state.ready, 'connected':app.state.connected,
                'busy':turn is not None, 'stage':turn.stage if turn else None, 'mode':settings.mode}

    @app.get('/api/history')
    async def history(request: Request, before: int | None = Query(None, ge=1), limit: int = Query(30, ge=1, le=100)):
        authorize(request)
        return app.state.store.page(before, limit)

    @app.post('/api/context/reset')
    async def reset(request: Request):
        authorize(request)
        origin = request.headers.get('origin')
        if request.headers.get('x-mosaico-action') != 'reset' or (origin and origin != str(request.base_url).rstrip('/')):
            raise HTTPException(403, '서버 페이지에서 초기화해 주세요.')
        session = app.state.session
        if session and session.turn:
            raise HTTPException(409, '대화를 처리 중입니다. 완료 후 다시 시도해 주세요.')
        app.state.store.reset()
        return {'reset':True, 'history_preserved':True}


PAGE = r'''<!doctype html>
<html lang="ko"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mosaico · 대화 관리</title>
<style>
:root{color-scheme:dark;--bg:#0c1520;--panel:#152332;--line:#2a3b4d;--ink:#eaf3fa;--muted:#a1b4c4;--accent:#74e2c1}*{box-sizing:border-box}[hidden]{display:none!important}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.6 system-ui,"Malgun Gothic",sans-serif}main{max-width:1180px;margin:auto;padding:36px 24px}header{display:flex;justify-content:space-between;align-items:center;gap:16px;flex-wrap:wrap}h1{font-size:26px;margin:0}h2{font-size:18px;margin:0 0 12px}.sub,small{color:var(--muted)}.pill{border:1px solid var(--line);border-radius:30px;padding:6px 14px;color:var(--accent)}.metrics{display:grid;grid-template-columns:repeat(3,1fr);gap:14px;margin:28px 0 16px}.card,.context,.chat,.auth{background:var(--panel);border:1px solid var(--line);border-radius:16px;padding:20px}.card span{display:block;color:var(--muted)}.number{font-size:30px;font-weight:650;letter-spacing:-1px}.context-head{display:flex;justify-content:space-between;gap:12px;align-items:center;flex-wrap:wrap}progress{width:100%;height:16px;accent-color:var(--accent);margin:15px 0 4px}button{background:#203b44;color:var(--ink);border:1px solid #42626a;border-radius:9px;padding:10px 16px;font:inherit;cursor:pointer}button:hover{background:#2c5057}button:disabled{opacity:.5;cursor:wait}.danger{background:#412e35;border-color:#79535c}.row{display:flex;justify-content:space-between;align-items:center;gap:12px;margin-top:28px;margin-bottom:12px}.chat{margin-bottom:14px}.meta{font-size:12px;color:var(--muted);display:flex;justify-content:space-between;gap:12px}.message{white-space:pre-wrap;overflow-wrap:anywhere;margin:8px 0 16px}.label{font-size:12px;color:var(--accent);font-weight:600;margin-top:14px}.answer{border-left:2px solid var(--accent);padding-left:14px}details{font-size:13px;color:var(--muted)}summary{cursor:pointer}a{color:var(--accent);overflow-wrap:anywhere}#notice{color:#ffd090;min-height:24px;margin:12px 0}input{padding:10px;background:var(--bg);color:var(--ink);border:1px solid var(--line);border-radius:8px;width:min(380px,100%)}.auth{margin-top:20px}.empty{text-align:center;padding:40px;color:var(--muted)}#more{display:block;margin:20px auto}#summary{white-space:pre-wrap;overflow-wrap:anywhere}.events{font-size:12px;color:var(--muted);margin-top:12px}@media(max-width:650px){main{padding:24px 14px}.metrics{gap:8px}.card{padding:12px}.number{font-size:23px}h1{font-size:22px}}
</style>
<main><header><div><h1>Mosaico <span class="sub">/ 대화 관리</span></h1><div class="sub">대화 기록과 컨텍스트, 사용량을 한곳에서 확인하세요.</div></div><div id="connection" class="pill">연결 확인 중</div></header>
<form id="auth" class="auth" hidden><label for="token">서버 접근 토큰</label> <input id="token" type="password" autocomplete="off" placeholder="토큰 입력"><button>연결</button><div class="sub">토큰은 이 페이지 메모리에만 보관합니다.</div></form>
<div id="notice" role="status" aria-live="polite"></div>
<section class="metrics"><div class="card"><span>입력 토큰</span><div id="input" class="number">—</div></div><div class="card"><span>캐시 입력 토큰</span><div id="cached" class="number">—</div></div><div class="card"><span>출력 토큰</span><div id="output" class="number">—</div></div></section>
<div class="sub" id="usage-note">Codex CLI가 보고한 사용량입니다. 캐시 입력은 입력 토큰에 포함됩니다.</div>
<section class="context" style="margin-top:20px"><div class="context-head"><h2>대화 컨텍스트 <span id="percent">—</span></h2><button id="reset" class="danger">컨텍스트 초기화</button></div><progress id="meter" max="100" value="0" aria-label="대화 컨텍스트 사용률"></progress><div id="context-count" class="sub">컨텍스트 확인 중</div><small>추정 토큰 / 서버의 압축 기준입니다. 모델 최대 컨텍스트 용량과는 다릅니다. 초기화해도 대화 기록과 사용량은 남습니다.</small><details style="margin-top:12px"><summary>현재 요약 및 압축 기록</summary><p id="summary"></p><div id="events" class="events"></div></details></section>
<div class="row"><h2 style="margin:0">챗 히스토리</h2><button id="refresh">새로고침</button></div><section id="chats" aria-label="대화 내역"><div class="empty">기록을 불러오는 중입니다.</div></section><button id="more" hidden>이전 대화 더 보기</button>
<footer class="sub" style="margin-top:32px">음성 원본은 저장하지 않습니다. 요약은 모델에 전달할 문맥만 압축하며 대화 원문은 보존합니다.</footer></main>
<script>
'use strict';
let token='',next=null,expanded=false,busy=false,polling=false,needsAuth=false;
const $=id=>document.getElementById(id),fmt=v=>v==null?'알 수 없음':v.toLocaleString('ko-KR');
async function api(path,options={}){const r=await fetch(path,{...options,headers:{...(token?{Authorization:'Bearer '+token}:{}),...options.headers}});if(r.status===401){needsAuth=true;$('auth').hidden=false;throw Error('서버 접근 토큰을 입력해 주세요.')}if(!r.ok){let detail='요청에 실패했습니다.';try{detail=(await r.json()).detail||detail}catch{}throw Error(typeof detail==='string'?detail:'요청 형식을 확인해 주세요.')}return r.json()}
const date=s=>new Date(s).toLocaleString('ko-KR');
function el(tag,text,cls){const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(cls)e.className=cls;return e}
const outcomes={active:'처리 중',completed:'재생 완료',error:'오류',cancelled:'취소됨',interrupted:'중단됨'};
function render(item){const article=el('article',undefined,'chat'),meta=el('div',undefined,'meta');meta.append(el('span',date(item.created_at)+' · '+(item.input_kind==='voice'?'음성':'텍스트')),el('span',(outcomes[item.outcome]||item.outcome)+(item.error?' · '+item.error:'')));article.append(meta,el('div','사용자','label'),el('div',item.user||'인식된 발화 없음','message'),el('div','Mosaico','label'),el('div',item.assistant||'답변 없음','message answer'));const detail=el('details');detail.append(el('summary','사용량 및 출처'));for(const c of item.calls){detail.append(el('p','입력 '+fmt(c.input_tokens)+' / 캐시 '+fmt(c.cached_input_tokens)+' / 출력 '+fmt(c.output_tokens)))}for(const s of item.sources){try{const u=new URL(s.url);if(!['http:','https:'].includes(u.protocol))continue;const a=el('a',s.title);a.href=u.href;a.target='_blank';a.rel='noopener noreferrer';detail.append(a,el('br'))}catch{}}detail.append(el('p','재생 확인: '+fmt(item.played_bytes)+' 바이트'));article.append(detail);return article}
async function history(append=false){const data=await api('/api/history'+(append&&next?'?before='+next:''));if(!append){$('chats').replaceChildren();expanded=false}for(const item of data.items)$('chats').append(render(item));if(!$('chats').children.length)$('chats').append(el('div','아직 대화 기록이 없습니다.','empty'));next=data.next_before;$('more').hidden=!next;if(append)expanded=true}
async function status(){const d=await api('/api/dashboard');$('auth').hidden=true;$('connection').textContent=!d.ready?'서버 준비 중':d.busy?'대화 처리 중':d.connected?'기기 연결됨 · 대기 중':'기기 연결 대기';busy=d.busy;$('reset').disabled=busy;$('input').textContent=fmt(d.usage.input_tokens);$('cached').textContent=fmt(d.usage.cached_input_tokens);$('output').textContent=fmt(d.usage.output_tokens);$('usage-note').textContent='Codex CLI 보고 사용량 · 캐시 입력은 전체 입력에 포함 · 요약 호출 포함'+(d.unknown_usage_calls?' · 사용량 미보고 '+d.unknown_usage_calls+'건 (합계는 확인된 값)':'');$('percent').textContent=d.context_percent+'%';$('meter').value=Math.min(100,d.context_percent);$('context-count').textContent=fmt(d.context_tokens_estimate)+' / '+fmt(d.context_threshold)+' 추정 토큰 · 누적 압축 '+d.compactions+'회';$('summary').textContent=d.summary||'저장된 요약이 없습니다.';$('events').replaceChildren(...d.events.map(e=>el('div',date(e.created_at)+' · '+(e.kind==='reset'?'컨텍스트 초기화':'대화 요약')+' · 세대 '+e.generation)));if(d.context_warning)$('notice').textContent='요약에 실패했습니다. 기존 요약과 최근 대화로 제한하여 진행합니다.'}
async function refresh(){if(polling)return;polling=true;try{await status();if(!expanded)await history();}catch(e){$('notice').textContent=e.message}finally{polling=false}}
$('auth').addEventListener('submit',e=>{e.preventDefault();needsAuth=false;token=$('token').value;$('token').value='';$('notice').textContent='';refresh()});$('refresh').onclick=()=>{expanded=false;$('notice').textContent='';refresh()};$('more').onclick=async()=>{try{await history(true)}catch(e){$('notice').textContent=e.message}};$('reset').onclick=async()=>{if(busy||!confirm('모델이 참고할 대화 문맥과 요약을 초기화할까요?\n대화 원문과 사용량 기록은 그대로 보존됩니다.'))return;try{await api('/api/context/reset',{method:'POST',headers:{'X-Mosaico-Action':'reset'}});$('notice').textContent='컨텍스트를 초기화했습니다. 대화 기록은 보존했습니다.';await refresh()}catch(e){$('notice').textContent=e.message}};refresh();setInterval(()=>{if(!needsAuth)refresh()},3000);
</script></html>'''
