#pragma once

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Player/ValorPlayerController.h"
#include "Session/ValorSessionSubsystem.h"
#include "ValorCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 데디 서버 네트워크 도구 공통: 서버 1(데디, 로컬 플레이어 없음) + 클라 A + 클라 B.
//  - 클라는 맵 없이 켜서(메인 메뉴) 테스트가 직접 127.0.0.1로 참가한다. 그래야 테스트가 돌기 시작한 뒤에 경기가 시작된다.
//  - 참가하면 이름을 NetA/NetB로 바꾼다. 서버와 상대 클라는 이 이름으로 누가 누구인지 안다.
//  - 실행: Scripts/RunDediTool.sh <도구 이름> "<서버 맵 URL>" (서버 → A → B 순서로 띄우고 결과를 모은다).
// =====================================================================================================

namespace ValorNetTool
{
	enum class ERole : uint8
	{
		Server,
		ClientA,
		ClientB
	};

	inline const TCHAR* RoleName(ERole Role)
	{
		return Role == ERole::Server ? TEXT("Server") : (Role == ERole::ClientA ? TEXT("ClientA") : TEXT("ClientB"));
	}

	inline const TCHAR* NameA() { return TEXT("NetA"); }
	inline const TCHAR* NameB() { return TEXT("NetB"); }

	inline const TCHAR* ClientName(ERole Role)
	{
		return Role == ERole::ClientB ? NameB() : NameA();
	}

	inline const TCHAR* OtherClientName(ERole Role)
	{
		return Role == ERole::ClientB ? NameA() : NameB();
	}

	inline UWorld* FindGameWorld()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
		{
			if (WorldContext.WorldType == EWorldType::Game && WorldContext.World())
			{
				return WorldContext.World();
			}
		}
		return nullptr;
	}

	// 이름으로 PlayerState를 찾는다(서버·클라 모두. 클라에서는 복제된 목록).
	template <typename TPlayerState = APlayerState>
	TPlayerState* FindPlayerState(const UWorld& World, const TCHAR* Name)
	{
		if (const AGameStateBase* GameState = World.GetGameState())
		{
			for (APlayerState* PlayerState : GameState->PlayerArray)
			{
				if (PlayerState && PlayerState->GetPlayerName() == Name)
				{
					return Cast<TPlayerState>(PlayerState);
				}
			}
		}
		return nullptr;
	}

	// 이름으로 캐릭터를 찾는다(시체 포함. 살아 있는지는 호출 쪽이 본다).
	inline AValorCharacter* FindCharacter(const UWorld& World, const TCHAR* Name)
	{
		const APlayerState* PlayerState = FindPlayerState(World, Name);
		return PlayerState ? Cast<AValorCharacter>(PlayerState->GetPawn()) : nullptr;
	}

	// 서버: 사람 플레이어 수(봇 제외).
	inline int32 CountHumans(const UWorld& World)
	{
		int32 Humans = 0;
		if (const AGameStateBase* GameState = World.GetGameState())
		{
			for (const APlayerState* PlayerState : GameState->PlayerArray)
			{
				Humans += PlayerState && !PlayerState->IsABot() ? 1 : 0;
			}
		}
		return Humans;
	}

	// 클라: 메뉴에서 127.0.0.1로 참가하고 이름을 바꾼다. 참가가 끝나고 서버가 내 이름을 받아들였으면 true.
	class FClientJoin
	{
	public:
		bool Update(UWorld& World, ERole Role)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World);
			if (!Controller || !Session)
			{
				return false;
			}
			if (!bJoinRequested)
			{
				if (!Controller->IsInMainMenu())
				{
					return false;
				}
				FString Error;
				Session->JoinGame(TEXT("127.0.0.1"), Error);
				bJoinRequested = true;
				return false;
			}
			if (World.GetNetMode() != NM_Client || !Controller->PlayerState || !Controller->GetPawn())
			{
				return false;
			}
			const FString Wanted = ClientName(Role);
			if (Controller->PlayerState->GetPlayerName() == Wanted)
			{
				return true;
			}
			// BeginPlay가 설정의 이름을 먼저 보낸다. 그 뒤에 보내야 덮어쓰지 않으므로, 이름이 아직 다르면 1초마다 다시 보낸다.
			const double Now = FPlatformTime::Seconds();
			if (Now - LastNameSendTime > 1.0)
			{
				Controller->ServerSetProfileName(Wanted);
				LastNameSendTime = Now;
			}
			return false;
		}

	private:
		bool bJoinRequested = false;
		double LastNameSendTime = -10.0;
	};
}

#endif
