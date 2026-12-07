# ESP-Mosaico

ESP-Mosaico 실험 프로젝트 모음입니다.

## mosaico_coco

[mosaico_coco](mosaico_coco/README.md)는 AI 버튼을 누르고 말하면 OpenAI Realtime API로 요청을 처리하고 Mosaico 스피커로 답하는 음성 에이전트입니다.

## helloworld

[helloworld](helloworld/README.md)는 문장 세 개가 물 위에 떠서 서로 부딪히는 입자 유체 데모입니다. 프로젝트 README에서 동작 GIF를 볼 수 있습니다.

- 물 입자 640~1,200개와 각 문장의 부력·회전·충돌 계산
- 빈 화면을 누르면 물 입자가 모이고, 이동하면 따라가며, 놓으면 중력으로 낙하
- 톱니바퀴 설정에서 파도 강도, 점성, 입자 수, 문장 세 개 편집
- 480×480 애니메이션 화면과 오른쪽 아래 설정 버튼
- PC 시뮬레이터와 ESP32-S31 펌웨어에서 같은 C 물리 코드 사용

현재 실행 스크립트는 개발 PC의 `C:\dev\esp-mosaico` 아래 ESP-IDF, Mosaico BSP 및 Python 도구 환경을 사용합니다. 환경 설정과 상세 실행 방법은 프로젝트 README를 참고하세요.

```powershell
cd C:\dev\git\esp-mosaico\helloworld
# 최초에는 펌웨어 빌드로 ESP-IDF 의존성을 준비합니다.
.\build-firmware.ps1
.\run-gsp-preview.ps1
```

빌드 결과, Python 캐시, 자동 설치되는 `managed_components`는 Git에서 제외합니다. 필요한 글꼴과 해당 라이선스는 프로젝트에 포함되어 있습니다.
