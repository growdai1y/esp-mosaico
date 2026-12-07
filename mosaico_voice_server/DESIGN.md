# PC 서버 프로젝트 설계

최신 성능 변경: 로컬 STT/TTS는 서버 시작 시 병렬 로드하고 전용 상주 프로세스에서 재사용한다. 요청당 모델 로딩 설명은 과거 구현 기록이다. 취소/timeout에는 해당 worker를 회수하고 다음 요청에서 복구한다.

상태: 설계 제안. [전체 구조·통신 규약](../docs/voice-interaction-design.md)이 규약의 원본이다.

현재 구현(2026-12-05): live 입력은 PC 로컬 faster-whisper small 한국어 STT가 기본이며, 실제 전사문을 기존 Codex CLI로 전달한다. 출력은 사용자 선택 음성 **모아(Moa)**, F4/속도1.0/피치1.5/포먼트 보존이다. STT/TTS 모델은 명시적 사전 다운로드만 허용한다. 아래 과거 단계의 클라우드 STT 제안·키 요구는 기본 경로에서 대체되었고, cloud backend를 명시적으로 선택할 때만 적용된다. 최신 실행 정보는 README와 TEST_REPORT를 따른다.

2026-12-05 구현 추가: 실행 및 설정은 [README](README.md), 확인된 동작과 제한은 [TEST_REPORT](TEST_REPORT.md)를 참조한다. 아래 설계의 예정 모듈은 현재 `session.py`에서 세션·턴·표정 수명을 함께 관리하는 형태로 구현했다. 오디오는 byte 한도가 있는 RAM에서 처리하고, 임시 파일은 CLI schema에만 사용한다.

로컬 TTS 선택 반영: 출력 기본값은 설치된 Windows 한국어 Heami 음성을 사용한다. Codex는 텍스트만 반환한다. 합성 중 임시 WAV를 사용하고 완료·취소 후 정리한다(위 초기 구현의 “CLI schema에만 사용”에서 확장). OpenAI TTS는 명시적 선택 사항이며, 입력 STT의 API 인증 요구는 별개다. local-demo 모드에서는 입력 전사만 고정 질문으로 대체하여 API 키 없이 실제 답변/로컬 음성/전송을 점검한다.

귀여운 음성 요청 반영: 현재 기본값은 Supertonic 3 공개 여성 F4/속도 1.08이다. 모델 다운로드는 별도 준비 명령으로 실행하고 런타임은 네트워크 다운로드 없이 로컬 ONNX 추론을 사용한다. Windows Heami와 cloud TTS는 선택적 backend로 유지한다. 실행 방법과 음성 비교 샘플은 README가 최신 기준이다.

## 목적과 기술 선택

Windows PC에서 장치의 녹음을 받아 텍스트로 변환하고 Codex CLI에 질문한 뒤 최종 답변을 음성으로 만들어 돌려준다. 기다리는 동안 독립적인 타이머가 장치에 표정 이벤트를 보낸다.

설계자 제안은 Python 3.12, asyncio, FastAPI/Uvicorn이다. 다른 선택인 Node.js도 subprocess/WebSocket에 적합하지만 음성 파일 처리와 STT/TTS 어댑터를 한 언어로 묶기 위해 Python을 선택했다. 모델 직접 API 호출은 CLI 중심 요구 때문에 기본 답변 경로로 선택하지 않았다.

## 제안 구조

아래 경로는 후속 구현 계획이며 현재 실행 파일은 없다.

| 예정 모듈 | 책임 |
|---|---|
| src/mosaico_voice_server/app.py | HTTPS/WSS 수명, health endpoint |
| transport.py / protocol.py | 인증, 프레임 검증, 송수신 큐, credit |
| sessions.py / turns.py | device/session/turn별 상태, cancel, deadline |
| stt.py | PCM→WAV→전사 제공자 어댑터 |
| codex_runner.py | CLI child process, JSONL parser, exit/cancel 처리 |
| speech.py | TTS, 포맷 정규화, 임시 파일 TTL |
| interaction.py | 1초 tick, 단계/표정 선택과 TTL |
| config.py | CLI 경로, 모델, timeout, TLS·장치 인증 설정 |
| tests/fixtures | 실제 버전 CLI JSONL 및 오디오/규약 fixture |

## 턴 처리

1. 인증된 장치 한 대당 활성 턴 하나를 허용한다. turn.start 형식과 포맷 검증 후 accepted를 보낸다.
2. 입력 PCM을 최대 30초/960000바이트까지 받아 bounded spool에 기록한다. input.end의 count/bytes가 수신값과 같아야 한다.
3. listening에서 transcribing으로 전환하며 interaction을 즉시 보낸다. WAV 헤더를 붙여 STT 어댑터를 호출한다. 무음/빈 전사는 CLI에 보내지 않고 NO_SPEECH로 종료한다.
4. thinking 상태로 전환하고 Codex를 실행한다. 현재 시각과 파일에서 읽은 기본 지역을 전달하며 최신 정보에는 live 웹 검색을 사용한다. 공개 이벤트만 읽어 진행 표시를 보완한다. 독립 1초 타이머는 계속 돈다.
5. 성공 exit와 최종 assistant 응답을 모두 확인하고 답변 스키마를 검증한다. 사용자가 명시한 기본 지역 변경이 있으면 JSON 파일을 원자적으로 갱신한다. response.text에 답변과 별도 sources를 보낸 뒤 synthesizing으로 전환한다. TTS에는 답변 텍스트만 전달한다.
6. TTS 전체 생성 결과를 임시 파일에 저장하고 PCM 포맷/길이를 확인한다. 초기 구현의 음성 길이는 최대 120초(5760000바이트). 초과 시 RESPONSE_TOO_LONG으로 종료한다.
7. audio.start 후 장치 credit을 기다리고 chunk를 송신한다. playback.started 후 speaking으로 전환한다. audio.end는 전송 완료 신호이며 playback.finished 후에만 turn.completed를 보낸다.
8. 어느 단계에서든 cancel/disconnect/deadline은 연관 태스크와 프로세스를 정리하고 임시 파일을 제거한다.

네트워크 송신은 writer 한 개가 직렬화한다. bounded 제어 큐를 오디오보다 우선하되 제어 폭주를 제한한다. 송신 seq는 enqueue 시점이 아닌 실제 송신 순서로 배정한다. interaction은 대기 중 이전값을 최신값으로 교체한다. 무제한 asyncio task·오디오 큐를 만들지 않는다. STT/TTS 동기 SDK나 변환 작업은 event loop 밖 worker로 이동한다.

## Codex CLI 계약

기본 경로는 `codex exec --json`이다. 설치 버전에서 지원되는 read-only sandbox와 output schema 옵션을 확인하고 고정한다. 사용자 음성 원문은 stdin으로 전달하고 실행은 shell=False와 인자 배열로 처리한다. 셸·PowerShell 문자열에 원문을 삽입하지 않는다. Windows에서는 실행 가능한 바이너리/지원 launcher 경로를 명시하고 프로세스 트리 취소를 검증한다.

어댑터는 JSONL의 thread/turn/item 이벤트를 내부 started/progress/final/failed로 정규화한다. 정확한 필드와 이벤트 목록은 설치 버전의 실제 fixture가 기준이다. stdout은 JSONL 전용, stderr는 별도 bounded 로그로 소비한다. 양쪽을 동시에 drain하고 라인 크기·누적 크기를 제한한다. 알 수 없는 이벤트는 무시하되 프로세스 성공이나 최종 답변으로 오인하지 않는다. malformed JSON, nonzero exit, deadline 초과, 최종 답변 없음은 명시적 실패다.

CLI 출력에 다음 구조를 요구하는 schema를 제안한다:

```json
{"answer_text":"좋아요. 오늘 계획을 함께 정리해 볼게요.","expression_hint":"warm"}
```

answer_text는 비어 있지 않은 한국어 구어체, 최대 2000자. expression_hint는 공통 expression enum이다. schema 출력이 해당 CLI에서 불가하면 서버에서 동일 검증을 수행한다. 프롬프트 지시만으로 형식 보장을 주장하지 않는다. 숨겨진 reasoning을 감정 근거로 쓰지 않는다.

초기 대화 문맥은 서버가 최근 완료된 사용자/assistant 텍스트 최대 8턴·총 12000자를 보관해 요청에 명시한다. 오래된 턴부터 제거한다. session reset 시 초기화하며 실패·취소 답변은 기록하지 않는다. 이 기본안에서는 CLI resume와 서버 문맥을 혼용하지 않는다. 후속에 resume를 쓸 경우 device별 thread 격리와 thread 수명 정책을 별도 도입한다.

CLI 로그인은 서비스 사용자 계정으로 사전 수행한다. 음성 API 자격과 별개이며 CLI 로그인만으로 STT/TTS 사용 권한이 준비되었다고 가정하지 않는다. 대화 worker는 별도 디렉터리/OS 권한, 제한한 도구 구성으로 실행한다. read-only sandbox만으로 모든 도구 실행이 차단된다고 가정하지 않고 설치 CLI의 정책을 검증한다.

## 중간 표정 생성

상태표는 공통 설계를 따른다. 1초 tick은 새 모델 요청 없이 현재 stage/expression을 반복하며 TTL을 갱신한다. 타이머와 CLI 수신·STT/TTS 호출을 별도 task로 관리한다. 의미 기반 중간 표정은 공개 assistant 메시지를 얻었을 때만 allowlist 규칙으로 선택하며, 기본 버전에서는 상태 기반으로 충분히 동작한다. 최종 expression_hint는 검증 후에만 적용한다.

표정은 답변 완료 전부터 주기적으로 도착하지만 매번 새로운 감정을 모델이 생성하는 것은 아니다. 매초 모델이 직접 판단하는 요구가 생기면 별도 저지연 분류기와 비용/오류 정책을 추가 설계한다.

## 설정·운영·테스트

설정 항목: listen host/port, TLS cert/key, device token 저장소, CLI executable/model/workdir, STT/TTS provider/model/voice, 단계별 timeout, input/output 한도. 비밀값은 PC 환경/OS 비밀 저장소로 주입하고 Git에 넣지 않는다. 기본 서비스는 지정 LAN 인터페이스에만 bind하며 방화벽은 장치 서브넷으로 제한한다. `/healthz`에는 준비 여부만 표시하고 토큰·전사문은 반환하지 않는다.

startup preflight는 CLI 버전·실행 경로·인증 준비, 음성 제공자 설정, TLS/쓰기 가능한 spool을 확인한다. 준비 실패를 health에 반영하고 장치 턴을 수락하지 않는다. Python/패키지 버전은 구현 시 lockfile로 고정한다. CLI와 음성 모델 버전 변경 시 fixture 및 한국어 왕복 시험을 다시 수행한다.

테스트는 mock STT/CLI/TTS와 가짜 WebSocket 장치로 단계 전이, 1초 tick, 입력 한도, JSONL 오류, stdout/stderr drain, 중복·구형 턴 폐기, 느린 credit, timeout/cancel, playback ACK 순서를 검증한다. 실제 제공자 시험은 별도 opt-in 통합 테스트로 실행한다. 시간 기록은 turn 수신/STT 시작·끝/CLI 시작·끝/TTS 시작·끝/첫 재생/재생 완료로 분리한다. 정확한 합격 기준은 [전체 설계](../docs/voice-interaction-design.md)를 따른다.
