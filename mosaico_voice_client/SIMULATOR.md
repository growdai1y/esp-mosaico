# Windows esp32sim 음성 대화

## 실행 구조

PC 마이크 → native esp32sim의 I2S RX → 클라이언트 펌웨어 → 가상 Wi-Fi → PC 서버 → 로컬 STT → Codex → 모아 TTS → 펌웨어 I2S TX → 브라우저 WebAudio.

화면은 MOCHI 자산을 사용한다. 브라우저가 음성 서버에 직접 연결하는 방식이 아니다. 서버와 시뮬레이터는 localhost에서 실행하며, 가상 보드는 게이트웨이 10.0.2.2를 통해 호스트의 localhost TCP 서비스에 연결한다.

## 기본 실행

저장소 루트에서 서버의 준비된 Python 환경을 사용한다.

```powershell
.\mosaico_voice_server\.venv\Scripts\python.exe .\mosaico_voice_client\tools\run_voice_sim.py --open
```

실행기는 로컬 STT/TTS 모델과 Codex 로그인을 확인하는 실제 서버를 시작하고, 준비 후 시뮬레이터를 실행한다. 새 임시 토큰을 가상 UART로 전달하며 URL과 공개 실행 기록에 넣지 않는다. 다른 서버나 시뮬레이터를 종료하지 않는다. 종료는 실행한 터미널에서 Ctrl+C다. 이 실행기가 만든 프로세스와 하위 모델 프로세스만 회수한다.

브라우저의 마이크 기능은 localhost 또는 HTTPS와 사용자의 마이크 허용이 필요하다. 마이크·스피커를 활성화한 후 말하기를 누르고 말한다. 응답을 재생하는 동안에는 마이크 입력을 보내지 않는다. 브라우저 권한 거부와 입력 큐 초과는 화면 오류로 확인한다.

## WAV 자동 점검

```powershell
.\mosaico_voice_server\.venv\Scripts\python.exe .\mosaico_voice_client\tools\run_voice_sim.py --check-wav .\mosaico_voice_server\artifacts\local-stt-math-input.wav
```

입력은 16kHz/mono/PCM16 WAV, 최대 30초다. 동일한 native 마이크 경로를 통해 PCM을 넣고 실제 서버의 응답을 펌웨어가 재생하는지 확인한다. 종료 시 I2S 출력 WAV, 화면 PNG, 공개 결과 JSON 및 로그를 `.runtime/sim-*/`에 기록한다. 이 자동 점검은 사람의 청취나 물리 보드 검증을 대신하지 않는다.

두 턴 사이 취소 후 재시작까지 점검하려면 다음 도구를 사용한다. 실제 native I2S 출력 스트림과 MOCHI 화면을 증거로 저장하며, 실행기가 만든 서버와 시뮬레이터를 끝에 회수한다.

```powershell
.\mosaico_voice_server\.venv\Scripts\python.exe -m pip install -r .\mosaico_voice_client\requirements-tools.txt
.\mosaico_voice_server\.venv\Scripts\python.exe .\mosaico_voice_client\tools\check_voice_sim.py --input .\mosaico_voice_server\artifacts\local-stt-math-input.wav
```

## 소스와 빌드

펌웨어의 정식 SDK 프로젝트는 `C:/dev/esp-mosaico-sdk/vibe-workspace/projects/mosaico_voice_client`다. 이 폴더는 저장소의 `firmware/` junction으로도 접근할 수 있다. 코드 사본 두 개를 유지하지 않는다.

고정 ESP-IDF revision은 `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe`, target은 esp32s31이다. 공식 system-update-bundle을 사용해 가상 플래시를 합성한다. 실기기에는 쓰지 않는다. 기본 시뮬레이터 빌드 폴더는 `build-sim-home`이며 `--build-dir`로 선택한다. 실제 보드용 `build`와 분리하여 시뮬레이터에서만 하드웨어 코덱 초기화를 생략한다.

native esp32sim의 live PCM 전송 확장과 TCP 게이트웨이 별칭이 포함된 실행 파일이 필요하다. 설치된 SDK의 `esp32sim-native/target/release/esp32sim.exe`와 동일 소스의 `web/` UI를 함께 사용한다. 기존 웹 배포 폴더의 오래된 UI를 섞지 않는다.

## 처리 완료 의미

`VOICE PLAYBACK_FINISHED`는 가상 장치의 I2S 출력 완료다. `VOICE COMPLETE`는 서버 턴 완료다. 브라우저 WebAudio의 버퍼가 실제 끝난 시점과는 구분한다. 자동 점검은 I2S 출력과 서버 완료를 검증하며 실제 마이크 권한·스피커 청취는 브라우저에서 확인한다.

## 검증 결과 (2026-12-05)

실기기 코덱 초기화와 자동 검색을 추가한 뒤 별도 `build-sim-home`으로 전체 재검증했다. 실제 음성 두 턴은 각각 13.5초·13.859초(입력 약 5초 포함), 출력 24kHz이며 중간 취소 후 재질문도 통과했다. 기록은 `.runtime/sim-29b42122252d/integration.json`에 있다. 최초 시뮬레이터 빌드는 공식 `blank_ota_data` 타깃으로 초기 OTA 데이터를 생성한다.

MOCHI 애니메이션을 유지한 채 약 5초짜리 한국어 WAV를 native I2S 입력으로 넣고 실제 로컬 STT → Codex CLI → 모아 TTS → 펌웨어 I2S 출력까지 통과했다. 한 번의 왕복은 녹음 시작부터 재생 완료까지 12.8초였고 화면 166프레임이 전달됐다. 이어 두 번의 대화 사이에 취소를 넣은 점검도 통과했다(13.265초, 12.562초; 각각 입력 약 5초 포함). 두 출력 모두 24kHz mono PCM16이며 출력 오디오를 다시 STT로 확인해 정답 숫자 3을 확인했다.

검증 자료는 `.runtime/sim-6d23b8705354/`의 `integration.json`, `web-i2s-response-1.wav`, `web-i2s-response-2.wav`, `display.png`에 있다. 앞선 점검에서 서버 처리 오류가 한 번 발생했으며 이어진 전체 재검증은 성공했다. 서버는 허용된 오류 코드와 처리 단계만 기록하며 음성·답변·인증 토큰을 로그에 넣지 않는다.

브라우저 상단의 **Enable microphone → Hold to talk**을 사용한다. 장치 화면 안의 HOLD TO TALK은 펌웨어 터치 버튼이며 브라우저 마이크 수집을 시작하는 버튼과 구분한다. 실행 URL의 `audio_gain=1`은 모아 음성에 기존 시뮬레이터의 8배 모니터 증폭이 적용되어 왜곡되는 것을 방지한다.

시뮬레이터의 500ms 입력 제한은 유지했다. 오디오 동작 중 CPU가 쉬는 구간의 처리 비용을 줄이되 I2S 샘플·타이머·화면 이벤트 경계는 지킨다. 펌웨어의 100Hz RTOS에서 5ms가 0틱으로 변환되던 재생 완료 대기도 실제 500ms 기한과 양수 틱 대기로 수정했다. 서버·실행 도구 테스트 88개, MOCHI 원본 911프레임 일치 검증과 펌웨어 통신·오디오 수명주기 호스트 테스트가 통과했다. 진단 파일을 저장하지 못해도 실행기가 소유한 프로세스를 회수하는 회귀 테스트도 포함한다.

실제 마이크 권한과 사람의 청취, 물리 보드의 코덱·스피커는 별도 확인 대상이다. native 전체 라이브러리 테스트에는 변경 전부터 동일하게 실패하던 Windows UDP MTU 테스트 1개가 남아 있으며 이 음성 경로는 TCP를 사용한다.
