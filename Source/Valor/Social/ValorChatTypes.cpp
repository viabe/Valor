#include "Social/ValorChatTypes.h"

#include "Misc/ConfigCacheIni.h"

namespace ValorChatRules
{
	bool IsAllowedChatChar(TCHAR Character)
	{
		return Character >= TEXT(' ') && Character <= TEXT('~');
	}

	FString SanitizeMessage(const FString& Text)
	{
		FString Result;
		Result.Reserve(FMath::Min(Text.Len(), MaxMessageLength));
		for (const TCHAR Character : Text)
		{
			if (IsAllowedChatChar(Character))
			{
				Result.AppendChar(Character);
			}
			else if (Character == TEXT('\t'))
			{
				Result.AppendChar(TEXT(' '));
			}
		}
		Result.TrimStartAndEndInline();
		if (Result.Len() > MaxMessageLength)
		{
			Result.LeftInline(MaxMessageLength);
			Result.TrimEndInline();
		}
		return Result;
	}

	EValorChatChannel ResolveChannel(EValorChatChannel Requested, EValorTeam SenderTeam)
	{
		return Requested == EValorChatChannel::Team && SenderTeam == EValorTeam::None ? EValorChatChannel::All : Requested;
	}

	bool CanReceive(EValorChatChannel Channel, EValorTeam SenderTeam, EValorTeam ReceiverTeam)
	{
		if (Channel == EValorChatChannel::All)
		{
			return true;
		}
		return SenderTeam != EValorTeam::None && SenderTeam == ReceiverTeam;
	}

	bool CanReceivePing(EValorTeam SenderTeam, EValorTeam ReceiverTeam, bool bSameSender)
	{
		return bSameSender || (SenderTeam != EValorTeam::None && SenderTeam == ReceiverTeam);
	}

	TCHAR KeyToChatChar(const FKey& Key, bool bShift)
	{
		const FString Name = Key.GetFName().ToString();

		// 글자 키는 이름이 한 글자(A~Z).
		if (Name.Len() == 1 && FChar::IsAlpha(Name[0]))
		{
			return bShift ? FChar::ToUpper(Name[0]) : FChar::ToLower(Name[0]);
		}

		static const TCHAR* const DigitNames[] = {TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine")};
		static const TCHAR ShiftedDigits[] = {TEXT(')'), TEXT('!'), TEXT('@'), TEXT('#'), TEXT('$'), TEXT('%'), TEXT('^'), TEXT('&'), TEXT('*'), TEXT('(')};
		for (int32 Digit = 0; Digit < 10; ++Digit)
		{
			if (Name == DigitNames[Digit])
			{
				return bShift ? ShiftedDigits[Digit] : static_cast<TCHAR>(TEXT('0') + Digit);
			}
			if (Name == FString(TEXT("NumPad")) + DigitNames[Digit])
			{
				return static_cast<TCHAR>(TEXT('0') + Digit);
			}
		}

		struct FSymbolKey
		{
			FKey Key;
			TCHAR Plain;
			TCHAR Shifted;
		};
		static const FSymbolKey Symbols[] = {
			{EKeys::SpaceBar, TEXT(' '), TEXT(' ')},
			{EKeys::Period, TEXT('.'), TEXT('>')},
			{EKeys::Comma, TEXT(','), TEXT('<')},
			{EKeys::Slash, TEXT('/'), TEXT('?')},
			{EKeys::Semicolon, TEXT(';'), TEXT(':')},
			{EKeys::Apostrophe, TEXT('\''), TEXT('"')},
			{EKeys::LeftBracket, TEXT('['), TEXT('{')},
			{EKeys::RightBracket, TEXT(']'), TEXT('}')},
			{EKeys::Backslash, TEXT('\\'), TEXT('|')},
			{EKeys::Hyphen, TEXT('-'), TEXT('_')},
			{EKeys::Equals, TEXT('='), TEXT('+')},
			{EKeys::Tilde, TEXT('`'), TEXT('~')},
			{EKeys::Decimal, TEXT('.'), TEXT('.')},
			{EKeys::Subtract, TEXT('-'), TEXT('-')},
			{EKeys::Add, TEXT('+'), TEXT('+')},
			{EKeys::Multiply, TEXT('*'), TEXT('*')},
			{EKeys::Divide, TEXT('/'), TEXT('/')},
		};
		for (const FSymbolKey& Symbol : Symbols)
		{
			if (Key == Symbol.Key)
			{
				return bShift ? Symbol.Shifted : Symbol.Plain;
			}
		}
		return 0;
	}

	FString FormatPrefix(const FValorChatMessage& Message)
	{
		return FString::Printf(TEXT("%s%s %s: "), Message.bSenderDead ? TEXT("*DEAD* ") : TEXT(""),
			Message.Channel == EValorChatChannel::Team ? TEXT("(TEAM)") : TEXT("(ALL)"), *Message.SenderName);
	}

	const TCHAR* GetPingLabel(EValorPingType Type)
	{
		switch (Type)
		{
		case EValorPingType::Enemy: return TEXT("ENEMY SPOTTED");
		case EValorPingType::Danger: return TEXT("WATCH OUT");
		default: return TEXT("");
		}
	}

	const TCHAR* GetPingRadioText(EValorPingType Type)
	{
		switch (Type)
		{
		case EValorPingType::Enemy: return TEXT("Enemy spotted");
		case EValorPingType::Danger: return TEXT("Watch out here");
		default: return TEXT("");
		}
	}

	EValorPingType ResolvePingType(EValorPingType Requested, bool bValidEnemyTarget)
	{
		if (Requested == EValorPingType::Enemy && !bValidEnemyTarget)
		{
			return EValorPingType::Location;
		}
		return Requested;
	}

	bool IsEnemyTeam(EValorTeam SenderTeam, EValorTeam TargetTeam)
	{
		return SenderTeam == EValorTeam::None || TargetTeam != SenderTeam;
	}

	bool FRateLimiter::TryConsume(double Now, int32 MaxCount, double WindowSeconds)
	{
		Times.RemoveAll([Now, WindowSeconds](double Time) { return Now - Time >= WindowSeconds; });
		if (Times.Num() >= MaxCount)
		{
			return false;
		}
		Times.Add(Now);
		return true;
	}
}

namespace ValorChatRules
{
	FString FilterProfanity(const FString& Text, const TArray<FString>& BlockedWords)
	{
		FString Result = Text;
		int32 Index = 0;
		while (Index < Result.Len())
		{
			if (!FChar::IsAlnum(Result[Index]))
			{
				++Index;
				continue;
			}
			int32 End = Index;
			while (End < Result.Len() && FChar::IsAlnum(Result[End]))
			{
				++End;
			}
			const FString Word = Result.Mid(Index, End - Index).ToLower();
			for (const FString& Entry : BlockedWords)
			{
				const bool bPrefix = Entry.EndsWith(TEXT("*"));
				const FString Blocked = (bPrefix ? Entry.LeftChop(1) : Entry).ToLower();
				if (!Blocked.IsEmpty() && (bPrefix ? Word.StartsWith(Blocked) : Word == Blocked))
				{
					for (int32 Mask = Index; Mask < End; ++Mask)
					{
						Result[Mask] = TEXT('*');
					}
					break;
				}
			}
			Index = End;
		}
		return Result;
	}
}

namespace ValorChatFilter
{
	namespace
	{
		const TCHAR* Section = TEXT("/Script/Valor.ValorChatFilter");
	}

	bool IsEnabled()
	{
		bool bEnabled = true;
		if (GConfig)
		{
			GConfig->GetBool(Section, TEXT("bEnabled"), bEnabled, GGameUserSettingsIni);
		}
		return bEnabled;
	}

	void SetEnabled(bool bEnabled)
	{
		if (GConfig)
		{
			GConfig->SetBool(Section, TEXT("bEnabled"), bEnabled, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	const TArray<FString>& GetBlockedWords()
	{
		static TArray<FString> Words = []()
		{
			TArray<FString> Loaded;
			if (GConfig)
			{
				GConfig->GetArray(Section, TEXT("BlockedWords"), Loaded, GGameIni);
			}
			if (Loaded.IsEmpty())
			{
				Loaded = { TEXT("fuck*"), TEXT("shit*"), TEXT("bitch*"), TEXT("cunt*"), TEXT("asshole*"), TEXT("dick"), TEXT("dicks"), TEXT("bastard*"), TEXT("retard*"), TEXT("nigger*"), TEXT("nigga*"), TEXT("faggot*"), TEXT("kys") };
			}
			return Loaded;
		}();
		return Words;
	}

	FString GetDisplayText(const FString& Text)
	{
		return IsEnabled() ? ValorChatRules::FilterProfanity(Text, GetBlockedWords()) : Text;
	}
}
