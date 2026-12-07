# Mosaico Voice Client

## Versioned firmware source

The reproducible firmware source is stored in [source/](source/). The local
`firmware/` junction is a development convenience and is not versioned. Copy
the contents of `source/` into the SDK workspace's
`projects/mosaico_voice_client/` project before building with the public
workspace CLI. Do not copy generated build directories, credentials or NVS data.
The source snapshot includes the application components, host checks and
preconverted MOCHI assets; GIF originals remain in [artifacts/mochi/](artifacts/mochi/).

ESP-Mosaico에서 음성을 수집해 PC에 보내고, PC가 보내는 표정 이벤트를 렌더링하며 응답 음성을 재생하는 장치 프로젝트.

클라이언트 펌웨어는 SDK의 `projects/mosaico_voice_client`에 있으며, 이 폴더의 `firmware/` junction으로 같은 소스에 접근한다. Windows native esp32sim에서 PC 서버를 통한 음성 왕복과 취소 후 재질문을 검증했다. [실행 도구와 안내](SIMULATOR.md)에 따라 브라우저에서 `Enable microphone`을 누르고 `Hold to talk`을 누른 채 말하면 된다.

기본 화면 캐릭터는 **MOCHI**다. [자산 설정](asset_config.json)에서 [MOCHI 표정 30종](artifacts/mochi/manifest.json)을 지정한다. 펌웨어는 이 자산을 변환·내장해 사용하며, 음성은 기존 모아(Moa)를 유지한다.

- [장치 설계](DESIGN.md)
- [모찌 눈 표정 설계와 PC 이벤트 대응](EXPRESSION_DESIGN.md)
- [전체 구조와 통신 규약](../docs/voice-interaction-design.md)
- [PC 서버 프로젝트](../mosaico_voice_server/README.md)
- [집 Wi-Fi 자동 검색과 실기기 테스트](HOME_TEST.md)

펌웨어의 I2S 입력은 16kHz, 출력은 24kHz다. 실기기에 설치해 MOCHI 화면과 집 Wi-Fi를 통한 PC 서버 자동 연결을 확인했다. 실제 발화·청취에 의한 마이크·스피커 검증은 시뮬레이터 검증과 별도로 필요하다.

기기 UI는 영어다. 상단에는 Wi-Fi 연결, PC 검색, 서버 연결, 연결 완료/재접속 상태를 계속 표시한다. 버튼은 실제 녹음 시 `LISTENING - RELEASE TO SEND`와 분홍색으로 바뀌고, 답변 준비는 `THINKING...`, 음성 재생은 `SPEAKING...`으로 표시한다. 연결 전·처리 중 새 녹음은 차단한다.

대기 화면의 `SETTINGS`에서 볼륨과 답변 언어를 설정한다. Volume은 0–100%(기본 80%, 0은 음소거), Language는 Korean(기본값)·English·Japanese 등 31개 언어와 Auto를 지원한다. 선택값은 기기의 앱 전용 NVS에 저장되어 재시작 후에도 유지된다. 선택 언어는 음성 인식과 답변·음성 합성에 함께 적용되고, Auto는 현재 발화 언어를 따른다. 화면 표시는 계속 영어다.

응답 재생은 네트워크 수신과 분리된 전용 태스크가 담당하며, 약 80ms를 미리 확보한 뒤 고정 PCM 버퍼에서 재생한다. 선택한 모아 음성 설정은 F4·속도 1.0·피치 +1.5다.

집 LAN 연결은 TCP_NODELAY로 작은 재생 제어 메시지를 즉시 보내며, 실제 기기에서 발견한267ms 피드백 지연과80ms 뒤 재생 중단을 해결했다. 최신 실기기 텍스트 날씨 질문은11.563초/555,050바이트를 버퍼 고갈 없이 끝까지 재생 완료했다. 마이크 인식을 생략하고 같은 서버·스피커 경로를 점검하는 [텍스트 진단 도구](tools/device_text.py)와 결과는 [실기기 안내](HOME_TEST.md)를 따른다.
