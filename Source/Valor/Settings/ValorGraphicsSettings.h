#pragma once

#include "CoreMinimal.h"
#include "ValorGraphicsSettings.generated.h"

// 화면 설정(8-5). UValorUserSettings가 자기 구역에 저장한다(엔진 UGameUserSettings는 저장하지 않는다. 도구가 -ResX로 띄운 창 크기를 덮어쓰지 않게).
USTRUCT()
struct FValorGraphicsSettings
{
	GENERATED_BODY()

	// 사용자가 한 번이라도 바꿨나. 아니면 켤 때 아무것도 적용하지 않는다(엔진·도구 기본 그대로).
	UPROPERTY()
	bool bCustomized = false;

	// 그래픽 품질(엔진 확장성 전체 단계): 0 낮음, 1 중간, 2 높음, 3 최고.
	UPROPERTY()
	int32 Quality = 3;

	// 프레임 제한(초당). 0이면 제한 없음.
	UPROPERTY()
	int32 FrameRateLimit = 0;

	UPROPERTY()
	bool bVSync = false;

	// 창 모드: 0 전체 화면, 1 창 모드 전체 화면(테두리 없음), 2 창.
	UPROPERTY()
	int32 WindowMode = 1;

	// 해상도. 0이면 바탕 화면 해상도.
	UPROPERTY()
	int32 ResolutionX = 0;

	UPROPERTY()
	int32 ResolutionY = 0;
};

namespace ValorGraphicsRules
{
	inline constexpr int32 MaxQuality = 3;

	// 설정 창 선택지.
	VALOR_API const TArray<int32>& GetFrameRateOptions();
	VALOR_API const TCHAR* GetQualityLabel(int32 Quality);
	VALOR_API const TCHAR* GetWindowModeLabel(int32 WindowMode);
	VALOR_API FString GetFrameRateLabel(int32 FrameRateLimit);
	VALOR_API FString GetResolutionLabel(int32 X, int32 Y);

	// 저장 파일이 깨졌거나 손으로 고쳤을 때 쓸 수 있는 값으로(품질 0~3, 프레임 제한 0 또는 30~1000, 창 모드 0~2, 해상도 0 또는 640x480 이상).
	VALOR_API void Sanitize(FValorGraphicsSettings& Settings);

	// 목록에서 지금 값 다음(Direction +1)·이전(-1) 값. 목록에 없으면 가장 가까운 쪽부터. 끝에서 멈춘다.
	VALOR_API int32 StepOption(const TArray<int32>& Options, int32 Current, int32 Direction);

	// 켤 때 저장된 창 크기·모드를 적용해도 되나: 명령줄에 창 크기·모드를 직접 줬으면(도구 -ResX=1280 -windowed) 그것을 따른다.
	VALOR_API bool ShouldApplySavedWindow(const TCHAR* CommandLine);

	// 엔진에 적용한다(그리는 창이 없으면, 예를 들어 데디 서버·-nullrhi면 아무것도 하지 않는다). bApplyWindow면 해상도·창 모드도.
	VALOR_API void Apply(const FValorGraphicsSettings& Settings, bool bApplyWindow);

	// 이 모니터가 쓸 수 있는 해상도(작은 것부터, 너비*10000+높이로 묶은 값). 알 수 없으면 흔한 16:9 몇 개.
	VALOR_API TArray<int32> GetResolutionOptions();
	inline int32 PackResolution(int32 X, int32 Y) { return (X * 10000) + Y; }
}
