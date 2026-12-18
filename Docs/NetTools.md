# 네트워크 확인 도구(데디 서버 + 클라 둘)

이 프로젝트는 데디 서버 기준이다(Menu.md). 네트워크로만 생기는 문제(복제, 이동 예측, 서버 검증, 되감기 판정)는 실제 프로세스 셋을 띄워 확인한다.

- 서버 1: `UnrealEditor.exe -server`(데디, 로컬 플레이어 없음). 무기 주기·자리 옮기기 같은 서버 권한 일과 서버 쪽 측정을 한다.
- 클라 A, 클라 B: `-game`으로 맵 없이 켜서(메인 메뉴) 테스트가 직접 127.0.0.1로 참가하고 이름을 `NetA`/`NetB`로 바꾼다. 서버와 상대 클라는 이 이름으로 누가 누구인지 안다.
- 리슨 서버는 쓰지 않는다. 리슨 호스트는 서버이면서 플레이어라 서버 위치를 그대로 쓰고 이동 예측을 하지 않아서, 데디에서만 생기는 문제를 놓친다.

## 실행

에디터를 끈 상태로 빌드한 뒤(실행 파일이 DLL을 잡는다):

```
Scripts/RunDediTool.sh <도구> "<서버 맵 URL>"
```

| 도구 | 서버 맵 URL |
|---|---|
| `MatchNet` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=3?SelectTime=8?BuyTime=6?RoundTime=40?RoundEndTime=4` |
| `TagNet` | `/Game/Maps/ThridPersonExampleMap?game=DM` |
| `ChatNet` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=3` |
| `ThirdPersonAimNet` | `/Game/Maps/ThridPersonExampleMap?game=DM` |
| `DediNet` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=5?SelectTime=30` |
| `ServerCycle` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=1?RoundTime=30?RoundEndTime=1?MatchEndTime=3?WinRounds=2` |
| `Abandon` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=1?RoundTime=90?RoundEndTime=3?MatchEndTime=3?WinRounds=4` |
| `MapVote` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=2?RoundTime=60?MatchEndTime=8?SurrenderRound=1?MapPool=ValorEntry,ThridPersonExampleMap` |
| `Lan` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=3?ServerName=LAN TEST` |
| `Afk` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=2?RoundTime=120?RoundEndTime=2?AfkSeconds=20` |
| `LobbyTeam` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=12?SelectTime=30` |
| `Reconnect` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=25?RoundTime=40?RoundEndTime=2?MatchEndTime=3?WinRounds=4` |
| `Surrender` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=5?SelectTime=2?BuyTime=20?RoundTime=60?RoundEndTime=1?MatchEndTime=3?WinRounds=3?SurrenderRound=2?SurrenderVoteTime=6` |
| `MatchSummary` | `/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=1?RoundTime=30?RoundEndTime=2?MatchEndTime=4?WinRounds=2` |
| `RangeNet` | `/Game/Maps/ThridPersonExampleMap?Range=1?Bots=2` |

- 스크립트는 서버가 포트를 열면 A를, A가 서버에 들어가면 B를 띄운다(로그를 보고 기다린다). 셋이 끝나면 각자의 결과와 도구 로그 줄을 보여 주고, 셋 다 통과하면 종료 코드 0.
- 한 번에 2~3분 걸린다. 창 둘이 뜬다(가상 그림자·Lumen은 끔).
- 로그: `Saved/Logs/<도구>Server.log`, `<도구>ClientA.log`, `<도구>ClientB.log`.
- 이 PC에 다른 서버가 7777을 쓰고 있으면 서버가 바로 꺼진다. 띄워 둔 서버·게임 창을 먼저 닫는다.
- Git Bash 기준이다. 에디터 경로가 다르면 `UE_EDITOR=.../UnrealEditor.exe`.

## 도구

| 도구 | 서버 | A | B |
|---|---|---|---|
| `MatchNet`(Match.md) | 1라운드 구매 단계에 둘에게 밴달, 교전 시작에 B를 A 앞 1.3m로. 2라운드에 스파이크 가진 사람을 지점 A로, 설치되면 설치 보너스 +300 확인, 수비자를 스파이크 옆으로 | 1라운드: 앞 베기를 맞으면(체력 50) 돌아선다. 패배 보상. 2라운드: 공격이면 실제 4 키로 설치, 수비면 해체 | 요원 선택·확정, 실드 구매·되팔기 반응 시간(0.25초 안). 1라운드: 실제 3 키로 칼, 앞 베기 → 등 뒤 찌르기로 A 처치(킬피드 Knife), 승리 보상. 2라운드: 위와 같음 |
| `TagNet`(Weapons.md 피격 감속) | 가장 긴 빈 길을 골라 B를 A 앞 4m로. B가 맞을 때마다 서버 쪽 B 속도(감속을 무시한 B도 서버에서는 느려짐) | B가 다 달리는 속도가 되면 몸을 한 발씩, 두 번 쏜다(내 화면의 B를 겨눔, 서버가 되감아 판정) | 1회차: 27%까지 느려졌다 회복, 보정 0번. 2회차: 감속 무시 → 서버가 보정. 3회차: `ValorTagMe 0.8`로 2초, 여러 번 감속, 보정 0번 |
| `ChatNet`(Chat.md) | 대기실(3명을 기다려 경기를 시작하지 않음)에서 둘을 같은 팀으로, B의 `ready`를 받으면 B를 상대 팀으로. 끝에 받아들인 수(A 채팅 4·핑 6·적 발견 1/2, B 채팅 6) | 실제 키: Enter → `hello team` → Enter, Z 핑, Z 두 번(위험), 아군 B를 적 발견이라고 보냄(위치로 바뀜). B가 상대 팀이 되면 팀 채팅 `secret plan`, Shift+Enter `gl hf`(입력 칸 캡처), 300자·제어 문자 글, B를 보고 Z(적 발견, 캡처), 다시 핑. B의 8개 중 5개만 받음 | A의 팀 채팅·위험 핑·무전 줄 받음(캡처), 적 발견이라던 핑은 위치 → `ready`. 상대 팀이 된 뒤 A의 모두 채팅·120자로 거른 글만 받고 팀 채팅·핑·무전은 못 받음. `ValorMute` → PLAYERS 탭 캡처 → 풀기. 8개를 한 번에 → 내 글 5개 + 안내 3번 |
| `ThirdPersonAimNet`(WeaponAttachment.md) | 둘에게 밴달, B를 A 앞 3m로 | 서로 머리를 겨누고 상대 총(시뮬레이티드 프록시)이 내 눈을 향하는지 잰다(`TPNET`, `Saved/ThirdPersonAimNet/ClientA.png`) | 같은 측정 뒤 A에게 두 발(몸통, 머리 윗부분): 예측 탄착·서버 명중 확인·부위 |
| `ServerCycle`(Menu.md 2절) | 라운드마다 교전 시작에 A를 죽여 B 팀 2:0 승. 결과 화면 뒤 대기실(0라운드, 0:0, 둘 다 살아서 스폰, 기록·스파이크 없음) → 저절로 새 경기. 둘 다 나가면 경기를 접음(캐릭터 없음). A가 다시 오면 새 대기실 | 패배 화면 → 대기실 → 새 경기가 시작되면 나감 → 다시 들어가 새 대기실(1/2, 0라운드) 확인 | 승리 화면 → 대기실 → 새 경기가 시작되면 나감. 캡처 `Saved/ServerCycle` |
| `Reconnect`(Menu.md 3절) | 1라운드 구매 단계 건너뛰고 교전 시작에 A를 죽임. 2라운드 구매 단계에 A에게 크레딧 4000·궁극기 2를 주고 밴달을 사 줌. A가 나가면 보관 기록(크레딧·밴달·구매 1건), 돌아오면 그대로인지 확인하고 구매 단계를 건너뜀. A가 교전 중에 나가면 남은 캐릭터(8-1)를 죽이고, 그 사망과 진 팀 보상이 보관 기록에 들어가는지, 3라운드에 돌아오면 크레딧 = 나갈 때 + 보상, 밴달 없음 | 밴달이 보이면 나감 → 다시 참가해 내 화면의 팀·요원·사망·궁극기·크레딧·밴달 확인 → 교전이 시작되면 나감 → 다시 참가 | A가 두 번 나갔다 돌아오는 것을 보고(사람 수 2→1→2), 나가 있을 때마다 점수판 `DISCONNECTED` 목록에 A(7-7), 돌아오면 목록에서 빠짐, 돌아온 A의 사망 기록 확인 |
| `Abandon`(Menu.md 3절) | 1라운드 교전 중에 A가 나가면 A의 캐릭터가 남는지(살아 있음, A 팀, 교전 계속, DISCONNECTED 줄). A가 돌아오면 같은 캐릭터를 이어받는지. 다시 나가면 남은 캐릭터를 죽임 → B 팀 승, 사망은 A의 보관 기록에 | 교전 중에 나감 → 다시 참가해 교전 중 바로 살아 있는 캐릭터, 나간 자리 그대로 → 다시 나감 | 남은 캐릭터가 상대 팀으로 보임, 라운드 승리, 킬피드에 NetA(A 팀) |
| `MapVote`(Match.md 16절) | 1라운드 교전에 A가 `/ff`(혼자인 팀이라 바로 항복)로 경기 끝 → 투표 칸 `VALORENTRY / THRIDPERSONEXAMPLEMAP` → 표 0:2 → 결과 화면 뒤 새 월드(이긴 맵)에서 둘이 다시 대기실(0라운드, 투표 없음) | 키 1 → 키 2로 바꿈 → 새 맵으로 따라옴(내 표 풀림) → 나감 | `ValorVoteMap 2` → 따라옴 → 나감 |
| `Lan`(Menu.md 4절) | LAN에 알리고, 두 사람이 들어왔다 나가면 끝 | 메뉴에서 찾기 → `LAN TEST 0/10 LOBBY` → 목록 JOIN으로 참가 → B가 들어오면 나감 | 사람 수 1로 바뀐 것이 보일 때까지 다시 찾기 → 참가 → 3초 뒤 나감 |
| `Afk`(Menu.md 3절) | A가 내보내지면 자리(보관 기록)·캐릭터가 남고 B는 그대로인지 | 아무것도 누르지 않음 → 경고(10초 남음) → 내보내져 메뉴, 이유 `INACTIVITY` | 0.5초마다 실제 키 입력 → 경고·내보냄 없음, A가 사라지면 나감 |
| `LobbyTeam`(Menu.md 2절) | A가 B 팀으로 왔다가(살아서 다시 섬) 돌아가는 것을 봄. A가 나가면 끝 | B가 오면 팀 바꾸기 → B와 같은 팀, 새 캐릭터, 채팅 창 `YOU JOINED` → 다시 바꿔 원래 팀 → 요원 선택이 시작되면 바꾸기 → `ONLY ... IN THE LOBBY` 거부, 팀 그대로 → 나감 | 서버와 같은 확인, A가 나가면 나감 |
| `Surrender`(Match.md 13절) | 대기실에서 B를 A 팀으로 옮김(만장일치를 보려고. 상대 팀은 비어 있음). 라운드는 서버가 건너뜀. 1라운드: 투표 없음. 2라운드: 투표가 끝나고(실패) 같은 반에 두 번째 투표 없음. 3라운드(후반): 항복 통과 → 경기 끝(TeamA 항복, TeamB 승) → 대기실에서 항복 표시·반 기록 지움 | 1라운드 항복 → `FROM ROUND 2` 거부. 2라운드 항복(찬성 1/2) → 실패 결과 → 다시 항복 → `ALREADY VOTED THIS HALF`. 3라운드 팀 채팅 `/ff`로 항복(채팅 줄로는 안 옴) → 결과 화면(우리 팀 항복) | 2라운드: 투표 창(아직 안 함) → 실제 F6 → 내 반대로 실패. 3라운드: 실제 F5 → 통과, 결과 화면 |
| `MatchSummary`(Match.md 14절) | 교전 시작에 전투 점수를 주고(1라운드 A 50·B 300, 2라운드 A 250·B 200) A를 죽여 B 팀 2:0. 라운드 기록 2칸(B 팀 승, 전멸), 라운드 MVP NetB → NetA, 경기 MVP NetB, 팀 MVP NetA. 대기실에서 지움 | 1라운드 끝 `ROUND MVP NetB` 캡처, 결과 화면(점수판 라운드 줄·MVP 표시) 캡처, 대기실에서 지워진 것 확인 → 나감 | A와 같음. 캡처 `Saved/MatchSummary` |
| `RangeNet`(Match.md 15절) | 끝나지 않는 구매 단계(시간 없음), 사람 둘 A 팀, B 팀 봇 둘, 스파이크 없음, 크레딧 9000. A가 산 뒤 다시 9000. 봇을 죽이면 2초 뒤 다시, A를 죽이면 2초 뒤 다시(단계 그대로) | 밴달을 사서 가장 가까운 봇을 겨눠 한 발씩 → 명중 기록(캡처 `Saved/RangeNet`) → 죽었다 다시 시작되면 나감 | 사격장 표시 확인 → A가 나가면 나감 |
| `DediNet`(Menu.md) | 대기실 1/2 → 2/2 카운트다운 → 시작, 받은 이름, A에게만 보내기를 멈춤(죽은 서버 흉내), 정상 종료 | 연결 경고 → 20초 뒤 `TIMED OUT`으로 메뉴 | 나갔다 다시 참가, 정상 종료 시 바로 `LOST`로 메뉴 |

## 새 도구 만들기

- `Source/Valor/Tests/ValorNetToolCommon.h`: 역할(`ERole::Server/ClientA/ClientB`), 이름으로 PlayerState·캐릭터 찾기, 클라 참가·이름 바꾸기(`FClientJoin`).
- 테스트 이름은 `Valor.Tools.<도구>.Server`(`EAutomationTestFlags::ServerContext`), `.ClientA`, `.ClientB`(`ClientContext`)로 짓는다. 스크립트가 이 이름으로 실행한다.
- 서버 권한이 필요한 일(무기 주기, 순간이동)은 서버 역할에서 하고, 키 입력·조준은 클라 역할에서 한다.
- 서버가 상대를 시간 초과로 내보내는 등 엔진이 오류 로그를 남기는 것이 기다리는 결과라면 `AddExpectedError`로 적는다(DediNet 참고).
