# 서버 단독 기능 점검

## 2026-12-05 Codex 음성 실행 프로필

기본 `voice` 프로필에 짧은 전용 지침과 낮은 추론 강도를 적용했습니다.
`standard`는 이전 실행 설정을 보존합니다. 실제 같은 질문·빈 히스토리
비교에서 요일4469→4172ms, 날씨13688→10328ms였습니다. 날씨 입력
토큰39844→31392, 양쪽 모두 검색1회·한국어·기상청 출처를 확인했습니다.
이는 각1회 순차 측정으로 검색·캐시 차이가 있어 보편적인25% 개선이나
요금 절감을 보장하지 않습니다. [원자료](artifacts/codex-voice-profile-comparison.json).

전체183개 테스트55.76s 통과. 리뷰에서 발견한 성능 도구의 운영 지역
변경 가능성을 임시 복사본으로 격리하고, 추가 회귀1개도 통과했습니다.
상주 v13 실기기 텍스트 날씨 재생은260806바이트 완료·underruns0,
Codex10.500s·TTS1.657s·PCM준비12.172s·재생포함17.687s였습니다.
Moa F4/속도1/피치1.5,ko,볼륨100,DB/지역 파일을 보존했습니다.

## 2026-12-05 Codex CLI 접근 위반 복구

- 실기기 음성 두 건은 STT와 답변 재생까지 완료됐습니다. 다음 발화
  `오늘 날씨 알려줘`도 STT가 성공했으나 Codex CLI0.172.0이
  `0xC0000005`로 종료됐습니다. Windows Application1000 기록에서도
  codex.exe 내부 접근 위반(offset0x117b49ce)을 확인했습니다.
- 완료 전 이 종료 코드에만 새 프로세스로 한 번 재시도하도록 변경했습니다.
  원래 제한 시간, 프로세스 트리 종료, 입력·히스토리·언어 보존,
  시도별 사용량 기록을 유지합니다. 일반 오류/완료 응답은 재시도하지 않습니다.
- 실제 자식 프로세스에 Windows 종료 코드를 지정한 회귀 테스트에서
  첫 충돌 후 복구, 반복 충돌 제한, 일반 오류 제외, 완료 응답 제외,
  재시도 도중 원래 제한 시간 만료와 자식 종료를 확인했습니다.
- 전체 서버 테스트 **177 passed in56.31s**. 서버 v12로 적용했습니다.
- 실기기 텍스트 재시험에서는 Codex·조회·Moa TTS가 정상 완료됐으나,
  Wi-Fi 제어 전송492.8ms 지연 후 AUDIO_TX가 발생했습니다. 이 재생
  지연은 이 첫 시험의 실패로 기록하며, 재생 성공으로 계산하지 않습니다.
- 음성 앱의 물리 Wi-Fi를 WIFI_PS_NONE으로 변경해 DTIM 절전 대기를
  제거한 펌웨어를 공식 업데이트로 설치했습니다. 새 Boot ID
  1207370483207555124, ELF c3bdeb1497da8681ca18377f0baf26db4788a4652c8c17b0363d49dcdffdacf4,
  crash_count=0. UI·Wi-Fi 자격증명·ko·볼륨100은 유지했습니다.
- 이어진 실기기 텍스트 두 건 `오늘 날씨 알려줘`, `그럼 내일 날씨는 뭐야?`는
  모두 completed 및 playback_finished=true. 각각220682/254120바이트를
  손실 없이 기록했고 underruns=0/0, 최대 제어 전송12.412/14.700ms였습니다.
  이 두 시험은 STT를 생략하며 Codex→최신 조회→Moa→물리 기기 재생 ACK를
  검증합니다. 마이크는 앞선 v11 실제 발화 두 건에서 별도로 확인했습니다.
  단발 CLI 접근 위반 복구는 회귀 테스트로 확인했으며 CLI 자체의 네이티브
  결함을 수정했다거나 무선 지연이 항상 없음을 보장하지 않습니다.

## 2026-12-05 대화 저장·컨텍스트·한글 관리 화면

- 전체 서버 테스트: **172 passed in 55.03s**. DB 파일 복원, 여러 턴과 재접속, 취소·오류 보존, 컨텍스트 초기화 후 과거 문맥 제외 및 원문 보존, 압축 체크포인트·실패·반복 실패 입력 크기 제한, 사용량 파싱, 접근 제한·잘못된 Host·cross-origin 초기화 차단을 확인했다.
- 별도 loopback Mock 서버에서 실제 WebSocket CLI로 짧은 질문 2건, 긴 질문 9건, 후속 질문 1건을 완료했다. 각 답변은 테스트 음 24,000바이트이며 ACK는 가상 재생이다. Mock 서버 재시작 후 기록 보존을 확인했다. 초기 클라이언트 구현 오류로 중단된 테스트 1건도 중단 이력으로 남았다.
- 브라우저에서 한글 UI, 컨텍스트 비율, 챗 히스토리를 확인했다. 초기화 확인 창을 승인한 뒤 0%로 바뀌고 전체 13건의 내역과 누적 사용량 이력이 보존되는 것을 확인했다.
- 실제 설치된 Codex CLI에도 별도의 작은 테스트 대화를 요약 요청했다. 정상 한국어 요약과 실제 `input_tokens=14797`, `cached_input_tokens=0`, `output_tokens=58`을 수신했다. 이는 테스트 1회 수치이며 보편적 비용·절감률이 아니다. 이 독립 점검은 집 대화 내역이나 서버 합계에 삽입하지 않았다. CLI 자체 지침 등 고정 입력 비용은 대화 컨텍스트 추정 비율에 포함하지 않는다. 사용량 이벤트 형식은 [OpenAI 공식 문서](https://developers.openai.com/codex/noninteractive/)를 확인했다.
- 집 서버 v11을 18:16 KST에 재시작했다. `http://172.30.1.95:8765/` 한글 화면, `/healthz` 준비 완료, 실기기 연결·대기 상태를 확인했다. Moa F4·속도1·피치1.5 및 별도 채팅에서 추가한 STT 신호 진단은 보존했다. 실기기 마이크 수정 후 발화 재시험은 아직 대기 중이며 이 검증이 물리 마이크 성공을 뜻하지 않는다.
- 설계와 사용법: [설계서](../docs/superpowers/specs/2026-12-05-history-dashboard-design.md), [서버 사용법](README.md). 기본 DB는 `data/chat_history.sqlite3`, 기본 압축 기준은 대화 추정6,000토큰이다. 기준 초과 시 다음 질문 처리에서 압축하므로 화면에 일시적으로100%를 넘는 원본 문맥 비율이 나타날 수 있다. 모델에 넘기는 문맥과 요약 입력은 각각 제한한다. 단일 문답이 제한보다 큰 경우 원문과 기존 체크포인트를 보존하고 경고와 제한된 문맥을 사용한다.

아래 내용은 이전 단계의 검증 기록이다.

검사일: 2026-12-05, Windows / Python 3.12.10 / Codex CLI 0.172.0.

## 상주 모델 성능 개선

서버 시작 시 STT/TTS를 병렬 로드하고 요청 간 같은 모델 프로세스를 재사용하도록 변경했다. 모아 F4/속도1.0/피치+1.5, TTS8단계, Whisper small/int8/beam5는 유지했다.

- 전체 테스트: **81 passed in 21.81s**. 재사용·직렬화·timeout·취소 후 복구·반복 취소·종료 후 대기 요청 차단을 포함한다.
- 이전 요청별 프로세스의 평균: STT 2.351초 + 짧은 TTS 1.247초 = 3.598초(각 3회).
- 변경 후 준비된 모델의 평균: STT 1.163초 + 짧은 TTS 0.496초 = 1.659초(각 5회). 약 54% 단축.
- STT/TTS 모델 병렬 로딩 1.499초. CLI 준비·서버 시작 전체 시간과 구분한 값이다.
- STT 4/12/16 스레드를 각각 4회 재확인: 평균 1.236/1.157/1.261초. 이 PC에서 12를 선택했다. 기본값은 논리 CPU 수와 12 중 작은 값이며 환경 변수로 변경 가능하다.
- 같은 서버에서 실제 음성→로컬 STT→Codex→모아 응답을 두 번 실행: 5.547초/5.234초, 답변은 둘 다 “3이에요.”. 두 요청 사이 모델 프로세스가 동일함을 확인했다.
- 첫 표정 0.015초, 최대 표정 간격 1.015초. 서버의 정상 종료 후 두 worker의 종료를 확인했다.

측정 입력은 기존의 합성 한국어 수학 질문이며 실기기 마이크가 아니다. 짧은 입력과 답변의 표본이므로 모든 발화에 같은 개선율을 보장하지 않는다. Codex 클라우드 지연은 별도로 남는다. 문장별 조기 음성 재생은 이번 범위에 포함하지 않았다.

원자료: [변경 전](artifacts/performance-baseline.json), [변경 후](artifacts/performance-resident-final.json), [스레드 재확인](artifacts/performance-threads-confirm.json), [실제 왕복](artifacts/performance-roundtrip.json).

코드 검토에서 발견한 종료 후 worker 재시작 경합과 반복 취소 시 회수 중단은 회귀 테스트와 함께 수정했다. 모델 표준 출력은 내부 제어 채널과 분리하고, 음성·텍스트 본문을 운영 로그로 남기지 않는다.

## 로컬 STT 통합 및 모아 음성 이름

현재 선택 음성은 **모아(Moa)**다. F4/피치+1.5반음/속도1.0/포먼트 보존을 변경하지 않고 `voice_profiles/moa.json`에 비교·재현용 설정을 저장했다.

기본 live 모드에 faster-whisper1.2.1 + CPU/int8 Whisper small 한국어 STT를 연결했다. Systran/faster-whisper-small revision `536b0662742c02347bc0e980a01041f333bce120`을 명시적으로 받았으며 런타임은 local_files_only와 HF_HUB_OFFLINE을 사용한다. 클라우드 STT/TTS를 선택하지 않으면 OpenAI 클라이언트를 만들지 않는다.

전체 자동 테스트 **71 passed**. 실제 한국어 음성 질문 두 개의 인식, 무음/잘못된 PCM/입력 초과/모델 누락/취소·timeout 정리를 확인했다. 숫자 표기·띄어쓰기 차이는 허용하되 질문의 핵심 단어를 검사한다. 현재 PyAV19와 faster-whisper 파일 디코더 사이 API 차이를 확인했고, 장치의 고정 PCM을 Python wave+NumPy로 읽어 디코더를 거치지 않도록 구현했다.

실제 WebSocket live 시험 입력은 Windows 한국어 음성으로 생성한 “일 더하기 이는 얼마인가요? 짧게 대답해 주세요.”다. 인식 결과는 “일 더하기 이는 얼마인가요? 짧게 대답해주세요.”이며, Codex 응답은 “3이에요.”였다. 이 응답을 모아로 63530바이트/1.324초 합성해 fake device에 전송하고 재생 ACK를 확인했다. 전체 7.547초, 첫 표정0.016초, 최대 표정 간격1.000초. 파일은 `artifacts/local-stt-math-input.wav`, `artifacts/local-stt-codex-moa-response.wav`다. 실제 Mosaico 마이크·물리 스피커 검사는 아니다.

기존 WebSocket 취소 종료의 간헐 실패를 조사해, 정리 중 외부 취소가 들어오면 활성 턴 취소가 건너뛰어질 수 있는 순서를 재현했다. 실패 회귀 테스트를 추가하고 모든 소유 task를 먼저 취소한 뒤 shield된 정리를 기다리도록 수정했다. 20회 연속 오디오 대기 중 연결 종료 테스트도 통과했다. 새 로컬 STT 코드는 별도 검토에서 차단할 문제가 없었다.

이하 클라우드 STT 인증 문제와 고정 질문 모드 결과는 이전 구현 이력이다. 현재 기본 live 경로에는 그 인증 문제가 적용되지 않는다.

## 유아틱함 완화

사용자 청취 피드백에 따라 +5반음/포먼트 이동을 +1.5반음/원래 포먼트 보존으로 바꾸고 속도를 1.0으로 낮췄다. 이전 날씨 안내 문장으로 11.494초 비교 음성을 생성했다. 파일은 `artifacts/weather-voice-refined.wav`다. 전체 테스트 60개가 통과했다. 아래 어린이 톤 설정은 이전 이력이다.

## 어린이 캐릭터 톤으로 수정

사용자가 성인 여성 톤이 아닌 어린이 느낌을 요청했다. F4 기반 음성에 피치 +5반음, preserve_formants=False, 발화 속도 1.02를 적용했다. Pedalboard time_stretch의 stretch_factor=1.0으로 길이를 보존하며 pitch/formant를 함께 이동한다. 이는 실제 아동 음성 모델이나 아동 녹음이 아닌 합성 캐릭터 효과다. 사람이 청취해 자연스러움이나 인지 나이를 평가한 것은 아니다.

전체 테스트 **60 passed**. 240Hz 시험 신호가 +5반음(약 320Hz)으로 변하면서 길이는 보존되는지 검사했다. 설정 범위와 원래 톤 우회도 검사했다. 실제 WebSocket 시험은 5.828초에 207308바이트/4.319초 오디오를 전송했고 표정 최대 간격은 1.000초였다. 별도 인사 샘플은 5.2245초이며 `artifacts/child-character-sample.wav`에 저장했다. 실제 서버 결과는 `artifacts/child-korean-response.wav`다.

## 귀여운 음성 후보 선택과 적용

사용자 요청으로 기본 backend를 Supertonic 3 로컬 신경망 TTS로 변경했다. 공개 여성 프리셋 F1~F5로 동일 한국어 문장을 생성했다. 신호 기반 대략적인 중앙 피치 추정은 F1 201Hz, F2 201Hz, F3 175Hz, F4 237Hz, F5 191Hz였다. 높은 톤과 가벼운 템포를 목표로 F4/1.08배를 선택했다. 피치 추정은 음성 품질·귀여움의 청취 평가를 대신하지 않는다.

모델은 공개 아카이브의 고정 revision을 다운로드했다. 합성 시 auto_download=False이며 추가 다운로드·API 키·클라우드 합성 요청 없이 로컬 ONNX worker에서 처리한다. 44.1kHz 결과는 soxr로 24kHz mono PCM16으로 변환한다. Windows Heami backend도 선택 가능하다.

전체 테스트 **57 passed**. 실제 local-demo WebSocket 결과: 전체 6.250초, 첫 표정 0.015초, 최대 표정 간격 1.016초. Codex 답변 “오늘은 한 걸음이면 충분해요. 천천히 가도 괜찮아요!”로 197276바이트/4.110초 음성을 생성·전송했다. 입력 STT는 이전과 동일하게 고정 질문으로 대체한다. 샘플은 `artifacts/cute-korean-response.wav`, 비교 음성은 `artifacts/cute-candidate-F1.wav`~`cute-candidate-F5.wav`다. 별도 검토 후 worker 취소/timeout 정리와 손상 WAV 거부 시험도 포함했다.

## 로컬 한국어 TTS 추가 구현

Windows에 설치된 Microsoft Heami Desktop(ko-KR)을 사용한다. Codex는 텍스트만 생성하고, 출력 음성은 PC의 System.Speech가 생성한다. TTS에 별도 API 요청을 하지 않는다. cloud TTS backend는 명시적으로 선택할 때만 유지된다.

실제 명령: `.venv/Scripts/python -X utf8 -m mosaico_voice_server.smoke --spawn --mode local-demo --output artifacts/local-korean-response.wav`.

결과: 전체 5.093초, 첫 표정 0.015초, 최대 표정 간격 1.000초. 실제 Codex 텍스트 “오늘 내딛는 작은 한 걸음도 분명 앞으로 가는 거예요.”를 24000Hz/mono/PCM16 오디오 218376바이트(4.550초)로 합성해 전송했고 재생 ACK까지 확인했다. 출력 WAV는 218420바이트다. fake device가 재생을 대신하며 입력 STT는 고정 테스트 질문을 사용한다.

로컬 음성 생성, 실제 PCM 신호, 없는 음성 거부, cloud TTS 미호출, 취소 시 임시 파일 정리, 셸 문법을 일반 텍스트로 처리하는 경계를 추가 검사했다. 실사용 발음 품질을 사람이 청취해 평가한 결과는 아니다. 코드 검토에서는 중요한 결함이 없었고, 테스트용 질문 생성에 backend/voice 환경 설정이 반영되도록 보완했다.

추가 구현 후 전체 자동 테스트: **50 passed**. `pip check`와 Python 소스 컴파일 검사도 통과했다. 아래 42개 결과는 로컬 TTS 추가 전의 최초 검사 기록이다.

## 자동 테스트

명령: `.venv/Scripts/python -m pytest -q`.

결과: **42 passed**.

검증 항목:

- 48바이트 PCM header와 잘못된 크기·버전·홀수 오디오 거부.
- 전송 중인 chunk를 예약하는 credit 계산, 유효하지 않은 ACK 거부.
- 인증 실패·provider 준비 실패 시 연결 거부, health 상태.
- STT용 16kHz mono WAV와 TTS용 24kHz PCM의 SDK HTTP 경계.
- 실제 자식 프로세스로 JSONL 응답 파싱, stderr 100000자 drain, 잘못된 JSON·nonzero exit·최종 응답 없음.
- CLI 취소, 루트 종료 후 남은 자식 제거, 상속된 stderr의 종료 처리.
- 표정 반복, 최종 오디오 송수신, playback.finished 이전 완료 금지.
- 취소 후 새 턴, 이전 턴의 손상 메시지 폐기, malformed UUID 안전 처리.
- 중복 턴·BUSY·재접속·입력 초과·STT timeout·credit 정체·빈 전사·잘못된 출력 오디오.

코드 검토에서 발견한 stale turn 처리 순서, UUID 타입 검사, 프로세스 자식 정리 문제는 실패 재현 테스트를 추가한 후 수정했다.

## 실제 TCP/WebSocket 서버

명령: `.venv/Scripts/python -X utf8 -m mosaico_voice_server.smoke --spawn`.

실제 Uvicorn 프로세스와 loopback WebSocket으로 가짜 장치를 연결해 검사했다. 최초 측정은 전체 2.250초, 첫 표정 0.031초, 최대 표정 간격 1.016초. thinking 이벤트 3회, 출력 PCM 24000바이트/0.5초. 최종 WAV 저장과 턴 완료를 확인했다. 시간 수치는 실행마다 달라진다.

offline의 고정 전사/답변과 테스트 톤을 사용했다. 물리 스피커 재생과 실제 음성 인식은 포함하지 않는다. 종료 시 테스트 서버 프로세스를 정리한다.

## 실제 Codex CLI

로그인된 CLI를 실제 어댑터로 실행했다. 한국어 질문 “안녕하세요. 힘이 나는 한마디를 짧게 말해 주세요.”에 다음 JSON 응답을 검증했다:

```json
{"answer_text":"오늘은 한 걸음이면 충분해요. 그 한 걸음도 분명 앞으로 가는 거니까요.","expression_hint":"warm"}
```

Windows Job Object 적용 후에도 실행·응답 schema 검증이 성공했다. 사용자 전사문은 stdin으로만 전달하며 셸 명령에 삽입하지 않는다.

## 실제 음성 API 검사 제한

`--spawn --mode live` 시험에서 환경의 음성 API 자격이 **401 AuthenticationError**로 거절되었다. 실제 STT·TTS 왕복과 한국어 음성 품질은 확인되지 않았다. 유효한 API 키와 사용 가능한 모델을 설정한 뒤 README의 live smoke 명령으로 재검사해야 한다.

OpenAI SDK 어댑터의 업로드 형식·응답 PCM 처리·401 준비 상태 거부는 로컬 HTTP transport 테스트로 확인했다. 이것을 실제 클라우드 음성 왕복 성공으로 간주하지 않는다.

## Codex 내장 음성 추가 조사

설치된 CLI 0.172.0에서 experimental app-server 스키마를 생성해 `thread/realtime/appendAudio`, `outputAudio/delta`, transcript 알림 및 WebRTC SDP 인터페이스의 존재를 확인했다. 별도 음성 API 키 없이 ChatGPT 로그인만 사용하는 실제 호출도 시험했다(테스트 자식 프로세스 환경에서만 API 키 변수를 제외).

- WebSocket 기본 및 v3: `realtime conversation requires API key auth`, 수신 오디오 0바이트.
- WebRTC 기본 및 v1: `invalid_quicksilver_alpha_header` / `AVAS requires OpenAI-Alpha: quicksilver=v2.`, 수신 오디오 0프레임.
- WebRTC v2: `AVAS realtime calls require realtime v1 or v3`, 수신 오디오 0프레임.

따라서 인터페이스는 있지만 현재 설치/계정/백엔드 조합에서 내장 음성 왕복은 성공하지 않았다. 이를 모든 Codex 환경에서 불가능하다는 뜻으로 일반화하지 않는다. SDP/인증 토큰은 보고서에 기록하지 않았다. WebRTC 시험용 aiortc는 개발 가상환경에만 추가했으며 서버 런타임 필수 의존성이 아니다.

장치 로컬 TTS 대안도 조사했다. 설치된 Mosaico BSP에 `voice_tts` 예제가 있으나 중국어 Xiaole용이며, Espressif의 ESP32-S31 TTS 공식 문서도 중국어만 지원한다고 명시한다. 한국어 장치 로컬 TTS가 검증된 상태는 아니다. [공식 TTS 문서](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s31/speech_synthesis/readme.html).

## 설계에서 구체화한 결정

- 기존 미추적 설계 파일을 보존하기 위해 현재 체크아웃의 feature branch에서 작업했다. 커밋·push·merge는 수행하지 않았다.
- 단일 장치와 고정 byte 한도에 맞춰 전송은 bounded RAM을 쓴다. 로컬 TTS는 일시적인 WAV를 생성해 읽은 후 정리한다. 다중 장치 확장 시 RAM/임시 파일 예산을 다시 설계해야 한다.
- STT/TTS 외부 인증과 음성 품질, TLS 현장 배포, 보드 오디오는 이번 자동 시험으로 판정할 수 없으며 각각 외부 연동·현장 시험 항목으로 유지한다.
# 최신 정보·기본 지역 파일 검증 (2026-12-05)

- 서버/실행 도구 회귀:100passed/21.81s. 실제 Codex live 웹 검색 호출을 날씨와 최신 Python 공식 릴리스 질문에서 확인했다. 지역이 없는 질문은 기본 지역도 없을 때 지역을 물었다.
- 임시 JSON 프로필로 실제 CLI 검증:수원시 영통구 저장 → 새 runner/빈 history에서 오늘 날씨에 저장 지역 사용 → 부산 일회 조회 후 수원 유지 → 지역 삭제 후 빈 프로필. 실제 사용자 프로필에는 테스트 지역을 기록하지 않았다.
- 저장 파일 신규 인스턴스 읽기, 디스크 수정 재읽기, 원자 교체 실패 시 이전 파일 유지, 출처 URL 검증/크기 제한, 출처를 TTS에 읽지 않는 테스트가 통과했다.
- 실제 WebSocket live smoke:날씨 음성 입력 → 로컬 STT → 웹 검색을 사용하는 Codex → 모아 TTS →24kHz PCM 출력 성공. 첫 상태 응답0.032s, 상태 이벤트 최대 간격1.016s, 총19.829s, 출력575112bytes. 가상 DAC가 즉시 소비하는 서버 점검이며 물리 스피커 청취를 뜻하지 않는다.
- 초기 프로필 삭제 검증 중 CLI 비정상 종료가 한 번 있었으며 전체 재검증은 성공했다. 임의 CLI 원문을 로깅하지 않고 종료 코드/완료 여부만 진단한다. 현재 날씨 수치를 고정 테스트 기대값으로 저장하지 않는다.

# Persistent device language and Moa verification (2026-12-05)

## Text-to-device diagnostic follow-up

- Physical weather text test initially reproduced AUDIO_TX after3840bytes: server generated valid Korean answer/Moa audio, but ESP credit feedback arrived267ms after the initial two chunks. The existing80ms prefill exhausted; this was a real device transport failure absent from the native simulation.
- After home-client TCP_NODELAY, exact question “오늘 날씨 어때?” completed through the real device/server:11.563seconds,555050bytes, device accepted=written555050, underruns0, playback_finished=true and server turn completion. First replenishment arrived15ms after the initial chunks. The response used saved Hwaseong location, Korean and MoaF4/speed1/pitch1.5. Human listening confirmation remains separate.
- Final server suite with bounded first-eight text credit/send timing diagnostics:162passed/51.96s. Client11nativeprograms+orchestration and UI startup/settings regressions passed independently. Existing audio buffer sizes were preserved.

- Complete suite after optional text turns:162passed/47.16s. Eleven new tests cover STT bypass, the normal credited-audio/playback-completion round trip, invalid/mixed text payloads and forbidden audio/input.end on a text turn.
- Text turns use the normal device WebSocket, Codex/current-information lookup, Moa synthesis, credits and playback acknowledgement. Only microphone capture/transcription is bypassed.
- Home server v7 restarted with preloaded Moa F4/speed1/pitch1.5, ready at172.30.1.95:8765; the same physical device reconnected. This startup evidence alone does not establish successful speaker playback.

- Latest complete server regression: 151 tests passed (47.66s), including explicit language, Auto detection, per-turn isolation and supported TTS language handling.
- Device-selected language is optional in `turn.start`; Korean is the new device default. Legacy clients omitting the field retain Auto behavior.
- Actual forced-Korean Codex response to English input passed, alongside Korean/English local STT and TTS checks. Startup confirms resident Moa F4, speed1.0, pitch+1.5 and 24kHz output.
- Earlier reported English answer cannot be reconstructed: its input audio/transcript was not retained. New diagnostics record language/probability/timing and synthesis settings without recording utterance content.
- Physical speaker timbre and uninterrupted playback still require a real spoken turn; native simulator and buffering tests do not establish acoustic quality.

# Home LAN discovery verification (2026-12-05)

- Server regression: 112 tests passed in 26.31 seconds, including 17 explicit-home and DNS-SD lifecycle checks. Normal token/TLS requirements remain tested.
- Running live server: specific Wi-Fi IPv4 `172.30.1.95`, TCP8765. Models initialized before service registration. Proxy headers disabled.
- Independent multicast browser resolved `Mosaico-A9-Max._mosaico-voice._tcp.local.`, checked the exact TXT profile and connected without Authorization.
- Actual 16kHz WAV input through the discovered live server completed STT, current-information Codex response, interaction events and Moa TTS. 631954 bytes of 24kHz PCM returned; output `artifacts/home-response.wav`. Processing 18.36 seconds; first interaction0.016 seconds; maximum interaction gap1.016 seconds. The sample asks about Seoul; persisted default region remains Hwaseong.
- Focused independent code review found no remaining important server issues.
- Windows firewall configured through elevated setup (exit0): enabled inbound Python rules for TCP8765 and UDP5353, Wi-Fi interface and LocalSubnet only. Verified actual rule filters and repeated multicast/no-auth WS check successfully. Same-PC discovery does not prove remote Wi-Fi device access.
- Physical-board codec/microphone/speaker and real cross-device mDNS acceptance remain separate tests; no device was flashed.

# 2026-12-05 direct weather performance verification

- Final full regression: 214 passed in 62.92s; weather selection/freshness/cache/fallback/context tests included. Independent review: no remaining blockers.
- Resident server v15, launcher PID36076; Moa F4 speed1 pitch1.5 preserved. No firmware changes in this optimization.
- Physical text turn904021d0-e778-4083-bc38-f743bbf0b68a: direct HTTP2078ms, TTS1735ms, PCM ready3813ms, total8235ms including4249ms speech. All203964bytes written; underruns0.
- Physical follow-up5c616cb8-e022-4a8e-9cf7-1d025a590e97: cached weather0ms rounded, TTS2000ms, PCM ready2000ms, total7936ms including5851ms speech. All280868bytes written; underruns0.
- Compared with prior v13 today's weather PCM ready12172ms, this sample is68.7% faster. These are individual sequential samples, not a latency guarantee; STT excluded.
- Both device ACKs completed without error; dashboard lists both playback completions. Direct replies preserve history/source and known zero model usage. Current weather is Open-Meteo model data, not asserted station observation.
