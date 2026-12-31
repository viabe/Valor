# 미니맵

화면 왼쪽 위에 맵 그림을 놓고 나·아군·보이는 적·스파이크·연막·핑을 그린다. 모양과 설정은 발로란트 미니맵을 따른다.
캔버스(`AValorHUD`)가 그린다: `UI/ValorHUDMinimap.cpp`(그리기), `UI/ValorMinimap.*`(계산, 단위 테스트), `Settings/ValorMinimapSettings.*`(설정).

## 1. 화면

| 항목 | 내용 |
|---|---|
| 자리 | 왼쪽 위 정사각형. 1080p·크기 1.00에서 한 변 320픽셀, 가장자리 16픽셀. 어두운 반투명 뒤판 위에 맵 그림(투명도 0.85) |
| 나 | 노란 테두리 아이콘(조금 크게), 보는 방향 화살표, 시야 원뿔 |
| 아군 | 청록 테두리 아이콘, 화살표, 원뿔. 죽으면 회색 X |
| 적 | 빨간 테두리 아이콘. 나나 산 아군의 앞 60도 안에서 벽·연막에 안 가리면, 또는 정찰에 드러나면 보인다. 시야에서 사라지면 마지막 자리에 `?`로 2초 동안 흐려지며 남는다 |
| 아이콘 안 | 요원의 `MinimapIcon` 그림(동그랗게 자름). 비어 있으면 이름 첫 글자를 요원 색으로 |
| 스파이크 | 주황 마름모. 설치되면 모두에게(깜빡임), 떨어지면 공격 팀에게, 아군이 들고 있으면 그 아이콘 옆에 작게 |
| 연막 | 실제 반경 그대로의 회색 원, 테두리는 쓴 팀 색(우리 청록, 상대 빨강) |
| 핑 | 마름모 + 퍼지는 고리. 위치 핑은 노랑, 적 발견은 빨강, 위험은 주황. 음소거한 사람의 핑은 안 보인다 |
| 글자 | 사이트 글자(`AValorSpikeSite` 이름), 구역 이름(콜아웃), 미니맵 바로 아래에 지금 있는 구역 이름 |
| 숨김 | 요원 선택 창, 스킬 지도가 열려 있을 때. 맵 그림이 없는 레벨. 콘솔 `Valor.HUD.Minimap 0` |
| 큰 지도 | 지도 키(기본 Caps Lock, KEYS 탭 `MAP`)를 누르고 있는 동안 작은 미니맵 대신 화면 가운데에 맵 전체(화면 짧은 변의 0.76, 뒤 화면 어둡게, 글자 1.3배). 확대·ROTATE와 상관없이 고정: BASED ON SIDE면 우리 스폰이 아래, 아니면 그림 그대로. 아이콘·원뿔·적·스파이크·연막·핑은 작은 미니맵과 같다. 지금 있는 구역 이름은 숨긴다. 채팅·상점·설정 창·요원 선택 중에는 열리지 않는다 |

- 죽어서 관전 중이면 보고 있는 사람을 가운데에 둔다.
- 사격장 기록·항복 투표 패널은 미니맵 아래에 놓인다(`GetMinimapBottom`).
- 적 표시는 각 클라가 계산한다(모든 클라가 적 캐릭터를 이미 받고 있다). 화면 표시일 뿐 서버가 정보를 막지는 않는다.
- 스킬 지도(브림스톤 연막·궁극기)도 맵 그림이 있으면 그 그림을 펼친다. 없으면 예전처럼 위에서 한 번 찍는다.

## 2. 설정(설정 창 CONTROLS 탭 MINIMAP 열)

| 항목 | 값 | 기본 |
|---|---|---|
| ROTATE | ROTATE: 보는 방향이 늘 위, 나는 가운데 / FIXED: 지도가 돌지 않음 | ROTATE |
| FIXED ORIENTATION | BASED ON SIDE: 우리 스폰이 아래(90도 단위) / ALWAYS THE SAME: 그림 그대로 | BASED ON SIDE |
| KEEP PLAYER CENTERED | FIXED에서 나를 가운데에(끄면 맵 전체) | OFF |
| MINIMAP SIZE | 0.80 ~ 1.20 | 1.00 |
| MINIMAP ZOOM | 0.60 ~ 1.20. 가운데 보기는 그림 한 변의 0.5/확대, 맵 전체 보기는 1/확대 | 0.90 |
| MINIMAP VISION CONES | 시야 원뿔 | ON |
| SHOW MAP REGION NAMES | ALWAYS / NEVER | ALWAYS |

- RESET TAB은 조작과 미니맵을 함께 되돌린다. 바꾸면 바로 저장되고 다음 프레임부터 보인다(설정 창을 연 채로도 미니맵이 보인다).
- 기본값과 범위, 크기·색·원뿔 길이(52픽셀)·마지막 자리 시간(2초)은 발로란트를 기억으로 맞춘 추정이다. 숫자는 `ValorMinimapDraw`(그리기)와 `ValorMinimap`·`ValorMinimapRules`(계산)에 있다.

## 3. 맵 그림과 좌표

- 헤이븐 그림: `/Game/Valor/UI/Image/HavenMap`(1024×1024, 바깥은 투명).
- 월드 → 그림 좌표는 발로란트 API(`valorant-api.com/v1/maps`)의 Haven 숫자를 그대로 쓴다.
  - 그림 x = 월드 Y × 0.000075 + 1.09345, 그림 y = 월드 X × −0.000075 + 0.642728 (0~1, 왼쪽 위가 0,0).
  - 이 프로젝트의 `Haven_Map`은 원래 게임과 좌표가 같다: PlayerStart 두 개와 지점 A·C가 그림의 공격·수비 스폰, 노란 사이트 칸 위에 온다(`Valor.HUD.Minimap`이 확인).
- 구역 이름 21개도 같은 API의 콜아웃이다. 지금 있는 구역은 가장 가까운 콜아웃 점으로 정한다(발로란트는 구역 모양으로 정한다).

### 맵을 더하려면

`UI/ValorMinimap.cpp`의 `GetMaps()`에 한 줄을 더한다: 레벨 이름, 그림 경로, API의 xMultiplier·yMultiplier·xScalarToAdd·yScalarToAdd, 양 팀 스폰, 콜아웃.
레벨이 원래 게임과 좌표가 다르면(직접 만든 맵) 그림의 두 점과 월드의 두 점을 맞춰 네 숫자를 정한다.

## 4. 확인

| 이름 | 내용 |
|---|---|
| `Valor.HUD.Minimap` | 헤이븐 좌표(스폰·지점이 그림 위 맞는 칸에), ROTATE(나는 가운데, 보는 방향 위), FIXED(공격 90도·수비 270도, 우리 스폰 아래), 가운데 고정, 큰 지도(맵 전체, 확대 무시, 우리 스폰 아래), 자르기, 구역 이름, 설정 범위 |
| `Valor.Tools.MinimapFlow` | 헤이븐에서 봇 둘과: ROTATE → FIXED → 가운데 고정 → 크기·확대 최대 → 적이 시야에서 사라짐 → 2초 뒤 지워짐 → 지도 키를 누르면 큰 지도, 떼면 작은 미니맵 → 설정 창. 캡처 `Saved/MinimapFlow` |

```
UnrealEditor.exe Valor.uproject "/Game/ValorantContent/Maps/AuxiliaryZones/Haven_Map?game=Match?SelectTime=1?BuyTime=90"
  -game -windowed -ResX=1280 -ResY=720 -dx11 -ExecCmds="Automation RunTests Valor.Tools.MinimapFlow; Quit"
```

## 5. 나중에

- 요원 얼굴 아이콘 그림(`UValorAgentDefinition::MinimapIcon`에 넣으면 바로 보인다).
- 큰 지도를 누를 때마다 켜고 끄는 방식(지금은 누르고 있는 동안만).
- 아군 시야로 본 적을 서버가 정해 보내기(지금은 각 클라 계산).
