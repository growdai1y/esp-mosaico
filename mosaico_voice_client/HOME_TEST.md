# 집 Wi-Fi에서 실기기 테스트
## 텍스트로 실제 스피커까지 점검

최종 실기기 결과(2026-12-05 16:18): “오늘 날씨 어때?” → 경기도 화성시 날씨 한국어 답변 → 모아 음성 11.563초/555,050바이트 → 기기 재생 완료 → 서버 턴 완료. 기기 `accepted=written=555050`, `underruns=0`, RPC `playback_finished=true`, `last_error=""`를 확인했다. 볼륨은 사용자가 저장한100%, 언어ko를 유지했다. [실제 응답 기록](.runtime/device-weather-text.json), [완료 후 기기 화면](.runtime/device-weather-ready.png). 실제 사람의 청취 확인과 마이크 입력 품질은 별도다.

수정 전에는 다음 데이터를 요청하는 제어 메시지가267ms 지연돼80ms만 재생한 뒤 `AUDIO_TX`로 중단됐다. 집 LAN WebSocket에 TCP_NODELAY를 적용한 뒤 첫 보충 요청은 약15ms로 줄었고 전체 재생이 완료됐다. 버퍼 크기/시작 대기량을 늘려 숨기지 않았다. 초기 화면 상태 설정이 시간 초과일 때 앱 연결까지 포기하던 시작 문제도 입력을 잠근 상태의 재시도로 수정했다.

최신 설치 번들 SHA256 `2c2ca33f59ef39c2b4b268d4e1a54abb5fbdee965142a760d94d45bb3afbf132`, ELF `c73206ed1467968d0d7f3e046a0b799b3dd295747cfd5aaa97dd1f8087af3e2e`, Device ID `4553502d4952495301001c2904d123c2`, Boot ID `18207224163100888291`, 정상 앱·crash_count=0. 기존 Vibe Mode/Wi-Fi/언어/볼륨을 보존했다. 아래 이전 설치 기록은 해당 시점의 검사 이력이다.

음성 앱이 실행된 상태에서 공식 Iris RPC로 텍스트를 넣으면 마이크/STT만 생략하고 기기 → PC Codex/최신 정보 조회 → 모아 TTS → 기기 스피커의 경로를 사용한다. Vibe Mode의 복구 펌웨어로 전환하면 음성 앱이 중단되므로 전환하지 않는다.

저장소 루트에서 다음을 실행한다. 기본 질문은 “오늘 날씨 어때?”다.

```powershell
./mosaico_voice_server/.venv/Scripts/python.exe -X utf8 ./mosaico_voice_client/tools/device_text.py --device-id 4553502d4952495301001c2904d123c2
```

다른 질문은 `--text`로 지정한다. 도구는 공식 `mosaico.py iris rpc`만 사용하고 기기가 대기 중일 때 질문을 한 번 보낸다. 답변 일부(최대256 UTF-8 바이트), 선택 언어/볼륨, 실제 재생 완료 바이트와 서버 턴 완료를 확인한다. 출력의 `response_truncated`가 true이면 텍스트 표시만 잘린 것이며 음성 길이는 줄이지 않는다. 완료 시간 초과 시 기존 턴 상태를 먼저 확인하고 중복 전송하지 않는다. 재생 완료 ACK는 물리 스피커의 실제 청취를 대신하지 않는다.


PC 서버와 Mosaico를 같은 공유기의 Wi-Fi에 연결한다. Mosaico는 Vibe Mode에서 저장한 공용 Wi-Fi 설정을 사용한다. 앱에 SSID·암호·서버 IP를 다시 입력하지 않는다.

PC에서 서버를 실행한다.

```powershell
C:/dev/esp-mosaico/mosaico_voice_server/start-home.ps1
```

서버는 로컬 STT/TTS 모델을 시작할 때 로드한 뒤 유지한다. 준비가 끝나면 `_mosaico-voice._tcp.local.` 서비스를 광고한다. Mosaico가 IPv4와 포트를 찾아 `ws://<PC주소>:8765/v1/device`에 연결한다. 연결이 끊기면 다시 검색한다. PC의 IP가 바뀌면 서버를 재시작하면 새 주소로 광고한다.

이 실행 모드는 신뢰하는 집 LAN 전용으로 TLS 인증서와 인증 토큰이 필요 없다. 일반 서버 실행 모드의 인증 정책은 유지된다. 공유기 포트 포워딩은 설정하지 않는다.

Windows 방화벽의 최초 설정은 **관리자 PowerShell**에서 한 번 실행한다.

```powershell
C:/dev/esp-mosaico/mosaico_voice_server/setup-home-firewall.ps1
```

이 스크립트는 현재 Wi-Fi 인터페이스의 같은 서브넷에만 Python의 TCP 8765와 mDNS UDP 5353 수신을 허용한다. 같은 Python에 남은 Windows 방화벽 팝업 거부 규칙이 있으면 해당 규칙을 비활성화한다. 네트워크 분류는 변경하지 않는다. 현재 PC에는 관리자 권한으로 적용 완료했으며 두 허용 규칙의 활성 상태와 범위를 확인했다.

게스트 Wi-Fi의 기기 간 통신 차단 기능이 켜져 있으면 같은 SSID여도 검색·접속할 수 없다. 일반 집 Wi-Fi에서 사용한다. 서버의 기본 지역은 [프로필 파일](../mosaico_voice_server/data/user_profile.json)의 경기도 화성시다.

PC에서 실제 mDNS 검색과 연결을 점검한다.

```powershell
C:/dev/esp-mosaico/mosaico_voice_server/.venv/Scripts/python.exe C:/dev/esp-mosaico/mosaico_voice_server/tools/check_home_discovery.py
```

음성 왕복도 점검하려면 16kHz mono PCM16 WAV를 `--input`으로 지정한다. [실기기 펌웨어](firmware/build/mosaico_voice_client-system-update.irisfw)는 실제 하드웨어용이며, 시뮬레이터는 별도 `build-sim-home` 설정을 사용한다. Vibe Mode에서는 공식 `.irisfw` 업데이트 파일을 사용한다.

후속 설치 요청에 따라 물리 보드에 업데이트했고, 저장된 Wi-Fi를 사용한 실제 PC 서버 자동 연결과 MOCHI 화면을 확인했다. 실제 발화·청취에 의한 마이크·스피커 검증은 별도다.

## 준비 검증 기록 (2026-12-05)

- 최신 실기기용 공식 업데이트 패키지: 1,971,108바이트, SHA256 `c3ec6f63c069e36039eca19f91324ad35547f2c2e897f0cffbec0d5e88ed92cd`. 패키지 내 앱은 6,507,680바이트이며 main_app 파티션에 들어간다. Vibe Mode·공용 설정 영역 보존을 검사했다.
- 프로토콜·프레임·검색 프로필·비동기 검색 수명·실기기 오디오 수명의 호스트 검사 5종 통과. MOCHI 표정·렌더링 검사 3종과 전체 911프레임 비교 통과.
- 서버 회귀 검사 112개 통과. 실제 mDNS 검색 → 인증 헤더 없는 연결 → 로컬 STT → Codex → 모아 24kHz 응답 음성까지 통과했다.
- 외부 기기에서의 방화벽 통과와 물리 보드의 마이크·스피커는 아직 검증하지 않았다.
- 최종 분리 시뮬레이터 빌드로 실제 음성 두 턴과 취소 후 재질문을 통과했다. 입력 약 5초 포함 왕복 13.5초·13.859초, 출력 24kHz. 기록: `.runtime/sim-29b42122252d/integration.json`.

## 영어 상태 표시와 녹음 피드백
대기 화면의 `SETTINGS` → `LANGUAGE`에서 응답 언어를 선택한다. 기본값은 `Korean`이며, `Auto`는 발화 언어를 따른다. `VOLUME`은 기본 80%, 0%는 음소거다. 두 설정은 앱 전용 NVS에 저장되므로 재부팅 후에도 유지된다. 기기의 모든 메뉴와 상태 표시는 영어로 유지된다.

### 설정·재생 개선 최종 설치 (2026-12-05 15:37)

- 공식 업데이트 성공(58.7초), 번들 2,004,165바이트, SHA256 `720ec27e1aff61f2d3f3e0012e4682db5ed21b22610a2601430cb8eca13a5648`. Vibe Mode와 기존 Wi-Fi 설정을 보존했다.
- 같은 Device ID `4553502d4952495301001c2904d123c2`, 새 Boot ID `17223436859073675966`, 정상 앱, ELF SHA256 `d66a4b52b4f05b47a7cd95f189ec15a52ab856d89d88018f68c00c6e64c1152c`, crash_count=0.
- 실기기 [화면](.runtime/device-settings-ready.png)에서 `CONNECTED - READY`, `SETTINGS`, `HOLD TO TALK`를 확인했고, PC 서버에서 기기 IP `172.30.1.39` 재접속을 확인했다.
- 서버151개, 기기 호스트 검사8종 및 빌드 오케스트레이션, 얼굴/설정 검사를 통과했다. 네이티브 음성 왕복은 STT/답변/TTS 모두 한국어, 모아 F4·속도1·피치1.5, 출력63,530바이트 모두 기록, underruns=0을 확인했다.
- 시뮬레이터가 실시간보다 느려 원본16kHz PCM을 가상 시간에 맞춰 공급했다(입력5.0045초, 실제 공급6.469초). 이는 실시간 브라우저 마이크 성능이나 물리 스피커 청취를 검증한 결과는 아니다. 실기기에서 Settings 진입·볼륨/언어 변경과 실제 발화·청취는 직접 확인해야 한다.


상단 상태는 `CONNECTING WI-FI...`, `FINDING PC...`, `CONNECTING TO SERVER...`, `CONNECTED - READY`, `DISCONNECTED - RECONNECTING...`로 구분한다. Wi-Fi 설정이 없으면 `WI-FI SETUP REQUIRED`가 표시된다.

연결 후 `HOLD TO TALK`을 누르고 말한다. 실제 녹음이 시작되면 분홍색 `LISTENING - RELEASE TO SEND`로 바뀐다. 손을 떼면 금색 `THINKING...`, 응답 재생 중에는 파란색 `SPEAKING...`, 완료 후에는 다시 `HOLD TO TALK`이 표시된다. UI 언어와 관계없이 답변은 현재 발화 언어를 따른다.

실기기에서 발견한 DMA 입력 초과에 대응해 네트워크 전송과 분리한 RX 수집 태스크 및 고정 160ms PCM 링을 사용한다. 큐 초과는 오디오를 몰래 버리지 않고 명시적 오류로 처리한다. 정상 발화의 `Capture stats`에서 `dma_ovf=0`, `pcm_ovf=0`인지 추가 확인한다.

최종 실기기 업데이트 성공: Device ID `4553502d4952495301001c2904d123c2`, Boot ID `14170972155361219632`, 정상 앱 `mosaico_voice_client`, ELF SHA256 `aaab64b7392dd955aa6b6ad527586769fa506fb60b4c0d4a174f66c503f07e01`, crash_count=0. 실제 화면의 초록색 `CONNECTED - READY`와 `HOLD TO TALK`, PC 서버의 장치 IP `172.30.1.39` 접속을 확인했다. [실기기 캡처](.runtime/device-status-ready.png). 최종 UI의 녹음/처리/재생/복귀는 실제 펌웨어 시뮬레이터 두 번의 음성 왕복에서 확인했으며, 최종 실기기의 새 RX 경로는 사용자의 실제 발화로 추가 확인해야 한다.
