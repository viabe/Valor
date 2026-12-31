# 설정(6-4, 키 바꾸기 7-5, 화면·조준선 코드 8-5)

감도, 조준 방식, 조준선 모양, 키를 게임 안 설정 창에서 바꾸고 내 컴퓨터에 저장한다. 바꾸면 바로 적용되고 바로 저장된다.

## 1. 여는 방법

| 어디서 | 키 |
|---|---|
| 패키지 / `-game` 실행 | `Esc` 또는 `F10` |
| 에디터 PIE | `F10`(PIE에서 `Esc`는 플레이를 끝낸다) |
| 콘솔 | `ValorSettings` |

- 구매 메뉴가 열려 있으면 `Esc`는 상점부터 닫는다. 설정 창 위에서는 상점(`B`)이 열리지 않는다.
- 창이 열려 있는 동안은 커서가 보이고, 시점·사격·조준·스킬·관전 클릭이 멈춘다. 이동은 된다.
- 요원 선택·관전 중에도 열 수 있다. 그동안 아래 창(상점·요원 선택)은 그리지 않는다.

## 2. 항목

### 조작 탭

| 항목 | 값 | 기본 |
|---|---|---|
| SENSITIVITY | 발로란트와 같은 숫자. 1이면 마우스 1카운트에 0.07도. 막대는 0.05~5, `+/-`와 콘솔은 0.001~10 | 2.5(아래 4절) |
| SCOPED MULTIPLIER | 조준(ADS·저격 줌) 중 감도 배율. 1이면 줌 배율만큼 느려진다(밴달 0.8배, 오퍼레이터 1단 0.4배·2단 0.2배) | 1 |
| INVERT MOUSE | 위아래 반전 | 끔 |
| AIM DOWN SIGHTS | TOGGLE(누를 때마다 조준 ↔ 해제) / HOLD(누르는 동안만) | TOGGLE |
| SNIPER SCOPE | 저격총 줌. TOGGLE은 1단 → 2단(오퍼레이터) → 해제, HOLD는 누르는 동안 1단 | TOGGLE |
| AUTO RE-SCOPE | 쏘면 풀리는 저격총(오퍼레이터·마샬)을 다음 발 준비가 끝나면 다시 조준 | 끔 |

창 아래에 지금 감도로 360도 도는 마우스 거리(400/800/1600 DPI)를 보여 준다. 다른 게임 감도와 맞출 때 쓴다.

오른쪽 MINIMAP 열은 미니맵 설정 일곱 항목이다(Minimap.md 2절). 이 탭의 RESET TAB은 미니맵도 기본으로 돌린다.

### 조준선 탭

위에 미리보기(어두운 배경 / 밝은 배경, 게임과 같은 크기)가 있고, 그 왼쪽 위 `PRIMARY / ADS / SNIPER`로 고칠 조준선을 고른다(9-3). 미리보기도 그 칸을 보여 준다.

| 칸 | 내용 |
|---|---|
| PRIMARY | 기본 조준선(아래 표) |
| ADS | 맨 위 `ADS CROSSHAIR`: `SCOPE DOT`(조준경 점, 기본 = 이 프로젝트의 원래 모습) / `SAME AS PRIMARY`(조준 중에도 기본 조준선) / `CUSTOM`(조준 전용 조준선, 아래 항목이 이것을 고친다. 탄퍼짐 선도 기본과 같이 벌어진다) |
| SNIPER | 저격 조준경 가운데 점: 켬/끔, 색(견본 8개), 두께(0~4, 1 = 3픽셀), 투명도 |

| 묶음 | 항목 |
|---|---|
| GENERAL | 색(견본 8개: 흰색·초록·연두·노란 연두·노랑·하늘·분홍·빨강, 다른 색은 `ValorCrosshairColor`), 외곽선 켬/끔·투명도·두께, 가운데 점 켬/끔·투명도·두께 |
| INNER LINES / OUTER LINES | 보이기, 투명도, 길이, 두께, 간격, 움직이면 벌어짐(MOVEMENT ERROR), 쏘면 벌어짐(FIRING ERROR) |

- 길이·두께·간격은 1080p 기준 픽셀이고 해상도에 비례한다.
- 기본값은 설정이 생기기 전 HUD에 박혀 있던 값과 같다(처음 열어도 화면이 바뀌지 않는다).
- `SCOPE DOT`의 조준경 점은 기본 조준선 색을 쓴다. 저격 점은 SNIPER 칸의 색(기본 흰색)이다.
- `RESET TAB`은 지금 칸만 기본으로(ADS는 방식도 `SCOPE DOT`으로).
- 발로란트 조준선 코드(8-5): 아래 `COPY CODE`는 지금 조준선을 코드로 클립보드에, `PASTE CODE`는 클립보드의 코드로 조준선을 바꾼다. 버튼 옆에 지금 코드가 보인다(예: `0;P;c;1;o;1;d;1;z;3;0b;0;1b;0`). 발로란트에 그대로 붙여 넣을 수 있다.
  - 세 구역을 읽고 쓴다(9-3): `P` 기본, `A` 조준(머리에 `s;1`이 있을 때만 쓴다 → ADS = `CUSTOM`), `S` 저격 점(`c`·`u` 색, `d` 점, `s` 두께, `o` 투명도). 예: `0;s;1;P;c;1;A;c;5;0l;3;S;c;7;s;0.5`.
  - `s;1`이 없는 코드를 넣으면 ADS가 `CUSTOM`이었을 때만 `SAME AS PRIMARY`로 바꾼다(`SCOPE DOT`은 발로란트에 없는 이 프로젝트의 방식이라 그대로 둔다). 기본값과 같은 값은 코드에 없다(모두 기본이면 `0`).
  - 저격 점 기본값은 지금까지 화면과 같은 흰 점이다(발로란트 기본과 다를 수 있다).
  - 읽는 값: 색 견본(`c` 0~7)·사용자 색(`c;8;u;RRGGBBAA`), 외곽선 `h`·`t`·`o`, 가운데 점 `d`·`z`·`a`, 안쪽(`0`)·바깥(`1`) 선 `b` 보이기·`t` 두께·`l` 길이·`o` 간격·`a` 투명도·`m` 이동 오차·`f` 연사 오차. 없는 기능(연사 때 흐려짐, 세로 길이 따로 등)은 건너뛴다. 범위 밖 값은 자른다. 코드가 아니면 바꾸지 않고 이유를 보여 준다.
  - 규칙은 `Settings/ValorCrosshairCode.h`.

### 키 탭(7-5)

| 열 | 동작(기본 키) |
|---|---|
| MOVEMENT | 앞 W, 뒤 S, 왼쪽 A, 오른쪽 D, 걷기 Left Shift, 앉기 Left Ctrl, 점프 Space |
| COMBAT | 사격 LMB, 조준 RMB, 재장전 R, 줍기·사용 F, 주무기 1, 보조무기 2, 칼 3, 스파이크 4, 버리기 G, 다음 무기 휠 아래, 이전 무기 휠 위 |
| ABILITIES / INTERFACE | 스킬 C · Q · E(고유) · X(궁극기), 상점 B, 점수판 Tab, 핑 Z(7-4, Chat.md), 큰 지도 Caps Lock(누르고 있는 동안, Minimap.md) |

- 칸을 누르면 `PRESS A KEY`가 되고, 다음에 누른 키(키보드, 마우스 버튼, 휠 위·아래)가 묶인다. `Esc`는 취소다(창은 닫히지 않는다).
- 다른 동작이 쓰고 있는 키를 고르면 두 동작의 키가 서로 바뀐다(창 아래에 `JUMP = C   (ABILITY 1 MOVED TO SPACE)`). 키가 빠지는 동작이 없다.
- 묶을 수 없는 키: `Esc`·`F10`(설정 창, 고정), `~`(콘솔), `Enter`(채팅, 고정), 마우스 이동, 게임패드. 게임패드 매핑은 에셋 그대로다.
- 바꾸면 바로 적용된다(게임 중에도). 상점·스파이크·스킬 안내 글자도 지금 키를 보여 준다.
- 동작마다 키 칸 둘(9-2): 왼쪽 기본 키, 오른쪽 보조 키(기본은 없음). 둘 다 같은 동작을 한다(이동 보조 키도 원본 이동 줄을 그대로 베껴 방향이 같다). 키를 기다리는 중 Backspace는 그 칸을 비운다(Esc는 취소). 다른 칸이 쓰던 키를 고르면 그 칸은 이 칸의 예전 키를 받는다(보조 칸이 비어 있었으면 그 칸은 비게 된다). 콘솔: `ValorBindKey2 Jump J`, 비우기 `ValorBindKey2 Jump None`. 저장은 `KeyBindings=(Overrides=..., Secondary=...)`(보조는 묶은 것만).

### 화면 탭(VIDEO, 8-5)

| 묶음 | 항목 |
|---|---|
| DISPLAY | 창 모드(FULLSCREEN / BORDERLESS / WINDOWED), 해상도(DESKTOP 또는 모니터가 쓸 수 있는 해상도), 렌더 배율(50~100%, 9-4) |
| PERFORMANCE | 그래픽 품질(LOW / MEDIUM / HIGH / EPIC, 엔진 확장성 전체 단계), 프레임 제한(UNLIMITED, 30·60·120·144·165·240·360), VSYNC |
| DETAILS(9-4) | 항목별 품질 LOW~EPIC: 그림자, 텍스처, 효과, 후처리, 안티에일리어싱, 시야 거리(엔진 확장성 항목). 그래픽 품질을 바꾸면 모두 그 값으로 맞춰지고, 그 뒤 하나씩 바꾼다. 식생·셰이딩·반사·전역 조명은 그래픽 품질을 따른다 |

- 9-4 전 저장 파일에는 항목별 값이 없다(-1). 그러면 그래픽 품질을 따른다. 렌더 배율은 엔진 `ResolutionQuality`(r.ScreenPercentage)다.
- `[<]`·`[>]`로 고르면 바로 적용하고 저장한다. 해상도·창 모드는 그 값을 바꿨을 때만 창에 적용한다(BORDERLESS는 바탕 화면 크기).
- 엔진의 `UGameUserSettings`는 저장하지 않고 이 설정 구역(`Graphics=`)에 둔다. 한 번도 바꾸지 않았으면 켤 때 아무것도 적용하지 않는다(엔진 기본 그대로). 바꾼 적이 있으면 켤 때 적용하되, 명령줄에 창 크기·모드(`-ResX`·`-windowed` 등, 확인 도구)를 줬으면 창은 명령줄을 따른다.
- 데디 서버·`-nullrhi`(그리는 창 없음)는 적용하지 않는다. 규칙은 `Settings/ValorGraphicsSettings.h`.

### 소리 탭(AUDIO, 9-1)

| 항목 | 값 | 기본 |
|---|---|---|
| MASTER | 모든 소리. 엔진 오디오 장치의 전체 볼륨(`SetTransientPrimaryVolume`) | 100% |
| SOUND EFFECTS | 총소리·명중음 등 게임 효과음. `ValorAudio::Play2D/PlayAtLocation`이 볼륨을 곱한다 | 100% |
| VOICE | 요원 대사·안내 음성(지금은 음성 소리가 없다. 생기면 `EValorSoundCategory::Voice`로 낸다) | 100% |
| MUTE WHEN UNFOCUSED | 게임 창이 뒤로 가면 소리 끔(`FApp::SetUnfocusedVolumeMultiplier`) | 끔 |

- 바꾸면 바로 적용하고 저장한다(`Audio=`). 켤 때와 내 컨트롤러가 시작할 때(맵·PIE 창마다 오디오 장치가 새로 생길 수 있다) 다시 건다. 데디 서버·`-NoSound`는 오디오 장치가 없어 아무것도 안 한다. 규칙은 `Settings/ValorAudioSettings.h`.
- 새 게임 소리는 `UGameplayStatics::PlaySound*` 대신 `ValorAudio::`로 낸다(효과음 볼륨이 먹게).

`RESET TAB`은 보고 있는 탭만 기본값으로 되돌린다.

게임 중에는 오른쪽 위에 `LEAVE MATCH`가 있다(두 번 눌러 메뉴로, Menu.md).

## 3. 콘솔 명령(정확한 숫자)

| 명령 | 효과 |
|---|---|
| `ValorSens 0.4` | 감도 |
| `ValorScopedSens 1` | 조준 감도 배율 |
| `ValorCrosshairColor 00FF00` | 조준선 색(6자리 16진수, `#` 있어도 됨) |
| `ValorCrosshairImport 0;P;c;1;d;1` | 발로란트 조준선 코드로 조준선 바꾸기(8-5) |
| `ValorCrosshairExport` | 지금 조준선 코드를 콘솔에 쓰고 클립보드에 |
| `ValorSettings` | 설정 창 열기·닫기 |
| `ValorBindKey Jump V` | 키 바꾸기. 동작 이름은 `ValorKeys`가 보여 주는 이름, 키 이름은 엔진 키 이름(`SpaceBar`, `LeftMouseButton`, `ThumbMouseButton`, `MouseScrollUp`, `One`, `LeftAlt` …) |
| `ValorKeys` | 지금 키 목록 |
| `ValorResetKeys` | 모든 키를 기본으로 |
| `Valor.Input.RawMouseLook 0` | 예전 시점 경로로 되돌린다(비교용, 아래 4절). 기본 1 |

## 4. 마우스 시점이 바뀐 점

- 예전: 입력 매핑(IMC_Player)의 `IA_Look` 값으로 돌렸다. 에셋에 든 배율(0.07)과 엔진 배율(2.5)이 곱해져 1카운트에 0.175도였다. 이것은 발로란트 감도 2.5와 같다(도구로 잰 값).
- 지금: 컨트롤러가 이번 프레임 마우스 원시 이동량(카운트)을 읽어 `0.07도 × 감도`로 직접 돌린다(`AValorPlayerController::UpdateRotation`). 입력 매핑 값은 시점에 쓰지 않는다.
- 왜: 입력 매핑 값에는 에셋 배율과 엔진 배율이 섞여 "감도 1 = 몇 도"를 코드에서 알 수 없다. 원시 카운트를 쓰면 발로란트 감도를 그대로 옮겨 올 수 있고 프레임과도 무관하다.
- 기본 감도는 2.5로 두었다(예전과 같은 속도). 발로란트에서 쓰던 감도가 있으면 그 숫자를 넣으면 같은 거리로 돈다.
- 게임패드 오른쪽 스틱은 예전 경로 그대로다(같은 `IA_Look`에 묶여 있어서, 마우스가 움직이지 않은 프레임에만 그 값으로 돌린다). 감도 설정은 마우스에만 적용된다.
- 네트워크는 바뀌지 않았다. 회전 결과는 전과 같이 이동 요청으로 서버에 간다.

### 조준 감도

- 계산: `조준 중 감도 = 감도 × 조준 감도 배율 × 줌 비율`.
- 줌 비율은 `tan(줌 FOV/2) / tan(힙 FOV/2)`이다. 화면 중앙 근처에서 같은 마우스 거리가 같은 화면 거리를 움직이게 한다.
- 발로란트가 배율 1에서 이렇게 하는지는 공개 자료가 없어 추정이다. 조준이 너무 느리거나 빠르면 배율로 맞춘다.

## 5. 저장 위치

- 파일: `Saved/Config/WindowsEditor/GameUserSettings.ini`(에디터·`-game`). 패키지 빌드는 `Saved/Config/Windows/GameUserSettings.ini`.
- 구역: `[/Script/Valor.ValorUserSettings]`, 키는 `Controls=(...)`, `Crosshair=(...)`, `KeyBindings=(Overrides=((Action="Jump",Key="V")))`.
- 키는 기본에서 바뀐 동작만 쓴다. 손으로 고쳐 두 동작이 같은 키가 되면 앞 동작(표 순서)이 갖고 뒤 동작은 기본 키로, 기본 키도 쓰이고 있으면 키 없음(`-`)이 된다. 모르는 동작·키 이름은 무시한다.
- 해상도 등 엔진 설정 구역은 건드리지 않는다.
- 손으로 고친 값이 범위를 벗어나거나 깨져 있으면, 읽을 때 쓸 수 있는 값으로 돌린다.
- 에디터 PIE 창 여러 개는 같은 설정을 쓴다(한 컴퓨터의 한 파일).
- 복제하지 않는다. 내 컴퓨터에서만 쓰는 값이다.

## 6. 키 바꾸기가 입력에 닿는 방법

- 기본 입력은 BP가 정한 `IMC_Player` 에셋이다. 입력 라우터(`UValorInputRouterComponent`)가 에셋을 직접 올리지 않고, 컨트롤러 밑에 런타임 사본을 만들어 올린다.
- 사본은 에셋의 줄을 그대로 옮기되 "바꿀 수 있는 동작 + 그 동작의 기본 키"인 줄만 설정 키로 바꾼다. 그래서 이동 W/S/A/D의 축 바꾸기·부호 모디파이어와 게임패드·마우스 시점 줄은 그대로 남는다. 에셋에 기본 키 줄이 없으면 로그에 경고가 남고 그 동작은 키를 바꿀 수 없다.
- 무기 슬롯·스킬·상점 컨텍스트(코드로 만든 것)도 설정 키로 다시 만든다. 설정 창 `Esc`·`F10` 줄은 고정.
- 키가 바뀌면 설정이 알리고(`OnKeyBindingsChanged`), 지금 조종 중인 캐릭터의 라우터가 두 컨텍스트를 다시 만들고 매핑을 다시 계산하게 한다.
- 점수판은 입력 액션이 없어 HUD가 그 키가 눌려 있는지를 본다.
- 네트워크는 바뀌지 않았다. 키는 로컬 입력만 바꾸고, 서버는 전과 같은 요청을 받는다.

## 7. 확인 도구

| 도구 | 내용 |
|---|---|
| `Valor.Settings.KeyBindings` | 기본 키(겹침 없음·전부 묶을 수 있음), 묶을 수 없는 키, 서로 바꾸기, 저장값(바뀐 것만) ↔ 표, 깨진 저장값(모르는 동작, 없는 키, 겹침, 남의 기본 키, 비움). 보조 키(9-2): 묶기·남의 기본 키와 바꾸기·저장 ↔ 표·비우기·깨진 보조 키(겹침, Esc, 모르는 동작) |
| `Valor.Tools.KeyBindingFlow` | 데스매치 혼자. 런타임 사본 = 원본 줄 수(게임패드 줄 남음), 실제 Space 점프 → `ValorBindKey Jump V` 뒤 Space 안 됨·V 됨, `ValorBindKey2 Jump J` → 실제 J로 점프(보조 키), 칼 → N(3은 안 됨, N으로 칼), F10 KEYS 탭에서 칸 클릭 + K(재장전 = K), Esc 취소(창 유지), 보조 칸 클릭 + L·Backspace로 비움, 사격 → 휠 위(이전 무기와 바뀜), 탭 캡처(`Saved/KeyBindingFlow`), RESET TAB, Esc로 닫기. 끝나면 처음 키로 되돌린다 |
| `Valor.Settings.Rules` | 감도 → 도, 반전, 줌 비율(밴달 0.8·오퍼레이터 0.4), 막대 값 맞추기, 저장값 검사(NaN·범위), 기본 조준선 = 예전 HUD 값, 색 입력 |
| `Valor.Settings.CrosshairCode` | 조준선 코드: 기본 `0`, 점 조준선 읽기 → 다시 내보내면 같은 코드, 사용자 색·안쪽 선 값·다른 구역 무시, 범위 자르기·모르는 키, 잘못된 코드(빈 글, 0 아님, 값 없음, 숫자 아님, 색 아님)는 그대로 |
| `Valor.Settings.CrosshairProfiles` | 세 구역 코드 읽기 → 다시 쓰면 같은 코드, `s` 없으면 A 구역을 쓰지 않음, 저격 값 자르기·사용자 색, 설정에 넣을 때 조준 방식(DOT 유지 / CUSTOM / CUSTOM → PRIMARY), 설정 창 칸별 고칠 대상·초기화 |
| `Valor.Tools.CrosshairProfileFlow` | 데스매치 혼자. ADS 칸: `CUSTOM`·하늘·안쪽 길이 10(기본 조준선은 그대로, 코드 `0;s;1;A;c;5;0l;10`), SNIPER 칸: 빨강·1.5, 실제 우클릭 조준 → 화면에 조준 전용 조준선. 캡처 3장(`Saved/CrosshairProfileFlow`). 끝나면 처음대로 |
| `Valor.Settings.Graphics` | 선택지 넘기기(끝에서 멈춤, 목록에 없는 값), 저장값 검사, 명령줄 창 크기 우선, 표시 글, 항목별 품질(이전 파일은 전체 품질, 범위, 전체 품질이 모두 맞춤, 엔진 값, 다시 적용 판정) |
| `Valor.Tools.VideoSettingsFlow` | 데스매치 혼자. VIDEO 탭 클릭(품질 MEDIUM, 120 FPS, VSYNC, 그림자만 HIGH, 렌더 배율 90%) → 저장값·엔진 값(확장성 항목, 렌더 배율, `t.MaxFPS`, `r.VSync`)·저장 파일, 캡처. CROSSHAIR 탭 PASTE CODE(조준선이 바뀜, 캡처) → COPY CODE(같은 코드), 잘못된 코드는 그대로. 콘솔 가져오기·내보내기. VIDEO 탭 RESET TAB → 엔진도 기본. 창 모드·해상도는 누르지 않는다. 끝나면 설정·클립보드를 처음대로 (`Saved/VideoSettingsFlow`) |
| `Valor.Settings.Audio` | 볼륨 범위 자르기(NaN은 1), 분류별 볼륨, 창이 뒤에 있을 때 곱, 퍼센트 글자 |
| `Valor.Tools.AudioSettingsFlow` | 데스매치 혼자(소리 켬). AUDIO 탭 클릭(MASTER 95%, SOUND EFFECTS 90%, MUTE WHEN UNFOCUSED ON) → 저장값·저장 파일·`FApp` 곱 0, 캡처(`Saved/AudioSettingsFlow`). RESET TAB → 기본·곱 1. 끝나면 처음대로 |
| `Valor.Tools.SettingsFlow` | 데스매치 혼자. 예전 경로 속도 측정, 실제 마우스 입력 100카운트로 감도 0.5 = 3.5도(좌우·위·반전), 실제 우클릭으로 HOLD/TOGGLE, 조준 중 2.8도, 실제 F10으로 창 열기(커서·시점 멈춤·사격 막힘), 클릭 영역으로 값 바꾸기, 두 탭과 게임 조준선 캡처(`Saved/SettingsFlow`), 저장 파일 확인, 실제 Esc로 닫기. 끝나면 사용자 설정을 처음대로 되돌린다 |

실행:

```
UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=DM" -game -windowed -ResX=1280 -ResY=720 -ExecCmds="Automation RunTests Valor.Tools.SettingsFlow; Quit"
```

## 8. 나중에

- 설정 창과 미리보기는 캔버스로 그렸다(글자는 기본 폰트라 영어). 디자인 단계에서 UMG로 옮긴다. 설정 값 구조(`UValorUserSettings`)는 그대로 쓴다.
