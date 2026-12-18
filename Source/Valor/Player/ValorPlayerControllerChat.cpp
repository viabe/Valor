#include "Player/ValorPlayerController.h"

#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Player/ValorPlayerState.h"
#include "Social/ValorPingSight.h"
#include "ValorCharacter.h"

// 채팅·핑(7-4). 선언과 설명은 ValorPlayerController.h "채팅·핑".

DEFINE_LOG_CATEGORY_STATIC(LogValorChat, Log, All);

void AValorPlayerController::OpenChat(EValorChatChannel Channel)
{
	if (!IsLocalController() || IsInMainMenu() || bSettingsOpen)
	{
		return;
	}
	bChatOpen = true;
	ChatChannel = Channel;
	ChatDraft.Reset();
}

void AValorPlayerController::CloseChat()
{
	bChatOpen = false;
	ChatDraft.Reset();
}

void AValorPlayerController::HandleChatKey(const FInputKeyParams& Params)
{
	if (Params.Key == EKeys::Escape || Params.Key == EKeys::F10)
	{
		CloseChat();
		return;
	}
	if (Params.Key == EKeys::Enter)
	{
		// 빈 글이면 그냥 닫는다(서버도 다시 거른다).
		if (!ValorChatRules::SanitizeMessage(ChatDraft).IsEmpty())
		{
			ServerSendChat(ChatDraft, ChatChannel);
		}
		CloseChat();
		return;
	}
	if (Params.Key == EKeys::BackSpace)
	{
		ChatDraft.LeftChopInline(1);
		return;
	}
	if (Params.Key == EKeys::Tab)
	{
		ChatChannel = ChatChannel == EValorChatChannel::Team ? EValorChatChannel::All : EValorChatChannel::Team;
		return;
	}

	const bool bControl = IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
	if (bControl)
	{
		if (Params.Key == EKeys::V)
		{
			FString Clipboard;
			FPlatformApplicationMisc::ClipboardPaste(Clipboard);
			for (const TCHAR Typed : Clipboard)
			{
				if (ValorChatRules::IsAllowedChatChar(Typed) && ChatDraft.Len() < ValorChatRules::MaxMessageLength)
				{
					ChatDraft.AppendChar(Typed);
				}
			}
		}
		return;
	}

	const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
	const TCHAR Typed = ValorChatRules::KeyToChatChar(Params.Key, bShift);
	if (Typed != 0 && ChatDraft.Len() < ValorChatRules::MaxMessageLength)
	{
		ChatDraft.AppendChar(Typed);
	}
}

void AValorPlayerController::ValorSay(const FString& Text)
{
	ServerSendChat(Text, EValorChatChannel::All);
}

void AValorPlayerController::ValorTeamSay(const FString& Text)
{
	ServerSendChat(Text, EValorChatChannel::Team);
}

void AValorPlayerController::ServerSendChat_Implementation(const FString& Text, EValorChatChannel Channel)
{
	UWorld* World = GetWorld();
	const FString Clean = ValorChatRules::SanitizeMessage(Text);
	if (!World || Clean.IsEmpty())
	{
		return;
	}
	if (!ChatLimiter.TryConsume(World->GetRealTimeSeconds(), ValorChatRules::MaxMessagesPerWindow, ValorChatRules::MessageWindowSeconds))
	{
		ClientChatNotice(TEXT("TOO MANY MESSAGES. WAIT A MOMENT."));
		return;
	}
	// 항복 투표 명령(/ff 등): 채팅으로 보내지 않고 설정 창 SURRENDER와 같이 처리한다(시작 또는 찬성, 막히면 이유가 투표 창에 뜬다).
	if (ValorSurrenderRules::IsChatCommand(Clean))
	{
		ServerSurrenderVote_Implementation(true);
		return;
	}

	const AValorPlayerState* SenderState = GetPlayerState<AValorPlayerState>();
	const AValorCharacter* SenderCharacter = Cast<AValorCharacter>(GetPawn());
	FValorChatMessage Message;
	Message.SenderName = SenderState ? SenderState->GetPlayerName() : FString(TEXT("?"));
	Message.SenderTeam = SenderState ? SenderState->GetTeam() : EValorTeam::None;
	Message.Channel = ValorChatRules::ResolveChannel(Channel, Message.SenderTeam);
	Message.Text = Clean;
	Message.bSenderDead = SenderCharacter && !SenderCharacter->IsAlive();
	++ServerAcceptedChats;

	int32 Receivers = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AValorPlayerController* Receiver = Cast<AValorPlayerController>(It->Get());
		const AValorPlayerState* ReceiverState = Receiver ? Receiver->GetPlayerState<AValorPlayerState>() : nullptr;
		if (Receiver && ValorChatRules::CanReceive(Message.Channel, Message.SenderTeam, ReceiverState ? ReceiverState->GetTeam() : EValorTeam::None))
		{
			Receiver->ClientReceiveChat(Message);
			++Receivers;
		}
	}
	UE_LOG(LogValorChat, Log, TEXT("%s%s (%d receivers)"), *ValorChatRules::FormatPrefix(Message), *Message.Text, Receivers);
}

void AValorPlayerController::ClientReceiveChat_Implementation(const FValorChatMessage& Message)
{
	FChatLogEntry Entry;
	Entry.Message = Message;
	Entry.LocalTime = GetLocalTime();
	AddChatLogEntry(Entry);
}

void AValorPlayerController::ClientChatNotice_Implementation(const FString& Text)
{
	FChatLogEntry Entry;
	Entry.Message.Text = Text;
	Entry.LocalTime = GetLocalTime();
	Entry.bNotice = true;
	AddChatLogEntry(Entry);
}

void AValorPlayerController::AddChatLogEntry(const FChatLogEntry& Entry)
{
	ChatLog.Add(Entry);
	if (ChatLog.Num() > ValorChatRules::MaxLogLines)
	{
		ChatLog.RemoveAt(0, ChatLog.Num() - ValorChatRules::MaxLogLines);
	}
}

bool AValorPlayerController::RequestPing()
{
	UWorld* World = GetWorld();
	if (!World || !IsLocalController())
	{
		return false;
	}
	// 두 번 누르면 위험(세 번째는 다시 보통 핑부터).
	const double Now = GetLocalTime();
	const bool bDanger = Now - LastPingPressTime <= ValorChatRules::DangerDoubleTapSeconds;
	LastPingPressTime = bDanger ? -10.0 : Now;

	// 지금 보는 시점(관전 중이면 관전 카메라)의 화면 가운데.
	FVector ViewLocation;
	FRotator ViewRotation;
	GetPlayerViewPoint(ViewLocation, ViewRotation);

	// 가운데 가까이 보이는 적이 있으면 적 발견(위험 두 번 누름이 아니면).
	if (!bDanger)
	{
		const AValorPlayerState* MyState = GetPlayerState<AValorPlayerState>();
		if (AValorCharacter* Enemy = ValorPingSight::FindAimedEnemy(*World, ViewLocation, ViewRotation.Vector(), MyState ? MyState->GetTeam() : EValorTeam::None,
			GetPawn(), ValorChatRules::EnemyPingConeDegrees, ValorChatRules::PingMaxDistance))
		{
			ServerPing(Enemy->GetActorLocation(), EValorPingType::Enemy, Enemy);
			return true;
		}
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorPing), true, GetPawn());
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, ViewLocation, ViewLocation + (ViewRotation.Vector() * ValorChatRules::PingMaxDistance), ECC_Visibility, QueryParams))
	{
		return false;
	}
	ServerPing(Hit.ImpactPoint, bDanger ? EValorPingType::Danger : EValorPingType::Location, nullptr);
	return true;
}

void AValorPlayerController::ServerPing_Implementation(FVector_NetQuantize Location, EValorPingType Type, AActor* Target)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// 보낸 사람 시점에서 핑이 닿을 수 있는 거리인지(아무 데나 찍지 못하게). 관전 카메라는 서버에 없어 캐릭터 시점으로 본다.
	FVector ViewLocation;
	FRotator ViewRotation;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	if (FVector::Dist(ViewLocation, Location) > ValorChatRules::PingMaxDistance + ValorChatRules::PingServerSlack)
	{
		return;
	}
	if (!PingLimiter.TryConsume(World->GetRealTimeSeconds(), ValorChatRules::MaxPingsPerWindow, ValorChatRules::PingWindowSeconds))
	{
		return;
	}

	const AValorPlayerState* SenderState = GetPlayerState<AValorPlayerState>();
	const EValorTeam SenderTeam = SenderState ? SenderState->GetTeam() : EValorTeam::None;
	const FString SenderName = SenderState ? SenderState->GetPlayerName() : FString(TEXT("?"));

	// 적 발견(7-6): 살아 있는 적이고, 거리 안이고, 보낸 사람 눈에서 보여야 한다(벽·연막 너머 적을 핑으로 알리지 못하게). 아니면 그 자리 위치 핑.
	bool bValidEnemy = false;
	if (Type == EValorPingType::Enemy)
	{
		const AValorCharacter* TargetCharacter = Cast<AValorCharacter>(Target);
		const AValorPlayerState* TargetState = TargetCharacter ? TargetCharacter->GetPlayerState<AValorPlayerState>() : nullptr;
		bValidEnemy = TargetCharacter && TargetCharacter != GetPawn() && TargetCharacter->IsAlive()
			&& ValorChatRules::IsEnemyTeam(SenderTeam, TargetState ? TargetState->GetTeam() : EValorTeam::None)
			&& FVector::Dist(ViewLocation, TargetCharacter->GetActorLocation()) <= ValorChatRules::PingMaxDistance + ValorChatRules::PingServerSlack
			&& ValorPingSight::IsCharacterVisible(*World, ViewLocation, *TargetCharacter);
		if (bValidEnemy)
		{
			Location = TargetCharacter->GetActorLocation();
		}
	}
	const EValorPingType FinalType = ValorChatRules::ResolvePingType(Type, bValidEnemy);
	++ServerAcceptedPings;
	if (Type == EValorPingType::Enemy)
	{
		++ServerEnemyPingRequests;
		ServerEnemyPingsAccepted += FinalType == EValorPingType::Enemy ? 1 : 0;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AValorPlayerController* Receiver = Cast<AValorPlayerController>(It->Get());
		const AValorPlayerState* ReceiverState = Receiver ? Receiver->GetPlayerState<AValorPlayerState>() : nullptr;
		if (Receiver && ValorChatRules::CanReceivePing(SenderTeam, ReceiverState ? ReceiverState->GetTeam() : EValorTeam::None, Receiver == this))
		{
			Receiver->ClientReceivePing(Location, SenderName, FinalType);
		}
	}
}

void AValorPlayerController::ClientReceivePing_Implementation(FVector_NetQuantize Location, const FString& SenderName, EValorPingType Type)
{
	const double Now = GetLocalTime();
	Pings.RemoveAll([&SenderName, Now](const FPingMarker& Ping) { return Ping.SenderName == SenderName || Now - Ping.LocalTime > ValorChatRules::PingLifetimeSeconds; });
	FPingMarker& Ping = Pings.AddDefaulted_GetRef();
	Ping.Location = Location;
	Ping.SenderName = SenderName;
	Ping.LocalTime = Now;
	Ping.Type = Type;

	// 적 발견·위험은 팀 채팅에 무전 한 줄(받는 사람은 같은 팀이므로 팀 = 내 팀).
	if (Type != EValorPingType::Location)
	{
		const AValorPlayerState* MyState = GetPlayerState<AValorPlayerState>();
		FChatLogEntry Entry;
		Entry.Message.SenderName = SenderName;
		Entry.Message.SenderTeam = MyState ? MyState->GetTeam() : EValorTeam::None;
		Entry.Message.Channel = EValorChatChannel::Team;
		Entry.Message.Text = ValorChatRules::GetPingRadioText(Type);
		Entry.LocalTime = Now;
		Entry.bPing = true;
		AddChatLogEntry(Entry);
	}
}
