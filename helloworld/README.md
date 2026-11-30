# Hello Mosaico!

![실행 중인 ESP-Mosaico 시뮬레이터를 10초간 캡처한 화면.](docs/mosaico-demo.gif)

[톱니바퀴 설정 화면 보기](docs/mosaico-settings.png)

ESP-Mosaico의 검은 화면 가운데에 파란 수면을 그리고, **Hello Leo!!**, **오늘도 행복한 하루!**, **잘 할 수 있어!** 세 문장이 물결 위에 떠 있는 애니메이션을 표시합니다. 오른쪽 위 태양의 햇살은 시계 방향으로 회전합니다.

## 이 PC의 개발 환경 (2026-11-30)

- 원본 저장소: `C:\dev\git\esp-mosaico` (commit `0b531b1b1ae1829a56d805a981f88f237327e2bc`)
- 이 폴더는 원본 저장소의 `helloworld`를 복사한 작업본입니다. Git 저장소와 자동 동기화되지 않습니다.
- 설치 루트: `C:\dev\esp-mosaico`
- ESP-IDF: release/v6.2, commit `2b10d1278a547f5dc92efbe516144b4ae85f80cb`
- ESP32-S31 GCC 16.1.0, CMake 4.0.3, Ninja 1.12.1, Microsoft C++ Build Tools 2022 및 Windows SDK 설치 완료
- GSP 컴포넌트 1.5.1, GSPC 요구 버전 0.6.1. 시뮬레이터 1.5.1의 `--capabilities` 실행 확인 완료
- Python 3.12 가상환경은 Codex 번들 Python을 기반으로 합니다. Codex 런타임 경로가 사라질 경우 Python 환경을 재생성해야 합니다.

PowerShell에서 이 폴더로 이동한 뒤 아래 명령을 사용합니다. 스크립트가 개발 환경을 자동으로 활성화합니다.

```powershell
.\build-firmware.ps1
.\run-gsp-preview.ps1
```

2026-11-30 검증 완료: 사용자가 Windows 앱 제어 설정을 변경한 뒤 ESP32-S31 펌웨어 빌드, 물리 검사 전체, GSP 480×480 렌더링 및 프레임 간 애니메이션 변화 검사를 통과했습니다. 펌웨어는 `build-gsp/mosaico_helloworld.bin`에 생성됩니다. 한글 글꼴 데이터가 포함된 펌웨어는 `partitions.csv`에서 정의한 4 MiB 앱 파티션을 사용합니다. 실제 보드 플래시와 하드웨어 검증은 수행하지 않았습니다.

웹 미리보기 기본 주소는 http://127.0.0.1:3222/ 입니다. 포트가 사용 중이면 실행 로그에 출력된 주소를 사용하세요. 이번 검증 화면은 `C:\dev\esp-mosaico\helloworld-live.png`, 검증 스크립트는 `C:\dev\esp-mosaico\verify-preview.py`에 있습니다.

설치 및 오류 로그: `C:\dev\esp-mosaico\*.log`. 기존의 문서만 남은 `managed_components`는 `C:\dev\esp-mosaico\backups\managed_components-docs`에 보관하고 공식 패키지를 복원했습니다.

## 코드를 읽는 순서

`main/app.hpp`에서 화면과 글을 준비합니다.

```cpp
Screen black_screen{Colors::Black};
Text message{
    "오늘도 행복한 하루!",
    Colors::White,
    Font{Fonts::NotoSansKR, FontSize{24}}
};
```

`main/app.cpp`에서 배경과 물 위의 글자를 준비합니다. 현재 물은 640~1,200개 입자를 사용하는 2차원 SPH 계열 근사 모델입니다. 글자를 잡아 옮기고 놓으면 중력과 부력을 다시 적용합니다. 오른쪽 아래 톱니바퀴로 설정을 엽니다.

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

애니메이션 영역의 빈 곳을 누르고 있으면 물 입자가 해당 위치로 모입니다. 누른 채 이동하면 모이는 위치도 따라갑니다. 터치를 놓으면 현재 속도를 유지하면서 중력과 기존 파도가 다시 적용되어 물이 쏟아집니다. 마우스로는 왼쪽 버튼을 누르고 이동하면 됩니다.

글자를 누르면 기존 글자 드래그가 우선합니다. 톱니바퀴와 설정 화면의 입력은 물을 끌어당기지 않습니다. 끌어당기는 동안에도 SPH 압력·점성·벽 충돌은 유지됩니다. 터치 위치는 물리 영역 안으로 제한합니다.

검증: 기존 물리 검사와 새 모으기·이동·놓기·모서리 안정성 검사 통과. 공식 GSP 입력 API로 누르기/이동/놓기를 주입한 결과, 물의 화면상 평균 높이가 약 340px → 109px → 346px로 변하는 것을 확인했습니다. ESP32-S31 펌웨어 빌드도 검증하며, 실제 보드 터치와 처리 성능은 별도 검증이 필요합니다.

## 세 문장의 충돌과 드래그

`main/app.hpp`의 세 문장을 각각 독립된 위치·속도·회전·부력으로 움직입니다. 글자의 실제 잉크 영역에 여백을 둔 사각형이 충돌 영역이며 화면에 테두리를 그리지는 않습니다. `main/water_physics.h`의 크기를 렌더링 생성기도 함께 읽어, 이미지와 물리 영역이 일치하게 합니다. 긴 문장은 화면에 들어오도록 가로 폭을 줄입니다.

회전 사각형의 네 축을 검사하는 SAT로 겹침을 판정하고 위치를 분리합니다. 접근하는 두 물체에는 반발계수 0.65의 충돌 충격을 적용합니다. 문장을 누르면 해당 문장만 드래그하며, 빠른 포인터 이동은 4픽셀 이하로 나눠 다른 문장을 뚫고 지나가지 않게 처리합니다. 벽과 다른 문장 사이에 막히면 드래그한 문장도 밀릴 수 있습니다. 손을 떼면 다시 중력과 부력이 적용됩니다.

세 문장 모두의 드래그·벽 충돌·겹침 해소·반발 검사와 기존 물리 검사를 통과했습니다. 공식 GSP 시뮬레이터에서 세 문장과 애니메이션을 확인했고 ESP32-S31 펌웨어 빌드를 완료했습니다. 글자의 마스크를 빌드 시 생성하고, 물과 같은 캔버스에 그려 문장 위치와 회전을 별도 명령으로 보내는 시간을 줄입니다. 실기기 터치와 성능은 별도 확인이 필요합니다.

## 입자 유체와 글자 부력

`main/water_physics.c`는 현재 설정된 수만큼 입자의 압력, 근접 압력, 점성, 중력과 충돌을 계산합니다. 공간 격자로 가까운 입자만 탐색하고, 짧은 거리에서는 지름에 가까운 최소 간격을 유지하도록 입자를 밀어냅니다. 벽에 접한 입자는 이웃을 안쪽으로 밀어 같은 위치에 쌓이지 않게 합니다. 계산은 1/120초 이하 간격으로 double-density relaxation을 적용합니다. 탄성 스프링은 사용하지 않습니다. 이는 화면용 2차원 유체 근사이며, 검증된 공학용 3차원 Navier–Stokes 해석기는 아닙니다.

참고: [Clavet, Beaudoin & Poulin, Particle-based Viscoelastic Fluid Simulation, SCA 2005](https://diglib.eg.org/items/7cad7994-b781-40ce-ad04-0bf61dc94279).

첫 번째 문장은 반쯤 잠겨 떠 있습니다. 문장 너비에 걸쳐 수면 높이를 샘플링하고 위아래 이동 속도를 제한해 짧은 물기둥에 튀지 않고 부드럽게 움직입니다. 두 번째 문장은 물속 중간을, 세 번째 문장은 바닥과 간격을 둔 물속 하단을 따라 움직입니다. 세 문장 모두 깊이에 관계없이 흰색으로 표시하고 물의 흐름을 따라 좌우로 움직입니다. 수면에 걸쳐 뜨는 문장은 물결과 함께 약 15도 이내에서 기울고, 나머지 두 문장은 수평에 가깝게 유지합니다. 충돌 영역은 현재 문구의 렌더링 너비를 기준으로 다시 계산합니다. 잠긴 면적에 비례하는 아르키메데스 부력과 수직 저항, 물 흐름에 따른 수평 저항, 회전 토크를 적용합니다. 수면은 바닥 물덩어리에 연결된 영역으로 추정하며, 공중의 물방울과 글자 자신이 밀어낸 공간을 수면으로 오인하지 않게 처리합니다. 수면 속도도 개별 입자의 침강 속도가 아닌 수면 높이 변화로 계산합니다.

글자와 입자의 겹침은 한 단계에서 최대 `70 * dt` 픽셀만 해소합니다. 한 번에 겹침을 전부 밀어내 속도가 폭증하는 것을 방지합니다. 드래그 중에도 물은 흐르며, 놓으면 글자의 속도를 0으로 두고 중력부터 다시 적용합니다. 글자와 물 입자는 화면 탱크 벽에서 반사됩니다.

## 화면과 성능

시작할 때 물은 화면 아래 약 3/5를 채웁니다. 첫 화면에는 물과 세 문장, 태양이 보이고 톱니바퀴는 오른쪽 아래에, 다시 시작 버튼은 같은 높이의 왼쪽 아래에 겹쳐 그립니다. 다시 시작 버튼을 누르고 있으면 가까운 물 입자부터 왼쪽과 오른쪽 아래로 끌립니다. 손을 떼면 두 모서리의 물이 위쪽과 화면 안쪽으로 퍼지고, 문장은 처음 위치로 이동합니다. 돌아가는 동안에는 문장끼리 지나갈 수 있고, 도착한 뒤 현재 설정으로 다시 움직입니다. 톱니바퀴를 누르고 항목을 선택해 값을 입력·적용합니다. 파도 강도는 0~20(기본값 10), 점성은 0~7(기본값 5), 입자 수는 640~1200 사이의 정수입니다. 입자 수의 기본값은 1,200개입니다. 세 문장은 화면 키보드에서 한글, 영문, 숫자와 기본 문장부호로 각각 편집할 수 있습니다. 문장마다 UTF-8 최대 63바이트를 입력할 수 있습니다. 기본 문구는 `main/app.hpp`에서 정의합니다.

ESP-Mosaico는 [공식 사양](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html)에 따라 320MHz 듀얼 코어와 PSRAM 16MB를 사용합니다. 현재 프로파일은 CPU 320MHz, SPIRAM 250MHz, 유체 코드 `-O3`, 공간 격자 탐색, 코어 1 물리 작업, PSRAM RGB565 렌더 버퍼를 사용합니다. 목표는 물리 약 60Hz, 화면 약 30Hz이며 실제 보드 처리량을 보장하는 수치는 아닙니다. 펌웨어는 5초 간격으로 계산 시간과 가용 PSRAM을 로그에 남깁니다. 실기기 최대 성능은 플래시 후 측정해야 하며, PC 벤치마크를 ESP 성능으로 해석하면 안 됩니다.

시뮬레이터는 `run-gsp-preview.ps1`로 PC 네이티브 백엔드와 함께 실행합니다. 장면만 단독으로 열면 물리가 실행되지 않습니다. 실행 중인 백엔드 EXE는 잠기므로 소스 재빌드 전에 기존 미리보기를 종료하세요. Python 생성 도구에는 `python -m pip install -r tools/requirements.txt`로 Pillow를 설치합니다.

검사:

```powershell
cmake --build build-preview/live-water --config Release --target water_physics_check
.\build-preview\live-water\checks\Release\water_physics_check.exe
```

입자 수 유지, 수치 안정성, 드래그와 해제, 네 벽 충돌, 바닥과 양쪽 벽의 입자 겹침 해소, 높은 파도 강도, 문장별 깊이와 수평 복귀를 검사합니다. 기본 강도 10에서 수면의 평균 높낮이 차이가 50픽셀을 넘는지도 검사합니다. 조파는 양쪽 160픽셀 구역에 완만한 수평 힘을 가해 물덩어리를 움직이고, 직접적인 상승 힘은 작게 유지합니다.
