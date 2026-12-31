// 설정 창(AValorHUD의 일부). ValorHUD.cpp가 이미 길어서 이 창만 따로 둔다.
//
// 구조: 항목 표(탭 → 열 → 항목)를 한 번 만들어 두고, 그리기와 클릭 처리가 같은 표를 본다(항목을 더하면 둘 다 따라온다).
// 항목은 설정 값의 참조를 돌려주는 함수를 가진다. 바꾸면 바로 저장(UValorUserSettings::Save)하고, HUD·컨트롤러가 다음 프레임에 읽는다.
// 캔버스 UI라 글자는 영어(기본 폰트에 한글이 없다). 디자인은 UMG로 옮길 때 다시 한다.

#include "UI/ValorHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Player/ValorPlayerController.h"
#include "Settings/ValorCrosshairCode.h"
#include "Settings/ValorUserSettings.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Session/ValorSessionSubsystem.h"
#include "ValorGameState.h"
#include "GameFramework/GameStateBase.h"
#include "Player/ValorPlayerState.h"
#include "UI/ValorSettingsMenuView.h"

namespace ValorSettingsMenu
{
	enum class EItemType : uint8
	{
		Header,
		Float,
		Bool,
		Color,
		Key,
		// 선택지 하나를 [<] 값 [>]로 고른다(화면 탭, 8-5).
		Choice
	};

	using FFloatRef = float& (*)(UValorUserSettings&);
	using FBoolRef = bool& (*)(UValorUserSettings&);
	using FChoiceGet = int32 (*)(const UValorUserSettings&);
	using FChoiceSet = void (*)(UValorUserSettings&, int32);
	using FChoiceOptions = TArray<int32> (*)();
	using FChoiceLabel = FString (*)(int32);

	struct FItem
	{
		FName Id;
		const TCHAR* Label = TEXT("");
		EItemType Type = EItemType::Header;

		// 막대 범위(Min~Max)와 끌 때 단위(Step), +/- 버튼 단위(ButtonStep). 버튼은 LimitMin~LimitMax까지 간다(콘솔로 넣은 큰 값 유지).
		float Min = 0.0f;
		float Max = 1.0f;
		float Step = 0.01f;
		float ButtonStep = 0.01f;
		float LimitMin = 0.0f;
		float LimitMax = 1.0f;
		int32 Decimals = 2;
		// 0~1 값을 "75%"로 보인다(소리, 9-1).
		bool bPercent = false;
		FFloatRef FloatRef = nullptr;

		FBoolRef BoolRef = nullptr;
		const TCHAR* TrueLabel = TEXT("ON");
		const TCHAR* FalseLabel = TEXT("OFF");

		EValorKeyAction KeyAction = EValorKeyAction::Count;

		FChoiceGet ChoiceGet = nullptr;
		FChoiceSet ChoiceSet = nullptr;
		FChoiceOptions ChoiceOptions = nullptr;
		FChoiceLabel ChoiceLabel = nullptr;
	};

	FItem MakeHeader(const TCHAR* Label)
	{
		FItem Item;
		Item.Label = Label;
		return Item;
	}

	FItem MakeFloat(const TCHAR* Id, const TCHAR* Label, float Min, float Max, float Step, float ButtonStep, int32 Decimals, FFloatRef Ref, float LimitMin, float LimitMax)
	{
		FItem Item;
		Item.Id = FName(Id);
		Item.Label = Label;
		Item.Type = EItemType::Float;
		Item.Min = Min;
		Item.Max = Max;
		Item.Step = Step;
		Item.ButtonStep = ButtonStep;
		Item.LimitMin = LimitMin;
		Item.LimitMax = LimitMax;
		Item.Decimals = Decimals;
		Item.FloatRef = Ref;
		return Item;
	}

	// 범위를 넘을 일이 없는 값(투명도·길이 등): 버튼 한계 = 막대 범위.
	FItem MakeFloat(const TCHAR* Id, const TCHAR* Label, float Min, float Max, float Step, int32 Decimals, FFloatRef Ref)
	{
		return MakeFloat(Id, Label, Min, Max, Step, Step, Decimals, Ref, Min, Max);
	}

	// 소리 볼륨(9-1): 0~1, 1% 단위, 75%로 보인다.
	FItem MakeVolume(const TCHAR* Id, const TCHAR* Label, FFloatRef Ref)
	{
		FItem Item = MakeFloat(Id, Label, 0.0f, 1.0f, 0.01f, 2, Ref);
		Item.bPercent = true;
		return Item;
	}

	FItem MakeBool(const TCHAR* Id, const TCHAR* Label, FBoolRef Ref, const TCHAR* TrueLabel = TEXT("ON"), const TCHAR* FalseLabel = TEXT("OFF"))
	{
		FItem Item;
		Item.Id = FName(Id);
		Item.Label = Label;
		Item.Type = EItemType::Bool;
		Item.BoolRef = Ref;
		Item.TrueLabel = TrueLabel;
		Item.FalseLabel = FalseLabel;
		return Item;
	}

	FItem MakeColor()
	{
		FItem Item;
		Item.Id = FName(TEXT("Color"));
		Item.Label = TEXT("COLOR");
		Item.Type = EItemType::Color;
		return Item;
	}

	// 키 한 줄: 동작 이름 + 지금 키 버튼(누르면 다음 키를 기다린다). 클릭 영역은 Set_Key_<동작 저장 이름>.
	FItem MakeKey(EValorKeyAction Action)
	{
		FItem Item;
		Item.Id = ValorKeyBindingRules::GetActionId(Action);
		Item.Label = ValorKeyBindingRules::GetActionLabel(Action);
		Item.Type = EItemType::Key;
		Item.KeyAction = Action;
		return Item;
	}

	FItem MakeChoice(const TCHAR* Id, const TCHAR* Label, FChoiceGet Get, FChoiceSet Set, FChoiceOptions Options, FChoiceLabel ValueLabel)
	{
		FItem Item;
		Item.Id = FName(Id);
		Item.Label = Label;
		Item.Type = EItemType::Choice;
		Item.ChoiceGet = Get;
		Item.ChoiceSet = Set;
		Item.ChoiceOptions = Options;
		Item.ChoiceLabel = ValueLabel;
		return Item;
	}

	// 항목별 품질 한 줄(9-4, VIDEO 탭 DETAILS). 함수 포인터에 담으려고 항목을 템플릿 인자로 받는다.
	template <ValorGraphicsRules::EDetail Detail>
	FItem MakeDetail(const TCHAR* Id, const TCHAR* Label)
	{
		return MakeChoice(Id, Label,
			[](const UValorUserSettings& S) { return ValorGraphicsRules::GetDetail(S.GetGraphics(), Detail); },
			[](UValorUserSettings& S, int32 Value) { ValorGraphicsRules::GetDetail(S.EditGraphics(), Detail) = Value; },
			[]() { return TArray<int32>{0, 1, 2, 3}; },
			[](int32 Value) { return FString(ValorGraphicsRules::GetQualityLabel(Value)); });
	}

	// 조준선 색 견본 이름(GetCrosshairColorPresets 순서, 발로란트 코드 c 0~7).
	FString GetColorPresetName(int32 Index)
	{
		static const TCHAR* const Names[] = {TEXT("WHITE"), TEXT("GREEN"), TEXT("YELLOW GREEN"), TEXT("GREEN YELLOW"), TEXT("YELLOW"), TEXT("CYAN"), TEXT("PINK"), TEXT("RED")};
		return Index >= 0 && Index < UE_ARRAY_COUNT(Names) ? FString(Names[Index]) : FString(TEXT("CUSTOM"));
	}

	// 0 조작, 1 조준선, 2 키, 3 플레이어(음소거, 7-6. 항목 표 없이 지금 있는 사람 목록을 그린다), 4 화면(8-5), 5 소리(9-1).
	constexpr int32 NumTabs = 6;

	using FColumns = TArray<TArray<FItem>>;

	const FColumns& GetColumns(int32 Tab)
	{
		using namespace ValorSettingsRules;

		// 0: 조작. 감도는 발로란트 숫자(1 = 0.07도/카운트). 막대는 0.05~5(기본 2.5가 가운데쯤), 버튼·콘솔은 0.001~10.
		static const FColumns Controls = {
			{
				MakeHeader(TEXT("MOUSE")),
				MakeFloat(TEXT("Sens"), TEXT("SENSITIVITY"), 0.05f, 5.0f, 0.001f, 0.01f, 3,
					[](UValorUserSettings& S) -> float& { return S.EditControls().MouseSensitivity; }, MinSensitivity, MaxSensitivity),
				MakeFloat(TEXT("ScopedSens"), TEXT("SCOPED MULTIPLIER"), 0.1f, 2.0f, 0.001f, 0.01f, 3,
					[](UValorUserSettings& S) -> float& { return S.EditControls().ScopedSensitivityMultiplier; }, MinScopedMultiplier, MaxScopedMultiplier),
				MakeBool(TEXT("Invert"), TEXT("INVERT MOUSE"), [](UValorUserSettings& S) -> bool& { return S.EditControls().bInvertMouse; }),
			},
			{
				MakeHeader(TEXT("AIM")),
				MakeBool(TEXT("ADS"), TEXT("AIM DOWN SIGHTS"), [](UValorUserSettings& S) -> bool& { return S.EditControls().bToggleADS; }, TEXT("TOGGLE"), TEXT("HOLD")),
				MakeBool(TEXT("SniperZoom"), TEXT("SNIPER SCOPE"), [](UValorUserSettings& S) -> bool& { return S.EditControls().bToggleSniperZoom; }, TEXT("TOGGLE"), TEXT("HOLD")),
				MakeBool(TEXT("ReScope"), TEXT("AUTO RE-SCOPE"), [](UValorUserSettings& S) -> bool& { return S.EditControls().bAutoReScopeAfterShot; }),
			},
			{
				// 미니맵: 발로란트 GENERAL > MINIMAP과 같은 일곱 항목(Docs/Minimap.md).
				MakeHeader(TEXT("MINIMAP")),
				MakeBool(TEXT("MapRotate"), TEXT("ROTATE"), [](UValorUserSettings& S) -> bool& { return S.EditMinimap().bRotate; }, TEXT("ROTATE"), TEXT("FIXED")),
				MakeBool(TEXT("MapOrientation"), TEXT("FIXED ORIENTATION"), [](UValorUserSettings& S) -> bool& { return S.EditMinimap().bFixedBasedOnSide; }, TEXT("BASED ON SIDE"), TEXT("ALWAYS THE SAME")),
				MakeBool(TEXT("MapCentered"), TEXT("KEEP PLAYER CENTERED"), [](UValorUserSettings& S) -> bool& { return S.EditMinimap().bKeepPlayerCentered; }),
				MakeFloat(TEXT("MapSize"), TEXT("MINIMAP SIZE"), ValorMinimapRules::MinSize, ValorMinimapRules::MaxSize, 0.01f, 2,
					[](UValorUserSettings& S) -> float& { return S.EditMinimap().Size; }),
				MakeFloat(TEXT("MapZoom"), TEXT("MINIMAP ZOOM"), ValorMinimapRules::MinZoom, ValorMinimapRules::MaxZoom, 0.01f, 2,
					[](UValorUserSettings& S) -> float& { return S.EditMinimap().Zoom; }),
				MakeBool(TEXT("MapCones"), TEXT("MINIMAP VISION CONES"), [](UValorUserSettings& S) -> bool& { return S.EditMinimap().bVisionCones; }),
				MakeBool(TEXT("MapRegions"), TEXT("SHOW MAP REGION NAMES"), [](UValorUserSettings& S) -> bool& { return S.EditMinimap().bShowRegionNames; }, TEXT("ALWAYS"), TEXT("NEVER")),
			}};

		// 1: 조준선. 기본/안쪽 선/바깥 선 세 열.
		static const FColumns Crosshair = {
			{
				MakeHeader(TEXT("GENERAL")),
				MakeColor(),
				MakeBool(TEXT("Outlines"), TEXT("OUTLINES"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().bOutlines; }),
				MakeFloat(TEXT("OutlineOpacity"), TEXT("OUTLINE OPACITY"), 0.0f, 1.0f, 0.05f, 2, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().OutlineOpacity; }),
				MakeFloat(TEXT("OutlineThickness"), TEXT("OUTLINE THICKNESS"), 1.0f, 6.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().OutlineThickness; }),
				MakeBool(TEXT("CenterDot"), TEXT("CENTER DOT"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().bCenterDot; }),
				MakeFloat(TEXT("DotOpacity"), TEXT("DOT OPACITY"), 0.0f, 1.0f, 0.05f, 2, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().CenterDotOpacity; }),
				MakeFloat(TEXT("DotThickness"), TEXT("DOT THICKNESS"), 1.0f, 6.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().CenterDotThickness; }),
			},
			{
				MakeHeader(TEXT("INNER LINES")),
				MakeBool(TEXT("InnerShow"), TEXT("SHOW"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().Inner.bShow; }),
				MakeFloat(TEXT("InnerOpacity"), TEXT("OPACITY"), 0.0f, 1.0f, 0.05f, 2, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Inner.Opacity; }),
				MakeFloat(TEXT("InnerLength"), TEXT("LENGTH"), 0.0f, 20.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Inner.Length; }),
				MakeFloat(TEXT("InnerThickness"), TEXT("THICKNESS"), 0.0f, 10.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Inner.Thickness; }),
				MakeFloat(TEXT("InnerOffset"), TEXT("OFFSET"), 0.0f, 20.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Inner.Offset; }),
				MakeBool(TEXT("InnerMove"), TEXT("MOVEMENT ERROR"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().Inner.bMovementError; }),
				MakeBool(TEXT("InnerFire"), TEXT("FIRING ERROR"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().Inner.bFiringError; }),
			},
			{
				MakeHeader(TEXT("OUTER LINES")),
				MakeBool(TEXT("OuterShow"), TEXT("SHOW"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().Outer.bShow; }),
				MakeFloat(TEXT("OuterOpacity"), TEXT("OPACITY"), 0.0f, 1.0f, 0.05f, 2, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Outer.Opacity; }),
				MakeFloat(TEXT("OuterLength"), TEXT("LENGTH"), 0.0f, 20.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Outer.Length; }),
				MakeFloat(TEXT("OuterThickness"), TEXT("THICKNESS"), 0.0f, 10.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Outer.Thickness; }),
				MakeFloat(TEXT("OuterOffset"), TEXT("OFFSET"), 0.0f, 20.0f, 1.0f, 0, [](UValorUserSettings& S) -> float& { return S.EditMenuCrosshair().Outer.Offset; }),
				MakeBool(TEXT("OuterMove"), TEXT("MOVEMENT ERROR"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().Outer.bMovementError; }),
				MakeBool(TEXT("OuterFire"), TEXT("FIRING ERROR"), [](UValorUserSettings& S) -> bool& { return S.EditMenuCrosshair().Outer.bFiringError; }),
			}};

		// 2: 키. 이동 / 무기 / 스킬·화면 세 열(EValorKeyAction 순서). 설정 창 Esc·F10은 고정이라 없다.
		static const FColumns Keys = {
			{
				MakeHeader(TEXT("MOVEMENT")),
				MakeKey(EValorKeyAction::MoveForward),
				MakeKey(EValorKeyAction::MoveBackward),
				MakeKey(EValorKeyAction::MoveLeft),
				MakeKey(EValorKeyAction::MoveRight),
				MakeKey(EValorKeyAction::Walk),
				MakeKey(EValorKeyAction::Crouch),
				MakeKey(EValorKeyAction::Jump),
			},
			{
				MakeHeader(TEXT("COMBAT")),
				MakeKey(EValorKeyAction::Fire),
				MakeKey(EValorKeyAction::AimDownSights),
				MakeKey(EValorKeyAction::Reload),
				MakeKey(EValorKeyAction::Interact),
				MakeKey(EValorKeyAction::EquipPrimary),
				MakeKey(EValorKeyAction::EquipSecondary),
				MakeKey(EValorKeyAction::EquipMelee),
				MakeKey(EValorKeyAction::UseSpike),
				MakeKey(EValorKeyAction::DropWeapon),
				MakeKey(EValorKeyAction::NextWeapon),
				MakeKey(EValorKeyAction::PreviousWeapon),
			},
			{
				MakeHeader(TEXT("ABILITIES / INTERFACE")),
				MakeKey(EValorKeyAction::Ability1),
				MakeKey(EValorKeyAction::Ability2),
				MakeKey(EValorKeyAction::Signature),
				MakeKey(EValorKeyAction::Ultimate),
				MakeKey(EValorKeyAction::BuyMenu),
				MakeKey(EValorKeyAction::Scoreboard),
				MakeKey(EValorKeyAction::Ping),
				MakeKey(EValorKeyAction::Map),
			}};

		// 4: 화면. 바꾸면 바로 적용하고 저장한다(UValorUserSettings::Save → ValorGraphicsRules::Apply).
		static const FColumns Video = {
			{
				MakeHeader(TEXT("DISPLAY")),
				MakeChoice(TEXT("WindowMode"), TEXT("WINDOW MODE"),
					[](const UValorUserSettings& S) { return S.GetGraphics().WindowMode; },
					[](UValorUserSettings& S, int32 Value) { S.EditGraphics().WindowMode = Value; },
					[]() { return TArray<int32>{0, 1, 2}; },
					[](int32 Value) { return FString(ValorGraphicsRules::GetWindowModeLabel(Value)); }),
				MakeChoice(TEXT("Resolution"), TEXT("RESOLUTION"),
					[](const UValorUserSettings& S) { return ValorGraphicsRules::PackResolution(S.GetGraphics().ResolutionX, S.GetGraphics().ResolutionY); },
					[](UValorUserSettings& S, int32 Value) { S.EditGraphics().ResolutionX = Value / 10000; S.EditGraphics().ResolutionY = Value % 10000; },
					[]() { return ValorGraphicsRules::GetResolutionOptions(); },
					[](int32 Value) { return ValorGraphicsRules::GetResolutionLabel(Value / 10000, Value % 10000); }),
				MakeChoice(TEXT("RenderScale"), TEXT("RENDER SCALE"),
					[](const UValorUserSettings& S) { return S.GetGraphics().RenderScale; },
					[](UValorUserSettings& S, int32 Value) { S.EditGraphics().RenderScale = Value; },
					[]() { return ValorGraphicsRules::GetRenderScaleOptions(); },
					[](int32 Value) { return FString::Printf(TEXT("%d%%"), Value); }),
			},
			{
				MakeHeader(TEXT("PERFORMANCE")),
				MakeChoice(TEXT("Quality"), TEXT("GRAPHICS QUALITY"),
					[](const UValorUserSettings& S) { return S.GetGraphics().Quality; },
					[](UValorUserSettings& S, int32 Value) { ValorGraphicsRules::SetOverallQuality(S.EditGraphics(), Value); },
					[]() { return TArray<int32>{0, 1, 2, 3}; },
					[](int32 Value) { return FString(ValorGraphicsRules::GetQualityLabel(Value)); }),
				MakeChoice(TEXT("FpsLimit"), TEXT("FRAME RATE LIMIT"),
					[](const UValorUserSettings& S) { return S.GetGraphics().FrameRateLimit; },
					[](UValorUserSettings& S, int32 Value) { S.EditGraphics().FrameRateLimit = Value; },
					[]() { return ValorGraphicsRules::GetFrameRateOptions(); },
					[](int32 Value) { return ValorGraphicsRules::GetFrameRateLabel(Value); }),
				MakeBool(TEXT("VSync"), TEXT("VSYNC"), [](UValorUserSettings& S) -> bool& { return S.EditGraphics().bVSync; }),
			},
			{
				// 항목별 품질(9-4). GRAPHICS QUALITY를 바꾸면 모두 그 값으로 맞춰진다.
				MakeHeader(TEXT("DETAILS")),
				MakeDetail<ValorGraphicsRules::EDetail::Shadows>(TEXT("Shadows"), TEXT("SHADOWS")),
				MakeDetail<ValorGraphicsRules::EDetail::Textures>(TEXT("Textures"), TEXT("TEXTURES")),
				MakeDetail<ValorGraphicsRules::EDetail::Effects>(TEXT("Effects"), TEXT("EFFECTS")),
				MakeDetail<ValorGraphicsRules::EDetail::PostProcess>(TEXT("PostProcess"), TEXT("POST PROCESSING")),
				MakeDetail<ValorGraphicsRules::EDetail::AntiAliasing>(TEXT("AntiAliasing"), TEXT("ANTI-ALIASING")),
				MakeDetail<ValorGraphicsRules::EDetail::ViewDistance>(TEXT("ViewDistance"), TEXT("VIEW DISTANCE")),
			}};

		// 5: 소리. 바꾸면 바로 적용하고 저장한다(UValorUserSettings::Save → ValorAudioRules::Apply).
		static const FColumns Audio = {
			{
				MakeHeader(TEXT("VOLUME")),
				MakeVolume(TEXT("MasterVolume"), TEXT("MASTER"), [](UValorUserSettings& S) -> float& { return S.EditAudio().MasterVolume; }),
				MakeVolume(TEXT("SfxVolume"), TEXT("SOUND EFFECTS"), [](UValorUserSettings& S) -> float& { return S.EditAudio().SfxVolume; }),
				MakeVolume(TEXT("VoiceVolume"), TEXT("VOICE"), [](UValorUserSettings& S) -> float& { return S.EditAudio().VoiceVolume; }),
			},
			{
				MakeHeader(TEXT("OTHER")),
				MakeBool(TEXT("MuteUnfocused"), TEXT("MUTE WHEN UNFOCUSED"), [](UValorUserSettings& S) -> bool& { return S.EditAudio().bMuteWhenUnfocused; }),
			}};

		// 1(조준 칸, 9-3): 맨 위에 조준 방식. 아래 항목은 CUSTOM일 때 쓰는 조준 전용 조준선을 고친다.
		static const FColumns CrosshairAds = []()
		{
			FColumns Columns = Crosshair;
			Columns[0].Insert(MakeChoice(TEXT("AdsMode"), TEXT("ADS CROSSHAIR"),
				[](const UValorUserSettings& S) { return static_cast<int32>(S.GetAdsCrosshairMode()); },
				[](UValorUserSettings& S, int32 Value) { S.SetAdsCrosshairMode(static_cast<EValorAdsCrosshairMode>(Value)); },
				[]() { return TArray<int32>{0, 1, 2}; },
				[](int32 Value) { return FString(ValorSettingsRules::GetAdsModeLabel(static_cast<EValorAdsCrosshairMode>(Value))); }), 1);
			return Columns;
		}();

		// 1(저격 칸, 9-3): 조준경 가운데 점.
		static const FColumns CrosshairSniper = {
			{
				MakeHeader(TEXT("SNIPER SCOPE CENTER DOT")),
				MakeBool(TEXT("SniperDot"), TEXT("CENTER DOT"), [](UValorUserSettings& S) -> bool& { return S.EditSniperCrosshair().bCenterDot; }),
				MakeChoice(TEXT("SniperColor"), TEXT("DOT COLOR"),
					[](const UValorUserSettings& S) { return FMath::Max(0, ValorSettingsRules::GetCrosshairColorPresets().IndexOfByKey(S.GetSniperCrosshair().Color)); },
					[](UValorUserSettings& S, int32 Value)
					{
						const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();
						S.EditSniperCrosshair().Color = Presets.IsValidIndex(Value) ? Presets[Value] : Presets[0];
					},
					[]() { TArray<int32> Options; for (int32 Index = 0; Index < ValorSettingsRules::GetCrosshairColorPresets().Num(); ++Index) { Options.Add(Index); } return Options; },
					[](int32 Value) { return GetColorPresetName(Value); }),
				MakeFloat(TEXT("SniperThickness"), TEXT("DOT THICKNESS"), 0.0f, ValorSettingsRules::MaxSniperDotThickness, 0.1f, 1,
					[](UValorUserSettings& S) -> float& { return S.EditSniperCrosshair().CenterDotThickness; }),
				MakeFloat(TEXT("SniperOpacity"), TEXT("DOT OPACITY"), 0.0f, 1.0f, 0.05f, 2,
					[](UValorUserSettings& S) -> float& { return S.EditSniperCrosshair().CenterDotOpacity; }),
			}};

		switch (Tab)
		{
		case 1:
		{
			const int32 Profile = UValorUserSettings::Get().GetCrosshairEditProfile();
			return Profile == 1 ? CrosshairAds : (Profile == 2 ? CrosshairSniper : Crosshair);
		}
		case 5: return Audio;
		case 2: return Keys;
		case 4: return Video;
		case 3: { static const FColumns NoItems; return NoItems; }
		default: return Controls;
		}
	}

	const FItem* FindItem(FName Id)
	{
		for (int32 Tab = 0; Tab < NumTabs; ++Tab)
		{
			for (const TArray<FItem>& Column : GetColumns(Tab))
			{
				for (const FItem& Item : Column)
				{
					if (Item.Id == Id && Item.Type != EItemType::Header)
					{
						return &Item;
					}
				}
			}
		}
		return nullptr;
	}

	FString FormatValue(float Value, int32 Decimals)
	{
		switch (Decimals)
		{
		case 0: return FString::Printf(TEXT("%.0f"), Value);
		case 1: return FString::Printf(TEXT("%.1f"), Value);
		case 2: return FString::Printf(TEXT("%.2f"), Value);
		default: return FString::Printf(TEXT("%.3f"), Value);
		}
	}

	FName HitBoxName(const FItem& Item, const TCHAR* Action)
	{
		return FName(*FString::Printf(TEXT("Set_%s_%s"), *Item.Id.ToString(), Action));
	}

	// 설계 크기(이 크기를 배율로 키우거나 줄인다). 두 탭이 같은 크기라 탭을 바꿔도 창이 흔들리지 않는다.
	constexpr float DesignWidth = 1300.0f;
	constexpr float DesignHeight = 660.0f;
	constexpr float RowHeight = 34.0f;
	constexpr float ColumnGap = 24.0f;

	// 캔버스 색은 선형 값이라 0.07도 화면에서는 밝은 회색으로 보인다. 어두운 창은 0.01대로 잡는다.
	const FLinearColor PanelColor(0.012f, 0.014f, 0.02f, 1.0f);
	const FLinearColor ButtonColor(0.06f, 0.065f, 0.08f, 1.0f);
	const FLinearColor SelectedColor(0.1f, 0.45f, 0.4f, 1.0f);
	const FLinearColor AccentColor(0.95f, 0.9f, 0.6f, 1.0f);
	const FLinearColor LabelColor(0.85f, 0.85f, 0.85f, 1.0f);
	const FLinearColor HintColor(0.6f, 0.6f, 0.6f, 1.0f);

	// 플레이어 탭 목록: 나와 봇을 빼고, 우리 팀 → 상대 팀 → 팀 없음, 이름 순.
	TArray<const AValorPlayerState*> GetOtherPlayers(const UWorld* World, const APlayerState* Self)
	{
		TArray<const AValorPlayerState*> Players;
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		const AValorPlayerState* SelfState = Cast<AValorPlayerState>(Self);
		const EValorTeam SelfTeam = SelfState ? SelfState->GetTeam() : EValorTeam::None;
		if (!GameState)
		{
			return Players;
		}
		for (const APlayerState* Player : GameState->PlayerArray)
		{
			const AValorPlayerState* ValorPlayer = Cast<AValorPlayerState>(Player);
			if (ValorPlayer && Player != Self && !Player->IsABot())
			{
				Players.Add(ValorPlayer);
			}
		}
		auto Order = [SelfTeam](const AValorPlayerState& Player)
		{
			return Player.GetTeam() == EValorTeam::None ? 2 : (Player.GetTeam() == SelfTeam ? 0 : 1);
		};
		Players.Sort([&Order](const AValorPlayerState& A, const AValorPlayerState& B)
		{
			return Order(A) != Order(B) ? Order(A) < Order(B) : A.GetPlayerName() < B.GetPlayerName();
		});
		return Players;
	}
}

bool AValorHUD::IsSettingsMenuOpen() const
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	return ValorController && ValorController->IsSettingsOpen();
}

void AValorHUD::UpdateActiveSettingsSlider(float MouseX)
{
	using namespace ValorSettingsMenu;
	const FItem* Item = FindItem(ActiveSettingsSlider);
	const FVector2D* Span = SettingsSliderSpans.Find(ActiveSettingsSlider);
	if (!Item || !Span || Item->Type != EItemType::Float || !Item->FloatRef)
	{
		return;
	}
	const float Fraction = (MouseX - Span->X) / FMath::Max(Span->Y, 1.0f);
	Item->FloatRef(UValorUserSettings::Get()) = ValorSettingsRules::FractionToValue(Fraction, Item->Min, Item->Max, Item->Step);
}

bool AValorHUD::HandleSettingsHitBox(const FString& BoxName)
{
	using namespace ValorSettingsMenu;
	AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	TArray<FString> Parts;
	BoxName.ParseIntoArray(Parts, TEXT("_"));
	if (!ValorController || Parts.Num() < 2 || Parts[0] != TEXT("Set"))
	{
		return false;
	}

	UValorUserSettings& Settings = UValorUserSettings::Get();
	const FString& Target = Parts[1];
	const FString Action = Parts.Num() > 2 ? Parts[2] : FString();

	if (Target == TEXT("Tab"))
	{
		ValorController->SettingsTab = FMath::Clamp(FCString::Atoi(*Action), 0, NumTabs - 1);
		ValorController->CancelKeyCapture();
		ValorController->KeyBindMessage.Reset();
		return true;
	}
	if (Target == TEXT("Mute") && Parts.Num() > 3)
	{
		// 플레이어 탭(7-6): Set_Mute_Chat_<PlayerId> / Set_Mute_Ping_<PlayerId>. 누를 때마다 켜고 끈다.
		const int32 PlayerId = FCString::Atoi(*Parts[3]);
		for (const AValorPlayerState* Player : GetOtherPlayers(GetWorld(), ValorController->PlayerState))
		{
			if (Player->GetPlayerId() == PlayerId)
			{
				const FString Name = Player->GetPlayerName();
				if (Action == TEXT("Chat"))
				{
					ValorController->SetChatMuted(Name, !ValorController->IsChatMuted(Name));
				}
				else if (Action == TEXT("Ping"))
				{
					ValorController->SetPingMuted(Name, !ValorController->IsPingMuted(Name));
				}
				break;
			}
		}
		return true;
	}
	if (Target == TEXT("Close"))
	{
		ValorController->SetSettingsOpen(false);
		return true;
	}
	if (Target == TEXT("SwitchTeam"))
	{
		// 대기실 팀 바꾸기(7-7): 결과는 창을 닫으면 채팅 창에 보인다.
		ValorController->SwitchTeam();
		ValorController->SetSettingsOpen(false);
		return true;
	}
	if (Target == TEXT("Surrender"))
	{
		// 항복 투표(7-3): 우리 팀 투표가 없으면 시작, 있으면 찬성. 결과·이유는 창을 닫으면 왼쪽에 보인다.
		ValorController->SurrenderVote(true);
		ValorController->SetSettingsOpen(false);
		return true;
	}
	if (Target == TEXT("Leave"))
	{
		// 두 번 눌러야 나간다(첫 번째는 3초 동안 "CONFIRM LEAVE"로 바뀐다).
		const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
		if (Now <= ValorController->LeaveConfirmUntil)
		{
			ValorController->LeaveConfirmUntil = -1.0;
			if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this))
			{
				Session->ReturnToMainMenu();
			}
		}
		else
		{
			ValorController->LeaveConfirmUntil = Now + 3.0;
		}
		return true;
	}

	if (Target == TEXT("Reset"))
	{
		// 보고 있는 탭만 기본값으로.
		if (ValorController->SettingsTab == 1)
		{
			Settings.ResetCrosshair();
		}
		else if (ValorController->SettingsTab == 2)
		{
			ValorController->CancelKeyCapture();
			Settings.ResetKeyBindings();
			ValorController->KeyBindMessage = TEXT("ALL KEYS RESET TO DEFAULT");
		}
		else if (ValorController->SettingsTab == 3)
		{
			ValorController->ClearMutes();
			return true;
		}
		else if (ValorController->SettingsTab == 4)
		{
			Settings.ResetGraphics();
		}
		else if (ValorController->SettingsTab == 5)
		{
			Settings.ResetAudio();
		}
		else
		{
			Settings.ResetControls();
			Settings.ResetMinimap();
		}
		Settings.Save();
		return true;
	}
	if (Target == TEXT("Color"))
	{
		const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();
		const int32 Index = FCString::Atoi(*Action);
		if (Presets.IsValidIndex(Index))
		{
			Settings.EditMenuCrosshair().Color = Presets[Index];
			Settings.Save();
		}
		return true;
	}

	if (Target == TEXT("Profile"))
	{
		// 조준선 칸(9-3): 0 기본, 1 조준, 2 저격.
		Settings.SetCrosshairEditProfile(FCString::Atoi(*Action));
		return true;
	}

	if (Target == TEXT("CodeCopy"))
	{
		// 조준선 코드(8-5): 지금 조준선을 발로란트 코드로 클립보드에.
		const FString Code = ValorCrosshairCode::Make(Settings.MakeCrosshairCodeData());
		FPlatformApplicationMisc::ClipboardCopy(*Code);
		ValorController->KeyBindMessage = TEXT("CROSSHAIR CODE COPIED TO CLIPBOARD");
		return true;
	}
	if (Target == TEXT("CodePaste"))
	{
		// 클립보드의 발로란트 코드로 조준선을 바꾼다.
		FString Clipboard;
		FPlatformApplicationMisc::ClipboardPaste(Clipboard);
		FValorCrosshairCodeData Imported;
		FString Error;
		if (ValorCrosshairCode::TryParse(Clipboard, Imported, Error))
		{
			Settings.ApplyCrosshairCode(Imported);
			Settings.Save();
			ValorController->KeyBindMessage = TEXT("CROSSHAIR CODE IMPORTED");
		}
		else
		{
			ValorController->KeyBindMessage = FString::Printf(TEXT("CLIPBOARD IS NOT A CROSSHAIR CODE: %s"), *Error.ToUpper());
		}
		return true;
	}

	if (Target == TEXT("Key") || Target == TEXT("Key2"))
	{
		// 키 버튼: 다음에 누른 키를 묶는다(컨트롤러 InputKey). 기다리는 중인 버튼을 다시 누르면... 그 클릭(LMB)이 키로 묶이므로
		// 여기까지 오지 않는다. 그래서 취소는 Esc다.
		const EValorKeyAction KeyAction = ValorKeyBindingRules::FindActionById(FName(*Action));
		if (KeyAction != EValorKeyAction::Count)
		{
			ValorController->BeginKeyCapture(KeyAction, Target == TEXT("Key2") ? 1 : 0);
		}
		return true;
	}

	const FItem* Item = FindItem(FName(*Target));
	if (!Item)
	{
		return false;
	}

	if (Item->Type == EItemType::Float && Item->FloatRef)
	{
		float& Value = Item->FloatRef(Settings);
		if (Action == TEXT("Minus") || Action == TEXT("Plus"))
		{
			const float Direction = Action == TEXT("Plus") ? 1.0f : -1.0f;
			Value = ValorSettingsRules::SnapToStep(Value + (Direction * Item->ButtonStep), Item->LimitMin, Item->LimitMax, Item->Step);
			Settings.Save();
		}
		else if (Action == TEXT("Bar"))
		{
			// 누른 곳으로 바로 옮기고, 버튼을 떼기 전까지 끌 수 있다(떼면 저장).
			ActiveSettingsSlider = Item->Id;
			float MouseX = 0.0f;
			float MouseY = 0.0f;
			PlayerOwner->GetMousePosition(MouseX, MouseY);
			UpdateActiveSettingsSlider(MouseX);
		}
		return true;
	}

	if (Item->Type == EItemType::Bool && Item->BoolRef)
	{
		Item->BoolRef(Settings) = Action == TEXT("On");
		Settings.Save();
		return true;
	}

	if (Item->Type == EItemType::Choice && Item->ChoiceGet && Item->ChoiceSet && Item->ChoiceOptions)
	{
		const int32 Direction = Action == TEXT("Plus") ? 1 : -1;
		Item->ChoiceSet(Settings, ValorGraphicsRules::StepOption(Item->ChoiceOptions(), Item->ChoiceGet(Settings), Direction));
		Settings.Save();
		return true;
	}
	return false;
}

void AValorHUD::DrawSettingsMenu(float RequestedScale)
{
	using namespace ValorSettingsMenu;
	AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	if (!ValorController || !GEngine || !Canvas)
	{
		return;
	}

	UValorUserSettings& Settings = UValorUserSettings::Get();
	const int32 Tab = FMath::Clamp(ValorController->SettingsTab, 0, NumTabs - 1);

	// 끌던 막대: 버튼을 누르고 있으면 따라가고, 떼면 저장한다. 막대 위치는 지난 프레임에 기록한 것을 쓴다.
	float MouseX = -1.0f;
	float MouseY = -1.0f;
	PlayerOwner->GetMousePosition(MouseX, MouseY);
	if (ActiveSettingsSlider != NAME_None)
	{
		if (PlayerOwner->IsInputKeyDown(EKeys::LeftMouseButton))
		{
			UpdateActiveSettingsSlider(MouseX);
		}
		else
		{
			ActiveSettingsSlider = NAME_None;
			Settings.Save();
		}
	}
	SettingsSliderSpans.Reset();

	// 창이 화면 안에 들어오도록 줄인다(글자 배율이 커도, PIE 창이 작아도).
	const float S = FMath::Min3(RequestedScale, (Canvas->ClipX * 0.96f) / DesignWidth, (Canvas->ClipY * 0.94f) / DesignHeight);
	const float PanelWidth = DesignWidth * S;
	const float PanelHeight = DesignHeight * S;
	const float PanelX = (Canvas->ClipX - PanelWidth) * 0.5f;
	const float PanelY = (Canvas->ClipY - PanelHeight) * 0.5f;
	UFont* SmallFont = GEngine->GetSmallFont();
	UFont* MediumFont = GEngine->GetMediumFont();

	DrawRect2D(FLinearColor::Black, 0.0f, 0.0f, Canvas->ClipX, Canvas->ClipY, 0.6f);
	DrawRect2D(PanelColor, PanelX, PanelY, PanelWidth, PanelHeight, 0.97f);

	// 글자를 칸 높이 가운데에 놓는다.
	auto DrawCenteredText = [&](const FString& Text, const FLinearColor& Color, float X, float Y, float Height, UFont* Font, float AlignX)
	{
		float TextWidth = 0.0f;
		float TextHeight = 0.0f;
		GetTextSize(Text, TextWidth, TextHeight, Font, S);
		DrawShadowedText(Text, Color, X, Y + ((Height - TextHeight) * 0.5f), Font, S, AlignX);
	};

	auto DrawButton = [&](float X, float Y, float Width, float Height, const FString& Text, bool bSelected, FName HitBox)
	{
		const bool bHovered = MouseX >= X && MouseX <= X + Width && MouseY >= Y && MouseY <= Y + Height;
		FLinearColor Background = bSelected ? SelectedColor : ButtonColor;
		if (bHovered)
		{
			Background = Background * 1.4f;
		}
		DrawRect2D(Background, X, Y, Width, Height, 0.95f);
		DrawCenteredText(Text, FLinearColor::White, X + (Width * 0.5f), Y, Height, SmallFont, 0.5f);
		AddHitBox(FVector2D(X, Y), FVector2D(Width, Height), HitBox, true);
	};

	// 제목·탭·닫기.
	const float Margin = 26.0f * S;
	DrawCenteredText(TEXT("SETTINGS"), FLinearColor::White, PanelX + Margin, PanelY + (12.0f * S), 40.0f * S, MediumFont, 0.0f);
	const float TabY = PanelY + (60.0f * S);
	// 탭 6개 + 오른쪽 위 버튼 4개(게임 중)가 한 줄에 들어가는 폭.
	const float TabWidth = 96.0f * S;
	const float TabHeight = 36.0f * S;
	static const TCHAR* const TabNames[] = {TEXT("CONTROLS"), TEXT("CROSSHAIR"), TEXT("KEYS"), TEXT("PLAYERS"), TEXT("VIDEO"), TEXT("AUDIO")};
	for (int32 TabIndex = 0; TabIndex < NumTabs; ++TabIndex)
	{
		DrawButton(PanelX + Margin + (TabIndex * (TabWidth + (10.0f * S))), TabY, TabWidth, TabHeight, TabNames[TabIndex], TabIndex == Tab, FName(*FString::Printf(TEXT("Set_Tab_%d"), TabIndex)));
	}
	// 오른쪽 위 버튼: 닫기, 탭 초기화, (게임 중) 나가기. 오른쪽부터 채운다.
	const float TopButtonWidth = 140.0f * S;
	float ButtonRight = PanelX + PanelWidth - Margin;
	auto DrawTopButton = [&](const FString& Text, bool bHighlight, FName HitBox)
	{
		DrawButton(ButtonRight - TopButtonWidth, TabY, TopButtonWidth, TabHeight, Text, bHighlight, HitBox);
		ButtonRight -= TopButtonWidth + (10.0f * S);
	};
	DrawTopButton(TEXT("CLOSE"), false, TEXT("Set_Close"));
	DrawTopButton(TEXT("RESET TAB"), false, TEXT("Set_Reset"));
	if (!ValorController->IsInMainMenu())
	{
		const bool bConfirming = GetWorld() && GetWorld()->GetRealTimeSeconds() <= ValorController->LeaveConfirmUntil;
		if (bConfirming)
		{
			// 확인 단계는 빨간 바탕으로 눈에 띄게.
			const float X = ButtonRight - TopButtonWidth;
			DrawRect2D(FLinearColor(0.55f, 0.05f, 0.05f, 1.0f), X - (2.0f * S), TabY - (2.0f * S), TopButtonWidth + (4.0f * S), TabHeight + (4.0f * S), 1.0f);
		}
		DrawTopButton(bConfirming ? TEXT("CONFIRM LEAVE") : TEXT("LEAVE MATCH"), false, TEXT("Set_Leave"));

		// 경기 모드(라운드제)에서만: 대기실(0라운드 대기)이면 팀 바꾸기(7-7), 경기 중이면 항복 투표(7-3).
		const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
		if (ValorGameState && ValorGameState->UsesRounds())
		{
			if (ValorGameState->GetRoundPhase() == EValorRoundPhase::WaitingToStart && ValorGameState->GetRoundNumber() == 0)
			{
				DrawTopButton(TEXT("SWITCH TEAM"), false, TEXT("Set_SwitchTeam"));
			}
			else
			{
				DrawTopButton(TEXT("SURRENDER"), false, TEXT("Set_Surrender"));
			}
		}
	}

	const float ContentX = PanelX + Margin;
	const float ContentWidth = PanelWidth - (Margin * 2.0f);
	float ContentY = TabY + TabHeight + (18.0f * S);

	// 조준선 탭: 미리보기(어두운 배경 / 밝은 배경). 게임과 같은 크기(1080p 기준 배율)로 그린다.
	if (Tab == 1)
	{
		const float PreviewHeight = 110.0f * S;
		const float HalfWidth = ContentWidth * 0.5f;
		DrawRect2D(FLinearColor(0.03f, 0.03f, 0.04f, 1.0f), ContentX, ContentY, HalfWidth, PreviewHeight, 1.0f);
		DrawRect2D(FLinearColor(0.55f, 0.57f, 0.6f, 1.0f), ContentX + HalfWidth, ContentY, HalfWidth, PreviewHeight, 1.0f);
		const float GameScale = Canvas->ClipY / 1080.0f;
		// 미리보기는 지금 고치는 칸(9-3): 기본 조준선 / 조준 중 모습 / 저격 점.
		const int32 Profile = Settings.GetCrosshairEditProfile();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float PreviewX = ContentX + (HalfWidth * (Side == 0 ? 0.5f : 1.5f));
			const float PreviewY = ContentY + (PreviewHeight * 0.5f);
			if (Profile == 2)
			{
				DrawSniperDot(Settings.GetSniperCrosshair(), PreviewX, PreviewY, GameScale);
			}
			else if (Profile == 1 && !Settings.GetAdsCrosshair())
			{
				DrawAdsDot(Settings.GetCrosshair(), PreviewX, PreviewY, GameScale);
			}
			else
			{
				DrawCrosshair(Profile == 1 ? *Settings.GetAdsCrosshair() : Settings.GetCrosshair(), PreviewX, PreviewY, GameScale, 0.0f, 0.0f);
			}
		}
		// 칸 고르기 버튼(미리보기 왼쪽 위).
		static const TCHAR* const ProfileNames[] = {TEXT("PRIMARY"), TEXT("ADS"), TEXT("SNIPER")};
		const float ProfileWidth = 92.0f * S;
		const float ProfileHeight = 24.0f * S;
		for (int32 ProfileIndex = 0; ProfileIndex < 3; ++ProfileIndex)
		{
			DrawButton(ContentX + (6.0f * S) + (ProfileIndex * (ProfileWidth + (6.0f * S))), ContentY + (6.0f * S), ProfileWidth, ProfileHeight, ProfileNames[ProfileIndex],
				ProfileIndex == Profile, FName(*FString::Printf(TEXT("Set_Profile_%d"), ProfileIndex)));
		}
		ContentY += PreviewHeight + (16.0f * S);
	}

	// 항목 열.
	const FColumns& Columns = GetColumns(Tab);
	const float ColumnWidth = (ContentWidth - (ColumnGap * S * (Columns.Num() - 1))) / FMath::Max(1, Columns.Num());
	const float Row = RowHeight * S;
	const float ControlHeight = 26.0f * S;
	const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();
	float LowestY = ContentY;

	for (int32 ColumnIndex = 0; ColumnIndex < Columns.Num(); ++ColumnIndex)
	{
		const float ColumnX = ContentX + (ColumnIndex * (ColumnWidth + (ColumnGap * S)));
		const float ControlX = ColumnX + (ColumnWidth * 0.42f);
		const float ControlRight = ColumnX + ColumnWidth - (4.0f * S);
		const float ControlWidth = ControlRight - ControlX;
		float Y = ContentY;

		for (const FItem& Item : Columns[ColumnIndex])
		{
			const float ControlY = Y + ((Row - ControlHeight) * 0.5f);
			if (Item.Type == EItemType::Header)
			{
				DrawCenteredText(Item.Label, AccentColor, ColumnX, Y, Row, SmallFont, 0.0f);
				DrawRect2D(AccentColor, ColumnX, Y + Row - (3.0f * S), ColumnWidth, FMath::Max(1.0f, 1.0f * S), 0.35f);
				Y += Row;
				continue;
			}

			FString Label = Item.Label;
			if (Item.Type == EItemType::Color)
			{
				Label += FString::Printf(TEXT("  #%s"), *Settings.EditMenuCrosshair().Color.ToHex().Left(6));
			}
			DrawCenteredText(Label, LabelColor, ColumnX + (4.0f * S), Y, Row, SmallFont, 0.0f);

			if (Item.Type == EItemType::Float && Item.FloatRef)
			{
				// [-] [막대] [+] 값
				const float Value = Item.FloatRef(Settings);
				const float ButtonSize = ControlHeight;
				const float ValueWidth = 60.0f * S;
				const float Gap = 6.0f * S;
				const float PlusX = ControlRight - ValueWidth - Gap - ButtonSize;
				const float BarX = ControlX + ButtonSize + Gap;
				const float BarWidth = FMath::Max(10.0f * S, PlusX - Gap - BarX);
				DrawButton(ControlX, ControlY, ButtonSize, ButtonSize, TEXT("-"), false, HitBoxName(Item, TEXT("Minus")));
				DrawButton(PlusX, ControlY, ButtonSize, ButtonSize, TEXT("+"), false, HitBoxName(Item, TEXT("Plus")));

				const float Fraction = ValorSettingsRules::ValueToFraction(Value, Item.Min, Item.Max);
				const float TrackHeight = 6.0f * S;
				const float TrackY = ControlY + ((ControlHeight - TrackHeight) * 0.5f);
				DrawRect2D(FLinearColor(0.25f, 0.26f, 0.3f, 1.0f), BarX, TrackY, BarWidth, TrackHeight, 1.0f);
				DrawRect2D(SelectedColor * 1.4f, BarX, TrackY, BarWidth * Fraction, TrackHeight, 1.0f);
				const float KnobWidth = 6.0f * S;
				DrawRect2D(FLinearColor::White, BarX + (BarWidth * Fraction) - (KnobWidth * 0.5f), ControlY + (2.0f * S), KnobWidth, ControlHeight - (4.0f * S), Item.Id == ActiveSettingsSlider ? 1.0f : 0.85f);
				AddHitBox(FVector2D(BarX, ControlY), FVector2D(BarWidth, ControlHeight), HitBoxName(Item, TEXT("Bar")), true);
				SettingsSliderSpans.Add(Item.Id, FVector2D(BarX, BarWidth));

				DrawCenteredText(Item.bPercent ? ValorAudioRules::FormatPercent(Value) : FormatValue(Value, Item.Decimals), FLinearColor::White, ControlRight, Y, Row, SmallFont, 1.0f);
			}
			else if (Item.Type == EItemType::Bool && Item.BoolRef)
			{
				const bool bValue = Item.BoolRef(Settings);
				const float ButtonWidth = (ControlWidth - (6.0f * S)) * 0.5f;
				DrawButton(ControlX, ControlY, ButtonWidth, ControlHeight, Item.TrueLabel, bValue, HitBoxName(Item, TEXT("On")));
				DrawButton(ControlX + ButtonWidth + (6.0f * S), ControlY, ButtonWidth, ControlHeight, Item.FalseLabel, !bValue, HitBoxName(Item, TEXT("Off")));
			}
			else if (Item.Type == EItemType::Key)
			{
				// 지금 키 두 칸(기본 / 보조, 9-2). 기다리는 중이면 강조하고 안내 글자.
				const float KeyWidth = (ControlWidth - (6.0f * S)) * 0.5f;
				for (int32 Slot = 0; Slot < ValorKeyBindingRules::NumSlots; ++Slot)
				{
					const bool bCapturing = ValorController->KeyCaptureAction == Item.KeyAction && ValorController->KeyCaptureSlot == Slot;
					const FString KeyText = bCapturing ? FString(TEXT("PRESS A KEY")) : ValorKeyBindingRules::GetKeyLabel(Settings.GetKey(Item.KeyAction, Slot));
					DrawButton(ControlX + (Slot * (KeyWidth + (6.0f * S))), ControlY, KeyWidth, ControlHeight, KeyText, bCapturing,
						FName(*FString::Printf(TEXT("Set_%s_%s"), Slot == 0 ? TEXT("Key") : TEXT("Key2"), *ValorKeyBindingRules::GetActionId(Item.KeyAction).ToString())));
				}
			}
			else if (Item.Type == EItemType::Choice && Item.ChoiceGet && Item.ChoiceLabel)
			{
				// [<] 값 [>]
				const float ButtonSize = ControlHeight;
				DrawButton(ControlX, ControlY, ButtonSize, ButtonSize, TEXT("<"), false, HitBoxName(Item, TEXT("Minus")));
				DrawButton(ControlRight - ButtonSize, ControlY, ButtonSize, ButtonSize, TEXT(">"), false, HitBoxName(Item, TEXT("Plus")));
				DrawCenteredText(Item.ChoiceLabel(Item.ChoiceGet(Settings)), FLinearColor::White, (ControlX + ControlRight) * 0.5f, Y, Row, SmallFont, 0.5f);
			}
			else if (Item.Type == EItemType::Color)
			{
				// 색 견본. 지금 색은 흰 테두리.
				const float Swatch = FMath::Min(ControlHeight - (4.0f * S), (ControlWidth - (5.0f * S * (Presets.Num() - 1))) / FMath::Max(1, Presets.Num()));
				const float SwatchY = Y + ((Row - Swatch) * 0.5f);
				for (int32 Index = 0; Index < Presets.Num(); ++Index)
				{
					const float SwatchX = ControlX + (Index * (Swatch + (5.0f * S)));
					if (Settings.EditMenuCrosshair().Color == Presets[Index])
					{
						const float Border = 2.0f * S;
						DrawRect2D(FLinearColor::White, SwatchX - Border, SwatchY - Border, Swatch + (Border * 2.0f), Swatch + (Border * 2.0f), 1.0f);
					}
					DrawRect2D(FLinearColor::FromSRGBColor(Presets[Index]), SwatchX, SwatchY, Swatch, Swatch, 1.0f);
					AddHitBox(FVector2D(SwatchX, SwatchY), FVector2D(Swatch, Swatch), FName(*FString::Printf(TEXT("Set_Color_%d"), Index)), true);
				}
			}
			Y += Row;
		}
		LowestY = FMath::Max(LowestY, Y);
	}

	// 조작 탭: 감도를 거리로(마우스 DPI별 360도 도는 거리). 다른 게임 감도와 맞춰 볼 때 쓴다.
	if (Tab == 0)
	{
		const float DegreesPerCount = ValorSettingsRules::YawDegreesPerCount * Settings.GetControls().MouseSensitivity;
		auto CentimetersPer360 = [DegreesPerCount](float Dpi) { return DegreesPerCount > 0.0f ? (360.0f / DegreesPerCount) / Dpi * 2.54f : 0.0f; };
		DrawShadowedText(FString::Printf(TEXT("360 TURN:  %.1f cm @ 400 DPI   |   %.1f cm @ 800 DPI   |   %.1f cm @ 1600 DPI   (SAME NUMBERS AS VALORANT SENSITIVITY)"),
			CentimetersPer360(400.0f), CentimetersPer360(800.0f), CentimetersPer360(1600.0f)), HintColor, ContentX, LowestY + (14.0f * S), SmallFont, S, 0.0f);
	}

	// 플레이어 탭(7-6): 이름(팀 색) / 팀 / 채팅·핑 음소거 버튼.
	if (Tab == 3)
	{
		const TArray<const AValorPlayerState*> Players = GetOtherPlayers(GetWorld(), ValorController->PlayerState);
		const AValorPlayerState* SelfState = ValorController->GetPlayerState<AValorPlayerState>();
		const EValorTeam SelfTeam = SelfState ? SelfState->GetTeam() : EValorTeam::None;
		const float NameX = ContentX + (8.0f * S);
		const float TeamX = ContentX + (ContentWidth * 0.36f);
		const float ChatX = ContentX + (ContentWidth * 0.52f);
		const float PingX = ContentX + (ContentWidth * 0.72f);
		const float ButtonWidth = ContentWidth * 0.18f;
		float Y = ContentY;
		DrawShadowedText(TEXT("PLAYER"), HintColor, NameX, Y, SmallFont, S, 0.0f);
		DrawShadowedText(TEXT("TEAM"), HintColor, TeamX, Y, SmallFont, S, 0.0f);
		DrawShadowedText(TEXT("CHAT"), HintColor, ChatX, Y, SmallFont, S, 0.0f);
		DrawShadowedText(TEXT("PINGS"), HintColor, PingX, Y, SmallFont, S, 0.0f);
		Y += Row;
		if (Players.Num() == 0)
		{
			DrawShadowedText(TEXT("NO OTHER PLAYERS"), LabelColor, NameX, Y + (4.0f * S), SmallFont, S, 0.0f);
			Y += Row;
		}
		for (const AValorPlayerState* Player : Players)
		{
			const FString Name = Player->GetPlayerName();
			const bool bAlly = Player->GetTeam() != EValorTeam::None && Player->GetTeam() == SelfTeam;
			const bool bEnemy = Player->GetTeam() != EValorTeam::None && SelfTeam != EValorTeam::None && !bAlly;
			const FLinearColor NameColor = bEnemy ? FLinearColor(1.0f, 0.45f, 0.42f, 1.0f) : FLinearColor(0.45f, 0.95f, 0.85f, 1.0f);
			DrawCenteredText(Name.Left(24), NameColor, NameX, Y, ControlHeight, SmallFont, 0.0f);
			DrawCenteredText(bAlly ? TEXT("ALLY") : (bEnemy ? TEXT("ENEMY") : TEXT("-")), LabelColor, TeamX, Y, ControlHeight, SmallFont, 0.0f);
			const bool bChatMuted = ValorController->IsChatMuted(Name);
			const bool bPingMuted = ValorController->IsPingMuted(Name);
			DrawButton(ChatX, Y, ButtonWidth, ControlHeight, bChatMuted ? TEXT("MUTED") : TEXT("ON"), bChatMuted, FName(*FString::Printf(TEXT("Set_Mute_Chat_%d"), Player->GetPlayerId())));
			DrawButton(PingX, Y, ButtonWidth, ControlHeight, bPingMuted ? TEXT("MUTED") : TEXT("ON"), bPingMuted, FName(*FString::Printf(TEXT("Set_Mute_Ping_%d"), Player->GetPlayerId())));
			Y += Row;
		}
		DrawShadowedText(TEXT("MUTING HIDES THAT PLAYER'S CHAT AND PINGS ON YOUR SCREEN ONLY.  IT RESETS WHEN YOU LEAVE THE SERVER.  CONSOLE: ValorMute <NAME>"),
			HintColor, ContentX, Y + (14.0f * S), SmallFont, S, 0.0f);
	}

	// 조준선 탭(8-5): 발로란트 조준선 코드 복사·붙여넣기와 지금 코드.
	if (Tab == 1)
	{
		const float ButtonWidth = 170.0f * S;
		const float Y = LowestY + (12.0f * S);
		DrawButton(ContentX, Y, ButtonWidth, ControlHeight, TEXT("COPY CODE"), false, TEXT("Set_CodeCopy"));
		DrawButton(ContentX + ButtonWidth + (10.0f * S), Y, ButtonWidth, ControlHeight, TEXT("PASTE CODE"), false, TEXT("Set_CodePaste"));
		const bool bHasMessage = !ValorController->KeyBindMessage.IsEmpty();
		// 조준 칸(9-3)에서 CUSTOM이 아니면 아래 항목이 쓰이지 않는다고 알린다.
		const bool bAdsItemsUnused = Settings.GetCrosshairEditProfile() == 1 && Settings.GetAdsCrosshairMode() != EValorAdsCrosshairMode::Custom;
		const FString Text = bHasMessage ? ValorController->KeyBindMessage
			: (bAdsItemsUnused ? FString(TEXT("ADS CROSSHAIR = CUSTOM TO USE THE ITEMS ABOVE WHILE AIMING"))
				: FString::Printf(TEXT("VALORANT CODE:  %s"), *ValorCrosshairCode::Make(Settings.MakeCrosshairCodeData())));
		DrawCenteredText(Text.Left(110), bHasMessage ? AccentColor : HintColor, ContentX + (ButtonWidth * 2.0f) + (24.0f * S), Y, ControlHeight, SmallFont, 0.0f);
	}

	// 화면 탭(8-5).
	if (Tab == 4)
	{
		DrawShadowedText(TEXT("CHANGES APPLY RIGHT AWAY.  GRAPHICS QUALITY SETS ALL DETAILS.  RENDER SCALE BELOW 100% IS FASTER BUT BLURRIER.  BORDERLESS USES THE DESKTOP SIZE."),
			HintColor, ContentX, LowestY + (14.0f * S), SmallFont, S, 0.0f);
	}

	// 소리 탭(9-1).
	if (Tab == 5)
	{
		DrawShadowedText(TEXT("CHANGES APPLY RIGHT AWAY.  VOICE IS FOR AGENT VOICE LINES (NONE YET).  MUTE WHEN UNFOCUSED: NO SOUND WHILE THE GAME WINDOW IS IN THE BACKGROUND."),
			HintColor, ContentX, LowestY + (14.0f * S), SmallFont, S, 0.0f);
	}

	// 키 탭: 마지막 결과 또는 사용법.
	if (Tab == 2)
	{
		const bool bHasMessage = !ValorController->KeyBindMessage.IsEmpty();
		const FString Text = bHasMessage ? ValorController->KeyBindMessage
			: FString(TEXT("CLICK A KEY (LEFT: PRIMARY, RIGHT: SECONDARY), THEN PRESS THE NEW KEY.  A KEY IN USE SWAPS.  BACKSPACE CLEARS, ESC CANCELS.  ESC / F10 / ENTER ARE FIXED."));
		DrawShadowedText(Text, bHasMessage ? AccentColor : HintColor, ContentX, LowestY + (14.0f * S), SmallFont, S, 0.0f);
	}

	// 아래 안내.
	DrawShadowedText(TEXT("CHANGES SAVE AUTOMATICALLY   |   ESC / F10 TO CLOSE   |   CONSOLE: ValorSens 0.4   ValorCrosshairColor 00FF00   ValorBindKey Jump V"),
		HintColor, PanelX + (PanelWidth * 0.5f), PanelY + PanelHeight - (34.0f * S), SmallFont, S, 0.5f);
}

// === 위젯 설정 창이 쓰는 값(ValorSettingsMenuView.h) ===
// 캔버스 그리기와 같은 항목 표·같은 클릭 이름을 쓴다. 클릭은 위젯이 NotifyHitBoxClick으로 넘겨 HandleSettingsHitBox가 처리한다.

namespace ValorSettingsMenu
{
	namespace
	{
		FValorSettingsButtonView MakeButton(const FString& Label, const FString& Action, bool bSelected = false)
		{
			FValorSettingsButtonView Button;
			Button.Label = Label;
			Button.Action = Action;
			Button.bSelected = bSelected;
			return Button;
		}

		FValorSettingsRowView MakeRow(const FItem& Item, const AValorPlayerController& Controller, const UValorUserSettings& Settings)
		{
			UValorUserSettings& Editable = const_cast<UValorUserSettings&>(Settings);
			FValorSettingsRowView Row;
			Row.Id = Item.Id;
			Row.Label = Item.Label;
			const FString Id = Item.Id.ToString();
			switch (Item.Type)
			{
			case EItemType::Header:
				Row.Type = EValorSettingsRowType::Header;
				break;
			case EItemType::Float:
				if (Item.FloatRef)
				{
					// FloatRef는 고칠 수 있는 참조를 돌려주지만 여기서는 읽기만 한다.
					const float Value = Item.FloatRef(Editable);
					Row.Type = EValorSettingsRowType::Float;
					Row.Value = Item.bPercent ? ValorAudioRules::FormatPercent(Value) : FormatValue(Value, Item.Decimals);
					Row.Fraction = ValorSettingsRules::ValueToFraction(Value, Item.Min, Item.Max);
					Row.Buttons.Add(MakeButton(TEXT("-"), FString::Printf(TEXT("Set_%s_Minus"), *Id)));
					Row.Buttons.Add(MakeButton(TEXT("+"), FString::Printf(TEXT("Set_%s_Plus"), *Id)));
				}
				break;
			case EItemType::Bool:
				if (Item.BoolRef)
				{
					const bool bValue = Item.BoolRef(Editable);
					Row.Type = EValorSettingsRowType::Bool;
					Row.Buttons.Add(MakeButton(Item.TrueLabel, FString::Printf(TEXT("Set_%s_On"), *Id), bValue));
					Row.Buttons.Add(MakeButton(Item.FalseLabel, FString::Printf(TEXT("Set_%s_Off"), *Id), !bValue));
				}
				break;
			case EItemType::Choice:
				if (Item.ChoiceGet && Item.ChoiceLabel)
				{
					Row.Type = EValorSettingsRowType::Choice;
					Row.Value = Item.ChoiceLabel(Item.ChoiceGet(Settings));
					Row.Buttons.Add(MakeButton(TEXT("<"), FString::Printf(TEXT("Set_%s_Minus"), *Id)));
					Row.Buttons.Add(MakeButton(TEXT(">"), FString::Printf(TEXT("Set_%s_Plus"), *Id)));
				}
				break;
			case EItemType::Key:
				Row.Type = EValorSettingsRowType::Key;
				for (int32 Slot = 0; Slot < ValorKeyBindingRules::NumSlots; ++Slot)
				{
					const bool bCapturing = Controller.KeyCaptureAction == Item.KeyAction && Controller.KeyCaptureSlot == Slot;
					Row.Buttons.Add(MakeButton(bCapturing ? FString(TEXT("PRESS A KEY")) : ValorKeyBindingRules::GetKeyLabel(Settings.GetKey(Item.KeyAction, Slot)),
						FString::Printf(TEXT("Set_%s_%s"), Slot == 0 ? TEXT("Key") : TEXT("Key2"), *ValorKeyBindingRules::GetActionId(Item.KeyAction).ToString()), bCapturing));
				}
				break;
			case EItemType::Color:
			{
				Row.Type = EValorSettingsRowType::Color;
				const FColor Current = Editable.EditMenuCrosshair().Color;
				Row.Value = FString::Printf(TEXT("#%s"), *Current.ToHex().Left(6));
				const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();
				for (int32 Index = 0; Index < Presets.Num(); ++Index)
				{
					FValorSettingsButtonView Swatch = MakeButton(FString(), FString::Printf(TEXT("Set_Color_%d"), Index), Current == Presets[Index]);
					Swatch.Swatch = FLinearColor::FromSRGBColor(Presets[Index]);
					Row.Buttons.Add(Swatch);
				}
				break;
			}
			}
			return Row;
		}
	}

	FValorSettingsView BuildView(const AValorPlayerController& Controller)
	{
		FValorSettingsView View;
		const UValorUserSettings& Settings = UValorUserSettings::Get();
		UValorUserSettings& Editable = const_cast<UValorUserSettings&>(Settings);
		const int32 Tab = FMath::Clamp(Controller.SettingsTab, 0, NumTabs - 1);
		View.Tab = Tab;

		static const TCHAR* const TabNames[] = {TEXT("CONTROLS"), TEXT("CROSSHAIR"), TEXT("KEYS"), TEXT("PLAYERS"), TEXT("VIDEO"), TEXT("AUDIO")};
		for (int32 Index = 0; Index < NumTabs; ++Index)
		{
			View.Tabs.Add(MakeButton(TabNames[Index], FString::Printf(TEXT("Set_Tab_%d"), Index), Index == Tab));
		}

		// 오른쪽 위 버튼(왼쪽부터): (게임 중) 팀 바꾸기 또는 항복, 나가기, 탭 초기화, 닫기.
		const UWorld* World = Controller.GetWorld();
		if (!Controller.IsInMainMenu())
		{
			const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			if (GameState && GameState->UsesRounds())
			{
				const bool bLobby = GameState->GetRoundPhase() == EValorRoundPhase::WaitingToStart && GameState->GetRoundNumber() == 0;
				View.TopButtons.Add(bLobby ? MakeButton(TEXT("SWITCH TEAM"), TEXT("Set_SwitchTeam")) : MakeButton(TEXT("SURRENDER"), TEXT("Set_Surrender")));
			}
			const bool bConfirming = World && World->GetRealTimeSeconds() <= Controller.LeaveConfirmUntil;
			FValorSettingsButtonView Leave = MakeButton(bConfirming ? TEXT("CONFIRM LEAVE") : TEXT("LEAVE MATCH"), TEXT("Set_Leave"));
			Leave.bWarning = bConfirming;
			View.TopButtons.Add(Leave);
		}
		View.TopButtons.Add(MakeButton(TEXT("RESET TAB"), TEXT("Set_Reset")));
		View.TopButtons.Add(MakeButton(TEXT("CLOSE"), TEXT("Set_Close")));

		for (const TArray<FItem>& Column : GetColumns(Tab))
		{
			TArray<FValorSettingsRowView>& Rows = View.Columns.AddDefaulted_GetRef();
			for (const FItem& Item : Column)
			{
				Rows.Add(MakeRow(Item, Controller, Settings));
			}
		}

		const bool bHasMessage = !Controller.KeyBindMessage.IsEmpty();
		View.bCrosshairTab = Tab == 1;
		View.bPlayersTab = Tab == 3;
		if (View.bCrosshairTab)
		{
			View.CrosshairProfile = Settings.GetCrosshairEditProfile();
			static const TCHAR* const ProfileNames[] = {TEXT("PRIMARY"), TEXT("ADS"), TEXT("SNIPER")};
			for (int32 Index = 0; Index < 3; ++Index)
			{
				View.Profiles.Add(MakeButton(ProfileNames[Index], FString::Printf(TEXT("Set_Profile_%d"), Index), Index == View.CrosshairProfile));
			}
			View.CodeButtons.Add(MakeButton(TEXT("COPY CODE"), TEXT("Set_CodeCopy")));
			View.CodeButtons.Add(MakeButton(TEXT("PASTE CODE"), TEXT("Set_CodePaste")));
			const bool bAdsItemsUnused = View.CrosshairProfile == 1 && Settings.GetAdsCrosshairMode() != EValorAdsCrosshairMode::Custom;
			View.Hint = bHasMessage ? Controller.KeyBindMessage
				: (bAdsItemsUnused ? FString(TEXT("ADS CROSSHAIR = CUSTOM TO USE THE ITEMS ABOVE WHILE AIMING"))
					: FString::Printf(TEXT("VALORANT CODE:  %s"), *ValorCrosshairCode::Make(Editable.MakeCrosshairCodeData())));
		}
		else if (View.bPlayersTab)
		{
			const AValorPlayerState* SelfState = Controller.GetPlayerState<AValorPlayerState>();
			const EValorTeam SelfTeam = SelfState ? SelfState->GetTeam() : EValorTeam::None;
			for (const AValorPlayerState* Player : GetOtherPlayers(World, Controller.PlayerState))
			{
				FValorSettingsPlayerRowView Row;
				Row.Name = Player->GetPlayerName().Left(24);
				const bool bAlly = Player->GetTeam() != EValorTeam::None && Player->GetTeam() == SelfTeam;
				Row.bEnemy = Player->GetTeam() != EValorTeam::None && SelfTeam != EValorTeam::None && !bAlly;
				Row.Team = bAlly ? TEXT("ALLY") : (Row.bEnemy ? TEXT("ENEMY") : TEXT("-"));
				const bool bChatMuted = Controller.IsChatMuted(Player->GetPlayerName());
				const bool bPingMuted = Controller.IsPingMuted(Player->GetPlayerName());
				Row.Chat = MakeButton(bChatMuted ? TEXT("MUTED") : TEXT("ON"), FString::Printf(TEXT("Set_Mute_Chat_%d"), Player->GetPlayerId()), bChatMuted);
				Row.Ping = MakeButton(bPingMuted ? TEXT("MUTED") : TEXT("ON"), FString::Printf(TEXT("Set_Mute_Ping_%d"), Player->GetPlayerId()), bPingMuted);
				View.Players.Add(MoveTemp(Row));
			}
			View.Hint = TEXT("MUTING HIDES THAT PLAYER'S CHAT AND PINGS ON YOUR SCREEN ONLY.  IT RESETS WHEN YOU LEAVE THE SERVER.  CONSOLE: ValorMute <NAME>");
		}
		else if (Tab == 0)
		{
			const float DegreesPerCount = ValorSettingsRules::YawDegreesPerCount * Settings.GetControls().MouseSensitivity;
			auto CentimetersPer360 = [DegreesPerCount](float Dpi) { return DegreesPerCount > 0.0f ? (360.0f / DegreesPerCount) / Dpi * 2.54f : 0.0f; };
			View.Hint = FString::Printf(TEXT("360 TURN:  %.1f cm @ 400 DPI   |   %.1f cm @ 800 DPI   |   %.1f cm @ 1600 DPI   (SAME NUMBERS AS VALORANT SENSITIVITY)"),
				CentimetersPer360(400.0f), CentimetersPer360(800.0f), CentimetersPer360(1600.0f));
		}
		else if (Tab == 2)
		{
			View.Hint = bHasMessage ? Controller.KeyBindMessage
				: FString(TEXT("CLICK A KEY (LEFT: PRIMARY, RIGHT: SECONDARY), THEN PRESS THE NEW KEY.  A KEY IN USE SWAPS.  BACKSPACE CLEARS, ESC CANCELS.  ESC / F10 / ENTER ARE FIXED."));
		}
		else if (Tab == 4)
		{
			View.Hint = TEXT("CHANGES APPLY RIGHT AWAY.  GRAPHICS QUALITY SETS ALL DETAILS.  RENDER SCALE BELOW 100% IS FASTER BUT BLURRIER.  BORDERLESS USES THE DESKTOP SIZE.");
		}
		else if (Tab == 5)
		{
			View.Hint = TEXT("CHANGES APPLY RIGHT AWAY.  VOICE IS FOR AGENT VOICE LINES (NONE YET).  MUTE WHEN UNFOCUSED: NO SOUND WHILE THE GAME WINDOW IS IN THE BACKGROUND.");
		}
		View.bMessage = bHasMessage && (Tab == 1 || Tab == 2);
		View.Footer = TEXT("CHANGES SAVE AUTOMATICALLY   |   ESC / F10 TO CLOSE   |   CONSOLE: ValorSens 0.4   ValorCrosshairColor 00FF00   ValorBindKey Jump V");
		return View;
	}

	bool SetFloatFraction(FName Id, float Fraction)
	{
		const FItem* Item = FindItem(Id);
		if (!Item || Item->Type != EItemType::Float || !Item->FloatRef)
		{
			return false;
		}
		Item->FloatRef(UValorUserSettings::Get()) = ValorSettingsRules::FractionToValue(Fraction, Item->Min, Item->Max, Item->Step);
		return true;
	}

	void SaveSettings()
	{
		UValorUserSettings::Get().Save();
	}
}
