#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "Player/ValorBotTypes.h"
#include "ValorBotController.generated.h"

class AValorCharacter;
class AValorWeaponBase;

/**
 * 연습용 봇 컨트롤러(콘솔 ValorAddBot, 행동 ValorBotMode, 실력 ValorBotSkill). 서버에만 있다
 * (컨트롤러는 복제되지 않는다. 봇의 PlayerState와 캐릭터는 복제된다).
 * PlayerState(팀·크레딧·전적)를 가져서 경기 규칙(팀 인원, 전멸 판정, 라운드 스폰, 관전 대상, 점수판)에 사람과 똑같이 들어간다.
 *
 * 왜 사람과 같은 입력 경로인가: 봇은 서버의 "로컬 컨트롤러"다(서버 권한 + 원격 소유자 없음 → IsLocalController). 그래서 사람의 입력 함수
 *   (HandleFireInputPressed/Released, HandleReloadInputPressed, AddMovementInput)를 그대로 부르면 서버 권위 경로를 바로 탄다.
 *   → 발사 간격·반동 패턴·탄 퍼짐·이동 부정확도·피격 감속·랙 보상·어시스트가 사람과 똑같이 적용되고, 봇 전용 피해 코드가 없다.
 *   조준은 컨트롤 회전이다(사람의 마우스와 같음). 이동은 캐릭터 이동 컴포넌트가 서버에서 바로 처리하고, 클라에는 보통 캐릭터처럼 복제된다.
 *   데디 서버에서도 그대로다(봇은 원래 서버에만 있다).
 * 왜 Tick인가: 조준(회전)과 이동 입력은 매 프레임 넣어야 부드럽다(이동 입력은 프레임마다 소비된다). 무거운 일(시야 추적, 구매,
 *   피격 감지)은 0.1초마다만 한다. Idle 봇은 Tick을 끈다.
 * 한계(트레이드오프):
 *   - 맵에 내비메시가 없어서 길찾기 대신 직선 + 장애물 피하기만 한다(Hunt). 복잡한 맵에서는 벽에 막힐 수 있다.
 *   - 스파이크 설치·해체, 스킬 사용, 조준경(ADS), 앉기·걷기는 하지 않는다.
 *   - Hunt는 적 위치를 안다(걸어갈 방향만). 쏘는 것은 실제로 보일 때(벽·연막에 가리지 않을 때)만이다.
 */
UCLASS()
class VALOR_API AValorBotController : public AController
{
	GENERATED_BODY()

public:
	AValorBotController();

	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaSeconds) override;

	// 행동·실력 바꾸기(서버, GameMode가 부른다). Idle이면 Tick을 끄고 방아쇠를 놓는다.
	void SetBotConfig(EValorBotBehavior NewBehavior, EValorBotSkill NewSkill);
	EValorBotBehavior GetBehavior() const { return Behavior; }
	EValorBotSkill GetSkill() const { return Skill; }

	// 섬광에 맞음(서버, 섬광 효과가 부른다). 이 시간 동안 적을 보지 못하고 쏘지 않는다.
	void NotifyFlashed(float Seconds);

	// 테스트·디버그용 상태.
	AValorCharacter* GetCurrentTarget() const { return Target.Get(); }
	bool IsTriggerHeld() const { return bTriggerHeld; }
	int32 GetTriggerPressCount() const { return TriggerPressCount; }
	bool IsFlashed() const;

	// 실력 수치를 직접 바꾼다(자동 확인 도구용). 다음 SetBotConfig까지 유지된다.
	void OverrideSkillProfile(const FValorBotSkillProfile& NewProfile) { Profile = NewProfile; }
	// 무빙 기준점(Strafe·Fight가 이 근처에 머문다). 빙의할 때 스폰 자리로 정해진다. 순간이동시킨 뒤 부른다.
	void SetAnchor(const FVector& NewAnchor) { Anchor = NewAnchor; }
	// 난수 시드(같은 시드면 같은 무빙·조준 오차 순서).
	void SetRandomSeed(int32 Seed) { Random.Initialize(Seed); }

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

private:
	AValorCharacter* GetValorCharacter() const;
	void ResetCombatState();

	// 0.1초마다: 구매·장착, 피격 감지, 시야(표적 고르기).
	void Think(double Now);
	void UpdateShopping();
	void UpdatePerception(double Now);
	bool CanSee(const AValorCharacter& Other, const FVector& EyeLocation) const;
	void AcquireTarget(AValorCharacter* NewTarget, double Now);
	FVector GetAimPoint(const AValorCharacter& Other) const;

	// 매 프레임: 조준, 방아쇠, 이동.
	void UpdateAim(float DeltaSeconds, double Now);
	void UpdateTrigger(double Now);
	void UpdateMovement(double Now);
	void PressTrigger(double HoldUntil);
	void ReleaseTrigger();

	// 이동 도우미.
	bool IsPathBlocked(const FVector& Direction, float DistanceCm) const;
	void UpdateStrafeDirection(double Now);
	FVector PickHuntDirection(const FVector& Goal) const;
	bool IsEngagementAllowedByMatch() const;
	AValorCharacter* FindNearestEnemy() const;

	EValorBotBehavior Behavior = EValorBotBehavior::Idle;
	EValorBotSkill Skill = EValorBotSkill::Normal;
	FValorBotSkillProfile Profile;
	FRandomStream Random;

	double NextThinkTime = 0.0;

	// 표적·조준.
	TWeakObjectPtr<AValorCharacter> Target;
	double TargetAcquiredTime = 0.0;
	double TargetLastSeenTime = 0.0;
	double LastHadTargetTime = -1000.0;
	bool bAimAtHead = false;
	FVector2D AimError = FVector2D::ZeroVector;		// (요, 피치) 도
	FVector2D AimErrorGoal = FVector2D::ZeroVector;
	double NextJitterTime = 0.0;
	FRotator DesiredAim = FRotator::ZeroRotator;

	// 방아쇠.
	bool bTriggerHeld = false;
	double TriggerReleaseTime = 0.0;
	double NextTriggerTime = 0.0;
	int32 TriggerPressCount = 0;

	// 피격·섬광 감지.
	float LastVitality = -1.0f;
	double AlertUntil = -1000.0;
	double FlashedUntil = -1000.0;

	// 이동.
	FVector Anchor = FVector::ZeroVector;
	FVector MoveDirection = FVector::ZeroVector;
	int32 StrafeSign = 1;
	double NextStrafeDecisionTime = 0.0;
	double NextHuntDecisionTime = 0.0;
	FVector ProgressCheckLocation = FVector::ZeroVector;
	double NextProgressCheckTime = 0.0;
	FVector UnstuckDirection = FVector::ZeroVector;
	double UnstuckUntil = -1000.0;

	// 구매·탄창.
	TWeakObjectPtr<AValorWeaponBase> PeakMagazineWeapon;
	int32 PeakMagazineAmmo = 0;
};
