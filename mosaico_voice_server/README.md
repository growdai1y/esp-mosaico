# Mosaico Voice Server

Codex 실행 프로필의 기본값은 `voice`입니다. 음성 대화용 짧은 지침과
`model_reasoning_effort="low"`를 자식 프로세스에만 적용합니다. 기존
실행 방식으로 돌아가려면 서버 시작 전 `MOSAICO_CODEX_PROFILE=standard`를
설정합니다. 모델·최신 검색·대화 저장·Moa 음색은 유지하며, 전역 Codex
설정이나 유료 우선 처리 등급은 변경하지 않습니다.

Codex CLI가 답변·완료 이벤트를 내보내기 전에 Windows 접근 위반
(`0xC0000005`)으로 종료되면 새 프로세스로 한 번만 재시도합니다.
두 시도는 원래 제한 시간을 공유하며 각각 사용량을 기록합니다. 충돌한
시도의 사용량을 받지 못하면 0으로 계산하지 않고 미보고로 유지합니다.
일반 오류, 취소, 이미 완료된 응답은 자동 재시도하지 않습니다.

## 한글 서버 관리 화면 · 대화 영구 저장

서버가 실행 중이면 브라우저에서 `http://<PC IP>:8765/`에 접속한다. 현재 집 PC 주소는 `http://172.30.1.95:8765/`이다. 집 LAN 모드는 별도 토큰 없이 같은 LAN에서 사용할 수 있다. 일반 인증 모드에서는 관리 화면에 기존 서버 토큰을 입력한다. 토큰은 브라우저 저장소나 URL에 저장하지 않는다.

- 사용자 질문, 답변, 출처, 성공·오류·취소·재생 결과를 SQLite 파일에 저장하고 재연결·재시작 후 복원한다. 적용 이전에 메모리에서 사라진 대화는 복구하지 못한다. 마이크 원본은 저장하지 않는다.
- 화면에서 입력·캐시 입력·출력 토큰과 대화별 사용량을 확인한다. 실제 Codex JSONL의 `turn.completed.usage`를 사용하며, 값이 없으면 알 수 없음으로 표시한다. 캐시 입력은 전체 입력에 포함된다. 요약 호출도 합산하며 요금으로 환산하지 않는다.
- 컨텍스트 비율은 **대화 문맥의 추정 토큰 / 설정한 압축 기준**이다. 모델 최대 컨텍스트 용량이나 실제 청구 토큰 수가 아니다. 새 질문 처리 시 기준을 넘으면 이전 문답을 요약하고 최근 문답을 유지한다. 답변 직후 아직 압축되지 않은 기록 때문에 비율이 100%를 넘을 수 있다. 실제 모델 전달 문맥과 요약 입력에는 각각 크기 제한을 적용한다.
- **컨텍스트 초기화**는 요약과 모델이 참고할 대화 경계만 초기화한다. 전체 챗 히스토리와 누적 사용량은 보존한다. 확인 창이 있고, 대화 처리 중에는 실행하지 않는다. 별도 지역 설정 파일은 유지한다.
- 요약 실패 시 이전 체크포인트를 보존하고, 제한된 최근 문맥으로 응답한다. 오래된 기록은 작은 배치로 요약하므로 실패 후 재시도 입력도 무한히 커지지 않는다. 단일 문답이 설정 기준보다 큰 경우에는 제한된 문맥과 경고를 사용한다. 이 경우 기준을 늘리거나 컨텍스트를 초기화할 수 있다.

환경 변수는 서버 시작 전에 설정한다. 별도 DB 서버나 추가 패키지는 필요 없다.

```powershell
$env:MOSAICO_HISTORY_PATH = "C:/dev/esp-mosaico/mosaico_voice_server/data/chat_history.sqlite3"
$env:MOSAICO_CONTEXT_TOKENS = "6000" # 지원 범위 1000..32000, 추정 대화 토큰
```

### 별도 Mock 서버와 반복 클라이언트

실기기가 연결된 서버를 점유하지 않도록 별도 loopback 포트를 사용한다. 이 서버는 실제 STT·Codex·TTS 대신 고정 테스트 응답과 테스트 음을 사용하며, 실제 AI 토큰 사용량은 알 수 없음이다.

```powershell
.venv/Scripts/python.exe -X utf8 tools/mock_server.py --port 8877
# 다른 터미널에서: 두 질문, 질문마다 재연결, PCM 저장 및 가상 재생 ACK
.venv/Scripts/python.exe -X utf8 tools/mock_client.py --reconnect --output .runtime/mock-audio
```

Mock 화면: `http://127.0.0.1:8877/`, 테스트 전용 토큰: `mock-local`. `--question`을 여러 번 지정하거나 `--questions-file`에 UTF-8 JSON 질문 배열을 제공한다. `--url`로 별도 테스트 대상 서버를 지정할 수 있고, 그 서버 토큰은 `MOSAICO_DEVICE_TOKEN` 환경 변수로 전달한다. 재생 ACK는 시뮬레이션이며 물리 마이크·스피커 검증을 대신하지 않는다.

기기 화면은 영어로 표시한다. Settings → Language에서 선택한 언어를 음성 인식과 답변 텍스트·음성에 함께 적용하며, 기기의 기본값은 Korean이다. Auto를 선택하면 로컬 Whisper가 현재 발화 언어를 감지하고, 언어 메타데이터가 없는 STT는 Codex가 현재 발화에서 추론한 언어를 사용한다. 선택한 모아 F4·속도 1.0·피치 +1.5 설정은 유지한다.

현재 로컬 Supertonic 3은 한국어·영어·일본어 등을 포함한 31개 언어를 지원한다. 중국어 등 지원하지 않는 음성 합성 언어는 텍스트 답변 이후 명시적인 오류로 처리하며 임의의 다른 언어로 읽거나 유료 클라우드로 자동 전환하지 않는다. Windows 음성 백엔드는 한국어 전용이다.

이 Windows PC에서 장치 음성을 받아 STT → Codex CLI → TTS를 실행하고, 처리 중에도 표정 이벤트를 주기적으로 보내는 서버 프로젝트.

Python 서버와 Mosaico 대역 WebSocket 클라이언트가 구현되어 있다. 장치 없이 전체 통신 흐름을 시험할 수 있다.

- [서버 설계](DESIGN.md)
- [전체 구조와 통신 규약](../docs/voice-interaction-design.md)
- [장치 프로젝트](../mosaico_voice_client/README.md)

## 설치

Python 3.12 이상. 이 디렉터리에서 PowerShell로 실행한다.

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.lock
.\.venv\Scripts\python.exe -m pip install -e . --no-deps
# 최초 1회: 로컬 음성 모델 다운로드 (약 400MB, 이후 합성은 오프라인)
.\.venv\Scripts\python.exe -m mosaico_voice_server.download_voice_model
# 최초 1회: 로컬 한국어 STT 모델 다운로드 (약 490MB)
.\.venv\Scripts\python.exe -m mosaico_voice_server.download_stt_model
```

## 장치 없이 테스트

```powershell
.\.venv\Scripts\python.exe -m pytest -q
.\.venv\Scripts\python.exe -X utf8 -m mosaico_voice_server.smoke --spawn
```

`--spawn`은 임의 loopback 포트에 서버를 띄우고 가짜 장치를 연결한 다음 서버를 종료한다. 장치 토큰은 환경에 없으면 임시로 생성한다. PCM 입력 → 반복 interaction → 답변 텍스트 → 오디오 chunk → 재생 ACK → 턴 완료까지 검사한다. 결과 WAV는 `artifacts/smoke-response.wav`에 저장한다.

기본 **offline 모드**는 고정 전사·답변과 0.5초 테스트 톤을 사용한다. 실제 음성 인식이나 합성 발화의 품질 시험이 아니다. 네트워크·인증·표정 타이머·오디오 전송 검증용이다. fake device는 스피커를 대신해 PCM을 수집하고 ACK한다. Windows 스피커로 자동 재생하지 않는다.

## 서버 실행

```powershell
$env:MOSAICO_DEVICE_TOKEN = (& .\.venv\Scripts\python.exe -c "import secrets; print(secrets.token_urlsafe(32))")
$env:MOSAICO_MODE = "offline"
.\.venv\Scripts\python.exe -m mosaico_voice_server
```

기본 주소: `http://127.0.0.1:8765/healthz`, 장치 연결: `ws://127.0.0.1:8765/v1/device`. 장치는 WebSocket upgrade에 `Authorization: Bearer <MOSAICO_DEVICE_TOKEN>`을 넣는다. 토큰은 같은 프로세스 환경에서 읽고 장치에 별도 프로비저닝한다. 한 서버 프로세스에 장치 한 대만 연결한다. Uvicorn worker를 여러 개로 실행하지 않는다.

별도 PowerShell에서 가짜 장치를 연결하려면 같은 토큰을 안전하게 설정하고 실행한다:

```powershell
.\.venv\Scripts\python.exe -X utf8 -m mosaico_voice_server.smoke
```

## 로컬 한국어 TTS로 실제 응답 시험

기본 음성 이름은 **모아(Moa)**다. 유아틱함을 줄인 밝고 앳된 합성 톤이며, 비교·재현용 설정은 [모아 프로필](voice_profiles/moa.json)에 저장되어 있다. Supertonic 3 F4를 바탕으로 속도 **1.0배**, 피치 **+1.5반음**, 원래 포먼트 보존을 적용한다. 단순히 재생 속도를 올리지 않고 발화 길이를 유지한다. 실제 어린이 녹음이나 어린이 전용 학습 프리셋이 아닌 성인 합성 음성의 DSP 보정이다. 모델 다운로드 후 PC의 ONNX Runtime에서 합성하므로 TTS API 키나 인터넷을 사용하지 않는다. Codex에는 텍스트만 요청한다. 프로필 JSON은 비교용 기록이며 설정 적용은 아래 환경 변수 또는 기본값을 사용한다.

```powershell
.\.venv\Scripts\python.exe -X utf8 -m mosaico_voice_server.smoke --spawn --mode local-demo --output artifacts/child-korean-response.wav
```

**local-demo는 입력 전사만 고정된 테스트 질문으로 대체**한다. 실제 Codex 답변 → 실제 로컬 한국어 음성 합성 → 실제 WebSocket 오디오 전송을 확인한다. 출력 WAV로 음성을 들어볼 수 있다. 물리 마이크 STT 성공을 뜻하지 않는다.

TTS는 기본 `supertonic` backend다. 로컬 모델이 없으면 준비 상태 검사에서 실패하며 서버가 자동 다운로드하지 않는다. 서버 시작 시 로드한 상주 Python worker에서 요청을 직렬 처리하고 44.1kHz 출력을 soxr로 24kHz/mono/PCM16 변환한다. 합성 중 임시 WAV를 만들며 성공·실패·취소 시 정리한다.

이 PC에는 `Microsoft Heami Desktop`(ko-KR)도 설치되어 있다. `$env:MOSAICO_TTS_BACKEND="windows"`로 바꾸면 이전 Windows 음성을 사용할 수 있다. 이 경로도 추가 TTS API가 필요하지 않다.

프리셋 비교 샘플은 `artifacts/cute-candidate-F1.wav`~`cute-candidate-F5.wav`에 있고, 실제 Codex 답변은 `artifacts/cute-korean-response.wav`다. 비교 문장은 “안녕! 나는 모자이코야. 오늘도 만나서 반가워! 우리 같이 재미있는 이야기를 해 볼까?”다.

이전 어린이 캐릭터 샘플은 `artifacts/child-character-sample.wav`, 당시 서버 응답은 `artifacts/child-korean-response.wav`다. 현재 모아보다 유아틱한 이전 버전이며 현재 기본값은 아니다. `MOSAICO_LOCAL_PITCH=0`으로 원래 톤을 사용할 수 있다. 보정은 로컬 Pedalboard/Rubber Band를 사용하며, Pedalboard의 GPL-3.0 라이선스는 해당 패키지 배포물에 보존되어 있다.

모델은 [Supertonic 공식 아카이브](https://github.com/supertone-oss-archive/supertonic)의 공개 프리셋을 사용한다. 모델 revision은 `aafc6e32416a594460b32413efc49d7fe4ce6d46`으로 고정한다. 코드 MIT, 모델 OpenRAIL-M 라이선스이며 다운로드 디렉터리에 원본 LICENSE를 보존한다. 모델/SDK는 현재 아카이브 상태로 업데이트 지원이 종료되어 검증한 버전을 고정해 사용한다. 타인의 목소리를 복제하지 않는다.

## 실제 STT → Codex → 로컬 TTS

서비스를 실행하는 Windows 계정에서 `codex login`을 먼저 완료한다. **기본 입력 STT와 출력 TTS는 모두 로컬이며 OpenAI 음성 API 키가 필요하지 않다.** STT는 faster-whisper small CPU/int8, 한국어 고정과 VAD를 사용한다. 출력은 모아 목소리다. Codex 답변 생성은 여전히 로그인된 Codex 서비스를 사용하므로 시스템 전체가 오프라인인 것은 아니다.

```powershell
$env:MOSAICO_MODE = "live"
$env:MOSAICO_STT_BACKEND = "local"
.\.venv\Scripts\python.exe -m mosaico_voice_server
```

실제 로컬 STT → Codex → 모아 TTS 왕복 시험은 다음과 같다. 기본 음성 처리에는 별도 API 요금이 없고, Codex 사용량은 발생한다.

```powershell
.\.venv\Scripts\python.exe -X utf8 -m mosaico_voice_server.smoke --spawn --mode live --output artifacts/smoke-live.wav
# 직접 녹음한 mono PCM16 / 16kHz WAV를 입력할 수도 있다.
.\.venv\Scripts\python.exe -X utf8 -m mosaico_voice_server.smoke --spawn --mode live --input question.wav
```

live에서 입력 파일을 생략하면 선택된 TTS로 한국어 테스트 질문을 만들고 16kHz로 변환해 입력한다. 이후 서버가 실제 STT→Codex→TTS를 수행한다. 합성 음성임을 실제 장치 설정 화면에도 표시해야 한다. OpenAI TTS가 필요하면 `MOSAICO_TTS_BACKEND=openai`를 명시적으로 선택한다.

실제 음성 인식 경로를 확인하려면 `--mode live`를 사용한다. `local-demo`는 예전부터 있던 고정 전사 모드라 실제 STT 검증용이 아니다. 자동 시험의 한국어 입력은 합성된 음성 파일이며 Mosaico 마이크 현장 품질은 별도 실기기 시험이 필요하다.

서버는 시작할 때 CLI 경로·로그인 및 로컬 STT/TTS 모델 로딩을 확인한다. STT 모델은 명시적으로 받은 고정 revision만 로드하며 worker는 local_files_only와 네트워크 오프라인 환경에서 실행한다. 모델이 없거나 불완전하면 자동 다운로드하지 않고 health503으로 실패한다. 추론은 취소 가능한 별도 프로세스에서 실행하므로 표정 타이머를 막지 않는다. 임시 입력 WAV와 전사 JSON은 완료·실패·취소 후 지운다. 운영 로그에는 음성·전사 본문을 남기지 않는다.

클라우드 STT를 선택하려면 `MOSAICO_STT_BACKEND=openai`와 유효한 `OPENAI_API_KEY`가 필요하다. 클라우드 TTS도 마찬가지이며, 선택한 클라우드 단계에 대해서만 API 클라이언트와 인증 검사를 수행한다. 기본 로컬 설정에서는 클라우드 음성 클라이언트 자체를 생성하지 않는다.

## 설정

| 환경 변수 | 기본값 / 의미 |
|---|---|
| MOSAICO_DEVICE_TOKEN | 필수, 장치 공유 토큰 |
| MOSAICO_MODE | offline / local-demo / live, 기본 offline |
| MOSAICO_HOST / MOSAICO_PORT | 127.0.0.1 / 8765 |
| MOSAICO_TLS_CERT / MOSAICO_TLS_KEY | PEM 인증서·키 파일. LAN bind 시 필수 |
| MOSAICO_CODEX | codex 실행 경로, 기본 PATH에서 codex |
| MOSAICO_CODEX_MODEL | 생략하면 CLI의 기본 모델 |
| MOSAICO_STT_BACKEND | local 기본값, openai 선택 가능 |
| MOSAICO_LOCAL_STT_MODEL_DIR | 프로젝트 .runtime/faster-whisper-small |
| MOSAICO_STT_THREADS | min(12, 논리 CPU 수) 기본값, CPU 스레드 1~16; 이 PC에서는 12 |
| MOSAICO_STT_MODEL | gpt-4o-mini-transcribe, openai STT에서만 사용 |
| MOSAICO_TTS_BACKEND | supertonic 기본값, windows / openai 선택 가능 |
| MOSAICO_LOCAL_MODEL_DIR | 프로젝트 .runtime/supertonic-3, 다운로드한 로컬 모델 경로 |
| MOSAICO_LOCAL_VOICE | F4 기본값, F1~F5 / M1~M5 |
| MOSAICO_LOCAL_SPEED | 1.0 기본값, 0.8~1.3 |
| MOSAICO_LOCAL_PITCH | +1.5반음 기본값, 0~8. 0이면 피치 보정 해제 |
| MOSAICO_WINDOWS_VOICE | Microsoft Heami Desktop, 설치된 ko-KR 음성 |
| MOSAICO_TTS_MODEL | gpt-4o-mini-tts, openai backend에서만 사용 |
| MOSAICO_VOICE | coral, openai backend에서만 사용 |
| OPENAI_API_KEY | 명시적으로 선택한 클라우드 STT/TTS에만 필요 |

집 Wi-Fi에서는 [start-home.ps1](start-home.ps1)을 실행한다. PC의 사설 IPv4를 자동 선택하고, 모델 준비 후 mDNS로 서버 주소를 알린다. 이 명시적인 집 LAN 모드에서는 TLS와 토큰이 필요 없다. [실기기 연결 안내](../mosaico_voice_client/HOME_TEST.md)에 최초 방화벽 설정과 점검 명령이 있다. 현재 PC에는 관리자 권한으로 방화벽 설정을 적용하고 허용 범위를 확인했다.

일반 실행 모드에서 LAN 접속에는 MOSAICO_HOST를 PC의 LAN IP로 설정하고 TLS 인증서/키를 지정한다. 장치에서 해당 CA를 신뢰하도록 설정해야 한다. 인터넷 공개 배포는 이번 범위에 포함하지 않는다.

## 구현 상태와 제한

- 표정은 상태에 따라 즉시, 이후 1초마다 보낸다. 최종 답변의 expression_hint는 말하는 표정에 반영한다. 모델의 내부 추론은 전달하지 않는다.
- 녹음 최대 30초/960000바이트, 응답 최대 120초/5760000바이트. 전송 버퍼는 단일 장치의 제한된 RAM을 사용한다. 로컬 TTS는 합성 중 임시 WAV를 사용하고 종료 후 지운다. `smoke`에서 명시한 결과 WAV는 남긴다.
- Codex는 매 턴 임시 작업 디렉터리에서 read-only sandbox와 shell/app/agent 기능 비활성화로 실행한다. Windows Job Object가 자식 트리 수명을 관리한다. CLI 원문 이벤트·stderr는 장치로 전달하지 않는다. 전용 서비스 OS 계정의 권한 제한은 실제 운영 시 별도 설정한다.
- 문맥은 세션 내 완료된 최대 8턴/12000자이며 재접속하면 초기화한다. CLI resume와 혼합하지 않는다.
- 설계의 파일 분리는 현재 규모에 맞춰 `session.py`에 턴·상태·표정 수명을 함께 두는 형태로 구현했다. 송신은 lock으로 직렬화하고, 오디오는 credit에 맞춰 chunk 하나씩 보내므로 무제한 큐가 없다.
- 현재는 완성된 답변 한 개를 합성해 보내는 방식이다. 문장 단위 조기 재생은 아직 구현하지 않았다.
- 로컬 STT/TTS는 서버 시작 시 독립 worker에서 병렬 로드하고 서버 수명 동안 재사용한다. 취소·timeout·worker 오류 시 해당 프로세스를 회수하고 다음 요청에서 다시 준비한다. 서버 종료 시 두 worker를 회수한다. Whisper small의 인식 정확도는 소음·발음·마이크에 따라 달라진다.
- 실제 Mosaico 마이크·스피커·렌더링, LAN TLS 배포와 실사용 한국어 발음·음질 평가는 별도 검증이 필요하다.

검사 결과와 외부 인증 제한은 [TEST_REPORT.md](TEST_REPORT.md)에 기록했다.

최신 샘플은 `artifacts/weather-voice-refined.wav`다. 이전과 같은 날씨 문장으로 음색을 비교하도록 만들었다. +5반음/포먼트 이동이 과하게 유아틱하다는 피드백을 반영해 +1.5반음/포먼트 보존/정상 속도로 변경했다. 청취 평가는 사용자가 확인한다.

## 최신 정보와 기본 지역 파일

날씨·뉴스·가격·일정 등 변하는 정보는 Codex CLI의 `web_search="live"`로 확인한다. 서버의 현재 날짜·시간대도 매 요청 전달한다. 단순 계산과 안정적인 상식에는 불필요한 검색을 요청하지 않는다. 검색이 필요하면 일반 대화보다 오래 걸릴 수 있으며, 실패하거나 해당 날짜 자료가 없으면 확인하지 못했다고 답하도록 지시한다. 지역을 모르는 날씨 질문에는 먼저 지역을 묻는다. 이 설정은 [공식 웹 검색 문서](https://learn.chatgpt.com/docs/web-search)에 따른다.

기본 지역은 **`data/user_profile.json` 파일**에 저장한다. 메모리나 대화 기록에만 의존하지 않고 매 요청 파일을 다시 읽으므로 서버 재시작·새 연결 뒤에도 유지된다. 사용자가 실제 지역을 알려주기 전에는 기본 지역이 비어 있다.

- “나는 수원시 영통구에 살아”, “앞으로 부산 기준으로 알려줘” → 기본 지역 저장·변경
- “오늘 날씨 알려줘” → 저장한 기본 지역으로 조회
- “제주도 날씨 한 번 알려줘” → 해당 질문만 제주도, 기본 지역 유지
- “저장된 지역 삭제해줘” → 파일의 기본 지역 삭제

시/군/구 수준의 지역만 저장하며 상세 주소나 전체 대화는 저장하지 않는다. 갱신은 임시 파일·fsync·원자적 교체로 처리한다. 저장 실패 시 저장 완료 답변을 보내지 않고 턴 오류를 반환한다. 파일은 Git에서 제외하며 경로는 `MOSAICO_PROFILE_PATH`로 변경할 수 있다. 현재 기본 지역은 이 PC 서버 사용자 공용이며 장치별 개인 프로필 구분은 하지 않는다.

출처는 `response.text.payload.sources`의 `{title,url}` 목록으로 전달하며 TTS는 `text`만 읽는다. 기존 클라이언트는 추가 필드를 무시하므로 펌웨어 변경 없이 음성 답변을 사용할 수 있다. 출처는 최대 5개/전체 UTF-8 6000바이트로 제한한다.

실제 CLI 점검은 `python tools/check_current_info.py`, 파일 저장·새 프로세스 읽기·일회 조회·삭제 점검은 `python tools/check_profile.py`로 실행한다. 후자는 임시 프로필만 쓰므로 실제 사용자 지역을 덮어쓰지 않는다.

## 상주 모델 성능 측정

### 단순 날씨 빠른 응답

기본 활성화된 `MOSAICO_FAST_WEATHER=1`은 저장 지역의 단순 한국어 오늘/내일 날씨를 Open-Meteo API에서 직접 조회해 모아로 읽는다. 현재 값은 기상 모델 자료이며 관측소 실측으로 단정하지 않는다. 지역·시간·단위·예보 날짜를 검증하고 30초 동안만 재사용한다. 지역이 불명확한 후속 질문, 다른 지역, 복합 질문, API 오류는 기존 Codex 처리로 돌아간다. 이전 대화가 있으면 직전 날씨 문맥이 같은 지역으로 확인될 때만 빠른 경로를 사용한다. 전체 조회 제한은 3초이며 실패 후 30초 동안 재시도를 쉬고 Codex를 사용한다. `MOSAICO_FAST_WEATHER=0`으로 끌 수 있다.

2026-12-05 실기기 텍스트 입력 검증에서 오늘 날씨 오디오 준비는 3.813초, 이어진 내일 날씨는 2.000초였다. 둘 다 모아 음성 재생 완료와 버퍼 부족 0회를 확인했다. STT 시간은 제외한 측정이며 직접 응답의 모델 토큰은 0이다. 대화와 출처는 기존 히스토리에 저장된다.

이 PC의 동일한 짧은 한국어 입력으로 측정한 STT+TTS 평균이 변경 전 3.60초에서 변경 후 1.66초로 약 54% 감소했다. 변경 후 STT 5회 평균 1.163초, 모아의 짧은 답변 TTS 5회 평균 0.496초다. 두 모델 병렬 로딩은 약 1.50초이며 서버 준비 때 지불한다. Codex 응답과 네트워크·장치 버퍼 지연은 이 수치에 포함하지 않는다. 모아 음색과 모델 품질 설정은 유지한다.

STT 4/12/16 스레드 확인 측정은 각각 평균 1.236/1.157/1.261초여서 이 PC의 기본을 12로 조정했다. 다른 CPU·입력 길이에서도 최적이라는 의미는 아니며 환경 변수로 조정할 수 있다. 실제 Codex 왕복 두 번은 5.547초와 5.234초였다. [검증 보고서](TEST_REPORT.md)를 참고한다.
