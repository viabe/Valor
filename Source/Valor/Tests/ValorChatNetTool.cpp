#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Tests/ValorNetToolCommon.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 채팅·핑(7-4, 데디 서버 + 클라 A·B, 대기실에서 경기를 시작하지 않고)
//  1) 서버가 둘을 같은 팀(A)으로. A가 실제 키로 Enter → "hello team" → Enter(팀 채팅), 바닥을 보고 Z(핑).
//     B는 팀 채팅과 A의 핑을 받는다(캡처). B가 모두 채팅 "ready"를 보내면 서버가 B를 B 팀으로 옮긴다.
//  2) 다른 팀: A가 팀 채팅 "secret plan"(B는 못 받음), Shift+Enter → "gl hf" → Enter(모두 채팅, 입력 칸 캡처),
//     제어 문자와 300자 글(서버가 거름: 120자), 다시 핑(B는 못 봄).
//  3) B가 모두 채팅 8개를 한 번에: 서버는 5개만 보내고 B에게 "TOO MANY" 안내. A는 5개를 받는다.
// 로그는 CHATNET으로 시작한다. 캡처: Saved/ChatNet.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh ChatNet "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=3"
// =====================================================================================================

namespace ValorChatNetTool
{
	using namespace ValorNetTool;

	AValorPlayerController* FindServerController(UWorld& World, const TCHAR* Name)
	{
		for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(It->Get());
			if (Controller && Controller->PlayerState && Controller->PlayerState->GetPlayerName() == Name)
			{
				return Controller;
			}
		}
		return nullptr;
	}

	EValorTeam TeamOf(const UWorld& World, const TCHAR* Name)
	{
		const AValorPlayerState* State = FindPlayerState<AValorPlayerState>(World, Name);
		return State ? State->GetTeam() : EValorTeam::None;
	}

	class FValorChatNetCommand : public IAutomationLatentCommand
	{
	public:
		FValorChatNetCommand(FAutomationTestBase* InTest, ERole InRole)
			: Test(InTest)
			, Role(InRole)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ChatNet"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 150.0)
			{
				Test->AddError(FString::Printf(TEXT("CHATNET %s 150초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}
			UWorld* World = FindGameWorld();
			if (!World)
			{
				return false;
			}
			return Role == ERole::Server ? UpdateServer(Now, *World) : (Role == ERole::ClientA ? UpdateClientA(Now, *World) : UpdateClientB(Now, *World));
		}

	private:
		bool UpdateServer(double Now, UWorld& World)
		{
			AValorPlayerController* A = FindServerController(World, NameA());
			AValorPlayerController* B = FindServerController(World, NameB());
			switch (Step)
			{
			case 0:
			{
				AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
				AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
				if (!A || !B || !StateA || !StateB || !A->GetPawn() || !B->GetPawn())
				{
					return false;
				}
				StateA->SetTeam(EValorTeam::TeamA);
				StateB->SetTeam(EValorTeam::TeamA);
				Test->AddInfo(TEXT("CHATNET Server: both on team A"));
				Step = 1;
				return false;
			}

			case 1:
			{
				// B의 "ready"(모두 채팅)를 받으면 B를 상대 팀으로.
				if (!A || !B || B->GetServerAcceptedChatCount() < 1)
				{
					return false;
				}
				FindPlayerState<AValorPlayerState>(World, NameB())->SetTeam(EValorTeam::TeamB);
				Test->AddInfo(TEXT("CHATNET Server: B moved to team B"));
				Step = 2;
				return false;
			}

			case 2:
				// 끝 무렵 받은 수를 기록해 둔다(클라가 나가면 컨트롤러가 사라진다).
				if (A && B)
				{
					ChatsA = A->GetServerAcceptedChatCount();
					PingsA = A->GetServerAcceptedPingCount();
					ChatsB = B->GetServerAcceptedChatCount();
					EnemyRequestsA = A->GetServerEnemyPingRequestCount();
					EnemyAcceptedA = A->GetServerEnemyPingAcceptedCount();
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CHATNET Server accepted: A chats=%d pings=%d enemyPings=%d/%d, B chats=%d"), ChatsA, PingsA, EnemyAcceptedA, EnemyRequestsA, ChatsB));
				Expect(ChatsA == 4, TEXT("A의 채팅 4개(hello team, secret plan, gl hf, 긴 글)"));
				Expect(PingsA == 6, TEXT("A의 핑 6개(위치, 위치+위험, 아군을 적이라 한 것, 적 발견, 위치)"));
				Expect(EnemyRequestsA == 2 && EnemyAcceptedA == 1, TEXT("적 발견 요청 2개 중 1개만 인정(아군은 위치로)"));
				Expect(ChatsB == 6, TEXT("B의 채팅 6개(ready + 8개 중 제한 안 5개)"));
				Step = 3;
				return false;

			case 3:
				return CountHumans(World) == 0;

			default:
				return true;
			}
		}

		bool UpdateClientA(double Now, UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			if (!Controller)
			{
				return false;
			}
			if (Step == 0 && !Join.Update(World, Role))
			{
				return false;
			}
			switch (Step)
			{
			case 0:
				if (TeamOf(World, NameA()) != EValorTeam::TeamA || TeamOf(World, NameB()) != EValorTeam::TeamA)
				{
					return false;
				}
				// 1) 팀 채팅: 실제 키로 Enter → 글자 → Enter.
				Press(*Controller, EKeys::Enter);
				Test->TestTrue(TEXT("CHATNET A Enter로 입력 칸 열림"), Controller->IsChatOpen());
				Test->TestEqual(TEXT("CHATNET A Enter = 팀 채팅"), Controller->GetChatChannel(), EValorChatChannel::Team);
				Type(*Controller, TEXT("hello team"));
				// 입력 칸이 열린 동안 W는 글자다(이동으로 가지 않는다).
				Press(*Controller, EKeys::W);
				Press(*Controller, EKeys::BackSpace);
				Test->TestEqual(TEXT("CHATNET A 입력 칸 글자"), Controller->GetChatDraft(), FString(TEXT("hello team")));
				Press(*Controller, EKeys::Enter);
				Test->TestFalse(TEXT("CHATNET A 보내면 입력 칸 닫힘"), Controller->IsChatOpen());
				Step = 1;
				return false;

			case 1:
				// 내 팀 채팅이 나에게도 돌아온다.
				if (!HasMessage(*Controller, NameA(), TEXT("hello team"), EValorChatChannel::Team))
				{
					return false;
				}
				// 핑: 바닥을 보고 Z.
				Controller->SetControlRotation(FRotator(-35.0f, Controller->GetControlRotation().Yaw, 0.0f));
				Step = 2;
				WaitUntil = Now + 0.2;
				return false;

			case 2:
				Press(*Controller, EKeys::Z);
				Step = 3;
				return false;

			case 3:
				if (!HasPing(*Controller, NameA()))
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CHATNET A own ping at %s"), *Controller->GetPings().Last().Location.ToString()));
				Test->TestEqual(TEXT("CHATNET A 바닥 핑 = 위치"), FindPing(*Controller, NameA())->Type, EValorPingType::Location);
				Step = 30;
				WaitUntil = Now + 0.5;
				return false;

			case 30:
				// 7-6 위험: 핑 키를 빨리 두 번(두 번째가 위험).
				Press(*Controller, EKeys::Z);
				Press(*Controller, EKeys::Z);
				Step = 31;
				return false;

			case 31:
			{
				const AValorPlayerController::FPingMarker* Ping = FindPing(*Controller, NameA());
				if (!Ping || Ping->Type != EValorPingType::Danger)
				{
					return false;
				}
				DangerTime = Ping->LocalTime;
				Test->AddInfo(TEXT("CHATNET A danger ping"));
				// 보내기 제한(3초에 3개)이 풀린 뒤에.
				Step = 32;
				WaitUntil = Now + 3.2;
				return false;
			}

			case 32:
			{
				// 7-6 서버 검사: 아군(B)을 적 발견이라고 보내면 서버가 위치 핑으로 바꾼다.
				const AValorCharacter* B = FindCharacter(World, NameB());
				if (!B)
				{
					return false;
				}
				Controller->ServerPing(B->GetActorLocation(), EValorPingType::Enemy, const_cast<AValorCharacter*>(B));
				Step = 33;
				return false;
			}

			case 33:
			{
				const AValorPlayerController::FPingMarker* Ping = FindPing(*Controller, NameA());
				if (!Ping || Ping->LocalTime <= DangerTime)
				{
					return false;
				}
				Test->TestEqual(TEXT("CHATNET A 아군을 적 발견으로 → 위치 핑"), Ping->Type, EValorPingType::Location);
				Step = 4;
				return false;
			}

			case 4:
				// 2) B가 상대 팀이 되면.
				if (TeamOf(World, NameB()) != EValorTeam::TeamB)
				{
					return false;
				}
				Controller->ValorTeamSay(TEXT("secret plan"));
				// Shift+Enter = 모두 채팅. 누름 상태(IsInputKeyDown)는 다음 입력 처리에서 바뀌므로 Shift를 먼저 누르고 다음 프레임에 Enter.
				Controller->InputKey(FInputKeyParams(EKeys::LeftShift, IE_Pressed, 1.0, false));
				Step = 40;
				WaitUntil = Now + 0.1;
				return false;

			case 40:
				Press(*Controller, EKeys::Enter);
				Controller->InputKey(FInputKeyParams(EKeys::LeftShift, IE_Released, 0.0, false));
				Test->TestEqual(TEXT("CHATNET A Shift+Enter = 모두 채팅"), Controller->GetChatChannel(), EValorChatChannel::All);
				Step = 41;
				WaitUntil = Now + 0.1;
				return false;

			case 41:
				// Shift를 뗀 것이 반영된 뒤에 친다(아니면 대문자).
				Type(*Controller, TEXT("gl hf"));
				Step = 5;
				WaitUntil = Now + 0.3;
				return false;

			case 5:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("ClientA_Typing.png"), true, false);
				Step = 6;
				WaitUntil = Now + 0.5;
				return false;

			case 6:
				Press(*Controller, EKeys::Enter);
				Controller->ServerSendChat(FString(TEXT("bad\x01\n")) + FString::ChrN(300, TEXT('z')), EValorChatChannel::All);
				Step = 60;
				return false;

			case 60:
			{
				// 7-6 적 발견: 상대가 된 B를 보고 Z.
				const AValorCharacter* B = FindCharacter(World, NameB());
				if (!B)
				{
					return false;
				}
				FVector ViewLocation;
				FRotator ViewRotation;
				Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
				Controller->SetControlRotation((B->GetActorLocation() - ViewLocation).Rotation());
				Step = 61;
				WaitUntil = Now + 0.3;
				return false;
			}

			case 61:
				EnemyPingSendTime = Controller->GetChatTime();
				Press(*Controller, EKeys::Z);
				Step = 62;
				return false;

			case 62:
			{
				const AValorPlayerController::FPingMarker* Ping = FindPing(*Controller, NameA());
				if (!Ping || Ping->LocalTime < EnemyPingSendTime)
				{
					return false;
				}
				const AValorCharacter* B = FindCharacter(World, NameB());
				const float Distance = B ? FVector::Dist(Ping->Location, B->GetActorLocation()) : -1.0f;
				Test->AddInfo(FString::Printf(TEXT("CHATNET A enemy ping type=%d distToB=%.0f"), static_cast<int32>(Ping->Type), Distance));
				Test->TestEqual(TEXT("CHATNET A 보이는 상대 = 적 발견"), Ping->Type, EValorPingType::Enemy);
				Test->TestTrue(TEXT("CHATNET A 적 발견 핑은 적 위치"), Distance >= 0.0f && Distance < 50.0f);
				Test->TestTrue(TEXT("CHATNET A 적 발견 무전 줄"), CountMessages(*Controller, NameA(), TEXT("Enemy spotted")) == 1);
				Step = 63;
				WaitUntil = Now + 0.3;
				return false;
			}

			case 63:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("ClientA_EnemyPing.png"), true, false);
				Controller->SetControlRotation(FRotator(-35.0f, Controller->GetControlRotation().Yaw + 90.0f, 0.0f));
				Step = 64;
				WaitUntil = Now + 0.5;
				return false;

			case 64:
				// 상대 팀에게는 가지 않는 위치 핑.
				Press(*Controller, EKeys::Z);
				Step = 7;
				return false;

			case 7:
			{
				// 3) B가 한 번에 보낸 8개 중 5개만 온다.
				const int32 Bursts = CountMessages(*Controller, NameB(), TEXT("burst"));
				if (Bursts < 5)
				{
					return false;
				}
				if (BurstSeenTime < 0.0)
				{
					BurstSeenTime = Now;
				}
				if (Now - BurstSeenTime < 2.0)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CHATNET A received bursts=%d log=%d"), Bursts, Controller->GetChatLog().Num()));
				Test->TestEqual(TEXT("CHATNET A 보내기 제한: B의 8개 중 5개"), Bursts, 5);
				Test->TestTrue(TEXT("CHATNET A 상대의 모두 채팅 ready 받음"), HasMessage(*Controller, NameB(), TEXT("ready"), EValorChatChannel::All));
				return true;
			}

			default:
				return true;
			}
		}

		bool UpdateClientB(double Now, UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			if (!Controller)
			{
				return false;
			}
			if (Step == 0 && !Join.Update(World, Role))
			{
				return false;
			}
			switch (Step)
			{
			case 0:
			{
				// 1) 같은 팀: A의 팀 채팅과 핑. 7-6: 위험 핑과 무전 줄.
				const AValorPlayerController::FPingMarker* Ping = FindPing(*Controller, NameA());
				if (!HasMessage(*Controller, NameA(), TEXT("hello team"), EValorChatChannel::Team) || !Ping || Ping->Type != EValorPingType::Danger)
				{
					return false;
				}
				DangerTime = Ping->LocalTime;
				Test->TestTrue(TEXT("CHATNET B 위험 무전 줄"), CountMessages(*Controller, NameA(), TEXT("Watch out here")) == 1);
				Test->AddInfo(TEXT("CHATNET B got team chat and danger ping from A"));
				Step = 1;
				WaitUntil = Now + 0.3;
				return false;
			}

			case 1:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("ClientB_TeamChatPing.png"), true, false);
				Step = 2;
				WaitUntil = Now + 0.5;
				return false;

			case 2:
			{
				// 아군인 나를 적 발견이라 한 핑은 서버가 위치 핑으로 바꿔 보낸다.
				const AValorPlayerController::FPingMarker* Ping = FindPing(*Controller, NameA());
				if (!Ping || Ping->LocalTime <= DangerTime)
				{
					return false;
				}
				Test->TestEqual(TEXT("CHATNET B 아군을 적이라 한 핑 = 위치"), Ping->Type, EValorPingType::Location);
				Test->TestEqual(TEXT("CHATNET B 적 발견 무전 줄 없음"), CountMessages(*Controller, NameA(), TEXT("Enemy spotted")), 0);
				FirstPingTime = Ping->LocalTime;
				Controller->ValorSay(TEXT("ready"));
				ReadyTime = Now;
				Step = 3;
				return false;
			}

			case 3:
			{
				// 2) 다른 팀: 모두 채팅과 거른 긴 글은 오고, 팀 채팅·핑은 오지 않는다.
				const FValorChatMessage* Long = FindMessageStarting(*Controller, NameA(), TEXT("bad"));
				if (TeamOf(World, NameB()) != EValorTeam::TeamB || !HasMessage(*Controller, NameA(), TEXT("gl hf"), EValorChatChannel::All) || !Long)
				{
					return false;
				}
				if (LongSeenTime < 0.0)
				{
					LongSeenTime = Now;
					return false;
				}
				// 핑이 올 시간을 준다.
				if (Now - LongSeenTime < 3.0)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CHATNET B long message len=%d"), Long->Text.Len()));
				Test->TestEqual(TEXT("CHATNET B 긴 글은 120자"), Long->Text.Len(), ValorChatRules::MaxMessageLength);
				Test->TestTrue(TEXT("CHATNET B 제어 문자 빠짐"), Long->Text.StartsWith(TEXT("badzzz")));
				Test->TestFalse(TEXT("CHATNET B 상대 팀 채팅 못 받음"), CountMessages(*Controller, NameA(), TEXT("secret")) > 0);
				Test->TestEqual(TEXT("CHATNET B 상대의 적 발견 무전 못 받음"), CountMessages(*Controller, NameA(), TEXT("Enemy spotted")), 0);
				const AValorPlayerController::FPingMarker* Ping = FindPing(*Controller, NameA());
				Test->TestTrue(TEXT("CHATNET B 상대 핑 못 봄(처음 핑 그대로)"), !Ping || Ping->LocalTime == FirstPingTime);
				// A가 아직 있을 때 음소거를 본다(7-6).
				Step = 6;
				return false;
			}

			case 4:
				// 3) 보내기 제한: 8개를 한 번에.
				for (int32 Index = 0; Index < 8; ++Index)
				{
					Controller->ValorSay(FString::Printf(TEXT("burst %d"), Index));
				}
				Step = 5;
				WaitUntil = Now + 2.0;
				return false;

			case 5:
			{
				int32 Notices = 0;
				for (const AValorPlayerController::FChatLogEntry& Entry : Controller->GetChatLog())
				{
					Notices += Entry.bNotice ? 1 : 0;
				}
				const int32 Bursts = CountMessages(*Controller, NameB(), TEXT("burst"));
				Test->AddInfo(FString::Printf(TEXT("CHATNET B own bursts=%d notices=%d"), Bursts, Notices));
				Test->TestEqual(TEXT("CHATNET B 내 글 5개만 돌아옴"), Bursts, 5);
				Test->TestEqual(TEXT("CHATNET B 막힌 3개마다 안내"), Notices, 3);
				// A가 받는 것을 볼 시간을 주고 끝낸다.
				Step = 9;
				WaitUntil = Now + 4.0;
				return false;
			}

			case 6:
				// 7-6 음소거: 콘솔로 A를 음소거하고 설정 창 PLAYERS 탭을 캡처.
				Controller->ValorMute(TEXT("neta"));
				Test->TestTrue(TEXT("CHATNET B 음소거(대소문자 무시)"), Controller->IsChatMuted(NameA()) && Controller->IsPingMuted(NameA()));
				Controller->SetSettingsOpen(true);
				Controller->SettingsTab = 3;
				Step = 7;
				WaitUntil = Now + 0.4;
				return false;

			case 7:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("ClientB_PlayersTab.png"), true, false);
				Step = 8;
				WaitUntil = Now + 0.5;
				return false;

			case 8:
				Controller->SetSettingsOpen(false);
				Controller->ValorMute(NameA());
				Test->TestFalse(TEXT("CHATNET B 다시 누르면 풀림"), Controller->IsChatMuted(NameA()) || Controller->IsPingMuted(NameA()));
				Controller->ValorMute(NameA());
				Controller->ValorUnmuteAll();
				Test->TestFalse(TEXT("CHATNET B 모두 풀기"), Controller->IsChatMuted(NameA()) || Controller->IsPingMuted(NameA()));
				// 3) 보내기 제한으로.
				Step = 4;
				WaitUntil = FMath::Max(Now, ReadyTime + 5.5);
				return false;

			default:
				return true;
			}
		}

		// 실제 키보드와 같은 경로(뷰포트 → 컨트롤러 InputKey). 채팅이 누름을 받으므로 같은 프레임에 떼도 된다.
		static void Press(AValorPlayerController& Controller, const FKey& Key)
		{
			Controller.InputKey(FInputKeyParams(Key, IE_Pressed, 1.0, false));
			Controller.InputKey(FInputKeyParams(Key, IE_Released, 0.0, false));
		}

		static void Type(AValorPlayerController& Controller, const TCHAR* Text)
		{
			for (const TCHAR* Character = Text; *Character; ++Character)
			{
				if (*Character == TEXT(' '))
				{
					Press(Controller, EKeys::SpaceBar);
				}
				else
				{
					Press(Controller, FKey(FName(FString::Chr(FChar::ToUpper(*Character)))));
				}
			}
		}

		static bool HasMessage(const AValorPlayerController& Controller, const TCHAR* Sender, const TCHAR* Text, EValorChatChannel Channel)
		{
			for (const AValorPlayerController::FChatLogEntry& Entry : Controller.GetChatLog())
			{
				if (!Entry.bNotice && Entry.Message.SenderName == Sender && Entry.Message.Text == Text && Entry.Message.Channel == Channel)
				{
					return true;
				}
			}
			return false;
		}

		static int32 CountMessages(const AValorPlayerController& Controller, const TCHAR* Sender, const TCHAR* Prefix)
		{
			int32 Count = 0;
			for (const AValorPlayerController::FChatLogEntry& Entry : Controller.GetChatLog())
			{
				Count += !Entry.bNotice && Entry.Message.SenderName == Sender && Entry.Message.Text.StartsWith(Prefix) ? 1 : 0;
			}
			return Count;
		}

		static const FValorChatMessage* FindMessageStarting(const AValorPlayerController& Controller, const TCHAR* Sender, const TCHAR* Prefix)
		{
			for (const AValorPlayerController::FChatLogEntry& Entry : Controller.GetChatLog())
			{
				if (!Entry.bNotice && Entry.Message.SenderName == Sender && Entry.Message.Text.StartsWith(Prefix))
				{
					return &Entry.Message;
				}
			}
			return nullptr;
		}

		static const AValorPlayerController::FPingMarker* FindPing(const AValorPlayerController& Controller, const TCHAR* Sender)
		{
			return Controller.GetPings().FindByPredicate([Sender](const AValorPlayerController::FPingMarker& Ping) { return Ping.SenderName == Sender; });
		}

		static bool HasPing(const AValorPlayerController& Controller, const TCHAR* Sender)
		{
			return FindPing(Controller, Sender) != nullptr;
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("CHATNET %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		FString OutputDirectory;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		double BurstSeenTime = -1.0;
		double LongSeenTime = -1.0;
		double ReadyTime = 0.0;
		double FirstPingTime = -1.0;
		int32 ChatsA = 0;
		int32 PingsA = 0;
		int32 ChatsB = 0;
		int32 EnemyRequestsA = 0;
		int32 EnemyAcceptedA = 0;
		double DangerTime = -1.0;
		double EnemyPingSendTime = -1.0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorChatNetServerTool, "Valor.Tools.ChatNet.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorChatNetServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorChatNetTool::FValorChatNetCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorChatNetClientATool, "Valor.Tools.ChatNet.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorChatNetClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorChatNetTool::FValorChatNetCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorChatNetClientBTool, "Valor.Tools.ChatNet.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorChatNetClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorChatNetTool::FValorChatNetCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
