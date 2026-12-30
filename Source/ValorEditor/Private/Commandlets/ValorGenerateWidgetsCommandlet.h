#pragma once

#include "Commandlets/Commandlet.h"
#include "ValorGenerateWidgetsCommandlet.generated.h"

/**
 * 시작 화면과 인게임 HUD의 기본 위젯 블루프린트를 /Game/Valor/UI에 만드는 커맨드렛.
 *
 * 왜 필요한가: C++ 부모(UValorHUDWidget 등)는 정해진 이름의 위젯을 찾아 값을 넣는다. 이름을 손으로 하나씩 맞추는 대신
 *   이름이 다 맞는 기본 배치를 만들어 두고, 에디터에서 위치·색·그림·애니메이션만 다듬게 한다.
 * 이미 있는 블루프린트는 건드리지 않는다(에디터에서 고친 내용을 지키려고). 처음부터 다시 만들려면 -overwrite.
 *
 * 실행(에디터를 닫은 상태에서):
 *   UnrealEditor-Cmd.exe "<경로>/Valor.uproject" -run=ValorGenerateWidgets [-overwrite] -unattended -nopause
 */
UCLASS()
class UValorGenerateWidgetsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UValorGenerateWidgetsCommandlet();

	virtual int32 Main(const FString& Params) override;
};
