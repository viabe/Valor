# 화면 위젯(UMG): 시작 화면과 인게임 HUD

값은 C++이 넣고, 모양(배치·색·글꼴·그림·애니메이션)은 위젯 블루프린트가 정한다. 블루프린트는 `Content/Valor/UI`에 있다.

| 블루프린트 | C++ 부모 | 내용 |
|---|---|---|
| `WBP_ValorMainMenu` | `UValorMainMenuWidget` | 시작 화면 |
| `WBP_ValorHUD` | `UValorHUDWidget` | 점수·시간, 체력·크레딧, 스킬, 무기·탄약, 킬피드 |
| `WBP_ValorAbilitySlot` | `UValorAbilitySlotWidget` | 스킬 한 칸(HUD에 네 개) |
| `WBP_ValorWeaponSlot` | `UValorWeaponSlotWidget` | 무기 한 칸(HUD에 세 개) |
| `WBP_ValorKillFeedRow` | `UValorKillFeedRowWidget` | 킬피드 한 줄(처치마다 만든다) |

조준선·조준경·상점·점수판·요원 선택·설정·채팅·스파이크 안내는 아직 캔버스(`AValorHUD`)가 그린다.

## 1. 에디터에서 고칠 때

- **위젯 이름은 바꾸지 않는다.** C++이 이름으로 찾는다(3절). 이름이 다르면 그 값만 안 나오고 오류는 없다. 테스트 `Valor.HUD.WidgetNames`가 빠진 이름을 경고로 알려 준다.
- 위치·크기·색·글꼴·그림은 자유롭게 바꾼다. 새 위젯을 더해도 된다.
- 필요 없는 위젯은 지워도 된다.
- 블루프린트에서 칠한 색이 평상시 색이다. 상태에 따라 바뀌는 색은 Class Defaults의 `Valor|Colors`에 있다(체력이 적을 때 `Warning Color`, 내 처치 줄 `My Kill Color` 등).
- 숨기고 보이는 것은 C++이 정한다. 묶음(`MatchGroup`, `CombatGroup`, `KillFeedBox`)의 Visibility를 바꿔도 실행하면 덮어쓴다.

자주 하는 일:

| 할 일 | 방법 |
|---|---|
| 시작 화면 배경 그림 | `WBP_ValorMainMenu`의 `BackgroundImage` → Brush의 Image에 텍스처, Color and Opacity를 흰색(알파 1)으로 |
| 스킬 아이콘 | `WBP_ValorHUD` Class Defaults → `Valor|Icons` → `Ability Icons`에 요원 클래스와 텍스처 네 장 |
| 글꼴 | 글꼴 파일을 콘텐츠로 가져와 각 글자의 Font에 지정(지금은 엔진 Roboto, 한글은 엔진 대체 글꼴) |
| 애니메이션 | 위젯 애니메이션을 만들고 이벤트에서 재생: `OnHealthChanged`, `OnMagazineChanged`, `OnScoreChanged`, `OnReadyChanged`, `OnHeldChanged`, `OnRowShown`, `OnConnectingChanged` 등 |
| 예전 캔버스 화면과 비교 | 콘솔 `Valor.HUD.UMG 0` / `1` |

처음 상태로 되돌리려면 에디터를 닫고 다시 만든다. `-overwrite`를 빼면 없는 것만 만든다(고친 블루프린트는 그대로).

```
UnrealEditor-Cmd.exe "<경로>/Valor.uproject" -run=ValorGenerateWidgets -overwrite -unattended -nopause
```

## 2. 시작 화면의 버튼

| 버튼 | 동작 |
|---|---|
| `PlayButton` 플레이 | 저장된 주소가 다른 서버면 그 서버로 참가. 이 PC 주소면 떠 있는 서버(7777)로, 없으면 로컬 데디 서버를 띄우고 들어간다 |
| `RecordButton` `AgentsButton` `ArmoryButton` `StoreButton` | 아직 없는 화면. 늘 비활성(C++이 끈다) |
| `ServerButton` 서버 | 기존 서버 화면(이름·주소·LAN 목록·로컬 서버 모드). `BACK`이나 Esc로 돌아온다 |
| `SettingsButton` 설정 / `QuitButton` 종료 | 설정 창 / 게임 끄기 |
| `StatusButton` | 접속 중에는 취소, 실패했으면 확인 |

- **에디터 PIE**: PIE 창은 이미 경기 서버에 붙어 열리므로 서버를 따로 띄우지 않고, 경기 위에 시작 화면을 먼저 띄운다.
  - 플레이를 누르면 화면만 걷힌다(저장된 주소는 보지 않는다). 창이 여럿이면 모두 눌러야 1초 뒤 요원 선택으로 넘어간다.
  - 그동안 경기 모드가 시작을 미루고(`AValorMatchGameMode::UpdateStartScreenHold`), 게임 입력은 막힌다. PIE가 아닌 서버는 이 알림을 무시한다.
  - 끄기: 콘솔 `Valor.PIE.StartScreen 0`(다음 PIE부터 바로 경기). 늘 끄려면 `DefaultEngine.ini`의 `[ConsoleVariables]`에 `Valor.PIE.StartScreen=0`.
- 플레이가 띄우는 서버의 모드는 서버 화면에서 고른 것(처음은 MATCH)이다.
- 잠긴 버튼을 열려면 `UValorMainMenuWidget::NativeOnInitialized`의 잠금 목록에서 빼고 클릭 함수를 붙인다.

## 3. 위젯 이름

`WBP_ValorHUD`

| 묶음 | 이름 |
|---|---|
| 위 가운데 | `MatchGroup` `ScoreGroup` `AllyScoreText` `EnemyScoreText` `TimerText` `PhaseText` `LobbyText` `RecordText` |
| 체력·크레딧 | `CombatGroup` `HealthText` `HealthBar` `ShieldGroup` `ShieldText` `ShieldBar` `CreditsGroup` `CreditsText` |
| 무기 | `AmmoGroup` `MagazineText` `MagazineBar` `ReserveText` `WeaponNameText` `WeaponStatusText` `PrimarySlot` `SecondarySlot` `MeleeSlot` |
| 스킬 | `AbilityGroup` `Ability1Slot`(C) `Ability2Slot`(Q) `SignatureSlot`(E) `UltimateSlot`(X) |
| 킬피드 | `KillFeedBox` |

- 스킬 칸: `KeyText` `NameText` `AmountText` `IconImage` `HeldFrame` `RechargeBar`
- 무기 칸: `KeyText` `NameText` `ActiveMark` `EquipBar`
- 킬피드 줄: `RowBackground` `KillerText` `WeaponText` `VictimText`
- 시작 화면: 2절의 버튼, `PlayerNameText` `StatusPanel` `StatusText` `StatusButtonText`

## 4. 구조

- `UI/ValorHUDView`: 게임 상태를 읽어 화면 값(`FValorHUDView`)을 만든다. 위젯 없이 단위 테스트한다. 캔버스와 위젯이 같은 글자 함수(`ValorHUDText`)를 쓴다.
- `UI/ValorHUDWidget`, `UI/ValorMainMenuWidget`: 값을 받아 지난 값과 다른 것만 화면에 쓴다. 스스로 Tick하지 않는다.
- `UI/ValorHUDWidgetHost.cpp`: `AValorHUD`가 위젯을 올리고 매 프레임 값을 넘긴다. 블루프린트가 없으면 캔버스로 그린다.
- 위젯은 캔버스보다 위에 그려진다. 겹치는 창이 열리면 `ValorHUDViews::ApplyVisibility`가 숨긴다.

| 상태 | 점수·시간 | 체력·탄약·스킬 | 킬피드 |
|---|---|---|---|
| 플레이 중 | 보임 | 보임 | 보임 |
| 사망·관전 | 보임 | 숨김 | 보임 |
| 상점, 점수판 | 보임 | 숨김 | 숨김 |
| 스킬 지도 | 숨김 | 보임 | 보임 |
| 요원 선택, 설정 | 숨김 | 숨김 | 숨김 |

- 섬광을 맞아도 HUD는 보인다(섬광은 캔버스라 위젯 아래에 깔린다). 화면의 장면은 그대로 가려진다.
- 네트워크: 이 화면에 복제된 값과 소유 클라의 예측 탄약을 읽기만 한다. 데디 서버에는 HUD가 없다.
- 배율: `DefaultEngine.ini`의 `UIScaleCurve`(1080p = 1.0, 720p = 0.78). 패키징: `DefaultGame.ini`가 `/Game/Valor/UI`를 항상 쿠킹한다.

## 5. 확인

| 이름 | 내용 |
|---|---|
| `Valor.HUD.ViewRules` | 글자·재충전 진행도·숨김 규칙 |
| `Valor.HUD.WidgetNames` | 블루프린트의 부모와 위젯 이름 |
| `Valor.Session.Rules` | 플레이 버튼이 갈 곳 |
| `Valor.Tools.HudWidget` | 실제 경기에서 위젯 글자 = 게임 상태, 창별 숨김, 킬피드(캡처 `Saved/HudWidget`) |
| `Valor.Tools.PieStart` | 진짜 에디터 PIE(리슨 1인, 데디 2인, 끔): 시작 화면이 먼저 나오고 플레이로 경기 시작(캡처 `Saved/PieStart`) |
| `Valor.Tools.MenuFlow` | 실제 마우스로 플레이·서버·설정, 잠긴 버튼(캡처 `Saved/MenuFlow`) |

## 6. 나중에

- 상점, 점수판, 라운드 결과, 요원 선택, 맵 로딩 화면(미니맵은 캔버스로 있다: Minimap.md)
- 전적·요원·무기고·상점 화면
