#!/bin/bash
# 데디 서버 네트워크 도구 실행: 서버 1(데디) + 클라 A + 클라 B를 띄우고 결과를 모은다.
#
#   Scripts/RunDediTool.sh <도구> "<서버 맵 URL>"
#   예) Scripts/RunDediTool.sh TagNet "/Game/Maps/ThridPersonExampleMap?game=DM"
#
# 도구 이름은 Valor.Tools.<도구>.Server / ClientA / ClientB 자동화 테스트를 가리킨다(Source/Valor/Tests/ValorNetToolCommon.h).
# - 서버가 포트를 연 뒤 A를, A가 서버에 들어간 뒤 B를 띄운다(고정 대기 대신 로그를 보고 기다린다).
# - 클라는 맵 없이 켜서(메인 메뉴) 테스트가 직접 127.0.0.1로 참가한다.
# - 에디터 실행 파일로 돌리므로(쿠킹 없음) 빌드는 에디터를 끈 상태에서 먼저 해 둔다.
# - 이 PC에 다른 서버가 7777을 쓰고 있으면 서버가 바로 꺼진다(Menu.md).
# 환경 변수:
#   UE_EDITOR     UnrealEditor.exe 경로(기본: D:/Unreal Projects/Unreal5/Engine/Binaries/Win64/UnrealEditor.exe)
#   SERVER_ARGS   서버에 더할 인자(예: -LogCmds="LogValorMovement Verbose")
#   CLIENT_ARGS   클라에 더할 인자
# 로그: Saved/Logs/<도구>Server.log, <도구>ClientA.log, <도구>ClientB.log. 셋 다 통과하면 종료 코드 0.

export MSYS_NO_PATHCONV=1
TOOL="$1"
SERVER_URL="$2"
if [ -z "$TOOL" ] || [ -z "$SERVER_URL" ]; then
  echo "사용법: $0 <도구> \"<서버 맵 URL>\""
  exit 2
fi

ROOT="$(cd "$(dirname "$0")/.." && (pwd -W 2>/dev/null || pwd))"
EDITOR="${UE_EDITOR:-D:/Unreal Projects/Unreal5/Engine/Binaries/Win64/UnrealEditor.exe}"
PROJECT="$ROOT/Valor.uproject"
LOGDIR="$ROOT/Saved/Logs"
# 테스트 창은 그래픽이 필요 없으므로 가상 그림자·Lumen을 끈다(첫 프레임 GPU 멈춤(TDR) 방지).
LIGHT="-dpcvars=r.Shadow.Virtual.Enable=0,r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=0"
SERVER_LOG="$LOGDIR/${TOOL}Server.log"
A_LOG="$LOGDIR/${TOOL}ClientA.log"
B_LOG="$LOGDIR/${TOOL}ClientB.log"
rm -f "$SERVER_LOG" "$A_LOG" "$B_LOG"

# 로그 파일에 문구가 나올 때까지 기다린다(최대 초). 시간 안에 나오지 않으면 1.
wait_for() {
  local FILE="$1" PATTERN="$2" LIMIT="$3"
  for ((i = 0; i < LIMIT; i++)); do
    grep -aq "$PATTERN" "$FILE" 2>/dev/null && return 0
    sleep 1
  done
  return 1
}

"$EDITOR" "$PROJECT" "$SERVER_URL" -server -unattended -nosound $SERVER_ARGS \
  -abslog="$SERVER_LOG" -ExecCmds="Automation RunTests Valor.Tools.$TOOL.Server; Quit" > /dev/null 2>&1 &
SERVER_PID=$!
if ! wait_for "$SERVER_LOG" "listening on port" 180; then
  echo "== 서버가 포트를 열지 못했습니다(로그: $SERVER_LOG)"
  grep -aE "Error|LogValorServer" "$SERVER_LOG" | tail -5
  kill $SERVER_PID 2>/dev/null
  exit 1
fi

"$EDITOR" "$PROJECT" -game -windowed -ResX=960 -ResY=540 -WinX=0 -WinY=40 -nosound $LIGHT $CLIENT_ARGS \
  -abslog="$A_LOG" -ExecCmds="Automation RunTests Valor.Tools.$TOOL.ClientA; Quit" > /dev/null 2>&1 &
A_PID=$!
# A가 서버에 들어간 뒤 B를 띄운다(A가 먼저 들어와야 이름·팀·자리 순서가 고정된다).
wait_for "$A_LOG" "Welcomed by server" 180 || echo "== A가 180초 안에 들어가지 못했습니다"

"$EDITOR" "$PROJECT" -game -windowed -ResX=960 -ResY=540 -WinX=970 -WinY=40 -nosound $LIGHT $CLIENT_ARGS \
  -abslog="$B_LOG" -ExecCmds="Automation RunTests Valor.Tools.$TOOL.ClientB; Quit" > /dev/null 2>&1 &
B_PID=$!

wait $B_PID
wait $A_PID
wait $SERVER_PID

STATUS=0
for ROLE in Server ClientA ClientB; do
  LOG="$LOGDIR/${TOOL}${ROLE}.log"
  RESULT=$(grep -aoE "Result=\{[A-Za-z]+\} Name=\{[A-Za-z]+\}" "$LOG" | head -1)
  echo "== $ROLE: ${RESULT:-no result}"
  [[ "$RESULT" == *"Success"* ]] || STATUS=1
  # 도구가 남긴 정보 줄(대문자 접두어: MATCHNET, TPNET, CYCLE ...)과 실패 줄.
  grep -aE "LogAutomationController: (Error: )?[A-Z]{4,} |LogAutomationController: Error: .*(실패|않았|없)" "$LOG" | grep -av "Test Completed" \
    | sed 's/^.*LogAutomationController: //' | head -30
done
exit $STATUS
