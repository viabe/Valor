# 메인 메뉴·서버 참가(6-5, 데디 서버 기준)

이 프로젝트는 데디 서버 기준이다(`ValorServer.Target.cs`, PIE `Play As Client`). 게임(클라)을 켜면 메인 메뉴가 나오고, 서버 주소로 참가한다. 서버는 따로 띄운다.

## 1. 메인 메뉴

처음 보이는 시작 화면은 위젯 `WBP_ValorMainMenu`다([UI.md](UI.md) 2절): 플레이를 누르면 바로 게임으로 들어간다. 아래 표는 시작 화면의 `서버` 버튼으로 여는 서버 화면이다(`BACK`이나 Esc로 돌아온다).

| 칸 | 내용 |
|---|---|
| NAME | 점수판·킬피드에 보이는 이름. 영문·숫자·`_`·`-`, 16자. 처음 켜면 `Player####`를 만든다(컴퓨터 계정 이름은 쓰지 않는다) |
| JOIN A SERVER | 서버 주소(`127.0.0.1`, `192.168.0.5:7777`)를 넣고 `JOIN` 또는 Enter. `Ctrl+V` 붙여넣기. 마지막 주소를 기억한다(처음은 127.0.0.1) |
| SERVERS ON THIS NETWORK (LAN) | 같은 망 서버 목록(8-3). 메뉴가 열리면 저절로 찾고 `REFRESH`로 다시(몇 초). 줄마다 `이름  사람/10  상태  핑`과 주소, `JOIN`(주소 칸에 넣고 참가). 3줄까지 |
| LOCAL SERVER (DEV) | 개발용. 모드(MATCH / DEATHMATCH / RANGE 사격장, Match.md 15절)를 고르고 `START LOCAL SERVER` → 이 PC에 데디 서버 프로세스를 띄우고 바로 붙는다. 떠 있으면 `STOP LOCAL SERVER` |
| SETTINGS | 6-4 설정 창(감도·조준 방식·조준선) |
| QUIT | 게임 끄기(띄워 둔 로컬 서버도 같이 꺼진다) |

- 입력 칸은 클릭해서 고른다. 빈 곳 클릭이나 Esc로 빠져나오고, Tab은 이름 칸과 주소 칸을 오간다.
- 자판은 영문 기준이다. 한글은 받지 않는다(기본 폰트에 없다).
- 접속하는 동안 `CONNECTING TO ...`와 `CANCEL`이 보인다. 아무도 없는 주소면 엔진 기본 시간(약 60초) 뒤 실패 문구가 뜬다.
- 실패하거나 끊기면 메뉴로 돌아와 빨간 칸에 이유를 보여 준다(`OK`로 지움).
  - 주소 오류: 예) `PORT MUST BE 1-65535`, `IP MUST BE FOUR NUMBERS 0-255`
  - 접속 실패: `COULD NOT CONNECT TO ...`
  - 서버가 꺼짐·끊김: `CONNECTION TO THE SERVER WAS LOST`
  - 버전 다름: `VERSION MISMATCH WITH THE SERVER`

## 2. 서버 띄우기

| 방법 | 명령 |
|---|---|
| 에디터 PIE | Net Mode `Play As Client`(에디터 안에서 데디 서버 + 클라). 시작 화면에서 플레이를 누르면 경기([UI.md](UI.md) 2절) |
| 개발용(쿠킹 없이) | `UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2" -server -log` |
| 메뉴에서 | `START LOCAL SERVER`(위 명령을 창 없이 띄움, 로그는 `Saved/Logs/LocalServer.log`, 최소 1명) |
| 패키지 | Server 대상(`ValorServer`)으로 패키징한 `ValorServer.exe "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2"`. 클라 폴더에 같이 두면 메뉴의 로컬 서버 버튼이 그것을 띄운다 |

서버 URL 옵션:

| 옵션 | 뜻 |
|---|---|
| `?Lobby=1` | 대기실: 시간 없이 사람을 기다린다 |
| `?MinPlayers=2` | 이만큼 모이면 카운트다운(기본 2, 1~10) |
| `?LobbyCountdown=10` | 카운트다운 초(기본 10). 그사이 인원이 줄면 다시 기다린다 |
| `?WinRounds=13` | 이만큼 먼저 이기면 경기 끝(기본 13, 전반은 하나 적게). 짧은 경기 확인용 |
| `?AfkSeconds=90` | 잠수 감지(8-2): 라운드 중 이만큼 입력이 없으면 내보냄. 기본 0(끔) |
| `?MapPool=Ascent,Bind` | 맵 고르기(9-5, Match.md 16절): 경기 끝에 다음 맵 투표 |
| `?game=DM` | 데스매치(바로 시작·부활) |
| `?Range=1?Bots=N` | 사격장(8-6, Match.md 15절): 끝나지 않는 구매 단계, 과녁 봇 N(기본 3) |
| 그 외 | `?BuyTime=` `?RoundTime=` `?SelectTime=` 등 기존 경기 옵션 |

- 대기실 화면: 위 가운데 `WAITING FOR PLAYERS` 아래 `LOBBY | 1 / 2 PLAYERS | WAITING FOR PLAYERS TO JOIN`. 다 모이면 시간이 카운트다운이 되고 `MATCH STARTS SOON`.
- 팀 바꾸기(7-7): 대기실에서 설정 창(F10/Esc) 위의 `SWITCH TEAM`(콘솔 `ValorSwitchTeam`)으로 상대 팀으로 옮긴다. 새 팀 스폰에 다시 서고, 결과는 채팅 창에 `YOU JOINED TEAM B`.
  - 경기 전 대기실(0라운드 대기)에서만. 요원 선택부터는 `YOU CAN ONLY SWITCH TEAMS IN THE LOBBY`.
  - 한 팀 5명까지(`TEAM B IS FULL`). 한쪽으로 쏠려도 막지 않는다(빈 팀은 전멸로 지지 않으므로 혼자 연습할 수 있다). 경기가 끝나 대기실로 돌아와도 팀은 그대로다.
- 방장이 없으므로 시작은 서버 규칙이다. 개발 중에 바로 시작하려면 콘솔 `ValorSkipPhase`(개발 빌드).
- 대기실 옵션 없이 띄우면(PIE 포함) 예전처럼 첫 사람이 들어오고 3초 뒤 시작한다.
- 경기가 끝나면(7-1) 결과 화면(`VICTORY`/`DEFEAT`, 점수판, `BACK TO LOBBY IN 0:15`) 뒤 대기실로 돌아온다.
  - 점수·처치 기록·크레딧·궁극기·바닥의 총·스킬 물체·스파이크를 지우고 남은 사람을 팀 스폰에 새로 세운다(죽어 있던 사람도). 팀은 그대로다.
  - 인원이 그대로면 바로 카운트다운 뒤 새 경기(요원 선택부터). 나간 사람이 있으면 다시 모일 때까지 기다린다.
  - 대기실 옵션이 없으면(PIE) 예전처럼 같은 사람으로 바로 새 경기(`NEW MATCH IN`).
- 사람이 모두 나가면 서버는 경기를 접고 처음으로 돌아간다(캐릭터 없음, 0라운드, 대기). 예전에는 빈 서버가 라운드를 혼자 계속 돌려서, 다음에 들어온 사람이 그 경기 중간에 떨어졌다.
- 경기 중에 들어온 사람은 다음 라운드까지 관전한다(경기는 그대로 이어진다).
- 한 PC에서 서버는 7777 하나만 쓸 수 있다. 이미 서버(손으로 띄운 서버, 다른 클라 창의 로컬 서버)가 7777을 쓰고 있으면:
  - 새로 띄운 서버는 로그에 `포트 7777번을 열 수 없어 서버를 끝냅니다`를 남기고 꺼진다. 엔진 기본값은 7778로 조용히 옮기는 것인데, 그러면 127.0.0.1로 참가한 클라가 먼저 떠 있던 서버에 붙어 헷갈린다(`DedicatedServerEngine.ini`의 `MaxPortCountToTry=0`).
  - 메뉴의 `START LOCAL SERVER`는 띄우지 않고 `PORT 7777 IS IN USE ...`를 보여 준다.
  - 서버 둘을 같이 띄우려면 두 번째에 `-port=7778`을 주고 클라는 `127.0.0.1:7778`로 참가한다.

## 3. 나가기

- 게임 중 `Esc`/`F10` → 설정 창 오른쪽 위 `LEAVE MATCH`. 한 번 누르면 3초 동안 `CONFIRM LEAVE`로 바뀌고, 그때 다시 누르면 메뉴로 간다.
- 콘솔 `ValorMainMenu`도 같다(PIE에서 메뉴를 볼 때도 쓴다).
- 서버가 정상 종료하면(접속을 닫고 끔) 클라들은 바로 `CONNECTION TO THE SERVER WAS LOST`와 함께 메뉴로 돌아간다.
  - 서버 로그 창에서 `Ctrl+C` 한 번이 정상 종료다(엔진이 끄기 전에 접속을 닫는다).
- 서버 프로세스가 갑자기 죽으면 접속을 닫는 신호가 오지 않는다. 그동안 클라 화면은 마지막 상태로 멈춰 있다(다른 사람이 나가도 캐릭터가 남아 보인다).
  - 2초 동안 서버에서 아무것도 오지 않으면 화면 가운데에 `CONNECTION PROBLEM - NO RESPONSE FROM THE SERVER`와 메뉴로 돌아가기까지 남은 초가 뜬다.
  - 20초(`DefaultEngine.ini`의 `ConnectionTimeout`, 엔진 기본 60초) 뒤 `CONNECTION TIMED OUT`으로 메뉴에 돌아간다. 그 전에 F10 → LEAVE MATCH로 나가도 된다.
  - 서버도 같은 20초로 응답 없는 클라를 내보낸다.
  - 에디터 PIE는 엔진이 시간 초과를 끈다. 경고는 뜨지만 저절로 끊기지 않는다.
  - 크래시, 작업 관리자 강제 종료, 서버 로그 창의 X 닫기(Windows가 몇 초 안에 끝내라고 해서 엔진이 바로 끊는다), `Ctrl+C` 두 번, `-unattended`로 띄운 서버의 `Ctrl+C`가 여기에 해당한다.
  - 메뉴의 `STOP LOCAL SERVER`·게임 끄기도 로컬 서버를 강제로 끈다. 그 서버에 다른 PC가 붙어 있었다면 그쪽은 20초 뒤에 안다.

### 잠수 감지(8-2)

- 서버 URL `?AfkSeconds=N`으로 켠다(기본 끔. 실제 서버는 90 정도 권장). 끈 채로 두는 까닭은 자동 확인 도구의 클라가 입력 없이 오래 서 있기 때문이다.
- 세는 때: 구매·교전·설치 뒤 단계에 살아 있을 때만. 죽어서 관전하거나 요원 선택·라운드 결과·대기실에서는 0으로 돌아간다.
- 입력: 키·마우스 버튼 누름, 마우스 이동(채팅 입력·구매 메뉴 클릭 포함). 클라가 1초에 한 번까지 서버에 알린다(`ServerNotifyActivity`, 비신뢰).
- 마지막 15초(N의 절반보다 길지 않게)는 화면 위에 빨간 경고 `INACTIVE - YOU WILL BE KICKED IN n S`. 입력이 있으면 사라진다.
- 내보내면 그 사람 메뉴에 `YOU WERE KICKED FOR INACTIVITY (AFK)`(엔진 `ClientWasKicked` → 세션이 끊김 알림 대신 보인다). 자리·캐릭터는 나간 사람과 똑같이 남아 다시 들어올 수 있다.

### 다시 들어오기(7-2 재접속 복구)

경기 중에 나가거나 끊긴 사람의 자리는 그 경기가 끝날 때까지 남는다. 같은 사람이 같은 서버에 다시 참가하면 이어서 한다.

- 되돌리는 것: 팀, 요원(확정 상태), 크레딧, 처치·사망·어시스트·헤드샷·전투 점수, 궁극기 포인트, 스킬 충전, 이름.
- 나가 있는 동안에도 팀과 같은 경제를 따른다: 라운드 보상(이김 3000 / 연패 보너스), 후반 경제 초기화, 연장전 크레딧.
- 장비
  - 구매 단계에 나가면 그때 장비(총·실드)와 이번 라운드 구매 기록을 남긴다. 같은 구매 단계에 돌아오면 그대로 들고 서고, 되팔 수도 있다.
    다음 라운드 이후에 돌아오면 그 장비를 가져간다(경제 초기화 라운드면 없어짐).
  - 교전 중에 나가면 캐릭터가 그 자리에 남는다(아래 8-1). 그 캐릭터가 죽으면 장비도 없어지고, 라운드 끝까지 살아남으면 장비를 다음 라운드로 가져간다(살아남은 사람과 같다).
- 돌아오는 시점: 요원 선택·구매 단계면 바로 팀 스폰에 서고, 교전 중이면 다음 라운드까지 관전한다.
- 요원: 나가 있는 사람의 요원은 그 사람 몫이라 같은 팀이 고를 수 없다. 요원 선택 중에 확정하지 않고 나갔다가 선택이 끝난 뒤에 오면 남은 요원으로 확정된다.
- 팀 자리: 새로 들어온 사람의 팀을 정할 때 나가 있는 사람도 센다(나간 사람의 자리를 남이 채우지 않는다).
- 남기지 않는 경우: 경기 전 대기실, 경기 끝 결과 화면, 봇. 사람이 모두 나가면 경기를 접으므로 기록도 지운다.
- 같은 사람 알아보기: 온라인 서브시스템 ID. 지금은 Null 서브시스템이라
  - 다른 PC끼리(각자 첫 번째로 켠 게임): ID가 PC마다 고정이라 게임을 껐다 켜도 이어진다.
  - 한 PC에서 게임을 둘 이상 켜면 두 번째부터는 켤 때마다 새 ID다. 그 창을 껐다 켜면 새 사람으로 들어온다(같은 창에서 LEAVE → 다시 참가는 이어짐).
  - Steam 같은 서브시스템을 쓰면 계정 ID가 된다.
- 구조: `AValorMatchGameMode`가 나가는 사람의 `PlayerState` 복사본(엔진 `AGameMode`의 비활성 PlayerState와 같은 방법: 복제하지 않고 점수판 목록 밖)을 `DisconnectedPlayers`에 둔다.
  엔진은 캐릭터를 치운 뒤에 `Logout`을 부르므로 장비는 그 직전(`AValorPlayerController::PawnLeavingGame`)에 적어 둔다.
- 점수판(7-7): 나가 있는 사람은 그 팀 줄 아래에 흐리게, 이름 뒤에 `DISCONNECTED`(요원·궁극기·처치 기록, 크레딧은 아군만). 서버가 보관 기록을 줄인 목록(`AValorGameState::GetDisconnectedPlayers`)을 복제한다. 돌아오면 원래 줄로 돌아간다.
- 남은 캐릭터(8-1): 라운드 중(구매·교전·설치 뒤·라운드 결과)에 나가면 캐릭터를 치우지 않고 컨트롤러만 뗀다. 발로란트처럼 그 자리에 서 있고 죽을 수 있다.
  - 팀 생존자로 센다. 팀의 마지막 한 명이 나가도 바로 전멸이 아니다(캐릭터가 죽거나 시간이 끝나야 라운드가 끝난다).
  - 팀·이름은 캐릭터에 적어 모두에게 복제한다(`AValorCharacter::GetAbandonedTeam`, `ValorTeams::GetTeamOf`가 이 값을 쓴다). 그래서 아군 사격 판정·봇·정찰이 그대로 동작한다.
  - 죽으면 사망·궁극기 포인트는 그 사람의 보관 기록에, 처치자는 평소처럼 보상을 받는다. 킬피드에는 그 사람 이름(`AValorGameMode::ResolveVictimState`).
  - 같은 라운드에 돌아오면 그 캐릭터를 그대로 이어받는다(자리·체력·장비). 교전 중이라도 관전하지 않는다. 캐릭터가 이미 죽었으면 예전처럼 다음 라운드까지 관전한다.
  - 다음 라운드 시작·경기 정리에 치운다. 캐릭터는 컨트롤러 없이도 떨어지기만 하고 움직이지 않는다(봇이 대신 움직이지 않는다).

## 4. 다른 컴퓨터와 하기

- 같은 공유기: 메뉴의 서버 목록(아래)에서 고르거나 서버 PC의 IP를 넣는다. 로컬 서버를 띄웠으면 메뉴에 `OTHERS JOIN WITH <IP>`가 보인다. 서버 PC의 Windows 방화벽이 처음 묻는 창은 허용해야 한다.
- 인터넷 너머: 서버 PC 공유기에서 UDP 7777을 포트 포워딩하고 공인 IP를 넣는다. 인터넷 서버 목록·NAT 통과는 아직 없다.

### 같은 망 서버 목록(8-3)

- 엔진 온라인 서브시스템 Null의 LAN 세션을 쓴다(`Session/ValorLanSubsystem`). 데디 서버는 맵이 열리면 저절로 알린다(따로 켤 것 없음).
- 서버 이름: URL `?ServerName=MY SERVER`(대문자, 영문·숫자·공백·`_-`, 24자). 없으면 서버 PC 이름.
- 상태: `LOBBY` / `AGENT SELECT` / `ROUND n  a:b` / `MATCH END  a:b` / `DEATHMATCH`. 사람 수와 함께 2초마다 고친다(봇 제외, 최대 10).
- 찾기: 클라가 LAN에 방송으로 묻고(UDP 14001, 엔진 기본) 답한 Valor 서버만 보인다(이름 키가 없는 세션은 뺀다). 주소는 서버가 답한 IP:포트.
- 막히면: 서버 PC 방화벽이 UDP 14001(알림)과 7777(게임)을 허용해야 한다. 한 PC에 서버를 둘 띄우면 두 번째는 알림 포트를 못 잡아 목록에 안 보일 수 있다(주소로는 참가 가능).
- 서버와 클라가 같은 빌드여야 한다.

## 5. 구조

| 부분 | 파일 | 하는 일 |
|---|---|---|
| 메뉴 게임 모드 | `ValorMenuGameMode` | 캐릭터 없이 컨트롤러만, 시점은 첫 PlayerStart 위(경기 맵이 배경). 데디 서버가 실수로 메뉴 모드로 열리면 경기 맵 기본 모드로 다시 연다 |
| 같은 망 목록 | `Session/ValorLanSubsystem`, `Session/ValorLanTypes` | 서버: LAN 세션 만들기·2초마다 상태 고치기. 클라: 찾기·목록. 이름·상태 문구 규칙 |
| 접속 관리 | `Session/ValorSessionSubsystem` | 참가(`ClientTravel`), 취소, 메뉴로, 로컬 데디 서버 띄우기·끄기(프로세스), 엔진의 네트워크·이동 실패를 문구로. 게임 인스턴스 서브시스템이라 맵이 바뀌어도 남는다 |
| 규칙 | `Session/ValorSessionTypes` | 서버 URL, 로컬 서버 명령줄, 이름 거르기, 주소 검사, 같은 이름 번호(`Ace 2`), 키 → 글자 |
| 화면 | `UI/ValorHUDMainMenu.cpp` | 메뉴 그리기·클릭. 대기실 안내는 `ValorHUD.cpp`, LEAVE 버튼은 설정 창 |
| 입력·이름 | `ValorPlayerController` | 메뉴 입력 칸 키 처리, 이름을 서버에 알림(`ServerSetProfileName`) |
| 대기실 | `ValorMatchGameMode` | `?Lobby=1`: 최소 인원·카운트다운. `GameState::LobbyMinPlayers`로 클라에 알림 |

- 이름: 접속 URL의 `Name`은 온라인 서브시스템 별명(`viabe-...`)이 덮어써서 쓸 수 없다. 그래서 들어간 뒤 서버 RPC로 바꾼다. 서버가 다시 거르고, 같은 이름이 있으면 ` 2`를 붙인다.
- 저장: 이름과 마지막 주소는 설정과 같은 `GameUserSettings.ini`의 `[/Script/Valor.ValorUserSettings]`에 있다.

### 설정 파일

- `DefaultEngine.ini`
  - `GameDefaultMap`: `ValorEntry` → 경기 맵(`ThridPersonExampleMap`).
    - `ValorEntry`는 레벨 블루프린트가 켜지자마자 `OpenLevel 127.0.0.1`로 서버에 붙는 클라 입구였다.
    - 이제 메뉴가 그 역할을 한다(주소 기본값 127.0.0.1). `ValorEntry`는 쓰지 않으니 지워도 된다(에디터 작업).
  - `LocalMapOptions=?game=Menu`: 클라가 기본 맵을 열 때(켤 때, 끊겨서 엔진이 기본 맵으로 보낼 때) 메인 메뉴가 된다.
  - `+GameModeClassAliases=(Name="Menu", ...)`: `?game=Menu` 별칭.
- `DedicatedServerEngine.ini`(데디 서버에서만 읽는다): `LocalMapOptions=`를 비워 서버가 메뉴 모드로 열리지 않게 한다. 서버 기본 맵은 원래대로 `ServerDefaultMap`(경기 맵).
- 에디터 PIE와 도구는 맵을 직접 열어서 이 설정을 타지 않는다. PIE의 시작 화면은 경기 위에 따로 띄운다(`Valor.PIE.StartScreen`).

## 6. 확인 도구

| 도구 | 내용 |
|---|---|
| `Valor.Session.Rules` | 서버 URL, 로컬 서버 명령줄(에디터·패키지), 이름 거르기, 주소 검사(포트, IPv4 0~255, IPv6 거부), 같은 이름 번호, 키 → 글자 |
| `Valor.Tools.MenuFlow` | 맵 없이 켜서 메뉴. 실제 키로 이름 입력(Shift·`_`·공백 거름)·저장, 잘못된 포트 문구, 아무도 없는 포트 접속 중 → 취소, 설정 창 열고 Esc로 닫기, 7777을 도구가 먼저 잡은 채 START LOCAL SERVER → `PORT 7777 IS IN USE`(띄우지도 붙지도 않음), START LOCAL SERVER → 데디 서버 프로세스에 붙음(대기실 최소 1명, 내 이름) → 카운트다운 뒤 저절로 시작 → F10 → LEAVE MATCH 두 번 → 메뉴(오류 없음) → STOP LOCAL SERVER로 프로세스 종료. 캡처 `Saved/MenuFlow` |
| `Valor.Session.Lan` | 서버 이름 거르기, 상태 문구, 목록 한 줄 |
| `Valor.Tools.Lan.Server/ClientA/ClientB` | 같은 망 목록(4절). A: 메뉴에서 찾기 → `LAN TEST 0/10 LOBBY` → 그 줄 JOIN으로 참가. B: 사람 수가 1로 바뀐 것을 보고 참가. 실행: `Scripts/RunDediTool.sh Lan ...`(NetTools.md) |
| `Valor.Tools.Reconnect.Server/ClientA/ClientB` | 재접속 복구(3절). 2라운드 구매 단계에 A가 밴달을 사고 나감 → 보관(크레딧·밴달·구매 1건) → 다시 참가: 팀·요원·사망·궁극기·크레딧·구매 기록·밴달 그대로 → 교전 중에 나감(A 팀 전멸) → 나가 있는 동안 진 팀 보상 → 3라운드에 돌아오면 크레딧 = 나갈 때 + 보상, 밴달 없음. 실행: `Scripts/RunDediTool.sh Reconnect ...`(NetTools.md) |
| `Valor.Tools.DediNet.Server/ClientA/ClientB` | 데디 서버 + 클라 둘(메뉴에서 127.0.0.1로 참가). 1/2명이면 시간 없이 대기 → 2명이면 카운트다운 → 시작, 서버가 받은 이름, B 나가기(오류 없음) → 경기 중 다시 참가 → 서버가 A에게만 보내기를 멈춤(갑자기 죽은 서버 흉내) → A: 2초부터 연결 경고, 20초 뒤 `CONNECTION TIMED OUT`으로 메뉴(서버도 A를 시간 초과로 내보냄) → 서버 정상 종료(접속 닫기) → B: 바로 `CONNECTION TO THE SERVER WAS LOST`로 메뉴. 캡처 `Saved/DediNet`. 실행: `Scripts/RunDediTool.sh DediNet ...`(NetTools.md) |

## 7. 나중에

- 디자인: 서버 화면·대기실을 UMG로(시작 화면은 옮김, UI.md).
- 인터넷 서버 목록, 초대·친구, NAT 통과(Steam 등 온라인 서브시스템), 맵 고르기.
