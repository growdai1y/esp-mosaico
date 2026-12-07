# Mosaico Coco

Coco는 ESP-Mosaico에서 녹음한 음성과 화면에 입력한 텍스트를 OpenAI API로 직접 전송합니다. PC 게이트웨이는 필요하지 않습니다.

고정 UI 문구는 영어입니다. AI 답변은 질문 언어를 따르는 기존 동작을 유지합니다. 31번 이후의 추가 애니메이션과 탭·쓰다듬기 반응은 제거했습니다.

- 기본 화면은 캐릭터, 오른쪽 위 설정 버튼, 아래쪽 말하기 버튼과 텍스트 입력 아이콘으로 구성됩니다. 텍스트 입력 아이콘을 누르면 큰 한글·영문 IME가 열립니다. Shift는 다음 한 글자에만 적용됩니다.
- 마이크 아이콘 또는 AI 버튼을 누른 채 말하고 손을 떼면 최대 8초의 녹음을 전송합니다. 녹음·전송·답변 음성 재생 상태를 아이콘으로 표시하고 완료 후 마이크 대기로 돌아갑니다.
- Settings 탭에서 캐릭터 크기(50~150%)와 볼륨(0~100%, 기본 50%)을 조정합니다. History 탭에는 마지막 성공한 질문·답변 한 쌍만 표시하며 재부팅 후에도 유지됩니다. 설정과 History 글씨는 24px입니다.
- 음성 답변은 marin 목소리에 차분하고 자연스럽게 밝은 음색 지시를 적용합니다.
- 하단 288×68 둥근 말하기 버튼은 왼쪽에 아이콘, 오른쪽에 녹음 중·보내는 중·답변 중 상태 문구를 표시합니다. 왼쪽의 68×68 입력 버튼으로 IME를 엽니다. 입력 후 ✓로 전송하고 ×로 닫습니다. 텍스트 질문에도 marin 음성으로 답하고 History에 기록합니다. 요청 실패 시 캐릭터는 error 표정을 유지하고, 녹음 버튼은 즉시 원래 상태로 돌아와 재시도할 수 있습니다. 실패한 질문과 오류 원인은 History에 저장됩니다. 음성 합성 실패 시 생성된 텍스트 답변도 함께 보존합니다.
- 음성은 녹음 → 음성 인식 API → Responses API → 음성 합성 API 순서로 처리합니다. 기본 모델은 gpt-transcribe, gpt-5.4-mini, gpt-4o-mini-tts입니다. 텍스트 입력은 같은 Responses API로 바로 보냅니다.
- 기기는 api.openai.com의 audio/transcriptions, responses, audio/speech만 호출합니다. HTTPS 인증서를 검증하며 시계 동기화에는 NTP를 사용합니다. 날씨·뉴스 등 최신 정보는 OpenAI의 web_search 도구로 조회하고, 반환된 출처가 있으면 답변 아래 표시합니다.
- 대화는 음성 인식 결과와 텍스트 답변으로 최근 4회까지 RAM에 보관합니다. 30분 동안 요청이 없으면 새로 시작합니다. 지역을 생략한 검색은 로컬 설정의 기본 위치를 사용합니다.

## 기기 설정

Wi-Fi는 Vibe Mode에 저장된 설정을 읽습니다. menuconfig의 Mosaico Coco에서 SSID를 지정하면 해당 빌드의 설정을 우선합니다. OpenAI API 키는 빌드에 넣지 않고 **Coco 실행 → PC 웹페이지에서 USB 연결 → 키 붙여넣기 → 기기에 저장 → 재부팅**으로 설정합니다. [USB 설정 가이드](setup/README.md)를 따르세요. 키는 보호되는 공통 `sysmeta` NVS의 `coco_keys` 공간에 저장하므로, 정상적인 Vibe 앱 교체 후 Coco를 재설치해도 재사용합니다. 일반 Shared information 문자열의 256바이트 제한과 별개로 1024바이트 키를 지원합니다. 기존 `nvs/coco` 키는 첫 실행에 복사·검증 후 이전 저장소에서 삭제합니다. 설정의 **OpenAI 키 보기**는 저장된 전체 값을 보여주며, **OpenAI 키 삭제**를 두 번 누르면 공통·이전 저장소의 해당 키만 삭제합니다. 삭제 후에는 USB로 재설정하고 재부팅하세요. 공장 초기화 시 키도 삭제됩니다. 키가 없는 기기도 USB 설정 화면을 사용할 수 있습니다.

## 빌드와 Vibe Mode 설치

ESP-IDF는 7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe, 타깃은 esp32s31입니다. 이 저장소의 vibe-workspace/submodule에 있는 BSP와 utils를 사용합니다. Windows GCC 16 패키지의 불완전한 헤더 변형을 피하기 위해 RTTI와 예외를 켭니다.

저장소 루트에서 ESP-IDF 환경을 준비한 뒤:

```powershell
$env:IDF_TARGET = 'esp32s31'
$env:IDF_TOOLS_PATH = 'C:/dev/esp-mosaico-sdk/idf-tools'
# This Windows toolchain needs its normalized multilib header directory.
$env:CPLUS_INCLUDE_PATH = 'C:/dev/esp-mosaico-sdk/idf-tools/tools/riscv32-esp-elf/esp-16.1.0_20260609/riscv32-esp-elf/riscv32-esp-elf/include/c++/16.1.0/riscv32-esp-elf/rv32imafc_zicsr_zmmul_zaamo_zalrsc_zca_zcf/ilp32f'
python vibe-workspace/submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py --project mosaico_coco --idf-path C:/dev/esp-mosaico-sdk/idf doctor
python vibe-workspace/submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py --project mosaico_coco --idf-path C:/dev/esp-mosaico-sdk/idf build
python vibe-workspace/mosaico.py iris system-update --project mosaico_coco
```

Vibe Mode의 유지 영역과 기기 설정을 보존합니다. 일반 앱은 OTA 쓰기를 하지 않으며 USB Iris를 통해 상태·로그와 Vibe Mode 진입을 제공합니다. 화면·오디오·네트워크 드라이버와 작업 생성이 성공한 다음 새 이미지를 정상으로 승인합니다.

## 검증

[프로토콜 테스트](tests/test_openai_protocol.c)는 WAV multipart, Responses 웹 검색 요청, 출처와 답변 파싱, TTS 요청 및 잘못된 응답 거부를 검사합니다. 기기 입력 경로는 다음 RPC로 검증합니다.

```powershell
python vibe-workspace/mosaico.py iris rpc 0xc0c0 1 --payload "Reply only with OK" --project mosaico_coco
```

개발용 Iris RPC 0xc0c0/1에 UTF-8 질문을 보내면 텍스트 요청 큐로 제출하며, 답변은 History에 표시됩니다.
RPC 0xc0c0/2는 정상 녹음 경로로 8초 동안 마이크를 녹음하고 OpenAI 음성 응답을 재생하는 기기 검증용 입력입니다.

이전 server.mjs, text.html과 게이트웨이 도구는 과거 PC 중계 방식의 자료이며 현재 기기 펌웨어에서는 사용하지 않습니다. tools/run-native-esp32sim.ps1은 현재 빌드의 System Update 번들을 네이티브 Windows Mosaico 시뮬레이터에서 실행합니다. -Check는 부팅 화면을 캡처하고 종료하며, Wi-Fi·실제 마이크·스피커 검증은 물리 기기에서 수행합니다.

현재 Speech API의 gpt-4o-mini-tts는 공식 문서상 2027-01-06 지원 종료 예정입니다. 이후에는 [권장 Realtime 음성 합성 경로](https://developers.openai.com/api/docs/guides/text-to-speech)로 전환해야 합니다.
