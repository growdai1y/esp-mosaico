# 장치 프로젝트 설계

기본 화면 캐릭터는 [MOCHI 자산 설정](asset_config.json)을 따른다. 표정 30종은 [MOCHI manifest](artifacts/mochi/manifest.json)의 ID와 loop/once/hold 모드로 재생한다.

상태: 설계 제안. [전체 설계·통신 규약](../docs/voice-interaction-design.md)을 함께 읽는다. 프로토콜은 공통 문서가 우선한다.

표정의 최신 기준은 [모찌 눈 표정 설계](EXPRESSION_DESIGN.md)다. 아래 초기 UI 스케치와 입 움직임 제안은 최신 기준으로 대체한다. 검은 배경과 크림색 눈 두 개로 사용자 제공 GIF 스타일을 표현한다.

## 역할과 환경

ESP-Mosaico는 PTT로 음성을 받아 PCM으로 전송하고, PC의 interaction 이벤트를 로컬 얼굴 애니메이션으로 렌더링하고, 응답 PCM을 스피커로 재생한다. AI 모델·STT·TTS·Codex 인증은 장치에 넣지 않는다.

기존 프로젝트의 ESP-IDF >=6.2, esp-mosaico-bsp, GSP 1.5.1 조합을 출발점으로 한다. 마이크·스피커 BSP 심볼, codec 초기화 순서와 핀 번호는 조사 후 확정한다. 현재 저장소 예제가 오디오를 지원한다고 가정하지 않는다.

## 접근 방식과 선택

PC가 얼굴 이미지/동영상을 계속 전송하는 방식은 대역폭·지연 부담이 있다. Unicode 이모지 전송은 글꼴과 표현 차이가 있다. **의미 enum을 수신해 로컬 벡터 얼굴/자산을 재생**하는 방식을 제안한다. 화면 구성은 480×480 기준이며 보드와 BSP에서 재확인한다.

```text
┌──────────────────────────┐
│ 연결 상태             취소 │
│                          │
│       눈  •    •         │
│          입  ◡           │
│                          │
│       생각하고 있어요      │
│    [누르고 말하기]         │
└──────────────────────────┘
```

## 제안 모듈과 작업 경계

아래는 승인 후 만들 구조이며 현재 파일이 아니다.

| 예정 모듈 | 책임 |
|---|---|
| main/app_main.c | 초기화, 상태 머신, 태스크 수명 |
| components/voice_capture | BSP/DMA 캡처, 16kHz mono PCM 변환, 20ms chunk |
| components/voice_transport | Wi-Fi/WSS, 인증, JSON·binary 검증, 재접속 |
| components/voice_player | 24kHz PCM 링버퍼, credit, DMA 출력, 재생 ACK |
| components/face_renderer | 표정 enum→로컬 GSP 애니메이션, TTL, RMS 입 움직임 |
| components/turn_controller | PTT, 취소, session/turn 식별, 전이 규칙 |
| components/voice_protocol | 공통 규약의 장치용 codec과 길이 검증 |

캡처/플레이어/네트워크는 별도 FreeRTOS 태스크로 동작한다. UI는 단일 렌더 태스크에서만 변경한다. 네트워크 콜백이 직접 GSP를 호출하지 않고 bounded queue에 이벤트를 게시한다. interaction queue는 오래된 표정을 최신값으로 교체하고, cancel/error/session 변경은 유실하지 않는 별도 제어 큐를 사용한다.

## 상태와 오디오 흐름

OFFLINE → CONNECTING → IDLE → RECORDING → WAITING → BUFFERING → PLAYING → IDLE.
WAITING의 PC 단계에 따라 transcribing/thinking/synthesizing을 표시한다. 터치 시 turn.start를 보내고 accepted 후 캡처한다. 승인 대기에는 연결 표정을 표시한다. 손을 떼면 input.end를 보내며 30초에 자동 종료한다. PLAYING에는 녹음 버튼 대신 취소를 제공한다. 취소 확인 후 새 턴을 시작할 수 있다.

입력 링버퍼 제안 32 KiB(약 1초). 네트워크 지연으로 버퍼가 넘치면 조용히 샘플을 버리지 않고 INPUT_OVERFLOW로 턴을 취소한다. 출력 링버퍼 제안 64 KiB(약 1.36초), 200ms(9600바이트) 확보 또는 짧은 오디오 전체 수신 시 재생 시작한다. 전체 답변을 RAM에 올리지 않는다. audio.start 수신 후 초기 credit을 보내고 소비에 맞춰 갱신한다.

ring 크기·DMA 메모리 위치는 실제 SRAM/PSRAM 제약과 측정으로 확정한다. 음성은 signed PCM16 little endian, 입력 16kHz/출력 24kHz mono를 기본으로 협상한다. BSP가 해당 속도를 지원하지 않으면 PC 쪽 포맷 변환을 우선한다. 장치에서 고비용 resampling을 당연시하지 않는다.

## 표정과 재생 동기화

- listening: 눈을 크게, 작은 파형. thinking: 고개 기울임/눈 깜빡임 반복.
- synthesizing: 입을 다문 준비 동작. speaking: 검증된 표정과 PCM RMS에 따른 입 열기.
- concerned/error: 조용한 오류 표식과 재시도 안내. 오류를 행복 표정으로 덮지 않는다.
- PC가 1초마다 보낸 interaction은 전환 신호이며 프레임별 좌표가 아니다. 장치가 로컬 시간으로 30fps 목표 보간을 수행한다.
- TTL 만료 시 neutral로 복귀한다. 연결 상실 시 오프라인 표식을 표시하며 재생은 중단한다.
- audio.end가 와도 큐가 비기 전 speaking을 유지한다. DMA 마지막 샘플이 재생된 뒤 playback.finished를 보낸다.

## 오류와 검증

잘못된 길이·UUID·chunk 순서·포맷은 재생에 넣지 않는다. 출력 underrun이 500ms 이상 지속되면 재생을 멈추고 오류 보고 후 버퍼를 비운다. 종료되지 않은 짧은 턴에도 무한 대기하지 않도록 공통 deadline을 사용한다.

하드웨어 확인 순서는 마이크 WAV 저장→로컬 PCM 출력→Wi-Fi 동작 중 오디오→GSP 렌더링 동시 실행이다. 가짜 서버로 중간 표정 반복, 알 수 없는 표정 fallback, TTL 만료, cancel, 재접속, 느린 전송을 검증한다. 최종 검증은 실기기에서 수행하고 입력 RMS/출력 underrun/최저 free heap/UI frame time을 기록한다. 합격 기준은 [전체 설계](../docs/voice-interaction-design.md)의 수치와 일치시킨다.

## 구현자 결정 범위

BSP API에 맞춘 드라이버 wrapper, 얼굴 곡선/색상, FreeRTOS 우선순위와 stack 크기는 구현자가 측정해 정한다. PTT와 반이중 방식, 턴 취소·식별 규칙, PC가 표정을 선택하는 역할은 이번 제안의 기능 경계다.
