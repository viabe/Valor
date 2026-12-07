# 연습용 봇 (6-6)

혼자 연습하거나 혼자 기능을 확인할 때 쓰는 봇이다. 움직이고, 적을 보면 반응해서 쏘고, 구매 단계에 총과 실드를 산다.
봇은 서버에만 있고(컨트롤러는 복제되지 않음), 클라에는 보통 캐릭터처럼 보인다. 데디 서버에서도 똑같이 돈다.

## 쓰는 법 (경기 모드 `?game=Match`, ` 키 콘솔)

| 명령 | 효과 |
|---|---|
| `ValorAddBot B` | B팀에 봇 1명(생략하면 인원이 적은 팀). 대기·구매 단계면 바로 나오고, 아니면 다음 라운드 |
| `ValorBotMode Fight` | 모든 봇(지금 있는 봇 + 앞으로 넣을 봇)의 행동 |
| `ValorBotSkill Hard` | 모든 봇의 실력 |

서버를 띄울 때 URL로 정할 수도 있다: `?BotMode=Fight?BotSkill=Hard`.

예) 혼자 1:1 연습: `ValorBotMode Fight` → `ValorBotSkill Normal` → `ValorAddBot B`.
예) 어시스트·점수판을 혼자 확인: `ValorBotMode Fight` → `ValorAddBot A`(아군) → `ValorAddBot B` 두세 번.

### 행동

| 행동 | 하는 일 |
|---|---|
| `Idle`(기본) | 가만히 서 있는다. 쏘지도 사지도 않는다(예전 허수아비. 자동 확인 도구들이 이것을 쓴다) |
| `Strafe` | 제자리 좌우 무빙(ADAD, 가끔 멈춤)만. 쏘지 않는다. 움직이는 표적 조준 연습 |
| `Fight` | 스폰 자리 근처에서 무빙하다가 보이는 적에게 반응해 쏜다(사격장·데스매치 봇) |
| `Hunt` | 교전 단계가 되면 가장 가까운 적 쪽으로 걸어가고, 15m 안에서 보이면 그 자리에서 싸운다 |

### 실력 (추정값, 발로란트 봇 수치는 공개되지 않음)

| | Easy | Normal | Hard |
|---|---|---|---|
| 반응 시간(처음 보고 첫 발까지) | 0.55초 | 0.35초 | 0.22초 |
| 처음 조준 오차 → 반감기 | 6° → 0.35초 | 4° → 0.22초 | 2.5° → 0.14초 |
| 남는 손떨림 | 1.2° | 0.6° | 0.25° |
| 최대 회전 속도 | 220°/초 | 400°/초 | 720°/초 |
| 머리 노릴 확률 | 15% | 35% | 60% |
| 연사 한 번(15m 기준, 10m 안 +2발, 25m 밖 2발) / 쉬는 시간 | 3발 / 0.45초 | 4발 / 0.32초 | 5발 / 0.25초 |

## 어떻게 움직이나

- **시야**: 정면 반각 60°, 60m 안, 벽(Visibility 채널)과 연막에 가리지 않을 때만 본다. 머리나 몸통 중 하나만 보여도 본다.
  연막 규칙은 섬광·정찰과 같다(선이 연막 구를 지나가면 가림, 연막 안에 있으면 가까운 것은 보임).
- **맞으면 돌아본다**: 체력+실드가 줄면 2초 동안 시야각 없이 주변을 다 본다.
- **섬광**: 섬광 효과가 봇에게는 "못 보는 시간"으로 간다(사람 화면이 하얘지는 시간과 같은 계산). 그동안 표적을 잃고 쏘지 않는다.
- **조준**: 표적을 잡으면 오차를 둔 곳에서 시작해 점점 맞춘다(플릭 → 미세 조정). 최대 회전 속도로만 돌린다.
- **사격**: 반응 시간이 지났고 조준이 "맞췄다고 생각한 곳"에 1.5° 안으로 도착하면 쏜다. 남은 오차는 그대로 빗나감이 된다.
  쏘는 동안은 멈춘다(움직이며 쏘면 이동 부정확도로 빗나간다). 잠깐 가려져 기억만 하는 표적은 쏘지 않는다(벽·연막 너머 사격 없음).
- **장전**: 탄창이 비면 바로, 2초 넘게 적이 없고 탄창을 반 넘게 썼으면 미리.
- **칼만 있을 때**: 2m 안에 들어온 적을 찌른다(Hunt면 다가간다).
- **구매**: 구매 단계 동안 소총 > 기관단총 > 기관총 > 산탄총 > 권총 순으로 살 수 있는 가장 좋은 총(같은 종류면 비싼 것), 남은 돈으로 가장 큰 실드.
  지금 가진 것보다 나은 게 없으면 사지 않는다. 저격총은 사지 않는다(조준경을 쓰지 않으므로).
- **구매·요원 선택 단계에는 싸우지 않는다**: 이 맵처럼 두 스폰이 서로 보이면 장벽 너머로 쏘게 되기 때문(발로란트도 구매 단계엔 서로 만나지 않는다).

## 왜 이렇게 만들었나

- **사람과 같은 입력 경로**: 봇은 서버의 로컬 컨트롤러라(서버 권한 + 원격 소유자 없음) 사람의 입력 함수(`HandleFireInputPressed/Released`,
  `HandleReloadInputPressed`, `AddMovementInput`)를 그대로 부르면 서버 권위 경로를 바로 탄다. 그래서 발사 간격·반동 패턴·탄 퍼짐·이동 부정확도·
  피격 감속·랙 보상·킬피드·어시스트·전투 점수가 사람과 똑같고, 봇 전용 피해 코드가 없다. 봇을 보면 게임 규칙이 맞는지도 같이 확인된다.
- **Tick**: 조준 회전과 이동 입력은 매 프레임 넣어야 부드럽다(이동 입력은 프레임마다 소비된다). 무거운 일(시야 추적·구매·피격 감지)은 0.1초마다만.
  Idle 봇은 Tick을 끈다.
- **회전 복제**: 일반 컨트롤러는 AIController처럼 폰 회전을 맞춰 주지 않으므로 봇이 직접 `FaceRotation`을 부른다. 요는 캐릭터 회전으로, 피치는
  `RemoteViewPitch`로 클라에 간다(데디 확인: 클라에서 본 봇 조준이 맞는 순간 나와 3.2°, 요 0.0°).
- **기본 Idle**: 봇을 세워 두고 쓰는 자동 확인 도구(ScoreFlow, SpectateFlow, AgentSelect, MeleeFlow, AbilityBlocks)가 그대로 돌게.

## 한계

- 맵에 내비메시가 없어서 길찾기 대신 직선 + 장애물 피하기(막히면 좌우로 돌려 보기, 1초 동안 못 움직이면 옆으로 비켜 가기)만 한다. 복잡한 맵에서는 막힐 수 있다.
- Hunt는 적 위치를 안다(걸어갈 방향을 정할 때만). 쏘는 것은 실제로 보일 때만이다.
- 스파이크 설치·해체, 스킬 사용, 조준경(ADS), 앉기·걷기는 하지 않는다.
- 봇은 경기 모드에서만 넣을 수 있다(데스매치 `?game=DM`에는 없다).

## 확인 도구

| 도구 | 확인하는 것 |
|---|---|
| `Valor.Bots.Rules` | 글자 → 행동·실력, 실력 단계 순서, 조준 회전(각속도·대각선·±180 경계), 오차 반감기, 점사 길이, 구매 고르기 |
| `Valor.Tools.BotFlow` | 단독(서버 권한). 크레딧 9000 → 소총 + 중형 실드 구매·장착 / 연막 너머 못 봄(그동안 무빙 약 3m, 기준점 근처) / 등 뒤 못 봄 / 맞으면 0.01초 뒤 돌아봄, 0.25초 뒤 첫 발 → 처치 / 다음 라운드 Hunt: 구매 단계엔 스폰, 교전이 되면 걸어옴 |
| `Valor.Tools.BotNet.Server/Client` | 데디 서버 + 클라 1(포트 7790). URL `?BotMode=Fight?BotSkill=Hard` / 클라에 봇과 산 총이 복제됨 / 맞는 순간 클라에서 본 봇 조준이 나를 향함 / 처치 복제 |

```
# BotFlow (단독)
UnrealEditor-Cmd.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?PreMatchTime=2?SelectTime=1?BuyTime=3?RoundTime=40?RoundEndTime=2"
  -game -nullrhi -unattended -ExecCmds="Automation RunTests Valor.Tools.BotFlow; Quit"

# BotNet (서버 → 15초 뒤 클라)
UnrealEditor-Cmd.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?Lobby=1?MinPlayers=1?LobbyCountdown=2?SelectTime=1?BuyTime=3?RoundTime=30?BotMode=Fight?BotSkill=Hard"
  -server -port=7790 -nullrhi -unattended -ExecCmds="Automation RunTests Valor.Tools.BotNet.Server; Quit"
UnrealEditor-Cmd.exe Valor.uproject 127.0.0.1:7790 -game -nullrhi -unattended -ExecCmds="Automation RunTests Valor.Tools.BotNet.Client; Quit"
```
