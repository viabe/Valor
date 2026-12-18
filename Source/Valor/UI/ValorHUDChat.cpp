#include "UI/ValorHUD.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Settings/ValorUserSettings.h"

// 채팅 창(왼쪽 아래, 크레딧 위)과 핑 표시(7-4). 데이터는 컨트롤러(받은 줄·입력 칸·핑)에서 읽기만 한다.

namespace
{
	const FLinearColor ChatAllyColor(0.45f, 0.95f, 0.85f, 1.0f);
	const FLinearColor ChatEnemyColor(1.0f, 0.45f, 0.42f, 1.0f);
	const FLinearColor ChatTeamTextColor(0.85f, 1.0f, 0.97f, 1.0f);
	const FLinearColor ChatAllTextColor(1.0f, 1.0f, 1.0f, 1.0f);
	const FLinearColor ChatNoticeColor(1.0f, 0.85f, 0.35f, 1.0f);
	const FLinearColor PingColor(1.0f, 0.82f, 0.25f, 1.0f);
	const FLinearColor EnemyPingColor(1.0f, 0.25f, 0.22f, 1.0f);
	const FLinearColor DangerPingColor(1.0f, 0.55f, 0.1f, 1.0f);

	FLinearColor GetPingColor(EValorPingType Type)
	{
		switch (Type)
		{
		case EValorPingType::Enemy: return EnemyPingColor;
		case EValorPingType::Danger: return DangerPingColor;
		default: return PingColor;
		}
	}

	// 화면에 그릴 채팅 한 줄(줄바꿈 뒤).
	struct FChatDrawLine
	{
		FString Prefix;
		FLinearColor PrefixColor;
		FString Text;
		FLinearColor TextColor;
		float Alpha = 1.0f;
	};

	FLinearColor WithAlpha(FLinearColor Color, float Alpha)
	{
		Color.A *= Alpha;
		return Color;
	}
}

void AValorHUD::DrawChat(float UIScale)
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	if (!ValorController || !GEngine || !Canvas)
	{
		return;
	}

	UFont* Font = GEngine->GetSmallFont();
	const float S = UIScale;
	const float Left = 24.0f * S;
	const float MaxWidth = FMath::Min(Canvas->ClipX * 0.4f, 620.0f * S);
	const bool bOpen = ValorController->IsChatOpen();
	const double Now = ValorController->GetChatTime();
	const AValorPlayerState* LocalState = ValorController->GetPlayerState<AValorPlayerState>();
	const EValorTeam LocalTeam = LocalState ? LocalState->GetTeam() : EValorTeam::None;

	float LineHeight = 0.0f;
	{
		float Unused = 0.0f;
		GetTextSize(TEXT("Ag"), Unused, LineHeight, Font, S);
	}
	auto TextWidth = [this, Font, S](const FString& Text)
	{
		float Width = 0.0f;
		float Height = 0.0f;
		GetTextSize(Text, Width, Height, Font, S);
		return Width;
	};

	// 줄바꿈: 단어 단위로 채우고, 한 단어가 너무 길면 글자 단위로 자른다. 첫 줄은 앞머리(이름)만큼 좁다.
	auto Wrap = [&TextWidth, MaxWidth](const FString& Text, float FirstLineIndent)
	{
		TArray<FString> Lines;
		FString Current;
		float Limit = MaxWidth - FirstLineIndent;
		TArray<FString> Words;
		Text.ParseIntoArray(Words, TEXT(" "), true);
		for (const FString& Word : Words)
		{
			const FString Candidate = Current.IsEmpty() ? Word : Current + TEXT(" ") + Word;
			if (TextWidth(Candidate) <= Limit)
			{
				Current = Candidate;
				continue;
			}
			if (!Current.IsEmpty())
			{
				Lines.Add(Current);
				Limit = MaxWidth;
				Current.Reset();
			}
			// 단어 하나가 한 줄보다 길다.
			FString Piece;
			for (const TCHAR Character : Word)
			{
				if (!Piece.IsEmpty() && TextWidth(Piece + Character) > Limit)
				{
					Lines.Add(Piece);
					Limit = MaxWidth;
					Piece.Reset();
				}
				Piece.AppendChar(Character);
			}
			Current = Piece;
		}
		if (!Current.IsEmpty() || Lines.Num() == 0)
		{
			Lines.Add(Current);
		}
		return Lines;
	};

	// 보일 줄: 닫혀 있으면 최근 MessageVisibleSeconds 안의 것(마지막 1초에 흐려짐) 6개까지, 열려 있으면 지난 줄 10개.
	const TArray<AValorPlayerController::FChatLogEntry>& Log = ValorController->GetChatLog();
	const int32 MaxEntries = bOpen ? 10 : 6;
	TArray<FChatDrawLine> DrawLines;
	int32 Shown = 0;
	for (int32 Index = Log.Num() - 1; Index >= 0 && Shown < MaxEntries; --Index)
	{
		const AValorPlayerController::FChatLogEntry& Entry = Log[Index];
		// 음소거한 사람의 줄은 없는 것처럼(7-6).
		if (!Entry.bNotice && (Entry.bPing ? ValorController->IsPingMuted(Entry.Message.SenderName) : ValorController->IsChatMuted(Entry.Message.SenderName)))
		{
			continue;
		}
		const float Age = static_cast<float>(Now - Entry.LocalTime);
		float Alpha = 1.0f;
		if (!bOpen)
		{
			if (Age > ValorChatRules::MessageVisibleSeconds)
			{
				break;
			}
			Alpha = FMath::Clamp(ValorChatRules::MessageVisibleSeconds - Age, 0.0f, 1.0f);
		}
		++Shown;

		FString Prefix;
		FLinearColor PrefixColor = ChatNoticeColor;
		FLinearColor TextColor = ChatNoticeColor;
		if (!Entry.bNotice)
		{
			const FValorChatMessage& Message = Entry.Message;
			const bool bAlly = Message.SenderTeam == LocalTeam && LocalTeam != EValorTeam::None;
			Prefix = ValorChatRules::FormatPrefix(Message);
			PrefixColor = (bAlly || LocalTeam == EValorTeam::None) ? ChatAllyColor : ChatEnemyColor;
			TextColor = Entry.bPing ? WithAlpha(DangerPingColor, 1.0f) : (Message.Channel == EValorChatChannel::Team ? ChatTeamTextColor : ChatAllTextColor);
		}
		// 채팅 거르기(9-6): 사람이 보낸 글만(안내·핑 무전은 그대로).
		const FString& DisplayText = Entry.bNotice || Entry.bPing ? Entry.Message.Text : ValorChatFilter::GetDisplayText(Entry.Message.Text);
		const TArray<FString> Wrapped = Wrap(DisplayText, TextWidth(Prefix));

		// 아래에서 위로 쌓으므로 뒤 줄부터 넣는다.
		for (int32 LineIndex = Wrapped.Num() - 1; LineIndex >= 0; --LineIndex)
		{
			FChatDrawLine& Line = DrawLines.AddDefaulted_GetRef();
			Line.Prefix = LineIndex == 0 ? Prefix : FString();
			Line.PrefixColor = PrefixColor;
			Line.Text = Wrapped[LineIndex];
			Line.TextColor = TextColor;
			Line.Alpha = Alpha;
		}
	}

	const float Gap = 3.0f * S;
	const float InputY = Canvas->ClipY - (250.0f * S);
	float Y = InputY - Gap;

	if (bOpen)
	{
		// 배경 패널(지난 줄 + 입력 칸).
		const float PanelHeight = (DrawLines.Num() * (LineHeight + Gap)) + LineHeight + (14.0f * S);
		DrawRect2D(FLinearColor::Black, Left - (8.0f * S), Y - (DrawLines.Num() * (LineHeight + Gap)) - (4.0f * S), MaxWidth + (16.0f * S), PanelHeight, 0.45f);

		// 입력 칸: "TEAM > hello_" (깜빡이는 커서). 길면 끝부분만 보인다.
		const bool bTeam = ValorController->GetChatChannel() == EValorChatChannel::Team && LocalTeam != EValorTeam::None;
		const FString Label = bTeam ? TEXT("TEAM > ") : TEXT("ALL > ");
		const bool bCaret = FMath::Fmod(Now, 1.0) < 0.55;
		FString Draft = ValorController->GetChatDraft();
		const float LabelWidth = TextWidth(Label);
		while (!Draft.IsEmpty() && TextWidth(Draft + TEXT("_")) > MaxWidth - LabelWidth)
		{
			Draft.RightChopInline(1);
		}
		DrawShadowedText(Label, bTeam ? ChatAllyColor : ChatAllTextColor, Left, InputY + (4.0f * S), Font, S, 0.0f);
		DrawShadowedText(Draft + (bCaret ? TEXT("_") : TEXT("")), FLinearColor::White, Left + LabelWidth, InputY + (4.0f * S), Font, S, 0.0f);
		const FString Hint = TEXT("ENTER: SEND   TAB: TEAM / ALL   ESC: CLOSE");
		DrawShadowedText(Hint, FLinearColor(0.7f, 0.7f, 0.7f, 0.9f), Left, InputY + LineHeight + (10.0f * S), Font, S * 0.85f, 0.0f);
	}

	for (const FChatDrawLine& Line : DrawLines)
	{
		Y -= LineHeight + Gap;
		float X = Left;
		if (!Line.Prefix.IsEmpty())
		{
			DrawShadowedText(Line.Prefix, WithAlpha(Line.PrefixColor, Line.Alpha), X, Y, Font, S, 0.0f);
			X += TextWidth(Line.Prefix);
		}
		DrawShadowedText(Line.Text, WithAlpha(Line.TextColor, Line.Alpha), X, Y, Font, S, 0.0f);
	}
}

void AValorHUD::DrawPings(float UIScale)
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	if (!ValorController || !GEngine || !Canvas || !PlayerOwner->PlayerCameraManager)
	{
		return;
	}

	const double Now = ValorController->GetChatTime();
	const FVector CameraLocation = PlayerOwner->PlayerCameraManager->GetCameraLocation();
	const FRotator CameraRotation = PlayerOwner->PlayerCameraManager->GetCameraRotation();
	const float S = UIScale;
	const float Margin = 40.0f * S;
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	UFont* Font = GEngine->GetSmallFont();

	for (const AValorPlayerController::FPingMarker& Ping : ValorController->GetPings())
	{
		const float Age = static_cast<float>(Now - Ping.LocalTime);
		if (Age < 0.0f || Age > ValorChatRules::PingLifetimeSeconds || ValorController->IsPingMuted(Ping.SenderName))
		{
			continue;
		}
		const float Alpha = FMath::Clamp(ValorChatRules::PingLifetimeSeconds - Age, 0.0f, 1.0f);

		// 화면 안이면 그 자리, 밖(뒤 포함)이면 그 방향의 화면 가장자리.
		const FVector Screen = Project(Ping.Location);
		FVector2D Position(Screen.X, Screen.Y);
		const bool bOnScreen = Screen.Z > 0.0f && Screen.X >= Margin && Screen.X <= Canvas->ClipX - Margin && Screen.Y >= Margin && Screen.Y <= Canvas->ClipY - Margin;
		if (!bOnScreen)
		{
			const FVector Local = CameraRotation.UnrotateVector(Ping.Location - CameraLocation);
			FVector2D Direction(Local.Y, -Local.Z);
			if (Direction.IsNearlyZero())
			{
				Direction = FVector2D(0.0f, 1.0f);
			}
			Direction.Normalize();
			const float HalfWidth = Center.X - Margin;
			const float HalfHeight = Center.Y - Margin;
			const float Scale = FMath::Min(FMath::Abs(Direction.X) > KINDA_SMALL_NUMBER ? HalfWidth / FMath::Abs(Direction.X) : BIG_NUMBER,
				FMath::Abs(Direction.Y) > KINDA_SMALL_NUMBER ? HalfHeight / FMath::Abs(Direction.Y) : BIG_NUMBER);
			Position = Center + (Direction * Scale);
		}

		// 마름모(처음 0.3초는 크게 퍼졌다 줄어든다) + 이름·거리.
		const float Pulse = 1.0f + (FMath::Clamp(1.0f - (Age / 0.3f), 0.0f, 1.0f) * 1.5f);
		const float Radius = 11.0f * S * Pulse;
		const FLinearColor Color = WithAlpha(GetPingColor(Ping.Type), Alpha);
		const FLinearColor Outline = FLinearColor(0.0f, 0.0f, 0.0f, 0.7f * Alpha);
		const FVector2D Corners[] = {
			Position + FVector2D(0.0f, -Radius), Position + FVector2D(Radius, 0.0f), Position + FVector2D(0.0f, Radius), Position + FVector2D(-Radius, 0.0f)};
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector2D& A = Corners[Index];
			const FVector2D& B = Corners[(Index + 1) % 4];
			DrawLine(A.X + 1.0f, A.Y + 1.0f, B.X + 1.0f, B.Y + 1.0f, Outline, 3.0f * S);
			DrawLine(A.X, A.Y, B.X, B.Y, Color, 2.0f * S);
		}
		DrawRect2D(GetPingColor(Ping.Type), Position.X - (2.0f * S), Position.Y - (2.0f * S), 4.0f * S, 4.0f * S, Alpha);
		// 적 발견·위험: 마름모 위에 글자.
		const FString Label = ValorChatRules::GetPingLabel(Ping.Type);
		if (!Label.IsEmpty())
		{
			float LabelWidth = 0.0f;
			float LabelHeight = 0.0f;
			GetTextSize(Label, LabelWidth, LabelHeight, Font, S);
			DrawShadowedText(Label, Color, Position.X, Position.Y - Radius - LabelHeight - (2.0f * S), Font, S, 0.5f);
		}

		const float Meters = FVector::Dist(CameraLocation, Ping.Location) / 100.0f;
		float LabelY = Position.Y + Radius + (4.0f * S);
		LabelY += DrawShadowedText(Ping.SenderName, Color, Position.X, LabelY, Font, S, 0.5f);
		DrawShadowedText(FString::Printf(TEXT("%.0fm"), Meters), Color, Position.X, LabelY, Font, S, 0.5f);
	}
}
