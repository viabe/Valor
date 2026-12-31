#include "Commandlets/ValorGenerateWidgetsCommandlet.h"

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/Slider.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "HAL/FileManager.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UI/ValorHUDWidget.h"
#include "UI/ValorMainMenuWidget.h"
#include "UI/ValorMenuWidgets.h"
#include "UI/ValorSettingsWidgets.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "WidgetBlueprint.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorGenerateWidgets, Log, All);

namespace ValorWidgetGen
{
	const TCHAR* const Folder = TEXT("/Game/Valor/UI");

	// 기본 색. 에디터에서 바꾸면 된다.
	const FLinearColor Ink(0.008f, 0.012f, 0.022f, 1.0f);
	const FLinearColor Panel(0.008f, 0.012f, 0.022f, 0.72f);
	const FLinearColor Track(1.0f, 1.0f, 1.0f, 0.14f);
	const FLinearColor Amber(0.88f, 0.45f, 0.06f, 1.0f);
	const FLinearColor Paper(0.86f, 0.83f, 0.76f, 1.0f);
	const FLinearColor Dim(0.45f, 0.47f, 0.5f, 1.0f);
	const FLinearColor Sky(0.22f, 0.55f, 0.95f, 1.0f);
	const FLinearColor Ally(0.35f, 0.95f, 0.8f, 1.0f);
	const FLinearColor Enemy(1.0f, 0.35f, 0.35f, 1.0f);

	FSlateFontInfo Font(int32 Size, bool bBold = true)
	{
		static UObject* const Roboto = LoadObject<UObject>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
		return FSlateFontInfo(Roboto, Size, bBold ? TEXT("Bold") : TEXT("Regular"));
	}

	/** 위젯 블루프린트 하나를 만드는 동안의 도우미. 이름을 준 위젯만 변수로 드러낸다. */
	struct FBuilder
	{
		explicit FBuilder(UWidgetBlueprint* InBlueprint)
			: Blueprint(InBlueprint)
			, Tree(InBlueprint->WidgetTree)
		{
		}

		template <typename WidgetType>
		WidgetType* Make(const TCHAR* Name = nullptr, UClass* Class = WidgetType::StaticClass())
		{
			WidgetType* Widget = Tree->ConstructWidget<WidgetType>(Class, Name ? FName(Name) : NAME_None);
			Widget->bIsVariable = Name != nullptr;
			return Widget;
		}

		UTextBlock* Text(const TCHAR* Name, const TCHAR* Sample, int32 Size, const FLinearColor& Color, bool bBold = true)
		{
			UTextBlock* Block = Make<UTextBlock>(Name);
			Block->SetText(FText::FromString(Sample));
			Block->SetFont(Font(Size, bBold));
			Block->SetColorAndOpacity(FSlateColor(Color));
			return Block;
		}

		// 판 없이 게임 화면 위에 바로 놓이는 글자: 밝은 하늘에서도 읽히게 그림자를 준다.
		UTextBlock* Outlined(const TCHAR* Name, const TCHAR* Sample, int32 Size, const FLinearColor& Color)
		{
			UTextBlock* Block = Text(Name, Sample, Size, Color);
			FSlateFontInfo Info = Block->GetFont();
			Info.OutlineSettings = FFontOutlineSettings(2, FLinearColor(0.0f, 0.0f, 0.0f, 0.75f));
			Block->SetFont(Info);
			return Block;
		}

		// 둥근 판. 브러시는 흰색이고 색은 Brush Color에 있다(C++이 상태 색을 넣는 자리와 같다).
		UBorder* Box(const TCHAR* Name, const FLinearColor& Color, float Radius, const FMargin& Padding)
		{
			UBorder* Border = Make<UBorder>(Name);
			Border->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, Radius));
			Border->SetBrushColor(Color);
			Border->SetPadding(Padding);
			return Border;
		}

		UProgressBar* Bar(const TCHAR* Name, const FLinearColor& Fill, float SamplePercent)
		{
			UProgressBar* Progress = Make<UProgressBar>(Name);
			FProgressBarStyle Style = Progress->GetWidgetStyle();
			Style.SetBackgroundImage(FSlateRoundedBoxBrush(Track, 3.0f));
			Style.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 3.0f));
			Progress->SetWidgetStyle(Style);
			Progress->SetFillColorAndOpacity(Fill);
			Progress->SetPercent(SamplePercent);
			return Progress;
		}

		USizeBox* Sized(UWidget* Content, float Width, float Height, const TCHAR* Name = nullptr)
		{
			USizeBox* Size = Make<USizeBox>(Name);
			if (Width > 0.0f)
			{
				Size->SetWidthOverride(Width);
			}
			if (Height > 0.0f)
			{
				Size->SetHeightOverride(Height);
			}
			if (Content)
			{
				Size->AddChild(Content);
			}
			return Size;
		}

		UButton* Button(const TCHAR* Name, UWidget* Content, const FLinearColor& Normal, const FLinearColor& Hovered, float Radius, const FMargin& Padding, EHorizontalAlignment Align)
		{
			UButton* Result = Make<UButton>(Name);
			FButtonStyle Style = Result->GetStyle();
			Style.SetNormal(FSlateRoundedBoxBrush(Normal, Radius));
			Style.SetHovered(FSlateRoundedBoxBrush(Hovered, Radius));
			Style.SetPressed(FSlateRoundedBoxBrush(Hovered * 0.8f, Radius));
			Style.SetDisabled(FSlateRoundedBoxBrush(Normal, Radius));
			Result->SetStyle(Style);
			UButtonSlot* ContentSlot = CastChecked<UButtonSlot>(Result->AddChild(Content));
			ContentSlot->SetPadding(Padding);
			ContentSlot->SetHorizontalAlignment(Align);
			ContentSlot->SetVerticalAlignment(VAlign_Center);
			return Result;
		}

		static UCanvasPanelSlot* Place(UCanvasPanel* Canvas, UWidget* Child, const FVector2D& Anchor, const FVector2D& Position)
		{
			UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Child);
			PanelSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
			PanelSlot->SetAlignment(Anchor);
			PanelSlot->SetPosition(Position);
			PanelSlot->SetAutoSize(true);
			return PanelSlot;
		}

		static UCanvasPanelSlot* Stretch(UCanvasPanel* Canvas, UWidget* Child)
		{
			UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Child);
			PanelSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			PanelSlot->SetOffsets(FMargin(0.0f));
			return PanelSlot;
		}

		static void Row(UHorizontalBox* Box, UWidget* Child, const FMargin& Padding = FMargin(0.0f), EVerticalAlignment Align = VAlign_Center, bool bFill = false)
		{
			UHorizontalBoxSlot* BoxSlot = Box->AddChildToHorizontalBox(Child);
			BoxSlot->SetPadding(Padding);
			BoxSlot->SetVerticalAlignment(Align);
			BoxSlot->SetSize(FSlateChildSize(bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic));
		}

		static void Column(UVerticalBox* Box, UWidget* Child, const FMargin& Padding = FMargin(0.0f), EHorizontalAlignment Align = HAlign_Fill)
		{
			UVerticalBoxSlot* BoxSlot = Box->AddChildToVerticalBox(Child);
			BoxSlot->SetPadding(Padding);
			BoxSlot->SetHorizontalAlignment(Align);
		}

		static void Layer(UOverlay* Overlay, UWidget* Child, const FMargin& Padding = FMargin(0.0f), EHorizontalAlignment Horizontal = HAlign_Fill, EVerticalAlignment Vertical = VAlign_Fill)
		{
			UOverlaySlot* LayerSlot = Overlay->AddChildToOverlay(Child);
			LayerSlot->SetPadding(Padding);
			LayerSlot->SetHorizontalAlignment(Horizontal);
			LayerSlot->SetVerticalAlignment(Vertical);
		}

		UWidgetBlueprint* Blueprint;
		UWidgetTree* Tree;
	};

	void BuildAbilitySlot(FBuilder& B)
	{
		UHorizontalBox* Top = B.Make<UHorizontalBox>();
		FBuilder::Row(Top, B.Text(TEXT("KeyText"), TEXT("C"), 15, Amber));
		FBuilder::Row(Top, B.Make<USpacer>(), FMargin(0.0f), VAlign_Center, true);
		UImage* Icon = B.Make<UImage>(TEXT("IconImage"));
		Icon->SetDesiredSizeOverride(FVector2D(26.0f, 26.0f));
		Icon->SetVisibility(ESlateVisibility::Collapsed);
		FBuilder::Row(Top, Icon, FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		FBuilder::Row(Top, B.Text(TEXT("AmountText"), TEXT("x2"), 13, Paper));

		UVerticalBox* Column = B.Make<UVerticalBox>();
		FBuilder::Column(Column, Top);
		FBuilder::Column(Column, B.Text(TEXT("NameText"), TEXT("ABILITY"), 11, Paper), FMargin(0.0f, 2.0f, 0.0f, 0.0f));
		FBuilder::Column(Column, B.Sized(B.Bar(TEXT("RechargeBar"), Amber, 0.4f), 0.0f, 4.0f), FMargin(0.0f, 5.0f, 0.0f, 0.0f));

		UBorder* Plate = B.Box(nullptr, Panel, 8.0f, FMargin(11.0f, 7.0f));
		Plate->AddChild(Column);
		UOverlay* Layers = B.Make<UOverlay>();
		// 들고 있는 스킬: 판보다 조금 큰 색 판이 테두리처럼 보인다.
		FBuilder::Layer(Layers, B.Box(TEXT("HeldFrame"), Amber, 10.0f, FMargin(0.0f)));
		FBuilder::Layer(Layers, Plate, FMargin(3.0f));
		B.Tree->RootWidget = B.Sized(Layers, 168.0f, 78.0f);
	}

	void BuildWeaponSlot(FBuilder& B)
	{
		UHorizontalBox* Line = B.Make<UHorizontalBox>();
		FBuilder::Row(Line, B.Make<USpacer>(), FMargin(0.0f), VAlign_Center, true);
		FBuilder::Row(Line, B.Outlined(TEXT("NameText"), TEXT("WEAPON"), 14, Paper));
		FBuilder::Row(Line, B.Outlined(TEXT("KeyText"), TEXT("1"), 12, Paper), FMargin(10.0f, 0.0f, 8.0f, 0.0f));
		FBuilder::Row(Line, B.Sized(B.Box(TEXT("ActiveMark"), Amber, 2.0f, FMargin(0.0f)), 4.0f, 18.0f));

		UVerticalBox* Column = B.Make<UVerticalBox>();
		FBuilder::Column(Column, Line);
		FBuilder::Column(Column, B.Sized(B.Bar(TEXT("EquipBar"), Amber, 0.5f), 110.0f, 3.0f), FMargin(0.0f, 2.0f, 0.0f, 0.0f), HAlign_Right);
		B.Tree->RootWidget = B.Sized(Column, 240.0f, 0.0f);
	}

	void BuildKillFeedRow(FBuilder& B)
	{
		UHorizontalBox* Line = B.Make<UHorizontalBox>();
		// 간격은 앞 글자 뒤에 둔다: 무기 이름이나 처치자가 없어 접혀도 이름이 붙지 않는다.
		FBuilder::Row(Line, B.Text(TEXT("KillerText"), TEXT("Killer"), 13, Paper), FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		FBuilder::Row(Line, B.Text(TEXT("WeaponText"), TEXT("VANDAL"), 11, Paper, false), FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		FBuilder::Row(Line, B.Text(TEXT("VictimText"), TEXT("Victim"), 13, Paper));
		UBorder* Plate = B.Box(TEXT("RowBackground"), Panel, 6.0f, FMargin(12.0f, 5.0f));
		Plate->AddChild(Line);
		// 이름 길이가 달라도 오른쪽 끝을 맞춘다.
		UOverlay* Root = B.Make<UOverlay>();
		FBuilder::Layer(Root, Plate, FMargin(0.0f, 0.0f, 0.0f, 5.0f), HAlign_Right, VAlign_Top);
		B.Tree->RootWidget = Root;
	}

	void BuildHUD(FBuilder& B, UClass* AbilitySlotClass, UClass* WeaponSlotClass)
	{
		UCanvasPanel* Root = B.Make<UCanvasPanel>(TEXT("Root"));
		B.Tree->RootWidget = Root;

		// 위 가운데: 우리 점수 | 시간 | 상대 점수, 아래에 단계와 전적.
		auto ScoreBox = [&B](const TCHAR* Name, const FLinearColor& Color)
		{
			UBorder* Plate = B.Box(nullptr, Panel, 8.0f, FMargin(0.0f));
			Plate->SetHorizontalAlignment(HAlign_Center);
			Plate->SetVerticalAlignment(VAlign_Center);
			Plate->AddChild(B.Text(Name, TEXT("0"), 22, Color));
			return B.Sized(Plate, 72.0f, 46.0f);
		};
		UBorder* TimerPlate = B.Box(nullptr, Panel, 8.0f, FMargin(0.0f));
		TimerPlate->SetHorizontalAlignment(HAlign_Center);
		TimerPlate->SetVerticalAlignment(VAlign_Center);
		TimerPlate->AddChild(B.Text(TEXT("TimerText"), TEXT("1:40"), 20, Paper));
		UHorizontalBox* Scores = B.Make<UHorizontalBox>();
		FBuilder::Row(Scores, ScoreBox(TEXT("AllyScoreText"), Ally));
		FBuilder::Row(Scores, B.Sized(TimerPlate, 128.0f, 46.0f), FMargin(6.0f, 0.0f));
		FBuilder::Row(Scores, ScoreBox(TEXT("EnemyScoreText"), Enemy));
		UVerticalBox* ScoreGroup = B.Make<UVerticalBox>(TEXT("ScoreGroup"));
		FBuilder::Column(ScoreGroup, Scores, FMargin(0.0f), HAlign_Center);
		FBuilder::Column(ScoreGroup, B.Outlined(TEXT("PhaseText"), TEXT("ROUND 1  |  ATTACK"), 12, Paper), FMargin(0.0f, 5.0f, 0.0f, 0.0f), HAlign_Center);
		FBuilder::Column(ScoreGroup, B.Outlined(TEXT("LobbyText"), TEXT("LOBBY"), 12, Amber), FMargin(0.0f, 3.0f, 0.0f, 0.0f), HAlign_Center);
		UVerticalBox* Match = B.Make<UVerticalBox>(TEXT("MatchGroup"));
		FBuilder::Column(Match, ScoreGroup, FMargin(0.0f), HAlign_Center);
		FBuilder::Column(Match, B.Outlined(TEXT("RecordText"), TEXT("K 0   D 0   A 0"), 11, Paper), FMargin(0.0f, 3.0f, 0.0f, 0.0f), HAlign_Center);
		FBuilder::Place(Root, Match, FVector2D(0.5, 0.0), FVector2D(0.0, 14.0));

		// 오른쪽 위: 킬피드.
		UVerticalBox* KillFeed = B.Make<UVerticalBox>(TEXT("KillFeedBox"));
		FBuilder::Place(Root, KillFeed, FVector2D(1.0, 0.0), FVector2D(-32.0, 84.0));

		UCanvasPanel* Combat = B.Make<UCanvasPanel>(TEXT("CombatGroup"));
		FBuilder::Stretch(Root, Combat);

		// 왼쪽 아래: 실드·체력 막대와 크레딧.
		UHorizontalBox* ShieldGroup = B.Make<UHorizontalBox>(TEXT("ShieldGroup"));
		FBuilder::Row(ShieldGroup, B.Sized(B.Bar(TEXT("ShieldBar"), Sky, 1.0f), 230.0f, 7.0f));
		FBuilder::Row(ShieldGroup, B.Text(TEXT("ShieldText"), TEXT("50"), 14, Sky), FMargin(14.0f, 0.0f, 0.0f, 0.0f));
		UHorizontalBox* HealthLine = B.Make<UHorizontalBox>();
		FBuilder::Row(HealthLine, B.Sized(B.Bar(TEXT("HealthBar"), Paper, 1.0f), 230.0f, 14.0f));
		FBuilder::Row(HealthLine, B.Sized(B.Text(TEXT("HealthText"), TEXT("100"), 28, FLinearColor::White), 78.0f, 0.0f), FMargin(14.0f, 0.0f, 0.0f, 0.0f));
		UHorizontalBox* Credits = B.Make<UHorizontalBox>(TEXT("CreditsGroup"));
		FBuilder::Row(Credits, B.Text(nullptr, TEXT("CREDITS"), 11, Paper));
		FBuilder::Row(Credits, B.Text(TEXT("CreditsText"), TEXT("800"), 14, Amber), FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		UVerticalBox* VitalsColumn = B.Make<UVerticalBox>();
		FBuilder::Column(VitalsColumn, ShieldGroup);
		FBuilder::Column(VitalsColumn, HealthLine);
		FBuilder::Column(VitalsColumn, Credits, FMargin(0.0f, 2.0f, 0.0f, 0.0f));
		UBorder* Vitals = B.Box(TEXT("VitalsPanel"), Panel, 12.0f, FMargin(18.0f, 10.0f));
		Vitals->AddChild(VitalsColumn);
		FBuilder::Place(Combat, Vitals, FVector2D(0.0, 1.0), FVector2D(28.0, -28.0));

		// 아래 가운데: 스킬 네 칸.
		UHorizontalBox* Abilities = B.Make<UHorizontalBox>(TEXT("AbilityGroup"));
		for (const TCHAR* Name : {TEXT("Ability1Slot"), TEXT("Ability2Slot"), TEXT("SignatureSlot"), TEXT("UltimateSlot")})
		{
			FBuilder::Row(Abilities, B.Make<UUserWidget>(Name, AbilitySlotClass), FMargin(4.0f, 0.0f));
		}
		FBuilder::Place(Combat, Abilities, FVector2D(0.5, 1.0), FVector2D(0.0, -28.0));

		// 오른쪽 아래: 무기 목록과 탄약.
		UHorizontalBox* Ammo = B.Make<UHorizontalBox>(TEXT("AmmoGroup"));
		FBuilder::Row(Ammo, B.Text(TEXT("MagazineText"), TEXT("25"), 32, FLinearColor::White), FMargin(0.0f), VAlign_Bottom);
		FBuilder::Row(Ammo, B.Text(nullptr, TEXT("/"), 16, Dim), FMargin(8.0f, 0.0f, 6.0f, 6.0f), VAlign_Bottom);
		FBuilder::Row(Ammo, B.Text(TEXT("ReserveText"), TEXT("50"), 16, Paper), FMargin(0.0f, 0.0f, 16.0f, 6.0f), VAlign_Bottom);
		FBuilder::Row(Ammo, B.Sized(B.Bar(TEXT("MagazineBar"), Amber, 1.0f), 90.0f, 6.0f), FMargin(0.0f, 0.0f, 0.0f, 14.0f), VAlign_Bottom);
		UHorizontalBox* WeaponLine = B.Make<UHorizontalBox>();
		FBuilder::Row(WeaponLine, B.Text(TEXT("WeaponNameText"), TEXT("WEAPON"), 13, Paper));
		FBuilder::Row(WeaponLine, B.Text(TEXT("WeaponStatusText"), TEXT("RELOADING"), 13, Amber), FMargin(12.0f, 0.0f, 0.0f, 0.0f));
		UVerticalBox* AmmoColumn = B.Make<UVerticalBox>();
		FBuilder::Column(AmmoColumn, Ammo);
		FBuilder::Column(AmmoColumn, WeaponLine);
		UBorder* AmmoPanel = B.Box(TEXT("AmmoPanel"), Panel, 12.0f, FMargin(18.0f, 8.0f));
		AmmoPanel->AddChild(AmmoColumn);
		UVerticalBox* Weapons = B.Make<UVerticalBox>();
		for (const TCHAR* Name : {TEXT("PrimarySlot"), TEXT("SecondarySlot"), TEXT("MeleeSlot")})
		{
			FBuilder::Column(Weapons, B.Make<UUserWidget>(Name, WeaponSlotClass), FMargin(0.0f, 0.0f, 0.0f, 3.0f), HAlign_Right);
		}
		FBuilder::Column(Weapons, B.Sized(AmmoPanel, 270.0f, 0.0f), FMargin(0.0f, 8.0f, 0.0f, 0.0f), HAlign_Right);
		FBuilder::Place(Combat, Weapons, FVector2D(1.0, 1.0), FVector2D(-28.0, -28.0));
	}

	void BuildMainMenu(FBuilder& B)
	{
		UCanvasPanel* Root = B.Make<UCanvasPanel>(TEXT("Root"));
		B.Tree->RootWidget = Root;

		// 배경: 그림을 넣으려면 Brush의 Image에 넣고 Color and Opacity를 흰색으로 바꾼다. 지금은 뒤의 맵이 어둡게 비친다.
		UImage* Background = B.Make<UImage>(TEXT("BackgroundImage"));
		Background->SetColorAndOpacity(FLinearColor(Ink.R, Ink.G, Ink.B, 0.8f));
		Background->SetVisibility(ESlateVisibility::HitTestInvisible);
		FBuilder::Stretch(Root, Background);

		UVerticalBox* Title = B.Make<UVerticalBox>();
		FBuilder::Column(Title, B.Text(TEXT("TitleText"), TEXT("VALOR"), 52, Paper));
		FBuilder::Column(Title, B.Sized(B.Box(nullptr, Amber, 2.0f, FMargin(0.0f)), 72.0f, 5.0f), FMargin(4.0f, 2.0f, 0.0f, 0.0f), HAlign_Left);
		FBuilder::Place(Root, Title, FVector2D(0.0, 0.0), FVector2D(96.0, 72.0));

		// 왼쪽 메뉴: 플레이 하나만 채워진 판이고, 아직 없는 화면은 흐린 줄에 "준비 중"을 붙인다.
		UVerticalBox* Menu = B.Make<UVerticalBox>(TEXT("MenuBox"));
		UButton* Play = B.Button(TEXT("PlayButton"), B.Text(nullptr, TEXT("플레이"), 30, Ink), Amber, FLinearColor(1.0f, 0.6f, 0.14f, 1.0f), 14.0f, FMargin(28.0f, 0.0f), HAlign_Left);
		FBuilder::Column(Menu, B.Sized(Play, 380.0f, 92.0f), FMargin(0.0f, 0.0f, 0.0f, 18.0f), HAlign_Left);
		const TPair<const TCHAR*, const TCHAR*> LockedRows[] = {
			{TEXT("RecordButton"), TEXT("전적")},
			{TEXT("AgentsButton"), TEXT("요원")},
			{TEXT("ArmoryButton"), TEXT("무기고")},
			{TEXT("StoreButton"), TEXT("상점")}};
		for (const TPair<const TCHAR*, const TCHAR*>& LockedRow : LockedRows)
		{
			UHorizontalBox* Line = B.Make<UHorizontalBox>();
			FBuilder::Row(Line, B.Text(nullptr, LockedRow.Value, 19, Paper), FMargin(0.0f), VAlign_Center, true);
			FBuilder::Row(Line, B.Text(nullptr, TEXT("준비 중"), 13, Paper));
			UButton* Locked = B.Button(LockedRow.Key, Line, Panel, FLinearColor(0.03f, 0.04f, 0.06f, 0.9f), 10.0f, FMargin(28.0f, 0.0f), HAlign_Fill);
			Locked->SetIsEnabled(false);
			FBuilder::Column(Menu, B.Sized(Locked, 380.0f, 56.0f), FMargin(0.0f, 0.0f, 0.0f, 8.0f), HAlign_Left);
		}
		FBuilder::Place(Root, Menu, FVector2D(0.0, 0.5), FVector2D(96.0, 30.0));

		// 왼쪽 아래: 원래 메뉴에 있던 기능.
		UHorizontalBox* Footer = B.Make<UHorizontalBox>();
		const TPair<const TCHAR*, const TCHAR*> FooterButtons[] = {{TEXT("ServerButton"), TEXT("서버")}, {TEXT("SettingsButton"), TEXT("설정")}, {TEXT("QuitButton"), TEXT("종료")}};
		for (const TPair<const TCHAR*, const TCHAR*>& FooterButton : FooterButtons)
		{
			UButton* Small = B.Button(FooterButton.Key, B.Text(nullptr, FooterButton.Value, 13, Paper), Panel, FLinearColor(0.05f, 0.065f, 0.1f, 0.95f), 8.0f, FMargin(0.0f), HAlign_Center);
			FBuilder::Row(Footer, B.Sized(Small, 118.0f, 42.0f), FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}
		FBuilder::Place(Root, Footer, FVector2D(0.0, 1.0), FVector2D(96.0, -64.0));

		// 오른쪽 위: 내 이름(서버 화면에서 바꾼다).
		UHorizontalBox* NameLine = B.Make<UHorizontalBox>();
		FBuilder::Row(NameLine, B.Sized(B.Box(nullptr, Amber, 5.0f, FMargin(0.0f)), 10.0f, 10.0f), FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		FBuilder::Row(NameLine, B.Text(TEXT("PlayerNameText"), TEXT("Player"), 15, Paper));
		UBorder* NamePlate = B.Box(nullptr, Panel, 18.0f, FMargin(18.0f, 8.0f));
		NamePlate->AddChild(NameLine);
		FBuilder::Place(Root, NamePlate, FVector2D(1.0, 0.0), FVector2D(-64.0, 72.0));

		// 아래 가운데: 접속 중·실패.
		UTextBlock* Status = B.Text(TEXT("StatusText"), TEXT("접속하고 있습니다."), 14, Paper, false);
		Status->SetAutoWrapText(true);
		UButton* StatusButton = B.Button(TEXT("StatusButton"), B.Text(TEXT("StatusButtonText"), TEXT("취소"), 13, Ink), Amber, FLinearColor(1.0f, 0.6f, 0.14f, 1.0f), 8.0f, FMargin(0.0f), HAlign_Center);
		UHorizontalBox* StatusLine = B.Make<UHorizontalBox>();
		FBuilder::Row(StatusLine, Status, FMargin(0.0f, 0.0f, 20.0f, 0.0f), VAlign_Center, true);
		FBuilder::Row(StatusLine, B.Sized(StatusButton, 96.0f, 40.0f));
		UBorder* StatusPlate = B.Box(nullptr, FLinearColor(Ink.R, Ink.G, Ink.B, 0.94f), 12.0f, FMargin(24.0f, 14.0f));
		StatusPlate->AddChild(StatusLine);
		FBuilder::Place(Root, B.Sized(StatusPlate, 760.0f, 0.0f, TEXT("StatusPanel")), FVector2D(0.5, 1.0), FVector2D(140.0, -140.0));
	}

	// === 창 위젯(상점·점수판·요원 선택·설정)이 같이 쓰는 도우미 ===

	// 색을 C++이 곱하는 버튼(상태에 따라 색이 바뀐다). 판 그림은 흰색이고, 마우스를 올리면 밝아진다.
	UButton* TintButton(FBuilder& B, const TCHAR* Name, UWidget* Content, float Radius, const FMargin& Padding, EHorizontalAlignment Align, EVerticalAlignment VAlign = VAlign_Center)
	{
		UButton* Result = B.Make<UButton>(Name);
		FButtonStyle Style = Result->GetStyle();
		Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor::White, Radius));
		Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1.8f, 1.8f, 1.8f, 1.0f), Radius));
		Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.7f, 0.7f, 0.7f, 1.0f), Radius));
		Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.55f), Radius));
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		Result->SetStyle(Style);
		Result->SetBackgroundColor(Panel);
		// 포커스를 가져가지 않는다: 키보드 입력은 계속 게임(컨트롤러)으로 간다(키 바꾸기·Esc).
		if (const FBoolProperty* Focusable = FindFProperty<FBoolProperty>(UButton::StaticClass(), TEXT("IsFocusable")))
		{
			Focusable->SetPropertyValue_InContainer(Result, false);
		}
		UButtonSlot* ContentSlot = CastChecked<UButtonSlot>(Result->AddChild(Content));
		ContentSlot->SetPadding(Padding);
		ContentSlot->SetHorizontalAlignment(Align);
		ContentSlot->SetVerticalAlignment(VAlign);
		return Result;
	}

	// 줄 사이 간격: 줄 위젯의 맨 바깥에 둔다(C++이 칸에 넣을 때 간격을 주지 않는다).
	UOverlay* Spaced(FBuilder& B, UWidget* Content, const FMargin& Padding)
	{
		UOverlay* Root = B.Make<UOverlay>();
		FBuilder::Layer(Root, Content, Padding);
		return Root;
	}

	UImage* Backdrop(FBuilder& B, float Alpha)
	{
		UImage* Image = B.Make<UImage>(TEXT("BackdropImage"));
		Image->SetColorAndOpacity(FLinearColor(Ink.R, Ink.G, Ink.B, Alpha));
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Image;
	}

	UTextBlock* Centered(UTextBlock* Block)
	{
		Block->SetJustification(ETextJustify::Center);
		return Block;
	}

	const FLinearColor Gold(1.0f, 0.78f, 0.25f, 1.0f);

	void BuildMenuButton(FBuilder& B)
	{
		UOverlay* Content = B.Make<UOverlay>();
		UImage* Swatch = B.Make<UImage>(TEXT("SwatchImage"));
		Swatch->SetVisibility(ESlateVisibility::Collapsed);
		FBuilder::Layer(Content, Swatch);
		FBuilder::Layer(Content, Centered(B.Text(TEXT("LabelText"), TEXT("BUTTON"), 11, Paper)), FMargin(12.0f, 3.0f), HAlign_Center, VAlign_Center);
		UButton* Button = TintButton(B, TEXT("ActionButton"), Content, 5.0f, FMargin(0.0f), HAlign_Fill, VAlign_Fill);
		USizeBox* Size = B.Sized(Button, 0.0f, 0.0f);
		Size->SetMinDesiredHeight(26.0f);
		Size->SetMinDesiredWidth(26.0f);
		B.Tree->RootWidget = Size;
	}

	// 색 견본: 안쪽 색 칸 + 바깥 판(고르면 판이 밝은 색이 되어 테두리처럼 보인다).
	void BuildSwatchButton(FBuilder& B)
	{
		UImage* Swatch = B.Make<UImage>(TEXT("SwatchImage"));
		UButton* Button = TintButton(B, TEXT("ActionButton"), Swatch, 4.0f, FMargin(3.0f), HAlign_Fill, VAlign_Fill);
		B.Tree->RootWidget = B.Sized(Button, 21.0f, 21.0f);
	}

	void BuildShopItem(FBuilder& B)
	{
		UHorizontalBox* Bottom = B.Make<UHorizontalBox>();
		FBuilder::Row(Bottom, B.Sized(B.Box(TEXT("OwnedMark"), Amber, 2.0f, FMargin(0.0f)), 18.0f, 4.0f));
		FBuilder::Row(Bottom, B.Make<USpacer>(), FMargin(0.0f), VAlign_Center, true);
		FBuilder::Row(Bottom, B.Text(TEXT("CostText"), TEXT("2900"), 13, Amber));
		UVerticalBox* Column = B.Make<UVerticalBox>();
		UTextBlock* ItemName = B.Text(TEXT("NameText"), TEXT("WEAPON"), 13, Paper);
		ItemName->SetClipping(EWidgetClipping::ClipToBounds);
		FBuilder::Column(Column, ItemName);
		FBuilder::Column(Column, Bottom, FMargin(0.0f, 8.0f, 0.0f, 0.0f));
		UButton* Button = TintButton(B, TEXT("ItemButton"), Column, 8.0f, FMargin(12.0f, 9.0f), HAlign_Fill, VAlign_Center);
		B.Tree->RootWidget = Spaced(B, B.Sized(Button, 196.0f, 66.0f), FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	void BuildShopColumn(FBuilder& B, UClass* ItemClass)
	{
		UVerticalBox* Column = B.Make<UVerticalBox>();
		FBuilder::Column(Column, B.Outlined(TEXT("TitleText"), TEXT("RIFLES"), 12, Paper));
		FBuilder::Column(Column, B.Sized(B.Box(nullptr, Amber, 1.0f, FMargin(0.0f)), 28.0f, 3.0f), FMargin(0.0f, 4.0f, 0.0f, 10.0f), HAlign_Left);
		FBuilder::Column(Column, B.Make<UVerticalBox>(TEXT("ItemsBox")));
		B.Tree->RootWidget = Spaced(B, Column, FMargin(6.0f, 0.0f));
		(void)ItemClass;
	}

	void BuildShop(FBuilder& B)
	{
		UCanvasPanel* Root = B.Make<UCanvasPanel>(TEXT("Root"));
		B.Tree->RootWidget = Root;
		FBuilder::Stretch(Root, Backdrop(B, 0.62f));

		UHorizontalBox* Credits = B.Make<UHorizontalBox>();
		FBuilder::Row(Credits, B.Text(nullptr, TEXT("CREDITS"), 12, Paper));
		FBuilder::Row(Credits, B.Text(TEXT("CreditsText"), TEXT("4200"), 22, Amber), FMargin(10.0f, 0.0f, 28.0f, 0.0f));
		FBuilder::Row(Credits, B.Text(nullptr, TEXT("BUY PHASE"), 12, Paper));
		FBuilder::Row(Credits, B.Text(TEXT("TimerText"), TEXT("0:25"), 22, Paper), FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		UVerticalBox* Header = B.Make<UVerticalBox>();
		FBuilder::Column(Header, Credits, FMargin(0.0f), HAlign_Center);
		FBuilder::Column(Header, B.Text(TEXT("HintText"), TEXT("CLICK TO BUY"), 11, Dim, false), FMargin(0.0f, 4.0f, 0.0f, 0.0f), HAlign_Center);
		UBorder* HeaderPlate = B.Box(nullptr, Panel, 12.0f, FMargin(26.0f, 10.0f));
		HeaderPlate->AddChild(Header);
		FBuilder::Place(Root, HeaderPlate, FVector2D(0.5, 0.0), FVector2D(0.0, 112.0));

		FBuilder::Place(Root, B.Make<UHorizontalBox>(TEXT("ColumnsBox")), FVector2D(0.5, 0.0), FVector2D(0.0, 200.0));
	}

	// 점수판 열 너비(머리줄과 줄이 같은 값을 쓴다).
	const float ScoreNameWidth = 330.0f;
	const float ScoreColumns[] = {86.0f, 86.0f, 70.0f, 46.0f, 46.0f, 46.0f};

	void BuildScoreboardRow(FBuilder& B)
	{
		UHorizontalBox* NameLine = B.Make<UHorizontalBox>();
		FBuilder::Row(NameLine, B.Text(TEXT("NameText"), TEXT("Player"), 13, Paper));
		FBuilder::Row(NameLine, B.Text(TEXT("AgentText"), TEXT("Agent"), 11, Dim, false), FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		FBuilder::Row(NameLine, B.Text(TEXT("TagText"), TEXT("MVP"), 11, Gold), FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		UHorizontalBox* Line = B.Make<UHorizontalBox>();
		FBuilder::Row(Line, B.Sized(NameLine, ScoreNameWidth, 0.0f));
		const TCHAR* const Names[] = {TEXT("UltimateText"), TEXT("CreditsText"), TEXT("ScoreText"), TEXT("KillsText"), TEXT("DeathsText"), TEXT("AssistsText")};
		const TCHAR* const Samples[] = {TEXT("3/7"), TEXT("2400"), TEXT("212"), TEXT("12"), TEXT("8"), TEXT("4")};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
		{
			FBuilder::Row(Line, B.Sized(Centered(B.Text(Names[Index], Samples[Index], 13, Paper, Index >= 2 ? true : false)), ScoreColumns[Index], 0.0f));
		}
		UBorder* Background = B.Box(TEXT("RowBackground"), FLinearColor(0.1f, 0.32f, 0.3f, 0.55f), 5.0f, FMargin(12.0f, 5.0f));
		Background->AddChild(Line);
		B.Tree->RootWidget = Spaced(B, Background, FMargin(0.0f, 0.0f, 0.0f, 3.0f));
	}

	void BuildRoundCell(FBuilder& B)
	{
		UBorder* Cell = B.Box(TEXT("CellBackground"), FLinearColor(0.1f, 0.5f, 0.45f, 0.85f), 3.0f, FMargin(0.0f));
		Cell->SetHorizontalAlignment(HAlign_Center);
		Cell->SetVerticalAlignment(VAlign_Center);
		Cell->AddChild(B.Text(TEXT("ReasonText"), TEXT("E"), 10, FLinearColor::White));
		B.Tree->RootWidget = B.Sized(Cell, 20.0f, 20.0f);
	}

	void BuildScoreboard(FBuilder& B)
	{
		UCanvasPanel* Root = B.Make<UCanvasPanel>(TEXT("Root"));
		B.Tree->RootWidget = Root;

		// 머리: 제목 · 라운드 / 오른쪽 점수.
		UHorizontalBox* Scores = B.Make<UHorizontalBox>();
		FBuilder::Row(Scores, B.Text(TEXT("AllyScoreText"), TEXT("7"), 26, Ally));
		FBuilder::Row(Scores, B.Text(nullptr, TEXT(":"), 18, Dim), FMargin(10.0f, 0.0f));
		FBuilder::Row(Scores, B.Text(TEXT("EnemyScoreText"), TEXT("5"), 26, Enemy));
		UHorizontalBox* Head = B.Make<UHorizontalBox>();
		FBuilder::Row(Head, B.Text(nullptr, TEXT("SCOREBOARD"), 20, Paper));
		FBuilder::Row(Head, B.Text(TEXT("RoundText"), TEXT("ROUND 13"), 12, Dim), FMargin(16.0f, 4.0f, 0.0f, 0.0f));
		FBuilder::Row(Head, B.Make<USpacer>(), FMargin(0.0f), VAlign_Center, true);
		FBuilder::Row(Head, Scores);

		UVerticalBox* Rounds = B.Make<UVerticalBox>(TEXT("RoundsGroup"));
		FBuilder::Column(Rounds, B.Make<UHorizontalBox>(TEXT("HistoryBox")), FMargin(0.0f, 10.0f, 0.0f, 0.0f), HAlign_Center);

		// 열 이름.
		UHorizontalBox* Columns = B.Make<UHorizontalBox>();
		FBuilder::Row(Columns, B.Sized(B.Text(nullptr, TEXT("PLAYER"), 10, Dim), ScoreNameWidth, 0.0f));
		const TCHAR* const Labels[] = {TEXT("ULT"), TEXT("CREDITS"), nullptr, TEXT("K"), TEXT("D"), TEXT("A")};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
		{
			UTextBlock* Label = Labels[Index] ? B.Text(nullptr, Labels[Index], 10, Dim) : B.Text(TEXT("ScoreLabelText"), TEXT("ACS"), 10, Dim);
			FBuilder::Row(Columns, B.Sized(Centered(Label), ScoreColumns[Index], 0.0f));
		}

		UVerticalBox* EnemyBox = B.Make<UVerticalBox>(TEXT("EnemySection"));
		FBuilder::Column(EnemyBox, B.Text(TEXT("EnemyTitleText"), TEXT("ENEMY TEAM"), 12, Enemy), FMargin(0.0f, 14.0f, 0.0f, 6.0f));
		FBuilder::Column(EnemyBox, B.Make<UVerticalBox>(TEXT("EnemyRowsBox")));

		UVerticalBox* Body = B.Make<UVerticalBox>();
		FBuilder::Column(Body, Head);
		FBuilder::Column(Body, Rounds);
		FBuilder::Column(Body, Spaced(B, Columns, FMargin(12.0f, 0.0f)), FMargin(0.0f, 16.0f, 0.0f, 4.0f));
		FBuilder::Column(Body, B.Text(TEXT("AllyTitleText"), TEXT("MY TEAM"), 12, Ally), FMargin(0.0f, 4.0f, 0.0f, 6.0f));
		FBuilder::Column(Body, B.Make<UVerticalBox>(TEXT("AllyRowsBox")));
		FBuilder::Column(Body, EnemyBox);

		UBorder* Plate = B.Box(nullptr, FLinearColor(Ink.R, Ink.G, Ink.B, 0.88f), 14.0f, FMargin(24.0f, 18.0f));
		Plate->AddChild(Body);
		FBuilder::Place(Root, Plate, FVector2D(0.5, 0.0), FVector2D(0.0, 110.0));
	}

	void BuildAgentCard(FBuilder& B)
	{
		UVerticalBox* Names = B.Make<UVerticalBox>();
		FBuilder::Column(Names, B.Text(TEXT("NameText"), TEXT("AGENT"), 20, Paper));
		FBuilder::Column(Names, B.Text(TEXT("RoleText"), TEXT("ROLE"), 11, Amber));
		UHorizontalBox* Head = B.Make<UHorizontalBox>();
		UImage* Portrait = B.Make<UImage>(TEXT("PortraitImage"));
		Portrait->SetDesiredSizeOverride(FVector2D(48.0f, 48.0f));
		FBuilder::Row(Head, Portrait, FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		FBuilder::Row(Head, Names);
		UTextBlock* Abilities = B.Text(TEXT("AbilitiesText"), TEXT("C  ABILITY\nQ  ABILITY\nE  ABILITY\nX  ABILITY"), 12, Paper, false);
		Abilities->SetLineHeightPercentage(1.15f);
		UTextBlock* Status = B.Text(TEXT("StatusText"), TEXT("SELECTED"), 12, Amber);
		UVerticalBox* Column = B.Make<UVerticalBox>();
		FBuilder::Column(Column, B.Sized(B.Box(TEXT("ColorBar"), Amber, 2.0f, FMargin(0.0f)), 0.0f, 4.0f), FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		FBuilder::Column(Column, Head);
		FBuilder::Column(Column, Abilities, FMargin(0.0f, 14.0f, 0.0f, 0.0f));
		UVerticalBoxSlot* Fill = Column->AddChildToVerticalBox(B.Make<USpacer>());
		Fill->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		FBuilder::Column(Column, Status, FMargin(0.0f), HAlign_Right);
		UButton* Button = TintButton(B, TEXT("CardButton"), Column, 12.0f, FMargin(14.0f, 12.0f), HAlign_Fill, VAlign_Fill);
		B.Tree->RootWidget = Spaced(B, B.Sized(Button, 230.0f, 260.0f), FMargin(7.0f, 0.0f));
	}

	void BuildAgentTeamRow(FBuilder& B)
	{
		UHorizontalBox* Line = B.Make<UHorizontalBox>();
		FBuilder::Row(Line, B.Sized(B.Outlined(TEXT("NameText"), TEXT("Player"), 14, Paper), 240.0f, 0.0f));
		FBuilder::Row(Line, B.Sized(B.Outlined(TEXT("AgentText"), TEXT("Agent"), 14, Paper), 170.0f, 0.0f));
		FBuilder::Row(Line, B.Outlined(TEXT("StatusText"), TEXT("LOCKED"), 12, Amber));
		B.Tree->RootWidget = Spaced(B, Line, FMargin(0.0f, 0.0f, 0.0f, 5.0f));
	}

	void BuildAgentSelect(FBuilder& B, UClass* ButtonClass)
	{
		UCanvasPanel* Root = B.Make<UCanvasPanel>(TEXT("Root"));
		B.Tree->RootWidget = Root;
		FBuilder::Stretch(Root, Backdrop(B, 0.82f));

		UVerticalBox* Title = B.Make<UVerticalBox>();
		FBuilder::Column(Title, B.Text(nullptr, TEXT("SELECT AGENT"), 30, Paper), FMargin(0.0f), HAlign_Center);
		FBuilder::Column(Title, B.Sized(B.Box(nullptr, Amber, 2.0f, FMargin(0.0f)), 72.0f, 4.0f), FMargin(0.0f, 4.0f, 0.0f, 8.0f), HAlign_Center);
		FBuilder::Column(Title, B.Text(TEXT("TimerText"), TEXT("0:30"), 22, Amber), FMargin(0.0f), HAlign_Center);
		FBuilder::Place(Root, Title, FVector2D(0.5, 0.0), FVector2D(0.0, 80.0));

		FBuilder::Place(Root, B.Make<UHorizontalBox>(TEXT("CardsBox")), FVector2D(0.5, 0.0), FVector2D(0.0, 220.0));
		FBuilder::Place(Root, B.Sized(B.Make<UUserWidget>(TEXT("LockInButton"), ButtonClass), 280.0f, 58.0f), FVector2D(0.5, 0.0), FVector2D(0.0, 512.0));

		UVerticalBox* Team = B.Make<UVerticalBox>();
		FBuilder::Column(Team, B.Text(nullptr, TEXT("YOUR TEAM"), 11, Dim), FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		FBuilder::Column(Team, B.Make<UVerticalBox>(TEXT("TeamBox")));
		FBuilder::Place(Root, Team, FVector2D(0.5, 0.0), FVector2D(0.0, 600.0));
	}

	void BuildSettingsRow(FBuilder& B, UClass* ButtonClass)
	{
		auto SmallButton = [&B, ButtonClass](const TCHAR* Name) { return B.Sized(B.Make<UUserWidget>(Name, ButtonClass), 26.0f, 26.0f); };

		UVerticalBox* Header = B.Make<UVerticalBox>(TEXT("HeaderGroup"));
		FBuilder::Column(Header, B.Text(TEXT("HeaderText"), TEXT("HEADER"), 12, Amber), FMargin(0.0f, 8.0f, 0.0f, 3.0f));
		FBuilder::Column(Header, B.Sized(B.Box(nullptr, FLinearColor(Amber.R, Amber.G, Amber.B, 0.35f), 0.0f, FMargin(0.0f)), 0.0f, 1.0f));

		UHorizontalBox* Float = B.Make<UHorizontalBox>(TEXT("FloatGroup"));
		FBuilder::Row(Float, SmallButton(TEXT("FloatMinusButton")));
		USlider* Slider = B.Make<USlider>(TEXT("ValueSlider"));
		FSliderStyle SliderStyle = Slider->GetWidgetStyle();
		SliderStyle.SetNormalBarImage(FSlateRoundedBoxBrush(FLinearColor(0.25f, 0.26f, 0.3f, 1.0f), 3.0f));
		SliderStyle.SetHoveredBarImage(FSlateRoundedBoxBrush(FLinearColor(0.32f, 0.33f, 0.38f, 1.0f), 3.0f));
		SliderStyle.SetNormalThumbImage(FSlateRoundedBoxBrush(Amber, 3.0f, FVector2f(8.0f, 18.0f)));
		SliderStyle.SetHoveredThumbImage(FSlateRoundedBoxBrush(FLinearColor(1.0f, 0.6f, 0.14f, 1.0f), 3.0f, FVector2f(8.0f, 18.0f)));
		SliderStyle.SetBarThickness(5.0f);
		Slider->SetWidgetStyle(SliderStyle);
		Slider->IsFocusable = false;
		Slider->SetValue(0.5f);
		FBuilder::Row(Float, Slider, FMargin(8.0f, 0.0f), VAlign_Center, true);
		FBuilder::Row(Float, SmallButton(TEXT("FloatPlusButton")));
		UTextBlock* Value = B.Text(TEXT("FloatValueText"), TEXT("0.50"), 12, Paper);
		Value->SetJustification(ETextJustify::Right);
		FBuilder::Row(Float, B.Sized(Value, 58.0f, 0.0f));

		UHorizontalBox* Choice = B.Make<UHorizontalBox>(TEXT("ChoiceGroup"));
		FBuilder::Row(Choice, SmallButton(TEXT("ChoiceMinusButton")));
		FBuilder::Row(Choice, Centered(B.Text(TEXT("ChoiceValueText"), TEXT("HIGH"), 12, Paper)), FMargin(6.0f, 0.0f), VAlign_Center, true);
		FBuilder::Row(Choice, SmallButton(TEXT("ChoicePlusButton")));

		UHorizontalBox* Buttons = B.Make<UHorizontalBox>();
		FBuilder::Row(Buttons, B.Make<UHorizontalBox>(TEXT("ButtonsBox")), FMargin(0.0f), VAlign_Center, true);
		FBuilder::Row(Buttons, B.Text(TEXT("ColorValueText"), TEXT("#FFFFFF"), 10, Dim, false), FMargin(8.0f, 0.0f, 0.0f, 0.0f));

		UOverlay* Controls = B.Make<UOverlay>();
		FBuilder::Layer(Controls, Float, FMargin(0.0f), HAlign_Fill, VAlign_Center);
		FBuilder::Layer(Controls, Choice, FMargin(0.0f), HAlign_Fill, VAlign_Center);
		FBuilder::Layer(Controls, Buttons, FMargin(0.0f), HAlign_Fill, VAlign_Center);

		UHorizontalBox* Item = B.Make<UHorizontalBox>(TEXT("ItemGroup"));
		FBuilder::Row(Item, B.Text(TEXT("LabelText"), TEXT("ITEM"), 11, Paper), FMargin(4.0f, 0.0f, 10.0f, 0.0f), VAlign_Center, true);
		FBuilder::Row(Item, B.Sized(Controls, 252.0f, 0.0f));

		UOverlay* Root = B.Make<UOverlay>();
		FBuilder::Layer(Root, Header, FMargin(0.0f), HAlign_Fill, VAlign_Bottom);
		FBuilder::Layer(Root, Item, FMargin(0.0f), HAlign_Fill, VAlign_Center);
		B.Tree->RootWidget = B.Sized(Root, 0.0f, 34.0f);
	}

	void BuildSettingsColumn(FBuilder& B)
	{
		B.Tree->RootWidget = B.Make<UVerticalBox>(TEXT("RowsBox"));
	}

	void BuildSettingsPlayerRow(FBuilder& B, UClass* ButtonClass)
	{
		UHorizontalBox* Line = B.Make<UHorizontalBox>();
		FBuilder::Row(Line, B.Sized(B.Text(TEXT("NameText"), TEXT("Player"), 13, Paper), 360.0f, 0.0f));
		FBuilder::Row(Line, B.Sized(B.Text(TEXT("TeamText"), TEXT("ALLY"), 12, Paper), 180.0f, 0.0f));
		FBuilder::Row(Line, B.Sized(B.Make<UUserWidget>(TEXT("ChatButton"), ButtonClass), 200.0f, 28.0f), FMargin(0.0f, 0.0f, 16.0f, 0.0f));
		FBuilder::Row(Line, B.Sized(B.Make<UUserWidget>(TEXT("PingButton"), ButtonClass), 200.0f, 28.0f));
		B.Tree->RootWidget = Spaced(B, Line, FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}

	void BuildCrosshairPreview(FBuilder& B)
	{
		// 그림은 C++(NativePaint)이 그린다. 칸 크기만 차지한다.
		B.Tree->RootWidget = B.Make<USpacer>();
	}

	void BuildSettings(FBuilder& B, UClass* PreviewClass)
	{
		UCanvasPanel* Root = B.Make<UCanvasPanel>(TEXT("Root"));
		B.Tree->RootWidget = Root;
		FBuilder::Stretch(Root, Backdrop(B, 0.6f));

		UHorizontalBox* Title = B.Make<UHorizontalBox>();
		FBuilder::Row(Title, B.Text(TEXT("TitleText"), TEXT("SETTINGS"), 24, Paper));
		FBuilder::Row(Title, B.Sized(B.Box(nullptr, Amber, 2.0f, FMargin(0.0f)), 40.0f, 4.0f), FMargin(14.0f, 6.0f, 0.0f, 0.0f));

		UHorizontalBox* TabLine = B.Make<UHorizontalBox>();
		FBuilder::Row(TabLine, B.Make<UHorizontalBox>(TEXT("TabsBox")));
		FBuilder::Row(TabLine, B.Make<USpacer>(), FMargin(0.0f), VAlign_Center, true);
		FBuilder::Row(TabLine, B.Make<UHorizontalBox>(TEXT("TopButtonsBox")));

		// 조준선 미리보기: 어두운 칸 / 밝은 칸, 왼쪽 위에 칸 고르기.
		auto PreviewHalf = [&B, PreviewClass](const TCHAR* Name, const FLinearColor& Color)
		{
			UOverlay* Half = B.Make<UOverlay>();
			FBuilder::Layer(Half, B.Box(nullptr, Color, 8.0f, FMargin(0.0f)));
			FBuilder::Layer(Half, B.Make<UUserWidget>(Name, PreviewClass));
			return Half;
		};
		UHorizontalBox* Previews = B.Make<UHorizontalBox>();
		FBuilder::Row(Previews, PreviewHalf(TEXT("DarkPreview"), FLinearColor(0.02f, 0.022f, 0.03f, 1.0f)), FMargin(0.0f, 0.0f, 4.0f, 0.0f), VAlign_Fill, true);
		FBuilder::Row(Previews, PreviewHalf(TEXT("LightPreview"), FLinearColor(0.55f, 0.57f, 0.6f, 1.0f)), FMargin(4.0f, 0.0f, 0.0f, 0.0f), VAlign_Fill, true);
		UOverlay* PreviewArea = B.Make<UOverlay>();
		FBuilder::Layer(PreviewArea, Previews);
		FBuilder::Layer(PreviewArea, B.Make<UHorizontalBox>(TEXT("ProfilesBox")), FMargin(8.0f), HAlign_Left, VAlign_Top);
		UVerticalBox* Crosshair = B.Make<UVerticalBox>(TEXT("CrosshairGroup"));
		FBuilder::Column(Crosshair, B.Sized(PreviewArea, 0.0f, 112.0f));

		UHorizontalBox* PlayerHead = B.Make<UHorizontalBox>();
		const TPair<const TCHAR*, float> Heads[] = {{TEXT("PLAYER"), 360.0f}, {TEXT("TEAM"), 180.0f}, {TEXT("CHAT"), 216.0f}, {TEXT("PINGS"), 200.0f}};
		for (const TPair<const TCHAR*, float>& Head : Heads)
		{
			FBuilder::Row(PlayerHead, B.Sized(B.Text(nullptr, Head.Key, 10, Dim), Head.Value, 0.0f));
		}
		UVerticalBox* Players = B.Make<UVerticalBox>(TEXT("PlayersGroup"));
		FBuilder::Column(Players, PlayerHead, FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		FBuilder::Column(Players, B.Text(TEXT("NoPlayersText"), TEXT("NO OTHER PLAYERS"), 12, Paper));
		FBuilder::Column(Players, B.Make<UVerticalBox>(TEXT("PlayersBox")));

		UTextBlock* Hint = B.Text(TEXT("HintText"), TEXT("HINT"), 11, Dim, false);
		Hint->SetAutoWrapText(true);
		UTextBlock* Footer = Centered(B.Text(TEXT("FooterText"), TEXT("CHANGES SAVE AUTOMATICALLY"), 10, Dim, false));

		UVerticalBox* Body = B.Make<UVerticalBox>();
		FBuilder::Column(Body, Title);
		FBuilder::Column(Body, TabLine, FMargin(0.0f, 14.0f, 0.0f, 0.0f));
		FBuilder::Column(Body, Crosshair, FMargin(0.0f, 16.0f, 0.0f, 0.0f));
		FBuilder::Column(Body, B.Make<UHorizontalBox>(TEXT("ColumnsBox")), FMargin(0.0f, 12.0f, 0.0f, 0.0f));
		FBuilder::Column(Body, Players, FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		FBuilder::Column(Body, B.Make<UHorizontalBox>(TEXT("CodeButtonsBox")), FMargin(0.0f, 12.0f, 0.0f, 0.0f), HAlign_Left);
		FBuilder::Column(Body, Hint, FMargin(0.0f, 12.0f, 0.0f, 0.0f));
		UVerticalBoxSlot* Fill = Body->AddChildToVerticalBox(B.Make<USpacer>());
		Fill->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		FBuilder::Column(Body, Footer, FMargin(0.0f, 8.0f, 0.0f, 0.0f));

		UBorder* Plate = B.Box(nullptr, FLinearColor(Ink.R, Ink.G, Ink.B, 0.97f), 16.0f, FMargin(28.0f, 22.0f));
		Plate->AddChild(Body);
		UCanvasPanelSlot* PlateSlot = FBuilder::Place(Root, B.Sized(Plate, 1320.0f, 700.0f), FVector2D(0.5, 0.5), FVector2D(0.0, 0.0));
		PlateSlot->SetAutoSize(true);
	}

	// 클래스 기본값의 ...Class 칸을 채운다(protected라 리플렉션으로 넣는다).
	void SetClassDefault(UObject* Defaults, const TCHAR* PropertyName, UClass* Value)
	{
		const FClassProperty* Property = FindFProperty<FClassProperty>(Defaults->GetClass(), PropertyName);
		check(Property);
		Property->SetObjectPropertyValue_InContainer(Defaults, Value);
	}

	bool Save(UWidgetBlueprint* Blueprint)
	{
		UPackage* Package = Blueprint->GetOutermost();
		Package->MarkPackageDirty();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		const bool bSaved = UPackage::SavePackage(Package, Blueprint, *Filename, SaveArgs);
		UE_CLOG(bSaved, LogValorGenerateWidgets, Display, TEXT("저장함: %s"), *Filename);
		UE_CLOG(!bSaved, LogValorGenerateWidgets, Error, TEXT("저장 실패: %s"), *Filename);
		return bSaved;
	}
}

UValorGenerateWidgetsCommandlet::UValorGenerateWidgetsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UValorGenerateWidgetsCommandlet::Main(const FString& Params)
{
	using namespace ValorWidgetGen;
	const bool bOverwrite = FParse::Param(*Params, TEXT("overwrite"));
	bool bOk = true;

	// 이름 하나를 만들고 저장한다. 이미 있으면 그대로 두고 그것을 돌려준다(다른 위젯이 그 클래스를 쓴다).
	auto Generate = [&](const TCHAR* Name, UClass* ParentClass, TFunctionRef<void(FBuilder&)> Build, TFunctionRef<void(UObject*)> SetDefaults) -> UClass*
	{
		const FString PackageName = FString(Folder) / Name;
		const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		if (IFileManager::Get().FileExists(*Filename))
		{
			if (!bOverwrite)
			{
				UE_LOG(LogValorGenerateWidgets, Display, TEXT("이미 있어 그대로 둠: %s"), *PackageName);
				const UWidgetBlueprint* Existing = LoadObject<UWidgetBlueprint>(nullptr, *PackageName);
				return Existing ? Existing->GeneratedClass.Get() : nullptr;
			}
			IFileManager::Get().Delete(*Filename);
		}

		UPackage* Package = CreatePackage(*PackageName);
		UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(ParentClass, Package, FName(Name), BPTYPE_Normal,
			UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
		if (!Blueprint)
		{
			UE_LOG(LogValorGenerateWidgets, Error, TEXT("만들지 못함: %s"), *PackageName);
			bOk = false;
			return nullptr;
		}
		FBuilder Builder(Blueprint);
		Build(Builder);
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		if (Blueprint->Status == BS_Error)
		{
			UE_LOG(LogValorGenerateWidgets, Error, TEXT("컴파일 오류: %s"), *PackageName);
			bOk = false;
			return nullptr;
		}
		SetDefaults(Blueprint->GeneratedClass->GetDefaultObject());
		bOk &= Save(Blueprint);
		return Blueprint->GeneratedClass;
	};
	auto NoDefaults = [](UObject*) {};

	UClass* AbilitySlot = Generate(TEXT("WBP_ValorAbilitySlot"), UValorAbilitySlotWidget::StaticClass(), BuildAbilitySlot, NoDefaults);
	UClass* WeaponSlot = Generate(TEXT("WBP_ValorWeaponSlot"), UValorWeaponSlotWidget::StaticClass(), BuildWeaponSlot, NoDefaults);
	UClass* KillFeedRow = Generate(TEXT("WBP_ValorKillFeedRow"), UValorKillFeedRowWidget::StaticClass(), BuildKillFeedRow, NoDefaults);
	if (!AbilitySlot || !WeaponSlot || !KillFeedRow)
	{
		return 1;
	}

	Generate(TEXT("WBP_ValorHUD"), UValorHUDWidget::StaticClass(),
		[&](FBuilder& Builder) { BuildHUD(Builder, AbilitySlot, WeaponSlot); },
		[&](UObject* Defaults)
		{
			// KillFeedRowClass는 protected라 리플렉션으로 넣는다(에디터 도구를 위해 게임 클래스를 열지 않는다).
			const FClassProperty* Property = FindFProperty<FClassProperty>(Defaults->GetClass(), TEXT("KillFeedRowClass"));
			check(Property);
			Property->SetObjectPropertyValue_InContainer(Defaults, KillFeedRow);
		});
	Generate(TEXT("WBP_ValorMainMenu"), UValorMainMenuWidget::StaticClass(), BuildMainMenu, NoDefaults);

	// 상점·점수판·요원 선택·설정 창(Docs/UI.md 1절). 줄·칸 위젯을 먼저 만들고 창의 ...Class에 넣는다.
	UClass* MenuButton = Generate(TEXT("WBP_ValorMenuButton"), UValorMenuButtonWidget::StaticClass(), BuildMenuButton, NoDefaults);
	UClass* SwatchButton = Generate(TEXT("WBP_ValorSwatchButton"), UValorMenuButtonWidget::StaticClass(), BuildSwatchButton, NoDefaults);
	UClass* ShopItem = Generate(TEXT("WBP_ValorShopItem"), UValorShopItemWidget::StaticClass(), BuildShopItem, NoDefaults);
	UClass* ScoreRow = Generate(TEXT("WBP_ValorScoreboardRow"), UValorScoreboardRowWidget::StaticClass(), BuildScoreboardRow, NoDefaults);
	UClass* RoundCell = Generate(TEXT("WBP_ValorRoundCell"), UValorRoundCellWidget::StaticClass(), BuildRoundCell, NoDefaults);
	UClass* AgentCard = Generate(TEXT("WBP_ValorAgentCard"), UValorAgentCardWidget::StaticClass(), BuildAgentCard, NoDefaults);
	UClass* TeamRow = Generate(TEXT("WBP_ValorAgentTeamRow"), UValorAgentTeamRowWidget::StaticClass(), BuildAgentTeamRow, NoDefaults);
	UClass* Preview = Generate(TEXT("WBP_ValorCrosshairPreview"), UValorCrosshairPreviewWidget::StaticClass(), BuildCrosshairPreview, NoDefaults);
	if (!MenuButton || !SwatchButton || !ShopItem || !ScoreRow || !RoundCell || !AgentCard || !TeamRow || !Preview)
	{
		return 1;
	}
	UClass* ShopColumn = Generate(TEXT("WBP_ValorShopColumn"), UValorShopColumnWidget::StaticClass(),
		[&](FBuilder& Builder) { BuildShopColumn(Builder, ShopItem); },
		[&](UObject* Defaults) { SetClassDefault(Defaults, TEXT("ItemClass"), ShopItem); });
	UClass* SettingsRow = Generate(TEXT("WBP_ValorSettingsRow"), UValorSettingsRowWidget::StaticClass(),
		[&](FBuilder& Builder) { BuildSettingsRow(Builder, MenuButton); },
		[&](UObject* Defaults)
		{
			SetClassDefault(Defaults, TEXT("ButtonClass"), MenuButton);
			SetClassDefault(Defaults, TEXT("SwatchClass"), SwatchButton);
		});
	UClass* PlayerRow = Generate(TEXT("WBP_ValorSettingsPlayerRow"), UValorSettingsPlayerRowWidget::StaticClass(),
		[&](FBuilder& Builder) { BuildSettingsPlayerRow(Builder, MenuButton); }, NoDefaults);
	if (!ShopColumn || !SettingsRow || !PlayerRow)
	{
		return 1;
	}
	UClass* SettingsColumn = Generate(TEXT("WBP_ValorSettingsColumn"), UValorSettingsColumnWidget::StaticClass(), BuildSettingsColumn,
		[&](UObject* Defaults) { SetClassDefault(Defaults, TEXT("RowClass"), SettingsRow); });
	if (!SettingsColumn)
	{
		return 1;
	}

	Generate(TEXT("WBP_ValorShop"), UValorShopWidget::StaticClass(), BuildShop,
		[&](UObject* Defaults) { SetClassDefault(Defaults, TEXT("ColumnClass"), ShopColumn); });
	Generate(TEXT("WBP_ValorScoreboard"), UValorScoreboardWidget::StaticClass(), BuildScoreboard,
		[&](UObject* Defaults)
		{
			SetClassDefault(Defaults, TEXT("RowClass"), ScoreRow);
			SetClassDefault(Defaults, TEXT("RoundCellClass"), RoundCell);
		});
	Generate(TEXT("WBP_ValorAgentSelect"), UValorAgentSelectWidget::StaticClass(),
		[&](FBuilder& Builder) { BuildAgentSelect(Builder, MenuButton); },
		[&](UObject* Defaults)
		{
			SetClassDefault(Defaults, TEXT("CardClass"), AgentCard);
			SetClassDefault(Defaults, TEXT("TeamRowClass"), TeamRow);
		});
	Generate(TEXT("WBP_ValorSettings"), UValorSettingsWidget::StaticClass(),
		[&](FBuilder& Builder) { BuildSettings(Builder, Preview); },
		[&](UObject* Defaults)
		{
			SetClassDefault(Defaults, TEXT("ButtonClass"), MenuButton);
			SetClassDefault(Defaults, TEXT("ColumnClass"), SettingsColumn);
			SetClassDefault(Defaults, TEXT("PlayerRowClass"), PlayerRow);
		});
	return bOk ? 0 : 1;
}
