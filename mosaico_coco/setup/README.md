# Coco USB 키 설정

이 기능이 포함된 Coco 펌웨어를 먼저 설치해야 합니다. 기존 펌웨어나 Vibe Mode에서는 새 키 저장 명령을 사용할 수 없습니다.

## 사용자 가이드

1. 기기에서 **Coco 앱**을 실행합니다. 키가 없다면 PC에서 USB로 설정하라는 안내가 나타납니다.
2. Mosaico의 애플리케이션 USB 포트를 데이터 케이블로 PC에 연결합니다. Windows 탐색기에 드라이브가 나타나지 않아도 정상입니다.
3. PC Chrome/Edge에서 [공개 USB 설정 페이지](https://growdai1y.github.io/coco-setup/)를 엽니다. Python이나 로컬 서버 설치가 필요하지 않습니다. 개발용 로컬 화면이 필요할 때만 저장소 루트에서 다음 명령을 사용합니다.

   ```powershell
   powershell -ExecutionPolicy Bypass -File mosaico_coco/tools/start-usb-setup.ps1
   ```

4. 공개 페이지 또는 개발용 localhost 페이지에서 진행합니다. 로컬 기본 주소는 `http://127.0.0.1:8790/`입니다. 공개 페이지 소스는 [coco-setup 저장소](https://github.com/growdai1y/coco-setup)에서 관리합니다. 로컬 서버는 정적 화면만 제공하며 OpenAI 요청을 중계하지 않습니다.
5. **USB로 Mosaico 연결**을 누릅니다. 브라우저가 보여주는 포트 선택 창에서 Mosaico의 **console/control** 포트를 선택합니다. COM 번호는 바뀔 수 있습니다. data 포트를 선택하면 시간이 초과되므로 다른 포트로 다시 연결합니다.
6. 자신의 OpenAI API 키를 복사하여 입력란에 붙여넣고 **기기에 저장**을 누릅니다. 앞뒤 공백은 제거하며, 내부 공백·줄바꿈은 거부합니다.
7. 저장 완료 메시지를 확인하고 **연결 해제**를 누릅니다. Coco 전원을 껐다 켭니다.
8. 다시 USB 연결 버튼을 눌러 **등록됨**이 표시되는지 확인합니다. 연결을 해제하고 USB를 분리합니다. 기존 Wi-Fi 설정으로 Coco를 사용합니다.

저장은 API 키의 유효성을 검사하는 OpenAI 요청을 보내지 않습니다. 실제 대화를 한 번 보내 인증 및 사용 가능 여부를 확인하세요. 키 교체도 같은 절차이며 기존 키를 화면으로 읽어오는 기능은 없습니다.

## 연결이 안 될 때

- 포트가 없음: 데이터 케이블인지, 애플리케이션 USB 포트인지, Coco가 실행 중인지 확인합니다.
- 접근 거부/포트 사용 중: Iris Workbench/Gateway, 시리얼 모니터, 다른 설정 탭의 연결을 해제합니다. 브라우저만 포트를 독점 사용합니다.
- 응답 시간 초과: 다른 Mosaico 포트를 선택합니다. 구버전 펌웨어라면 이 기능이 포함된 Coco를 설치합니다.
- Vibe Mode 안내: 기기에서 Coco 앱으로 전환합니다.
- 저장 중 분리: 성공으로 간주하지 말고 재연결합니다. 등록 여부는 키의 존재만 알려주므로 교체 결과가 불확실하면 사용자가 저장 버튼을 다시 눌러 원하는 키를 저장합니다. 자동 재전송은 없습니다.
- Wi-Fi 미설정: Vibe Mode에서 기존 Wi-Fi 설정을 먼저 완료합니다. 이 페이지는 API 키만 설정합니다.

## 개발 계약

- 기존 ESP-Iris 0.2 USB **control 포트 하나**를 사용합니다. `iris hello`, HELLO_ACK/AUTH_RESULT 후 bounded RPC를 전송합니다. shared SDK 소스 수정은 없습니다.
- service `0xc0c0`, method `0x10`: 빈 요청 → 키 등록 여부 1바이트(0/1).
- service `0xc0c0`, method `0x11`: 1..1024바이트 공백 없는 printable ASCII 키 → 성공 시 빈 응답. 실패는 표준 Iris RPC 오류입니다. 기존 method 1(텍스트), 2(음성)는 보존합니다.
- NVS partition `nvs`, namespace `coco`, key `openai_api_key`. 기존 UI 상태 `state`와 Wi-Fi 공용 설정은 건드리지 않습니다. NVS 쓰기, commit, reopen/readback 확인 후 성공을 응답합니다.
- 펌웨어의 빌드 설정에 키를 넣지 않습니다. 한 대화의 STT/Responses/TTS는 동일한 키 스냅샷을 사용합니다. 설정 화면은 키를 외부 서버/URL/로그/localStorage로 보내지 않습니다.
- NVS 암호화/물리 추출 방지를 보장하지 않습니다. 기존 펌웨어·빌드 산출물에 포함된 키는 새 빌드로 소급 삭제되지 않습니다.
- Web Serial의 보안 컨텍스트와 사용자 동작에 의한 포트 선택은 [MDN 문서](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API)를 따릅니다. OpenAI 인증 헤더는 [공식 API 문서](https://developers.openai.com/api/reference/overview/#authentication)의 Bearer 방식을 유지합니다.

## 테스트

저장소 루트에서 Node.js 24와 C11 호스트 컴파일러를 사용합니다.

```powershell
node --test mosaico_coco/setup/tests/*.test.mjs
gcc -std=c11 -Wall -Wextra -Werror -I mosaico_coco/tests/settings_stubs mosaico_coco/tests/test_settings.c mosaico_coco/main/coco_settings.c mosaico_coco/main/coco_settings_rpc.c -o mosaico_coco/build/test_settings.exe
& mosaico_coco/build/test_settings.exe
```

브라우저 스트림 모의 테스트와 fake NVS 테스트는 실제 USB 및 전원 재시작 증거를 대신하지 않습니다. 실제 기기에서 저장 → 전원 재시작 → 등록 상태 확인 → USB 분리 후 대화 순서로 검증합니다.

2026-12-08 검증: JavaScript17개 테스트, C 저장/RPC 테스트, ESP-IDF 빌드와 기기 설치 통과. 실제 USB에서 이 페이지의 JavaScript 프로토콜을 raw serial stream 어댑터로 실행해 저장 및 소프트웨어 재부팅 후 키 유지 확인. 저장한 키로 기기의 Responses와 음성 합성 성공. 브라우저의 실제 포트 선택창과 물리적 케이블 분리/전원 차단은 자동 검증하지 않았습니다.
