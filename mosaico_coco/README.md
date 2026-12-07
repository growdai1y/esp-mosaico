# Mosaico Coco

`Coco`는 mosai**CO**와 **CO**dex에서 따온 이름입니다.

ESP-Mosaico의 480 × 480 화면에서 음성 또는 텍스트로 Coco에게 질문할 수 있습니다. 최대 8초까지 녹음하며, 0.25초 미만 입력은 건너뜁니다. 보드의 AI 버튼을 누른 채 말하고 손을 떼는 방법도 지원합니다.

## 네이티브 ESP32-S31 시뮬레이터

프로젝트 폴더에서 `tools/run-native-esp32sim.ps1`을 실행하면 `.env`를 읽는 로컬 게이트웨이와 Windows `esp32sim-s31.exe`의 Mosaico 보드가 시작됩니다. 시뮬레이터의 사각형 LCD가 나타나면 기기 화면에서 아래와 같이 조작합니다. [네이티브 시뮬레이터 화면](http://127.0.0.1:8800/run.html)

- **음성**은 화면 아래 절반을 누르고 말한 뒤, 손을 떼서 보냅니다. 화면 아래 안내가 녹음, 전송, 응답 대기, 재생 상태를 표시합니다. 네이티브 시뮬레이터에서 처음 마이크 권한을 요청하면 허용한 뒤, 아래를 다시 누르고 말합니다. 자동 검증에서만 `COCO_SIM_SAMPLE_WAV`로 샘플을 지정할 수 있습니다.
- **텍스트**는 화면 위 절반을 터치해 키보드를 열고, `Send`로 보냅니다. **한/영** 키로 두벌식 한글과 영어를 전환합니다. 답변은 Mochi 아래 말풍선에 표시됩니다.

Mochi는 녹음 중에 `listening`, 전송 중에 `focus`, 응답 대기 중에 `thinking` 표정을 재생합니다. OpenAI가 응답에 맞춰 30개 중 하나를 선택하면 LCD가 해당 표정을 재생합니다. 원본 GIF와 목록은 `artifacts/mochi`에 있습니다. 원본을 바꾼 뒤 `python tools/pack-mochi.py`로 펌웨어용 데이터를 갱신합니다. 변환에는 Pillow가 필요합니다.

음성과 텍스트 답변은 핵심만 한두 문장으로 전달합니다. 날씨와 시세에 필요한 조회는 게이트웨이에서 처리합니다.

## PC 게이트웨이 실행

Node.js 24와 [OpenAI API 키](https://platform.openai.com/api-keys)가 필요합니다. PC와 Mosaico를 같은 신뢰할 수 있는 로컬 네트워크에 연결합니다. 녹음과 기기 토큰은 로컬 HTTP로 PC에 전달되고, PC는 OpenAI에 TLS WebSocket으로 연결합니다. OpenAI API 키는 PC 환경변수에만 저장합니다.

```powershell
cd C:\dev\git\esp-mosaico\mosaico_coco
$env:OPENAI_API_KEY = '<OpenAI API 키>'
$env:COCO_DEVICE_TOKEN = [guid]::NewGuid().ToString('N')
$env:COCO_HOST = '<Mosaico에서 접속 가능한 PC의 IPv4 주소>'
node server.mjs
```

프로젝트의 `.env`에 설정을 보관하는 경우 `node --env-file=.env server.mjs`로 실행합니다. 기존 `OPEN_API_KEY` 이름도 지원합니다. `.env`는 Git에서 제외됩니다.

게이트웨이 기본 포트는 8787입니다. 필요한 경우 Windows 방화벽에서 해당 포트의 인바운드 연결을 사설 네트워크에 허용합니다. 기기 설정에도 동일한 `COCO_DEVICE_TOKEN` 값을 입력합니다. 기본 모델은 `gpt-realtime-2.1-mini`이며 `COCO_MODEL`로 바꿀 수 있습니다.

## 텍스트 요청

같은 PC에서 `http://127.0.0.1:8787/`을 열면 요청 문장만 입력해 답변을 받을 수 있습니다. LAN에서 웹 화면을 열 때는 기기 토큰도 입력합니다. 프로그램에서 호출할 때는 `POST /text`에 기기 토큰을 Bearer 인증으로 보내고, 본문과 응답에 `text/plain; charset=utf-8`을 사용합니다.

## 최신 정보 조회

현재 시각, 날짜, 요일은 게이트웨이가 실행 중인 PC의 시계를 사용합니다. 기본 시간대는 한국(`Asia/Seoul`)입니다. `COCO_TIME_ZONE`으로 기본 시간대를 바꾸거나 질문에 원하는 도시의 시간을 지정할 수 있습니다.

지역이 필요한 질문에서 장소를 생략하면 `.env`의 `COCO_DEFAULT_LOCATION`, `COCO_DEFAULT_CITY`, `COCO_DEFAULT_COUNTRY`를 사용합니다. 질문에 명시한 지역은 기본 위치보다 우선합니다.

일반 대화는 OpenAI Realtime API가 답합니다. 현재 날씨와 단기 예보는 [Open-Meteo](https://open-meteo.com/en/docs)에서 지역과 시간대에 맞춰 조회합니다. 현재 날씨 값은 기상 모델의 추정치입니다. 국내 주식의 최신가는 네이버 증권에서 조회하며 답변에 거래소와 시세 기준 시각을 함께 표시합니다. 한국거래소(KRX)를 기본으로 사용하고, 넥스트레이드를 지정하면 NXT 시세를 조회합니다. 그 밖의 시세, 뉴스, 환율, 일정은 OpenAI Responses API의 `web_search`로 조회합니다. 검색으로 가져온 시세는 지연될 수 있습니다. 검색 기본 모델은 `gpt-5.4-mini`이며 `COCO_SEARCH_MODEL`로 변경할 수 있습니다.

## OpenAI 처리 내역 확인

1. [OpenAI Platform Logs](https://platform.openai.com/logs)에서 Coco API 키가 속한 프로젝트를 선택합니다.
2. **Traces**에서 `Mosaico Coco`를 찾아 Realtime 질문, 도구 호출과 응답을 확인합니다.
3. **Responses** 로그에서는 검색에 사용한 질문과 `web_search_call` 결과를 확인합니다. 검색 요청의 `resp_…` ID는 게이트웨이 콘솔에도 표시됩니다. 검색 응답은 OpenAI의 일반 Responses 보존 설정으로 저장됩니다.

## 보드 설정과 실행

이 프로젝트는 ESP32-S31용 독립 펌웨어입니다. 플래시하면 보드의 부팅 앱이 Coco로 바뀝니다. ESP-IDF 6.2와 ESP-Mosaico BSP를 사용합니다. 기본 BSP 경로는 `C:\dev\esp-mosaico\esp-mosaico-bsp`이며 다른 위치에서는 빌드 전에 `MOSAICO_BSP_ROOT`에 경로를 지정합니다.

```powershell
cd C:\dev\git\esp-mosaico\mosaico_coco
. C:\dev\esp-mosaico\activate.ps1
idf.py menuconfig
idf.py build
idf.py -p COMx flash monitor
```

`menuconfig`의 **Mosaico Coco** 메뉴에서 **Wi-Fi SSID**, **Wi-Fi password**, **Voice gateway URL including /voice**, **Gateway device token**을 설정합니다. URL 형식은 `http://<PC IPv4>:8787/voice`입니다. `COMx`를 보드의 실제 포트로 바꿉니다. 보드의 AI 버튼도 누르는 동안 녹음합니다.

답변을 받은 뒤 음성 또는 텍스트로 “그럼 내일은?”처럼 이어서 물을 수 있습니다. 보드가 부팅할 때 공통 대화 ID를 만들고, 게이트웨이는 최근 질문과 답변을 최대 네 차례까지 텍스트로 기억합니다. 30분 동안 대화가 없거나 보드 또는 게이트웨이를 재시작하면 새 대화로 시작합니다.

게이트웨이는 `GET /health`로 상태를 확인할 수 있습니다. `POST /voice`는 기기 토큰을 Bearer 인증으로 받고, 입력과 출력에 24 kHz 모노 signed 16-bit little-endian PCM을 사용합니다. [OpenAI Realtime 음성 처리 문서](https://developers.openai.com/api/docs/guides/realtime-conversations)
