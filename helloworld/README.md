# Hello Mosaico!

ESP-Mosaico의 검은 화면 가운데에 파란 수면을 그리고, **Hello 승재!!**가 처음부터 물결 위에 떠 있는 애니메이션을 표시합니다. 오른쪽 위 태양의 햇살은 시계 방향으로 회전합니다.

## 이 PC의 개발 환경 (2026-11-30)

- 원본 저장소: `C:\dev\git\esp-mosaico` (commit `0b531b1b1ae1829a56d805a981f88f237327e2bc`)
- 이 폴더는 원본 저장소의 `helloworld`를 복사한 작업본입니다. Git 저장소와 자동 동기화되지 않습니다.
- 설치 루트: `C:\dev\esp-mosaico`
- ESP-IDF: release/v6.2, commit `2b10d1278a547f5dc92efbe516144b4ae85f80cb`
- ESP32-S31 GCC 16.1.0, CMake 4.0.3, Ninja 1.12.1, Microsoft C++ Build Tools 2022 및 Windows SDK 설치 완료
- GSP 컴포넌트 1.5.1, GSPC 요구 버전 0.6.1. 시뮬레이터 1.5.1의 `--capabilities` 실행 확인 완료
- Python 3.12 가상환경은 Codex 번들 Python을 기반으로 합니다. Codex 런타임 경로가 사라질 경우 Python 환경을 재생성해야 합니다.

개발 도구 설치 후 `tools/activate.ps1`을 `C:\dev\esp-mosaico\activate.ps1`로 복사합니다. 이 파일은 설치 루트를 기준으로 ESP-IDF와 Python 환경을 활성화합니다. 필요한 디렉터리는 `esp-idf`, `esp-mosaico-bsp`, `esp-mosaico-utils`, `tools`, `venv`입니다.

PowerShell에서 이 폴더로 이동한 뒤 아래 명령을 사용합니다. 스크립트가 개발 환경을 자동으로 활성화합니다.

```powershell
.\build-firmware.ps1
.\run-gsp-preview.ps1
```

2026-11-30 검증 완료: 사용자가 Windows 앱 제어 설정을 변경한 뒤 ESP32-S31 펌웨어 빌드, 물리 검사 전체, GSP 480×480 렌더링 및 프레임 간 애니메이션 변화 검사를 통과했습니다. 펌웨어는 `build-gsp/mosaico_helloworld.bin`에 생성됩니다. 현재 앱 파티션 여유는 약 4%이므로 기능 추가 시 파티션 크기를 검토하세요. 실제 보드 플래시와 하드웨어 검증은 수행하지 않았습니다.

웹 미리보기 기본 주소는 http://127.0.0.1:3222/ 입니다. 포트가 사용 중이면 실행 로그에 출력된 주소를 사용하세요. 이번 검증 화면은 `C:\dev\esp-mosaico\helloworld-live.png`, 검증 스크립트는 `C:\dev\esp-mosaico\verify-preview.py`에 있습니다.

설치 및 오류 로그: `C:\dev\esp-mosaico\*.log`. 기존의 문서만 남은 `managed_components`는 `C:\dev\esp-mosaico\backups\managed_components-docs`에 보관하고 공식 패키지를 복원했습니다.

## 코드를 읽는 순서

`main/app.hpp`에서 화면과 글을 준비합니다.

```cpp
Screen black_screen{Colors::Black};
Text message{
    "Hello 승재!!",
    Colors::White,
    Font{Fonts::NotoSansKR, FontSize{24}}
};
```

`main/app.cpp`에서 배경과 물 위의 글자를 준비합니다. 현재 물은 2,048개 입자를 사용하는 2차원 SPH 계열 근사 모델입니다. 글자를 잡아 옮기고 놓으면 중력과 부력을 다시 적용합니다. 화면 아래 48픽셀의 작은 바에서 파도 숫자를 눌러 값을 입력하고, 점성은 세 단계로 조절합니다. 강도는 기본 5, 최솟값 0이며 퍼센트가 아닙니다.

```cpp
black_screen.draw_on(display);
water.float_on(display, message);
```

클래스 이름은 `PascalCase`, 함수·변수·파일 이름은 `snake_case`를 사용합니다.

## 하나의 화면, 두 실행 환경

`app.hpp`와 `app.cpp`가 화면의 원본입니다. 빌드할 때 `tools/scene_codegen`이 이 C++ 코드를 실행하여 GSP 장면을 생성합니다. 실제 보드 펌웨어와 공식 GSP 브라우저 미리보기는 각각 이 생성된 장면을 사용합니다. 화면을 바꾸려면 C++ 원본을 고치고 다시 빌드하거나 미리보기를 다시 실행하세요. 생성된 JSON을 직접 고칠 필요는 없습니다.

- `main/`: 앱의 화면 정의와 보드 시작 코드
- `components/`: 색, 화면, 글자, 글꼴과 위치를 나타내는 작은 클래스
- `ui/fonts/`: GSP가 사용하는 Noto Sans KR 글꼴과 라이선스
- `tools/`: C++ 화면을 GSP 장면으로 변환하는 빌드 도구
- `build-gsp/`, `build-preview/`: 자동 생성되는 펌웨어 및 미리보기 빌드 결과
- `managed_components/`: ESP-IDF가 관리하는 외부 라이브러리

GSP의 글꼴은 Noto Sans KR 24픽셀입니다. 한글과 영문을 함께 표시할 수 있습니다. 글꼴은 [Noto CJK 공식 저장소](https://github.com/notofonts/noto-cjk/tree/main/Sans/SubsetOTF/KR)에서 가져왔습니다. 글꼴의 SIL Open Font License는 `ui/fonts/NotoSansKR-LICENSE.txt`에 포함되어 있습니다. 글자 영역은 현재 높이가 40픽셀이므로 크기를 키울 때 영역도 함께 조정해야 합니다.

## 공식 브라우저 미리보기

PowerShell에서 프로젝트 폴더로 이동한 뒤 실행합니다.

```powershell
.\run-gsp-preview.ps1
```

출력되는 로컬 주소를 브라우저에서 열면 480×480 화면이 보입니다. 실행 중인 터미널에서 `Ctrl+C`를 누르면 미리보기가 종료됩니다. 이것은 GSP 화면 시뮬레이션이며 ESP32 칩 전체를 에뮬레이션하지 않습니다.

## 보드 펌웨어 빌드

이 PC의 ESP-IDF 6.2, Mosaico BSP, Visual Studio C++ Build Tools와 공식 ESP-GSP 도구를 사용합니다. C++ 화면 생성기는 PC 컴파일러로 실행되며, 펌웨어는 ESP32-S31용 컴파일러로 빌드됩니다.

```powershell
.\build-firmware.ps1
```

결과는 `build-gsp/`에 생성됩니다. `sdkconfig.defaults`는 새 빌드의 기본 설정입니다. 플래시는 보드의 현재 펌웨어를 덮어쓰므로 연결 포트와 기존 펌웨어를 확인한 다음 ESP-IDF의 `-B build-gsp`를 지정해 실행하세요.

```powershell
. 'C:\dev\esp-mosaico\activate.ps1'
idf.py --preview --no-configdep -B build-gsp -p COM3 flash monitor
```

`COM3`은 실제 포트로 바꾸고, 모니터는 `Ctrl + ]`로 종료합니다. ESP-IDF 6.2의 선택적 `configdep`은 공백이 있는 경로 문제로 끕니다. 실제 보드 화면은 별도로 검증해야 합니다.

## 터치로 물 모으기

애니메이션 영역의 빈 곳을 누르고 있으면 2,048개 물 입자가 해당 위치로 모입니다. 누른 채 이동하면 모이는 위치도 따라갑니다. 터치를 놓으면 현재 속도를 유지하면서 중력과 기존 파도가 다시 적용되어 물이 쏟아집니다. 마우스로는 왼쪽 버튼을 누르고 이동하면 됩니다.

글자를 누르면 기존 글자 드래그가 우선합니다. 하단 조절 바에서 시작한 터치와 숫자 키패드 입력은 물을 끌어당기지 않습니다. 끌어당기는 동안에도 SPH 압력·점성·벽 충돌은 유지됩니다. 터치 위치는 물리 영역 안으로 제한합니다.

검증: 기존 물리 검사와 새 모으기·이동·놓기·모서리 안정성 검사 통과. 공식 GSP 입력 API로 누르기/이동/놓기를 주입한 결과, 물의 화면상 평균 높이가 약 340px → 109px → 346px로 변하는 것을 확인했습니다. ESP32-S31 펌웨어 빌드도 통과했으며, 실제 보드 터치와 처리 성능은 별도 검증이 필요합니다.

## 입자 유체와 글자 부력

`main/water_physics.c`는 2,048개 입자의 압력, 근접 압력, 점성, 중력과 충돌을 계산합니다. 공간 격자로 가까운 입자만 탐색하고, 1/120초 이하 간격으로 double-density relaxation을 적용합니다. 탄성 스프링은 사용하지 않습니다. 이는 화면용 2차원 유체 근사이며, 검증된 공학용 3차원 Navier–Stokes 해석기는 아닙니다.

참고: [Clavet, Beaudoin & Poulin, Particle-based Viscoelastic Fluid Simulation, SCA 2005](https://diglib.eg.org/items/7cad7994-b781-40ce-ad04-0bf61dc94279).

글자는 물의 45% 밀도를 가정한 130×24 영역입니다. 잠긴 면적에 비례하는 아르키메데스 부력과 수직 저항, 물 흐름에 따른 수평 저항, 회전 토크를 적용합니다. 수면은 바닥 물덩어리에 연결된 영역으로 추정하며, 공중의 물방울과 글자 자신이 밀어낸 공간을 수면으로 오인하지 않게 처리합니다. 수면 속도도 개별 입자의 침강 속도가 아닌 수면 높이 변화로 계산합니다.

글자와 입자의 겹침은 한 단계에서 최대 `70 * dt` 픽셀만 해소합니다. 한 번에 겹침을 전부 밀어내 속도가 폭증하는 것을 방지합니다. 드래그 중에도 물은 흐르며, 놓으면 글자의 속도를 0으로 두고 중력부터 다시 적용합니다. 글자와 물 입자는 화면 탱크 벽에서 반사됩니다.

## 화면과 성능

컨트롤은 하단 48픽셀, 애니메이션은 480×432로 화면 높이의 90%입니다. 파도 숫자 입력, 점성 낮음·보통·높음 두 항목만 조절합니다. 숫자 입력란을 누르면 큰 숫자 키패드가 열립니다. 첫 숫자를 누르면 기존 값이 교체되고, 적용하면 강도가 반영됩니다. 닫기는 입력을 취소합니다. 지움으로 수정할 수 있으며, 빈 입력과 정수 범위 초과는 적용되지 않습니다. 숫자는 0~2147483647 범위이며 퍼센트가 아닙니다. 원본 문구와 글꼴은 `main/app.hpp`, UI 배치는 `tools/render_water.py`, 렌더링과 스레드는 `main/water_ui.c`에서 수정합니다.

ESP-Mosaico는 [공식 사양](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html)에 따라 320MHz 듀얼 코어와 PSRAM 16MB를 사용합니다. 현재 프로파일은 CPU 320MHz, SPIRAM 250MHz, 유체 코드 `-O3`, 공간 격자 탐색, 코어 1 물리 작업, PSRAM RGB565 렌더 버퍼를 사용합니다. 목표는 물리 약 60Hz, 화면 약 30Hz이며 실제 보드 처리량을 보장하는 수치는 아닙니다. 펌웨어는 5초 간격으로 계산 시간과 가용 PSRAM을 로그에 남깁니다. 실기기 최대 성능은 플래시 후 측정해야 하며, PC 벤치마크를 ESP 성능으로 해석하면 안 됩니다.

시뮬레이터는 `run-gsp-preview.ps1`로 PC 네이티브 백엔드와 함께 실행합니다. 장면만 단독으로 열면 물리가 실행되지 않습니다. 실행 중인 백엔드 EXE는 잠기므로 소스 재빌드 전에 기존 미리보기를 종료하세요. Python 생성 도구에는 `python -m pip install -r tools/requirements.txt`로 Pillow를 설치합니다.

검사:

```powershell
cmake --build build-preview/live-water --config Release --target water_physics_check
.\build-preview\live-water\checks\Release\water_physics_check.exe
```

입자 수 유지, 수치 안정성, 드래그와 해제, 네 벽 충돌, 높은 강도, 잔잔한 물에서의 부분 잠김을 검사합니다. 기본 강도 5에서 수면의 평균 높낮이 차이가 50픽셀을 넘는지도 검사합니다. 조파는 양쪽 160픽셀 구역에 완만한 수평 힘을 가해 물덩어리를 움직이고, 직접적인 상승 힘은 작게 유지합니다.
