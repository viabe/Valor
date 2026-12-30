// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Valor : ModuleRules
{
	public Valor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PrivateIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"NetCore",
			// 트레이서/총구 화염/탄착 이펙트(나이아가라) 재생용. 엔진 기본 활성 플러그인이라 추가 설정이 필요 없다.
			"Niagara",
			// 시작 화면·인게임 HUD 위젯(UI/ValorHUDWidget.h, ValorMainMenuWidget.h). 헤더가 UUserWidget을 상속해 공개 의존이다.
			"UMG",
			"Slate",
			"SlateCore"
		});

		// HUD 피격 방향 표시가 반투명 삼각형을 그릴 때 쓰는 흰색 텍스처(GWhiteTexture)가 RenderCore에 있다.
		PrivateDependencyModuleNames.Add("RenderCore");

		// 1인칭 팔 투본 IK(AnimationCore::SolveTwoBoneIK). 엔진 런타임 모듈이다.
		PrivateDependencyModuleNames.Add("AnimationCore");

		// 메인 메뉴·접속(6-5): 내 IP 표시(Sockets), 주소 붙여넣기(ApplicationCore 클립보드), 기본 맵 경로(EngineSettings).
		PrivateDependencyModuleNames.AddRange(new string[] { "Sockets", "ApplicationCore", "EngineSettings" });

		// 같은 망 서버 목록(8-3): 엔진 온라인 서브시스템(Null)의 LAN 세션.
		PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemUtils" });
	}
}
