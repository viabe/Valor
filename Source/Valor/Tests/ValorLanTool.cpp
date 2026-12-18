#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorPlayerController.h"
#include "Session/ValorLanSubsystem.h"
#include "Session/ValorSessionSubsystem.h"
#include "Tests/ValorNetToolCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 같은 망 서버 목록(8-3). 데디 서버(?ServerName=LAN TEST) + 클라 A·B.
//  - 서버: 맵이 열리면 LAN에 알린다. 두 사람이 들어왔다 나가면 끝.
//  - A: 메인 메뉴에서 찾기 → LAN TEST(0명, LOBBY)가 목록에 있음 → 그 줄의 JOIN(메뉴와 같은 함수)으로 참가.
//  - B: 사람 수가 1 이상(A가 들어감)으로 바뀐 것이 보일 때까지 다시 찾음 → 참가. A는 B가 들어오면 나간다.
// 로그는 LAN으로 시작한다.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh Lan "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=3?ServerName=LAN TEST"
// =====================================================================================================
namespace ValorLanTool
{
	using namespace ValorNetTool;

	const FValorLanServer* FindTestServer(const UValorLanSubsystem& Lan)
	{
		return Lan.GetLanServers().FindByPredicate([](const FValorLanServer& Server) { return Server.Name == TEXT("LAN TEST"); });
	}

	class FValorLanCommand : public IAutomationLatentCommand
	{
	public:
		FValorLanCommand(FAutomationTestBase* InTest, ERole InRole)
			: Test(InTest)
			, Role(InRole)
		{
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 120.0)
			{
				Test->AddError(FString::Printf(TEXT("LAN %s 120초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
				return true;
			}
			UWorld* World = FindGameWorld();
			if (!World)
			{
				return false;
			}
			return Role == ERole::Server ? UpdateServer(*World) : UpdateClient(Now, *World);
		}

	private:
		bool UpdateServer(UWorld& World)
		{
			const UValorLanSubsystem* Lan = UValorLanSubsystem::Get(&World);
			const int32 Humans = CountHumans(World);
			switch (Step)
			{
			case 0:
				if (Lan && Lan->IsAdvertising())
				{
					Test->AddInfo(TEXT("LAN Server: advertising"));
					Step = 1;
				}
				return false;
			case 1:
				if (Humans >= 2)
				{
					Test->AddInfo(TEXT("LAN Server: both joined"));
					Step = 2;
				}
				return false;
			default:
				return Humans == 0;
			}
		}

		bool UpdateClient(double Now, UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			UValorLanSubsystem* Lan = UValorLanSubsystem::Get(&World);
			UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World);
			if (!Controller || !Lan || !Session)
			{
				return false;
			}
			switch (Step)
			{
			case 0:
				// 메뉴에서 찾기(B는 A가 들어가 사람 수가 1이 될 때까지 다시 찾는다).
				if (!Controller->IsInMainMenu() || Now - StartTime < 4.0)
				{
					return false;
				}
				SearchCountBefore = Lan->GetCompletedSearchCount();
				Lan->FindLanServers();
				Step = 1;
				return false;

			case 1:
			{
				// 메뉴가 열릴 때 저절로 찾은 것과 섞이지 않게, 이 찾기가 끝난 뒤의 결과만 본다.
				if (Lan->GetCompletedSearchCount() <= SearchCountBefore)
				{
					if (!Lan->IsSearching())
					{
						Lan->FindLanServers();
					}
					return false;
				}
				const FValorLanServer* Server = FindTestServer(*Lan);
				const bool bWanted = Server && (Role == ERole::ClientA ? Server->Players == 0 : Server->Players >= 1);
				if (!bWanted)
				{
					// 서버가 아직 알리기 전이거나 사람 수가 아직 안 바뀌었다(2초마다 고친다): 다시 찾는다.
					Test->AddInfo(FString::Printf(TEXT("LAN %s: search %d -> %s"), RoleName(Role), Searches, Server ? *ValorLanRules::FormatRow(*Server) : TEXT("none")));
					if (++Searches > 25)
					{
						Expect(false, TEXT("목록에서 LAN TEST를 찾지 못함"));
						return true;
					}
					SearchCountBefore = Lan->GetCompletedSearchCount();
					Lan->FindLanServers();
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("LAN %s: found %s at %s"), RoleName(Role), *ValorLanRules::FormatRow(*Server), *Server->Address));
				Expect(Server->MaxPlayers == ValorLanRules::DefaultMaxPlayers, TEXT("최대 인원"));
				if (Role == ERole::ClientA)
				{
					Expect(Server->Status == TEXT("LOBBY"), TEXT("대기실 상태"));
				}
				Controller->MenuJoinAddress(Server->Address);
				Step = 2;
				return false;
			}

			case 2:
				// 목록 주소로 참가 완료.
				if (World.GetNetMode() != NM_Client || !Controller->PlayerState)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("LAN %s: joined"), RoleName(Role)));
				JoinedTime = Now;
				Step = 3;
				return false;

			case 3:
				// A는 B가 (바뀐 사람 수를 보고) 들어올 때까지 남는다. B는 들어오면 3초 뒤 나간다.
				if (Role == ERole::ClientA ? CountHumans(World) < 2 : Now - JoinedTime < 3.0)
				{
					return false;
				}
				Session->ReturnToMainMenu();
				Step = 4;
				return false;

			default:
				return Controller->IsInMainMenu();
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("LAN %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		int32 Step = 0;
		int32 Searches = 0;
		int32 SearchCountBefore = 0;
		double StartTime = -1.0;
		double JoinedTime = 0.0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLanServerTool, "Valor.Tools.Lan.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorLanServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorLanTool::FValorLanCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLanClientATool, "Valor.Tools.Lan.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorLanClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorLanTool::FValorLanCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLanClientBTool, "Valor.Tools.Lan.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorLanClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorLanTool::FValorLanCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
