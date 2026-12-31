#pragma once

#include "CoreMinimal.h"

class AValorPlayerController;

/**
 * 설정 창 한 프레임의 값. 캔버스 설정 창(ValorHUDSettingsMenu.cpp)과 같은 항목 표에서 만든다(항목을 더하면 위젯도 따라온다).
 *
 * 버튼마다 Action(캔버스 클릭 영역 이름, 예: Set_Sens_Plus)이 있다. 위젯은 누르면 그 이름을 AValorHUD::NotifyHitBoxClick에 넘긴다.
 * 막대만 다르다: 위젯 막대(USlider)가 0~1 값을 SetFloatFraction으로 넘기고, 다 끌면 SaveSettings를 부른다.
 */
enum class EValorSettingsRowType : uint8
{
	Header,
	Float,
	Bool,
	Color,
	Key,
	Choice
};

struct VALOR_API FValorSettingsButtonView
{
	FString Label;
	FString Action;
	bool bSelected = false;
	// 나가기 확인처럼 눈에 띄어야 하는 버튼.
	bool bWarning = false;
	// 색 견본(조준선 색). 알파 0이면 색 견본이 아니다.
	FLinearColor Swatch = FLinearColor::Transparent;

	bool operator==(const FValorSettingsButtonView& Other) const
	{
		return Label == Other.Label && Action == Other.Action && bSelected == Other.bSelected && bWarning == Other.bWarning && Swatch == Other.Swatch;
	}
};

struct VALOR_API FValorSettingsRowView
{
	EValorSettingsRowType Type = EValorSettingsRowType::Header;
	// 항목 이름(Sens, InnerLength 등). 막대가 SetFloatFraction에 넘긴다.
	FName Id;
	FString Label;
	// 막대·선택지의 지금 값 글자.
	FString Value;
	// 막대 위치 0~1.
	float Fraction = 0.0f;
	// Float: [-] [+] / Choice: [<] [>] / Bool: [켬] [끔] / Key: [기본] [보조] / Color: 견본들.
	TArray<FValorSettingsButtonView> Buttons;

	bool operator==(const FValorSettingsRowView& Other) const
	{
		return Type == Other.Type && Id == Other.Id && Label == Other.Label && Value == Other.Value && Fraction == Other.Fraction && Buttons == Other.Buttons;
	}
};

struct VALOR_API FValorSettingsPlayerRowView
{
	FString Name;
	// "ALLY" / "ENEMY" / "-".
	FString Team;
	bool bEnemy = false;
	FValorSettingsButtonView Chat;
	FValorSettingsButtonView Ping;

	bool operator==(const FValorSettingsPlayerRowView& Other) const
	{
		return Name == Other.Name && Team == Other.Team && bEnemy == Other.bEnemy && Chat == Other.Chat && Ping == Other.Ping;
	}
};

struct VALOR_API FValorSettingsView
{
	int32 Tab = 0;
	TArray<FValorSettingsButtonView> Tabs;
	// 오른쪽 위: 닫기, 탭 초기화, (게임 중) 나가기·팀 바꾸기·항복. 왼쪽부터 놓는 순서.
	TArray<FValorSettingsButtonView> TopButtons;
	// 항목 열. 플레이어 탭은 비어 있다.
	TArray<TArray<FValorSettingsRowView>> Columns;

	// 조준선 탭: 미리보기와 칸(기본·조준·저격) 고르기, 코드 복사·붙여넣기.
	bool bCrosshairTab = false;
	int32 CrosshairProfile = 0;
	TArray<FValorSettingsButtonView> Profiles;
	TArray<FValorSettingsButtonView> CodeButtons;

	// 플레이어 탭(음소거).
	bool bPlayersTab = false;
	TArray<FValorSettingsPlayerRowView> Players;

	// 탭 아래 안내 한 줄(마지막 결과가 있으면 그것, bMessage = true).
	FString Hint;
	bool bMessage = false;
	FString Footer;
};

namespace ValorSettingsMenu
{
	VALOR_API FValorSettingsView BuildView(const AValorPlayerController& Controller);

	// 막대 항목(Id)을 0~1 위치의 값으로 바꾼다(단위에 맞춘다). 저장은 하지 않는다(끄는 동안 매번 파일을 쓰지 않게).
	VALOR_API bool SetFloatFraction(FName Id, float Fraction);
	VALOR_API void SaveSettings();

	// 미리보기에서 쓰는 크기(1080p 기준 픽셀). 게임 화면의 AValorHUD 기본값과 같다.
	constexpr float AdsDotSize = 4.0f;
	constexpr float SniperBaseDotSize = 3.0f;
}
