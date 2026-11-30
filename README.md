# ESP-Mosaico

ESP-Mosaico 실험 프로젝트 모음입니다.

## helloworld

[helloworld](helloworld/README.md)는 한글 인사말을 드래그해 물 위에 떨어뜨리는 입자 유체 데모입니다.

- 2,048개 입자의 압력·점성·중력과 글자의 부력 계산
- 빈 화면을 누르면 물 입자가 모이고, 이동하면 따라가며, 놓으면 중력으로 낙하
- 숫자 키패드로 파도 강도 입력, 점성 3단계 조절
- 480×480 화면, 하단 48픽셀 컨트롤
- PC 시뮬레이터와 ESP32-S31 펌웨어에서 같은 C 물리 코드 사용

현재 실행 스크립트는 개발 PC의 `C:\dev\esp-mosaico` 아래 ESP-IDF, Mosaico BSP 및 Python 도구 환경을 사용합니다. 환경 설정과 상세 실행 방법은 프로젝트 README를 참고하세요.

```powershell
cd C:\dev\git\esp-mosaico\helloworld
# 최초에는 펌웨어 빌드로 ESP-IDF 의존성을 준비합니다.
.\build-firmware.ps1
.\run-gsp-preview.ps1
```

빌드 결과, Python 캐시, 자동 설치되는 `managed_components`는 Git에서 제외합니다. 필요한 글꼴과 해당 라이선스는 프로젝트에 포함되어 있습니다.
