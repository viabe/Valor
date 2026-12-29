# 요원과 스킬

요원은 스킬 네 칸(C / Q / E / X)과 자기 외형을 가진다. 스킬은 GAS 어빌리티로 만들고, 충전·궁극기 포인트·구매는 경기 규칙이 관리한다.
요원은 Brimstone, Omen, Breach, Phoenix 네 명이다. 이름, 역할, 조작 구조(지도에서 고르기, 누르고 있으면 충전, 벽 너머에 설치 등)와 가격·충전 수는
발로란트의 같은 요원을 참고했다. 스킬 이름, 모양, 피해·시간 같은 세부 수치는 이 프로젝트에서 정했다.

## 1. 요원

| 요원 | C | Q | E(시그니처, 매 라운드 1개 무료) | X(궁극기) |
|---|---|---|---|---|
| Brimstone(Controller) | Supply Relay: 회복 지대를 던진다(200, 1회) | Ember Canister: 불 지대를 쏜다(250, 1회) | Smoke Call: 지도에서 최대 3곳에 연막(100, 3회) | Mortar Rain: 지도에서 고른 곳을 포격(8점) |
| Omen(Controller) | Rift Step: 조준한 바닥으로 순간이동 15m(100, 2회) | Gloom Wave: 벽을 지나는 근시 파동(250, 1회) | Night Orb: 거리를 정해 던지는 연막(150, 2회, 40초 재충전) | Far Gate: 지도에서 고른 곳으로 순간이동(7점) |
| Breach(Initiator) | Through Charge: 벽 너머 폭발(200, 1회) | Wall Flare: 벽 너머 섬광(250, 2회) | Ground Swell: 충전한 만큼 나가는 어지러움 파동(1회, 60초 재충전) | Quake Line: 넓은 지진, 띄우고 어지럽게(8점) |
| Phoenix(Duelist) | Flame Curtain: 휘는 불벽, 시야를 막고 자신은 회복(150, 1회) | Cinder Toss: 불 지대, 자신은 회복(200, 1회) | Sun Curve: 왼쪽·오른쪽으로 휘는 섬광(250, 2회, 처치 2번에 1개) | Second Flame: 10초 안에 죽으면 표시한 자리로 돌아온다(7점) |

수치를 바꾸는 곳:

| 무엇 | 어디 |
|---|---|
| 가격, 최대·무료 충전, 재충전, 궁극기 포인트 | `AbilitySystem/Abilities/ValorAgentKits.cpp`의 요원 정의 |
| 드는 시간, 시전 시간, 사거리, 조작 방식, 화면 안내 | 같은 파일의 스킬 생성자(`CastConfig`) |
| 피해, 회복, 반경, 지속 시간, 속도 | `World/ValorAgentEffects.cpp`의 효과 생성자 |

## 2. 조작

| 방식(`EValorAbilityCastMode`) | 조작 | 스킬 |
|---|---|---|
| Instant | 키를 누르면 바로 | Supply Relay, Second Flame |
| Equip | 키로 들고 왼쪽 클릭(오른쪽 클릭은 다른 방식) | Ember Canister, Gloom Wave, Through Charge, Wall Flare, Quake Line, Cinder Toss, Sun Curve |
| Charge | 왼쪽을 누르고 있으면 멀어지고, 떼면 나간다 | Ground Swell |
| Steer | 왼쪽 클릭으로 쓰고, 누르고 있는 동안 시선을 따라 휜다 | Flame Curtain |
| AimPoint | 바닥을 조준하고 왼쪽 클릭 | Rift Step |
| Distance | 왼쪽 = 멀리, 오른쪽 = 가까이, 키를 다시 눌러 던진다 | Night Orb |
| MapPoints | 지도에서 왼쪽 클릭으로 고른다. 여러 곳이면 오른쪽 클릭으로 쓴다 | Smoke Call, Mortar Rain, Far Gate |

- 스킬을 들면 무기가 내려가고 쏠 수 없다. 같은 키, 무기 키, Esc(지도)로 내린다. 쓰고 나면 무기를 다시 꺼내는 시간이 든다.
- Rift Step·Far Gate는 시전하는 동안 움직일 수 없다. Far Gate는 X를 다시 누르면 취소되고, 쓴 포인트는 돌아오지 않는다.
- 이동 스킬과 Second Flame은 구매 단계에 쓸 수 없다(스폰 장벽 대신). 나머지는 쓸 수 있다.
- 지도에서 쓸 수 없는 자리(사거리 밖, 바닥 없음, 설 자리 없음)는 원이 빨갛게 보이고 고를 수 없다.

## 3. 외형

- 요원 정의의 `Body.Mesh`가 몸 메시다. 메시와 애니메이션은 `Content/ValorantAsset/`(저장소에 올리지 않는 로컬 에셋)에서 읽고, 없으면 마네킹으로 보인다.
- 네트워크: 서버가 캐릭터의 `AgentClass`를 정하고 모두에게 복제한다. 각 머신이 `ApplyAgentBody()`로 자기 화면의 메시·애니메이션을 바꾼다.
  서버도 같은 몸으로 바꾸므로 피격 판정 위치가 화면과 같다. 나중에 들어온 사람에게도 복제 값으로 같은 외형이 보인다.
- 3인칭 애니메이션은 `UValorAgentBodyAnimInstance`(C++)가 네 요원에 같이 쓴다. 1인칭 팔은 받아 둔 것이 Phoenix뿐이라 네 요원이 같이 쓴다.
- 데스매치에는 요원이 없어 마네킹 그대로다.

## 4. 스킬 틀

| 항목 | 규칙 |
|---|---|
| 칸 | C(Ability1) / Q(Ability2) / E(Signature) / X(Ultimate). 키는 설정에서 바꾼다 |
| 충전 | PlayerState에 둔다(죽고 다시 스폰돼도 남는다). 다음 라운드로 가져가고, 경제 초기화 라운드(1·13라운드)에는 무료 충전만 남는다 |
| 시그니처 | `FreeChargesPerRound`만큼 매 라운드 무료. `RechargeSeconds`·`RechargeKills`가 있으면 라운드 중에도 무료 수까지 다시 찬다 |
| 구매 | `Cost > 0`인 칸만 상점(ABILITIES 열)에서 최대 충전까지 산다. 이번 라운드에 산 충전은 되판다 |
| 궁극기 | 포인트가 `UltimatePointsRequired`만큼 모이면 쓴다(쓰면 0). 처치·사망·설치·해체 각 1점 |

흐름: 키 → `UValorAbilityCastComponent`(손 상태를 바로 예측) → `ServerCast`(버튼·정도·조준·지도 XY만 보냄) → 서버가 `ValorAbilityCastRules`로 시각·자리·비용을 다시 확인
→ GAS 어빌리티의 `ActivateAgentAbility` → 효과 액터 생성(복제).

- 손 상태는 모두에게 복제되어, 상대 화면에서도 무기를 내리고 던지는 자세가 보인다.
- 효과는 예측하지 않는다. 왕복 시간만큼 늦게 보이는 대신, 거부된 연막이 보였다 사라지는 일이 없다.
- 상태 이상(섬광·어지러움·근시)은 서버가 맞은 사람을 정하고 그 사람에게만 시간을 보낸다. 아군도 걸리고, 어지러움·근시는 쓴 사람은 걸리지 않는다.
- 어지러움의 감속은 피격 감속과 같은 경로(`ApplyBulletTag`)라 이동 예측과 어긋나지 않는다.
- 스킬 피해는 아군과 자신에게 33%만 들어간다.
- 라운드가 시작되면 스킬 물체를 모두 정리한다.

## 5. 효과 부품

| 부품 | 클래스 | 동작 |
|---|---|---|
| 공통 부모 | `AValorAbilityActor` | 만든 사람과 팀을 기억, 수명, 피해, 라운드 시작 정리 |
| 투척물 | `AValorAbilityProjectile` | 튕기거나 붙고, 옆으로 휠 수 있다. 퓨즈·착지 때 효과를 만든다. 캐릭터는 통과 |
| 연막 | `AValorSmokeCloud` | 서버 시각에 맞춰 펼쳐진다. 시야를 막고 탄은 막지 않는다. 섬광·정찰·봇·핑의 시야 판정도 가린다 |
| 지대 | `AValorAreaZone` | 반경 안에 초당 피해나 회복(팀 또는 자신) |
| 섬광 | `AValorFlashBurst` | 시선 각도와 가림으로 눈부심 시간을 정한다 |
| 움직이는 효과 | `AValorAbilityMover` | 시작점·방향·거리만 복제하고 각 머신이 위치를 계산한다(파동, 연막 구체) |
| 벽 너머 장치 | `AValorWallCharge` | 도화선 뒤 터진다(피해 또는 섬광) |
| 불벽 | `AValorFlameCurtain` | 자라는 동안 시선을 따라 휜다. 닿으면 피해, 쓴 사람은 회복 |
| 되돌아올 자리 | `AValorFlameReturn` | 죽음 대신 이 자리로 돌린다. 들고 있던 스파이크는 쓰러진 곳에 떨어진다 |

모양은 엔진 기본 도형이다. 이펙트와 소리는 디자인 단계에서 붙인다. 봇은 스킬을 쓰지 않는다.
지도 배경은 맵마다 그림을 만들지 않고, 지도를 펼 때 위에서 한 번 찍는다. 지붕이 있는 곳은 지붕이 보일 수 있다.

## 6. 요원 선택

- 경기 시작 전(접속 대기 뒤)과 새 경기마다 선택 단계(기본 30초, `?SelectTime=`)가 있다. 이동·사격 불가, 선택 창이 뜨고 커서가 보인다.
- 카드에 이름·역할·스킬 이름이 보인다. 클릭해 고르고(SELECTED) LOCK IN으로 확정한다(LOCKED). 같은 팀이 확정한 요원은 고를 수 없다(TAKEN: 이름).
- 사람이 모두 확정하면 1초 뒤 1라운드. 시간이 끝나면 고른 요원으로 자동 확정하고, 안 골랐거나 이미 쓰였으면 같은 팀이 안 쓴 첫 요원을 준다(다 쓰였으면 중복 허용).
- 봇은 선택 시작에 남은 요원을 바로 확정한다.
- 상태: PlayerState(요원 클래스, 확정 여부), GameState(요원 목록), 서버 RPC(`ServerSelectAgent`, `ServerLockAgent`) → 게임 모드가 검사.
- 경기 모드의 `bUseAgentSelect`를 끄면 선택 없이 기본 요원(`DefaultAgentClass`)으로 시작한다.

## 7. 새 요원 만들기

- `UValorAgentDefinition`을 상속해 이름, 역할, 색, 몸 메시, 네 칸을 정한다(`UValorAgent_Omen` 참고). BP로 만들어도 된다.
- 스킬은 `UValorAgentAbility`를 상속해 생성자에서 `CastConfig`를 정하고 `ActivateAgentAbility`(서버에서만 불림)를 구현한다.
- 고를 수 있는 목록은 게임 모드의 `AvailableAgents`다.

## 8. 개발용 명령과 확인 도구

| 명령 / 도구 | 내용 |
|---|---|
| `ValorAgent Omen` | 경기 중에 요원을 바꾼다(외형·스킬 모두) |
| `ValorUltPoints 8`, `ValorCredits 9000` | 궁극기 포인트, 크레딧 |
| `Valor.Match.Rules.Abilities` | 라운드 시작 충전, 구매 조건, 포인트 상한, 요원 자동 배정 |
| `Valor.Abilities.*` | 손 상태·비용·재충전 규칙, 자리 찾기(바닥·층·벽 너머), 지도 좌표, 요원 정의 |
| `Valor.Tools.AgentKitsBrimstone` / `Omen` / `Breach` / `Phoenix` | 혼자 + 허수아비 봇: 스킬 넷을 실제 키·마우스로 쓰고 효과·충전·재충전·라운드 정리 확인, 화면 저장(`Saved/AgentKits`) |
| `Valor.Tools.AgentSelect` | 혼자 + 봇: 실제 마우스로 고르기·LOCK IN, 아군이 확정한 요원 못 고름, 고른 요원의 외형·스킬 |
| `Valor.Tools.AgentBodyCapture` | 네 요원의 자세별 3인칭 화면 저장 |
| `Scripts/RunDediTool.sh AgentNet "<맵 URL>"` | 데디 서버 + 클라 2: 외형·손 상태·효과의 복제, 상태 이상이 맞은 사람에게만 가는지, 경기 중 요원 변경, 되돌아오기, 지도 연막 |
