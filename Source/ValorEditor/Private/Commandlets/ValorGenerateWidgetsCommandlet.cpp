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
	return bOk ? 0 : 1;
}
