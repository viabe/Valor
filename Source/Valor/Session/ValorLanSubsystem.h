#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Session/ValorLanTypes.h"
#include "ValorLanSubsystem.generated.h"

class FOnlineSessionSearch;

/**
 * 같은 망(LAN) 서버 목록(8-3). 엔진 온라인 서브시스템(Null)의 LAN 세션을 쓴다.
 *
 * 서버(데디): 맵이 열리면 LAN 세션을 만들어 알린다(이름·사람 수·상태). 2초마다 바뀐 값을 고친다.
 *   이름은 URL ?ServerName=MY SERVER(없으면 이 PC 이름). 한 PC에서 서버를 둘 띄우면 두 번째는 알리지 못할 수 있다(LAN 알림 포트를 같이 쓸 수 없음).
 * 클라(메인 메뉴): FindLanServers로 같은 망에 묻고(몇 초) 답한 Valor 서버를 목록으로. JOIN은 그 주소로 보통 참가와 같다.
 * 인터넷 너머 서버는 찾지 못한다(서버 주소를 직접 넣는다).
 */
UCLASS()
class VALOR_API UValorLanSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UValorLanSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// === 클라 ===
	// 같은 망에 서버를 묻는다(이미 찾는 중이면 무시). 끝나면 목록이 바뀐다.
	void FindLanServers();
	bool IsSearching() const { return bSearching; }
	// 한 번이라도 찾았는가(메뉴가 처음 열릴 때 저절로 찾는다).
	bool HasSearched() const { return bHasSearched; }
	const TArray<FValorLanServer>& GetLanServers() const { return Servers; }
	// 끝난 찾기 횟수(새 결과가 왔는지 알 때).
	int32 GetCompletedSearchCount() const { return CompletedSearchCount; }

	// === 서버 ===
	bool IsAdvertising() const { return bAdvertising; }

private:
	void HandlePostLoadMap(UWorld* LoadedWorld);
	void StartAdvertising(UWorld& World);
	void StopAdvertising();
	void UpdateAdvertisement();
	void HandleFindSessionsComplete(bool bWasSuccessful);

	FDelegateHandle PostLoadMapHandle;
	FDelegateHandle FindCompleteHandle;
	FTimerHandle UpdateTimerHandle;
	TWeakObjectPtr<UWorld> AdvertisedWorld;
	TSharedPtr<FOnlineSessionSearch> Search;
	TArray<FValorLanServer> Servers;
	FString ServerName;
	FString LastStatus;
	int32 LastPlayers = -1;
	int32 CompletedSearchCount = 0;
	bool bSearching = false;
	bool bHasSearched = false;
	bool bAdvertising = false;
};
