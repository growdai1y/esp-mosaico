# 모찌 눈 표정 설계

상태: 사용자 제공 GIF 스타일을 반영한 구현 전 설계.

## 현재 기본 캐릭터: MOCHI

사용자 지정에 따라 현재 클라이언트의 기본 화면 자산은 [MOCHI](artifacts/mochi/)다. [자산 설정](asset_config.json)이 [MOCHI manifest](artifacts/mochi/manifest.json)를 지정한다. 아래 모아 30종 검토는 이전 자산 기록이며 현재 선택은 MOCHI가 우선한다. 음성의 모아(Moa) 이름과 음색은 화면 캐릭터 선택과 독립적이다.

MOCHI manifest의 30개 ID와 파일을 사용하고 각 항목의 mode를 따른다. loop는 반복, once는 한 번 재생 후 현재 처리 단계의 기본 표정으로 복귀, hold는 한 번 재생 후 마지막 프레임을 유지한다. hold도 새 표정·취소·TTL 만료·턴 종료보다 우선하지 않는다. GIF 자체 반복 설정보다 manifest mode가 우선한다. 동일 이벤트 재수신은 재생을 처음부터 시작하지 않고 TTL만 갱신한다. 아직 실행 코드가 없으므로 자산 선택 설정과 렌더링 규칙을 먼저 반영한 상태다.

## 최신 자산: 모아 30종

실제 구현 기준은 [모아 자산 폴더](artifacts/moa/)와 [manifest](artifacts/moa/manifest.json)의 30종이다. 이전 채팅 첨부본 검사와 아래 6종 대응은 초기 참고 기록이며 최신 자산을 대체하지 않는다.

30개 모두 GIF로 정상 디코딩했으며 저장된 모든 프레임을 시간순으로 펼쳐 확인했다. 모두 320×240, 총 2520ms, 무한 반복(loop=0)이다. 저장 프레임은 9~36개이며 동일 화면 병합으로 지속 시간이 70~1610ms까지 다르다. README의 36프레임/70ms는 생성 시 기준이며, 재생기는 실제 GIF 프레임별 duration을 사용해야 한다. [프레임별 검토 시트 및 메타데이터](artifacts/moa-review/metadata.json)를 참고한다.

| 자산 ID | 전체 프레임에서 확인한 표현 |
|---|---|
| idle | 기본 눈 유지 후 양쪽 눈을 감았다 뜸 |
| attention | 눈을 크게 뜨며 주목 |
| listening | 기본 눈의 작은 높이·위치 변화 |
| thinking | 눈 높이를 줄이며 시선을 좌우로 이동 |
| speaking | 양쪽 눈 높이가 반복 변화 |
| complete / happy / satisfied | 웃는 곡선 눈의 작은 위치·크기 변화 |
| encourage | 세로 눈의 크기·위치 변화 |
| excited | 웃는 눈이 크게 위아래로 움직임 |
| impressed | 세로 눈이 커졌다 돌아옴 |
| affection | 웃는 눈과 분홍 볼 표시 |
| curious | 양쪽 눈 높이를 달리하며 기울임 |
| pondering | 좌우 눈의 높이를 번갈아 변화 |
| focus | 작고 낮은 눈의 미세한 변화 |
| discovery / idea | 눈 확대와 별 반짝임 |
| planning | 눈 높이와 좌우 위치 변화 |
| question | 좌우 비대칭 눈을 기울임 |
| confused | 좌우 눈 크기·기울기가 교대로 변화 |
| worried / sad | 낮아진 눈이 안쪽/바깥쪽으로 기울어짐 |
| error | 안쪽을 향한 꺾인 눈이 작게 움직임 |
| help | 기울어진 눈과 별 반짝임 |
| sleepy | 양쪽 눈이 천천히 가늘어졌다 열림 |
| bored | 가늘고 낮은 눈이 미세하게 움직임 |
| confirm | 세로 눈이 함께 위아래로 움직임 |
| choice | 눈이 좌우로 이동 |
| thanks | 웃는 곡선 눈이 함께 위아래로 움직임 |
| goodbye | 한쪽 눈을 감는 윙크 |

클라이언트는 manifest의 ID로 자산을 찾는 구조를 기준으로 한다. 처리 단계는 idle/listening/thinking/speaking/complete/error에 대응하고, 답변 감정은 나머지 의미 ID로 선택할 수 있도록 설계한다. 현재 서버의 6개 expression enum만으로는 30종을 직접 지정할 수 없으므로, 실제 연결 구현 때 별도 자산 ID 필드와 허용 목록 검증을 추가해야 한다. 아직 이 확장은 구현되지 않았다. 알 수 없는 ID는 idle로 돌아간다. 같은 ID 반복 수신 시 재생 위치를 유지한다.

첨부 파일 검사 결과: 전달된 여섯 파일은 확장자가 .gif이지만 실제 시그니처와 디코딩 형식은 모두 PNG이며 각각 정지 프레임 1개다. 프레임 지속 시간과 반복 정보도 없다. 따라서 아래 감정 대응은 파일명과 정지 이미지에 근거한 제안이며, 원본 애니메이션의 깜빡임·시선·동작 타이밍을 확인한 결과가 아니다. 실제 다중 프레임 원본 확보 후 동작을 확정한다. 검사 수치는 [메타데이터](artifacts/gif-review/metadata.json)에 기록했다.

## 화면과 역할

검은 배경에 따뜻한 크림색 눈 두 개만 표시한다. 입·문자 이모지는 추가하지 않는다. 사용자가 제공한 여섯 GIF의 눈 모양, 깜빡임, 시선 움직임을 기준으로 한다. 정지 첫 프레임만으로 동작을 판단하지 않고 구현 시 전체 프레임과 재생 시간을 확인한다.

PC는 답변과 의미에 맞는 표정 정보를 선택한다. Mosaico는 로컬에 저장한 애니메이션을 재생한다. GIF나 프레임 좌표를 매번 네트워크로 보내지 않는다. 원본 GIF 직접 재생과 로컬 도형 애니메이션 중에서는 원본 느낌 재현이 우선이며, 보드의 디코더·메모리·프레임 시간 측정 후 저장 형식을 결정한다.

## 표정 대응

기존 서버의 expression enum을 유지한다. 아래 이름은 장치 내부 자산 이름이며 새로운 통신 enum이 아니다.

| PC expression | 장치 자산 | 제공한 GIF 기준 | 의미 |
|---|---|---|---|
| neutral | mochi_idle | 1. 미니멀 모찌 눈 깜빡임 | 기본·대기 |
| attentive | mochi_focus | 5. 집중하는 빛나는 눈 | 경청·집중 |
| curious | mochi_think | 4. 생각하는 모찌 눈 | 이해·생각 중 |
| warm | mochi_shy | 3. 부끄러운 눈 깜빡임 | 부드러운 답변·감사 |
| happy | mochi_discover | 2. 모찌 눈의 발견 | 반가움·발견·기쁜 답변 |
| concerned | mochi_confused | 6. 혼란스러운 눈 | 모호함·걱정·오류 |

warm과 부끄러움은 완전히 같은 의미가 아니므로 기본은 부드러운 움직임으로 적용하고, 별도의 shy 감정이 필요해지면 프로토콜을 확장한다.

## 이벤트 적용과 음성

기존 interaction의 stage, expression, animation, intensity, ttl_ms를 사용한다. expression은 눈 자산을 고르고 stage/animation은 동작의 강도와 속도를 조절한다. 음성을 말하는 동안에도 눈만 움직이며 입을 추가하지 않는다.

- listening: attentive. transcribing/thinking: curious. synthesizing: neutral.
- speaking: Codex 답변의 검증된 expression_hint를 적용한다. 정보가 없거나 알 수 없는 값이면 neutral.
- 동일 expression/animation 이벤트는 TTL만 갱신한다. 매초 재생을 처음으로 돌리지 않는다.
- 다른 표정으로 바뀔 때는 짧은 전환을 사용한다. 정확한 전환 시간은 실제 화면에서 정한다.
- audio.end는 수신 완료다. 실제 재생이 끝날 때까지 답변 표정을 유지하고 playback.finished 이후 neutral로 돌아간다.
- speaking 중에는 기존 TTL 갱신 이벤트로 유지한다. TTL 만료·취소·연결 종료는 기존 턴 수명 규칙을 따른다. 연결 종료 시 오디오를 중단한다.
- 이전 turn/session 이벤트는 버린다. 오류는 concerned로 표시하며 새 답변으로 오인할 행복 표정을 쓰지 않는다.

## 구현과 확인 범위

현재 클라이언트에는 실행 코드가 없다. 구현 시 GIF 전 프레임 확인 → 화면 크기에 맞춘 자산 변환 → 로컬 재생 → 실제 interaction 수신 → 음성 재생 동기화 순으로 검증한다. 원본 종횡비를 보존하고 검은 여백으로 화면에 맞춘다.

확인할 항목은 여섯 표정 대응, 동일 이벤트 반복 시 연속 재생, 알 수 없는 값의 기본 표정, TTL 만료, 오래된 턴 무시, 음성 종료·취소·연결 종료다. 장치 메모리 사용량과 오디오 재생 중 프레임 시간도 측정한다.

이 문서는 기존 [장치 설계](DESIGN.md)의 얼굴 모양 및 입 움직임 제안을 대체한다. 공통 메시지 형식은 [통신 규약](../docs/voice-interaction-design.md)을 따른다.
