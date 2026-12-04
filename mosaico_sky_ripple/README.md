# 하늘결 (Sky Ripple)

ESP32-S31 Mosaico 보드용 Vibe Mode 앱이다. 480×480 화면에서 수면 96점의 파동과 입자 1,200개를 그린다. 물을 누르거나 끌거나 보드를 기울이면 수면이 반응한다. 선택한 국내 지역과 시각으로 해, 달, 별자리를 계산하고, 날씨와 바람에 따라 하늘과 수면의 연출을 바꾼다.

## 다른 PC에서 빌드하기

`mosaico_sky_ripple` 소스와 ESP32-S31용 ESP-IDF, 그리고 BSP와 utils가 포함된 [ESP-Mosaico Vibe Workspace](https://github.com/esp-mosaico/esp-mosaico-vibe)가 필요하다. 현재 `main`은 CMake와 컴포넌트 설정에서 Workspace 내 BSP와 ESP-Iris를 상대 경로로 참조한다. 상위 디렉터리는 바꿀 수 있다. 아래 폴더 사이의 상대 위치를 맞춘다.

```text
C:/dev/
  esp-mosaico-git/
    mosaico_sky_ripple/
  esp-mosaico/
    idf/
    vibe-workspace/
      submodule/
        esp-mosaico-bsp/
        esp-mosaico-utils/
    idf-tools/
```

- 이 저장소의 `main`에서 `mosaico_sky_ripple` 폴더 전체를 받는다. 소스, 화면 리소스, 파티션 테이블과 `sdkconfig*.defaults`가 들어 있다.
- Vibe Workspace에서 `git submodule update --init --recursive`를 실행한다. 현재 검증한 Workspace는 `1fbf0f7`, BSP는 `5f88b91`, utils는 `f58f4f9`다. ESP-Iris는 utils에 포함되어 있다.
- ESP-IDF 6.2의 `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe`를 사용하고, 대상은 `esp32s31`로 지정한다. ESP-IDF 도구를 설치하면 컴파일러, CMake, Ninja와 IDF용 Python 환경을 준비할 수 있다.
- UI 빌드는 ESP-GSP `1.5.1`과 GSPC `0.6.1`을 사용한다. 첫 구성에서 Component Registry와 GSPC 다운로드에 접근할 수 있어야 한다. 사내망에서 GSPC를 별도로 준비했다면 `GSPC_EXECUTABLE`에 실행 파일 경로를 지정한다. [Mosaico 앱 통합 가이드](https://github.com/esp-mosaico/esp-mosaico-utils/blob/main/mosaico-tools/docs/application-integration.md)

`build-*`, `managed_components`, `dependencies.lock`, `.codex-runs`는 로컬에서 생성된다. 새 PC에서는 SDK와 컴포넌트를 준비하고 새 빌드 디렉터리에서 시작한다.

### Vibe Mode 업데이트 파일 만들기

아래는 위 폴더 배치와 Python 3.12를 사용하는 PowerShell 예시다. ESP-Iris 패키징용 Python 환경은 최초 한 번 만든다.

```powershell
$app = 'C:/dev/esp-mosaico-git/mosaico_sky_ripple'
$sdk = 'C:/dev/esp-mosaico'
$irisTools = "$sdk/vibe-workspace/submodule/esp-mosaico-utils/ESP-Iris/components/esp_iris/tools"

py -3.12 -m venv "$sdk/iris-host"
$irisPython = "$sdk/iris-host/Scripts/python.exe"
& $irisPython -m pip install -r "$irisTools/requirements.lock"
```

새 ESP-IDF 체크아웃에는 최초 한 번 `git -C "$sdk/idf" submodule update --init --recursive`를 실행한 후, `IDF_TOOLS_PATH`를 지정하고 `& "$sdk/idf/install.ps1" esp32s31`로 도구를 설치한다. 아래 명령으로 펌웨어와 업데이트 패키지를 빌드한다. ESP-IDF 도구를 다른 위치에 설치했다면 `IDF_TOOLS_PATH`를 해당 경로로 바꾼다.

```powershell
$env:IDF_TOOLS_PATH = "$sdk/idf-tools"
$env:PYTHONUTF8 = '1'
. "$sdk/idf/export.ps1"
idf.py -C $app -B "$app/build-iris" -D IDF_TARGET=esp32s31 `
    -D "ESP_IRIS_PYTHON=$irisPython" system-update-bundle
```

펌웨어 프로젝트명은 `mosaico_sky_ripple`이다. 결과물은 `build-iris/mosaico_sky_ripple.bin`과 `build-iris/mosaico_sky_ripple-system-update.irisfw`다. Vibe Mode에서 앱을 올릴 때는 `.irisfw`를 사용한다. 이 패키지는 기존 Vibe Mode와 `sysmeta`의 Wi-Fi 설정을 유지한다. BIN만 빌드할 때는 `idf.py -C $app -B "$app/build-iris" -D IDF_TARGET=esp32s31 build`를 실행한다.

Windows의 ESP-IDF 6.2용 GCC 16.1.0에서 `bits/error_constants.h` 오류가 발생하면 현재 PowerShell 세션에 아래 헤더 경로를 지정한 뒤 빌드를 다시 실행한다.

```powershell
$toolchain = "$env:IDF_TOOLS_PATH/tools/riscv32-esp-elf/esp-16.1.0_20260609/riscv32-esp-elf"
$env:CPLUS_INCLUDE_PATH = "$toolchain/riscv32-esp-elf/include/c++/16.1.0/riscv32-esp-elf/rv32imafc_zicsr_zmmul_zaamo_zalrsc_zca_zcf/ilp32f/no-rtti"
```

## 시계와 하늘

실기기는 Vibe Mode에서 저장한 Wi-Fi 설정을 읽어 연결하고 SNTP로 한국 표준시를 맞춘다. 시작 시 동기화 화면을 최대 12초 표시한다. 시작할 때 동기화에 실패하면 2027년 1월 1일 오후 12시(KST)부터 시간이 흐른다. 이후 동기화가 성공하면 현재 시각으로 맞춘다. 왼쪽 위 시계는 시각을 표시한다.

화면 아래 슬라이더는 현재 시각 전후 12시간을 미리 보는 데 사용한다. 드래그한 뒤 손을 떼면 선택한 시각에 머물고, 슬라이더를 한 번 누르면 현재 시각으로 부드럽게 돌아온다. 하늘은 선택한 지역의 좌표와 표시 시각으로 계산한다. 해와 달은 각자의 출몰 시간에 따라 화면 왼쪽에서 떠서 오른쪽으로 지며, 지평선 부근에서는 수면 위로 서서히 드러난다. 해와 달의 빛은 수면에 반사된다. 별자리는 남쪽을 바라보는 평사 투영으로 그리며 낮에도 옅게 보인다. 별자리의 별이나 선을 약 0.65초 누르면 표시 설정이 열린다. 이름 표시 여부, 별 색과 크기, 선 색과 굵기를 변경할 수 있다. 초기화 후 적용하면 기존 별과 선 스타일로 돌아가고 이름은 숨겨진다. 이름 표시를 끄면 별자리를 짧게 눌러 이름을 잠시 표시할 수 있다. 이름이 보이는 동안 같은 별자리를 다시 누르거나, 이름 표시를 켠 상태에서 별자리나 이름을 누르면 확대 그림과 한글 이름, 짧은 설명이 나온다. 정보 화면을 누르면 닫힌다. 설명은 펌웨어에 내장되어 오프라인에서도 표시된다.

## 국내 지역과 날씨

- 오른쪽 위 날씨·지역 영역을 **짧게 누르면 지역 설정**이 열린다. 국내 시군구 이름으로 검색하거나 지도를 이동해 육지에 핀을 놓고 **적용**을 누른다. 날씨와 천체 계산에는 핀 좌표를 사용하며, 마지막으로 적용한 지역은 실기기의 NVS에 저장된다. [통계청 SGIS 기반 지도 데이터](https://github.com/statgarten/maps)
- 홈 오른쪽 위에는 지역, 날씨와 기온, 풍속과 풍향을 차례로 표시한다. 지역 변경이나 네트워크 복구 시 날씨를 갱신하고, 이후 15분마다 조회한다. 실시간 날씨를 가져올 수 없으면 지역만 표시하고 맑은 장면을 사용한다. [Open-Meteo](https://open-meteo.com/en/docs)
- 같은 영역을 **약 0.65초 누르면 날씨 설정**이 열린다. 날씨 28종, 기온 −40~45°C, 풍속 0~35m/s, 풍향 0~359°를 설정할 수 있다. 기온과 풍속 슬라이더는 0.5 단위다. **적용**을 누르면 홈에 `수동`이 표시되고, 기기에서 **실시간 날씨로 복귀**, ESP32Sim에서 **예시 날씨로 복귀**를 누르거나 앱을 다시 시작하면 기본 날씨로 돌아간다.
- 날씨에 따라 구름, 비와 수면 잔물결, 눈, 안개를 그린다. 바람은 강수의 이동과 수면에 영향을 준다. 시간 슬라이더로 하늘 시각을 바꿔도 날씨는 현재 표시 중인 날씨 값을 사용한다.

상업적으로 사용할 때는 이용 조건에 맞는 날씨 엔드포인트를 빌드 설정에서 지정한다. [Open-Meteo 이용 조건](https://open-meteo.com/en/terms)

## GSP PC 미리보기

ESP-IDF 환경을 활성화하고 한 번 구성해 관리 컴포넌트를 설치한 뒤 Vibe Workspace에서 미리보기를 실행한다. 프로젝트의 절대 경로를 넘기면 Workspace 안에 별도의 링크를 만들 필요가 없다.

```powershell
idf.py -C $app -B "$app/build-iris" -D IDF_TARGET=esp32s31 reconfigure
Set-Location "$sdk/vibe-workspace"
python .\mosaico.py project sim --project $app
```

Windows의 PC 미리보기에는 CMake와 C/C++ 컴파일러가 필요하다. PC 미리보기는 시스템 시각과 마우스 터치 입력을 사용한다. IMU와 LCD 성능은 실기기에서 측정한다.

## ESP32Sim 브라우저 미리보기

브라우저 미리보기에는 위에서 만든 `build-iris`의 플래시 이미지, Node.js 24, ESP32Sim의 웹 파일이 추가로 필요하다. [ESP32Sim `bb37b84c`](https://github.com/mikroverk/esp32sim/tree/bb37b84c4c6d49e644272846173d53dac0d0ca2e)를 체크아웃해 아래 패치를 적용한다. CO5300 패치는 QSPI 명령과 픽셀 데이터를 구분한다. 시계 패치는 가상 SNTP가 요청마다 PC의 현재 시각을 반환하게 한다.

ESP32Sim 소스 루트에서 `sh`를 사용할 수 있는 환경으로 아래 명령을 실행한다. 앱 경로는 위 배치 예시다.

```sh
git apply C:/dev/esp-mosaico-git/mosaico_sky_ripple/tools/esp32sim/co5300-quad-data.patch
git apply C:/dev/esp-mosaico-git/mosaico_sky_ripple/tools/esp32sim/ntp-wall-clock.patch
cargo test --locked -p esp32s31 --lib board::tests
sh tools/wasm-build.sh
sh tools/fetch-rom-elfs.sh web/wasm/fw
```

PowerShell에서 ESP32Sim의 `web` 파일을 프로젝트의 미리보기 디렉터리에 복사한다. 아래 예시의 `$sim`은 ESP32Sim을 체크아웃한 경로다. 이 리비전의 웹 화면은 Mosaico LCD에 원형 마스크를 적용하므로 복사본의 CSS를 바꿔 실제 보드처럼 정사각형으로 표시한다.

```powershell
$sim = 'C:/dev/esp32sim'
$site = "$app/.codex-runs/esp32sim/site"
New-Item -ItemType Directory -Force $site | Out-Null
Copy-Item "$sim/web/*" $site -Recurse -Force
$page = "$site/run.html"
$html = Get-Content -LiteralPath $page -Raw
$html = $html.Replace('#lcd.round { border-radius: 50% !important; }',
                      '#lcd.round { border-radius: 0 !important; }')
Set-Content -LiteralPath $page -Value $html -Encoding utf8

idf.py -C $app -B "$app/build-iris-sim" -D IDF_TARGET=esp32s31 -D MOSAICO_ESP32SIM_WEATHER=ON build
$env:MOSAICO_PYTHON = (Get-Command python).Source
node --use-env-proxy --use-system-ca "$app/tools/esp32sim/serve.mjs"
```

- [온라인 미리보기](http://127.0.0.1:3232/run.html?wasm&fw=mosaico_sky_ripple)
- [오프라인 미리보기](http://127.0.0.1:3232/run.html?wasm&fw=mosaico_sky_ripple_offline)

ESP32Sim 기본 웹 파일을 복사한 환경에서는 위 `run.html` 링크로 접속한다.

ESP32Sim 미리보기는 구름, 18.5°C, 서풍 3.2m/s를 예시 날씨로 표시하며 인터넷 연결 없이 동작한다. 온라인 미리보기는 가상 시간 기준 15초마다 시각을 동기화한다. 같은 브라우저의 온라인과 오프라인 미리보기는 마지막으로 적용한 지역을 공유하고 새로고침 시 복원한다. 보드에 설치할 파일은 위의 기본 설정으로 빌드한 `.irisfw`를 사용한다.
