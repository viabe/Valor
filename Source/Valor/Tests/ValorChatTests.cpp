#include "Social/ValorChatTypes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// 채팅·핑 규칙(7-4): 글 거르기, 팀 채팅 받는 사람, 핑 받는 사람, 키 → 글자, 보내기 제한.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorChatRulesTest, "Valor.Social.ChatRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorChatRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorChatRules;

	// 거르기: 앞뒤 공백, 제어 문자, 탭 → 공백, 캔버스 폰트에 없는 글자(한글), 길이.
	TestEqual(TEXT("앞뒤 공백"), SanitizeMessage(TEXT("  gg wp  ")), FString(TEXT("gg wp")));
	TestEqual(TEXT("제어 문자 빼기"), SanitizeMessage(TEXT("a\nb\rc\x01")), FString(TEXT("abc")));
	TestEqual(TEXT("탭 → 공백"), SanitizeMessage(TEXT("a\tb")), FString(TEXT("a b")));
	TestEqual(TEXT("한글 빼기"), SanitizeMessage(TEXT("hi 한글")), FString(TEXT("hi")));
	TestEqual(TEXT("기호 그대로"), SanitizeMessage(TEXT("rotate B! (2 left) 50% <ult>")), FString(TEXT("rotate B! (2 left) 50% <ult>")));
	TestTrue(TEXT("공백뿐 → 빈 글"), SanitizeMessage(TEXT("   \n ")).IsEmpty());
	TestEqual(TEXT("길이 자르기"), SanitizeMessage(FString::ChrN(300, TEXT('x'))).Len(), MaxMessageLength);
	TestEqual(TEXT("자른 끝 공백 없음"), SanitizeMessage(FString::ChrN(MaxMessageLength - 1, TEXT('x')) + TEXT(" y")), FString::ChrN(MaxMessageLength - 1, TEXT('x')));

	// 채널: 팀이 없으면 팀 채팅은 모두에게.
	TestEqual(TEXT("팀 있음 → 팀"), ResolveChannel(EValorChatChannel::Team, EValorTeam::TeamA), EValorChatChannel::Team);
	TestEqual(TEXT("팀 없음 → 모두"), ResolveChannel(EValorChatChannel::Team, EValorTeam::None), EValorChatChannel::All);
	TestEqual(TEXT("모두 → 모두"), ResolveChannel(EValorChatChannel::All, EValorTeam::TeamB), EValorChatChannel::All);

	// 받는 사람.
	TestTrue(TEXT("모두: 상대 팀도"), CanReceive(EValorChatChannel::All, EValorTeam::TeamA, EValorTeam::TeamB));
	TestTrue(TEXT("모두: 팀 없음도"), CanReceive(EValorChatChannel::All, EValorTeam::TeamA, EValorTeam::None));
	TestTrue(TEXT("팀: 같은 팀"), CanReceive(EValorChatChannel::Team, EValorTeam::TeamA, EValorTeam::TeamA));
	TestFalse(TEXT("팀: 상대 팀 못 받음"), CanReceive(EValorChatChannel::Team, EValorTeam::TeamA, EValorTeam::TeamB));
	TestFalse(TEXT("팀: 팀 없는 사람끼리 못 받음"), CanReceive(EValorChatChannel::Team, EValorTeam::None, EValorTeam::None));
	TestTrue(TEXT("핑: 같은 팀"), CanReceivePing(EValorTeam::TeamB, EValorTeam::TeamB, false));
	TestFalse(TEXT("핑: 상대 팀"), CanReceivePing(EValorTeam::TeamB, EValorTeam::TeamA, false));
	TestFalse(TEXT("핑: 팀 없으면 남은 못 봄"), CanReceivePing(EValorTeam::None, EValorTeam::None, false));
	TestTrue(TEXT("핑: 나는 봄"), CanReceivePing(EValorTeam::None, EValorTeam::None, true));

	// 키 → 글자.
	TestEqual(TEXT("a"), KeyToChatChar(EKeys::A, false), TEXT('a'));
	TestEqual(TEXT("Shift+A"), KeyToChatChar(EKeys::A, true), TEXT('A'));
	TestEqual(TEXT("1"), KeyToChatChar(EKeys::One, false), TEXT('1'));
	TestEqual(TEXT("Shift+1"), KeyToChatChar(EKeys::One, true), TEXT('!'));
	TestEqual(TEXT("공백"), KeyToChatChar(EKeys::SpaceBar, false), TEXT(' '));
	TestEqual(TEXT("Shift+/"), KeyToChatChar(EKeys::Slash, true), TEXT('?'));
	TestEqual(TEXT("숫자 패드 5"), KeyToChatChar(EKeys::NumPadFive, false), TEXT('5'));
	TestEqual(TEXT("F1은 글자 아님"), KeyToChatChar(EKeys::F1, false), static_cast<TCHAR>(0));
	TestEqual(TEXT("Enter는 글자 아님"), KeyToChatChar(EKeys::Enter, false), static_cast<TCHAR>(0));

	// 화면 앞머리.
	FValorChatMessage Message;
	Message.SenderName = TEXT("NetA");
	Message.Channel = EValorChatChannel::Team;
	TestEqual(TEXT("팀 앞머리"), FormatPrefix(Message), FString(TEXT("(TEAM) NetA: ")));
	Message.Channel = EValorChatChannel::All;
	Message.bSenderDead = true;
	TestEqual(TEXT("죽은 사람 모두 앞머리"), FormatPrefix(Message), FString(TEXT("*DEAD* (ALL) NetA: ")));

	// 핑 종류(7-6): 적 발견은 서버가 맞는 적일 때만, 아니면 위치. 위험은 그대로.
	TestEqual(TEXT("적 발견 맞음"), ResolvePingType(EValorPingType::Enemy, true), EValorPingType::Enemy);
	TestEqual(TEXT("적 발견 틀림 → 위치"), ResolvePingType(EValorPingType::Enemy, false), EValorPingType::Location);
	TestEqual(TEXT("위험 그대로"), ResolvePingType(EValorPingType::Danger, false), EValorPingType::Danger);
	TestEqual(TEXT("위치 그대로"), ResolvePingType(EValorPingType::Location, true), EValorPingType::Location);
	TestTrue(TEXT("다른 팀은 적"), IsEnemyTeam(EValorTeam::TeamA, EValorTeam::TeamB));
	TestFalse(TEXT("같은 팀은 적 아님"), IsEnemyTeam(EValorTeam::TeamA, EValorTeam::TeamA));
	TestTrue(TEXT("팀 없으면(데스매치) 모두 적"), IsEnemyTeam(EValorTeam::None, EValorTeam::None));
	TestEqual(TEXT("적 발견 표시"), FString(GetPingLabel(EValorPingType::Enemy)), FString(TEXT("ENEMY SPOTTED")));
	TestTrue(TEXT("위치 핑은 무전 줄 없음"), FString(GetPingRadioText(EValorPingType::Location)).IsEmpty());

	// 보내기 제한: 5초에 5개. 6번째는 막히고, 첫 글 5초 뒤에 다시 하나.
	FRateLimiter Limiter;
	for (int32 Index = 0; Index < MaxMessagesPerWindow; ++Index)
	{
		TestTrue(*FString::Printf(TEXT("제한 안 %d"), Index), Limiter.TryConsume(10.0 + (Index * 0.1), MaxMessagesPerWindow, MessageWindowSeconds));
	}
	TestFalse(TEXT("6번째 막힘"), Limiter.TryConsume(11.0, MaxMessagesPerWindow, MessageWindowSeconds));
	TestFalse(TEXT("막힌 것은 세지 않음(4.9초 뒤도 막힘)"), Limiter.TryConsume(14.9, MaxMessagesPerWindow, MessageWindowSeconds));
	TestTrue(TEXT("첫 글 5초 뒤 하나 풀림"), Limiter.TryConsume(15.0, MaxMessagesPerWindow, MessageWindowSeconds));
	TestFalse(TEXT("하나만 풀림"), Limiter.TryConsume(15.0, MaxMessagesPerWindow, MessageWindowSeconds));
	return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

// 채팅 거르기(9-6): 낱말 단위, 대소문자 무시, *로 끝나면 앞부분이 같은 낱말 모두.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorChatFilterTest, "Valor.Chat.Filter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorChatFilterTest::RunTest(const FString& Parameters)
{
	using namespace ValorChatRules;
	const TArray<FString> Words = { TEXT("shit*"), TEXT("ass"), TEXT("kys") };

	TestEqual(TEXT("낱말 가림"), FilterProfanity(TEXT("what the shit"), Words), FString(TEXT("what the ****")));
	TestEqual(TEXT("대소문자 무시"), FilterProfanity(TEXT("SHIT happens"), Words), FString(TEXT("**** happens")));
	TestEqual(TEXT("*로 끝나면 뒤가 붙어도"), FilterProfanity(TEXT("shitty aim"), Words), FString(TEXT("****** aim")));
	TestEqual(TEXT("전체 일치만(class 속 ass는 그대로)"), FilterProfanity(TEXT("class pass ass"), Words), FString(TEXT("class pass ***")));
	TestEqual(TEXT("문장 부호 사이"), FilterProfanity(TEXT("kys!!ass."), Words), FString(TEXT("***!!***.")));
	TestEqual(TEXT("길이 그대로"), FilterProfanity(TEXT("gl hf"), Words), FString(TEXT("gl hf")));
	TestEqual(TEXT("빈 목록"), FilterProfanity(TEXT("shit"), TArray<FString>()), FString(TEXT("shit")));

	// 설정 파일 목록(DefaultGame.ini)을 읽는다.
	TestTrue(TEXT("금지어 목록이 있다"), ValorChatFilter::GetBlockedWords().Num() > 0);

	// 켜고 끔(저장): 바꿨다 되돌린다.
	const bool bWasEnabled = ValorChatFilter::IsEnabled();
	ValorChatFilter::SetEnabled(true);
	TestEqual(TEXT("켜면 가림"), ValorChatFilter::GetDisplayText(TEXT("oh shit")), FString(TEXT("oh ****")));
	ValorChatFilter::SetEnabled(false);
	TestEqual(TEXT("끄면 원문"), ValorChatFilter::GetDisplayText(TEXT("oh shit")), FString(TEXT("oh shit")));
	ValorChatFilter::SetEnabled(bWasEnabled);
	return true;
}

#endif
