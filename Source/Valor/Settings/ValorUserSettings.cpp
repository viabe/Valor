#include "Settings/ValorUserSettings.h"

#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Session/ValorSessionTypes.h"

UValorUserSettings& UValorUserSettings::Get()
{
	return *GetMutableDefault<UValorUserSettings>();
}

void UValorUserSettings::PostInitProperties()
{
	Super::PostInitProperties();

	// CDO는 여기 오기 전에 ini 값을 읽었다. 손으로 고쳤거나 깨진 값은 쓸 수 있는 범위로 돌린다(저장은 하지 않는다).
	ValorSettingsRules::Sanitize(Controls);
	ValorSettingsRules::Sanitize(Crosshair);
	ValorSettingsRules::Sanitize(AdsCrosshair);
	ValorSettingsRules::Sanitize(SniperCrosshair);
	ValorGraphicsRules::Sanitize(Graphics);
	ValorAudioRules::Sanitize(Audio);
	ValorMinimapRules::Sanitize(Minimap);
	AppliedGraphics = Graphics;
}

void UValorUserSettings::Save()
{
	ValorSettingsRules::Sanitize(Controls);
	ValorSettingsRules::Sanitize(Crosshair);
	ValorSettingsRules::Sanitize(AdsCrosshair);
	ValorSettingsRules::Sanitize(SniperCrosshair);
	ValorGraphicsRules::Sanitize(Graphics);
	ValorMinimapRules::Sanitize(Minimap);

	// 소리(9-1): 싸므로 저장할 때마다 적용한다.
	ValorAudioRules::Sanitize(Audio);
	ValorAudioRules::Apply(Audio);

	// 화면(8-5): 바뀌었으면 바로 적용하고, 그 뒤로는 켤 때도 적용한다.
	const bool bWindowChanged = Graphics.WindowMode != AppliedGraphics.WindowMode || Graphics.ResolutionX != AppliedGraphics.ResolutionX
		|| Graphics.ResolutionY != AppliedGraphics.ResolutionY;
	const bool bGraphicsChanged = bWindowChanged || ValorGraphicsRules::QualityDiffers(Graphics, AppliedGraphics);
	if (bGraphicsChanged)
	{
		Graphics.bCustomized = true;
		ValorGraphicsRules::Apply(Graphics, bWindowChanged);
		AppliedGraphics = Graphics;
	}

	// 키: 저장값을 표로 풀었다 다시 묶어 겹침·잘못된 이름을 정리한다. 표가 바뀌었으면 입력 매핑을 다시 만들게 알린다.
	const TArray<FKey> PreviousTable = GetKeyTable();
	const TArray<FKey> NewTable = ValorKeyBindingRules::ResolveKeyTable(KeyBindings);
	KeyBindings = ValorKeyBindingRules::MakeBindings(NewTable);
	CachedKeyTable = NewTable;
	bKeyTableCached = true;

	// SaveConfig는 GConfig에 쓰고 파일로 내보낸다(Flush). 다른 구역(해상도 등)은 건드리지 않는다.
	SaveConfig(CPF_Config, *GGameUserSettingsIni);

	if (PreviousTable != NewTable)
	{
		OnKeyBindingsChanged.Broadcast();
	}
}

FKey UValorUserSettings::GetKey(EValorKeyAction Action, int32 Slot) const
{
	const TArray<FKey>& Table = GetKeyTable();
	const int32 Index = ValorKeyBindingRules::GetTableIndex(Action, Slot);
	return static_cast<int32>(Action) < ValorKeyBindingRules::NumActions && Table.IsValidIndex(Index) ? Table[Index] : EKeys::Invalid;
}

bool UValorUserSettings::IsKeyFor(EValorKeyAction Action, const FKey& Key) const
{
	return Key.IsValid() && (GetKey(Action, 0) == Key || GetKey(Action, 1) == Key);
}

const TArray<FKey>& UValorUserSettings::GetKeyTable() const
{
	if (!bKeyTableCached)
	{
		CachedKeyTable = ValorKeyBindingRules::ResolveKeyTable(KeyBindings);
		bKeyTableCached = true;
	}
	return CachedKeyTable;
}

bool UValorUserSettings::SetKey(EValorKeyAction Action, const FKey& Key, EValorKeyAction& OutSwappedAction)
{
	TArray<FKey> Table = GetKeyTable();
	if (!ValorKeyBindingRules::AssignKey(Table, Action, Key, OutSwappedAction))
	{
		return false;
	}
	KeyBindings = ValorKeyBindingRules::MakeBindings(Table);
	Save();
	return true;
}

bool UValorUserSettings::SetKey(EValorKeyAction Action, int32 Slot, const FKey& Key, EValorKeyAction& OutSwappedAction, int32& OutSwappedSlot)
{
	TArray<FKey> Table = GetKeyTable();
	if (!ValorKeyBindingRules::AssignKey(Table, Action, Slot, Key, OutSwappedAction, OutSwappedSlot))
	{
		return false;
	}
	KeyBindings = ValorKeyBindingRules::MakeBindings(Table);
	Save();
	return true;
}

void UValorUserSettings::ClearKey(EValorKeyAction Action, int32 Slot)
{
	TArray<FKey> Table = GetKeyTable();
	ValorKeyBindingRules::ClearKey(Table, Action, Slot);
	KeyBindings = ValorKeyBindingRules::MakeBindings(Table);
	Save();
}

void UValorUserSettings::ResetKeyBindings()
{
	KeyBindings = FValorKeyBindings();
}

void UValorUserSettings::ResetControls()
{
	Controls = FValorControlSettings();
}

void UValorUserSettings::ResetCrosshair()
{
	if (CrosshairEditProfile == 1)
	{
		AdsCrosshairMode = EValorAdsCrosshairMode::Dot;
		AdsCrosshair = FValorCrosshairSettings();
	}
	else if (CrosshairEditProfile == 2)
	{
		SniperCrosshair = FValorSniperCrosshairSettings();
	}
	else
	{
		Crosshair = FValorCrosshairSettings();
	}
}

const FValorCrosshairSettings* UValorUserSettings::GetAdsCrosshair() const
{
	switch (AdsCrosshairMode)
	{
	case EValorAdsCrosshairMode::Primary: return &Crosshair;
	case EValorAdsCrosshairMode::Custom: return &AdsCrosshair;
	default: return nullptr;
	}
}

FValorCrosshairCodeData UValorUserSettings::MakeCrosshairCodeData() const
{
	FValorCrosshairCodeData Data;
	Data.Primary = Crosshair;
	Data.bCustomAds = AdsCrosshairMode == EValorAdsCrosshairMode::Custom;
	Data.Ads = AdsCrosshair;
	Data.Sniper = SniperCrosshair;
	return Data;
}

void UValorUserSettings::ApplyCrosshairCode(const FValorCrosshairCodeData& Data)
{
	Crosshair = Data.Primary;
	SniperCrosshair = Data.Sniper;
	if (Data.bCustomAds)
	{
		AdsCrosshairMode = EValorAdsCrosshairMode::Custom;
		AdsCrosshair = Data.Ads;
	}
	else if (AdsCrosshairMode == EValorAdsCrosshairMode::Custom)
	{
		// 발로란트에서 조준 전용을 끈 코드: 조준 중에도 기본 조준선.
		AdsCrosshairMode = EValorAdsCrosshairMode::Primary;
	}
}

void UValorUserSettings::ResetGraphics()
{
	// 기본값으로 돌린 것도 사용자가 고른 것(켤 때 기본값을 적용한다).
	Graphics = FValorGraphicsSettings();
	Graphics.bCustomized = true;
}

void UValorUserSettings::ApplySavedGraphics()
{
	if (Graphics.bCustomized)
	{
		ValorGraphicsRules::Apply(Graphics, ValorGraphicsRules::ShouldApplySavedWindow(FCommandLine::Get()));
	}
	AppliedGraphics = Graphics;
}

void UValorUserSettings::ApplySavedAudio()
{
	ValorAudioRules::Apply(Audio);
}

FString UValorUserSettings::GetPlayerName()
{
	FString Sanitized = ValorSession::SanitizePlayerName(PlayerName);
	if (Sanitized.IsEmpty())
	{
		// 처음 켰을 때: 컴퓨터 계정 이름 대신(다른 사람에게 보이므로) 임의 번호 이름을 만든다.
		Sanitized = FString::Printf(TEXT("Player%04d"), FMath::RandRange(0, 9999));
		PlayerName = Sanitized;
		Save();
	}
	return Sanitized;
}

void UValorUserSettings::SetPlayerName(const FString& NewName)
{
	const FString Sanitized = ValorSession::SanitizePlayerName(NewName);
	if (!Sanitized.IsEmpty())
	{
		PlayerName = Sanitized;
	}
}

FString UValorUserSettings::GetSaveFilePath()
{
	return GGameUserSettingsIni;
}
