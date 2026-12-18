#include "Misc/AutomationTest.h"
#include "ValorMapVoteTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 맵 고르기(9-5) 규칙. 실제 투표·서버 이동은 Valor.Tools.MapVote.*(데디 서버 + 클라 둘).

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMapVoteRulesTest, "Valor.Match.Rules.MapVote", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorMapVoteRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorMapVoteRules;

	const TArray<FString> Pool = ParsePool(TEXT(" Ascent, /Game/Other/Bind ,,Ascent,Haven,Split"));
	TestEqual(TEXT("빈 칸·같은 맵 뺌"), Pool.Num(), 4);
	TestEqual(TEXT("이름만 → /Game/Maps"), Pool[0], FString(TEXT("/Game/Maps/Ascent")));
	TestEqual(TEXT("경로는 그대로"), Pool[1], FString(TEXT("/Game/Other/Bind")));
	TestEqual(TEXT("표시 이름"), GetDisplayName(TEXT("/Game/Maps/ThridPersonExampleMap")), FString(TEXT("THRIDPERSONEXAMPLEMAP")));
	TestEqual(TEXT("표시 이름(객체 경로)"), GetDisplayName(TEXT("/Game/Maps/Ascent.Ascent")), FString(TEXT("ASCENT")));

	TestEqual(TEXT("투표 칸은 앞 3개"), PickOptions(Pool).Num(), MaxOptions);
	TestEqual(TEXT("하나면 투표 없음"), PickOptions(ParsePool(TEXT("Ascent"))).Num(), 0);
	TestEqual(TEXT("둘이면 둘"), PickOptions(ParsePool(TEXT("Ascent,Bind"))).Num(), 2);

	TestEqual(TEXT("표 세기"), CountVotes({ 1, 1, 0, 5, -1 }, 3), TArray<int32>({ 1, 2, 0 }));
	TestEqual(TEXT("많은 쪽"), PickWinner({ 1, 2, 0 }), 1);
	TestEqual(TEXT("같으면 앞 칸"), PickWinner({ 0, 2, 2 }), 1);
	TestEqual(TEXT("표가 없으면 첫 칸"), PickWinner({ 0, 0 }), 0);
	TestEqual(TEXT("칸이 없으면 없음"), PickWinner(TArray<int32>()), static_cast<int32>(INDEX_NONE));
	return true;
}

#endif
