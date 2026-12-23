/**
 * @file EnemyPreparedCombat.cpp
 * @brief 준비된 적의 단일 추적 요청과 접촉 공격 시계를 관리합니다.
 */
#include "Character/Enemy/BaseEnemyCharacter.h"

#include "AIController.h"
#include "Character/Player/PlayerCharacter.h"
#include "Combat/CombatHitResolver.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "TimerManager.h"

void ABaseEnemyCharacter::SchedulePreparedPursuit()
{
	if (HasAuthority() && IsCombatReady() && !bStunned && !GetWorldTimerManager().TimerExists(PreparedPursuitTimer))
	{
		const float FirstDelay = 0.05f + 0.01f * (GetUniqueID() % 25);
		GetWorldTimerManager().SetTimer(PreparedPursuitTimer, this, &ABaseEnemyCharacter::UpdatePreparedPursuit,
			0.5f, FTimerManagerTimerParameters{.bLoop = true, .bMaxOncePerFrame = true, .FirstDelay = FirstDelay});
	}
}

void ABaseEnemyCharacter::UpdatePreparedPursuit()
{
	if (!IsCombatReady() || bStunned || !PreparedAssetLease)
	{
		StopPreparedPursuit();
		return;
	}
	const uint32 Life = ActivationGeneration;
	APlayerCharacter* Player = Cast<APlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Player && (!Player->GetPlayerHealthComp() || Player->GetPlayerHealthComp()->GetIsDead()))
	{
		Player = nullptr;
	}
	if (AAIController* EnemyController = Cast<AAIController>(GetController()))
	{
		if (PursuitGoal.Get() != Player)
		{
			PursuitGoal = Player;
			EnemyController->StopMovement();
		}
		if (Player && IsCombatReady() && IsActiveEnemyGeneration(Life) && EnemyController->GetPawn() == this
			&& EnemyController->GetMoveStatus() == EPathFollowingStatus::Idle
			&& !IsWithinPreparedContact(*Player))
		{
			EnemyController->MoveToActor(Player, 0.f, true, true, true, nullptr, false);
		}
	}
	if (PreparedWalkReferenceSpeed > 0.f && IsCombatReady() && IsActiveEnemyGeneration(Life))
	{
		GetMesh()->SetPlayRate(GetVelocity().Size2D() / PreparedWalkReferenceSpeed);
	}
}

void ABaseEnemyCharacter::StopPreparedPursuit()
{
	const bool bHadPursuit = GetWorldTimerManager().TimerExists(PreparedPursuitTimer);
	GetWorldTimerManager().ClearTimer(PreparedPursuitTimer);
	PursuitGoal.Reset();
	if (bHadPursuit)
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetMesh()->SetPlayRate(0.f);
		if (AAIController* EnemyController = Cast<AAIController>(GetController()))
		{
			EnemyController->StopMovement();
		}
	}
}

bool ABaseEnemyCharacter::IsWithinPreparedContact(const ACharacter& Target) const
{
	const UCapsuleComponent* Body = GetCapsuleComponent();
	const UCapsuleComponent* Other = Target.GetCapsuleComponent();
	const FVector Delta = Other->GetComponentLocation() - Body->GetComponentLocation();
	const double AxisGap = FMath::Max(0.0, FMath::Abs(Delta.Z) - Body->GetScaledCapsuleHalfHeight_WithoutHemisphere()
		- Other->GetScaledCapsuleHalfHeight_WithoutHemisphere());
	const double Reach = Body->GetScaledCapsuleRadius() + Other->GetScaledCapsuleRadius() + PreparedContactReach;
	if (Delta.SizeSquared2D() + AxisGap * AxisGap > FMath::Square(Reach)
		|| FMath::Abs(Delta.Z) >= Body->GetScaledCapsuleHalfHeight() + Other->GetScaledCapsuleHalfHeight())
	{
		return false;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyContact), false, this);
	Query.AddIgnoredActor(&Target);
	return !GetWorld()->LineTraceTestByChannel(Body->GetComponentLocation(), Other->GetComponentLocation(),
		ECC_Visibility, Query);
}

void ABaseEnemyCharacter::OnAttackEndOverlap(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, int32)
{
	if (PreparedAssetLease)
	{
		TArray<AActor*> Remaining;
		AttackRangeCollision->GetOverlappingActors(Remaining);
		if (Remaining.IsEmpty())
		{
			GetWorldTimerManager().ClearTimer(AttackTimerHandle);
		}
	}
}

void ABaseEnemyCharacter::SchedulePreparedContact(float MinimumDelay)
{
	if (!HasAuthority() || !IsCombatReady() || bStunned || EffectiveContactInterval <= 0.f
		|| GetWorldTimerManager().TimerExists(AttackTimerHandle))
	{
		return;
	}
	TArray<AActor*> Overlapping;
	AttackRangeCollision->GetOverlappingActors(Overlapping);
	if (Overlapping.IsEmpty())
	{
		return;
	}
	const double Delay = FMath::Max(static_cast<double>(MinimumDelay), ContactDeadline - GetWorld()->GetTimeSeconds());
	if (Delay <= 0.0)
	{
		AttackTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ABaseEnemyCharacter::EvaluatePreparedContact);
	}
	else
	{
		GetWorldTimerManager().SetTimer(AttackTimerHandle, this, &ABaseEnemyCharacter::EvaluatePreparedContact, Delay, false);
	}
}

void ABaseEnemyCharacter::RefreshPreparedContactRate()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const double Remaining = EffectiveContactInterval > 0.f
		? FMath::Clamp((ContactDeadline - Now) / EffectiveContactInterval, 0.0, 1.0)
		: SuspendedContactFraction;
	float Flat = 0.f;
	float Factor = 1.f;
	StatusEffectComp->GetStatAdjustment(ECombatStatusStat::AttackSpeed, Flat, Factor);
	const double Rate = (1.0 / AttackCooldown + Flat) * Factor;
	EffectiveContactInterval = !bStunned && Rate > 0.0 && FMath::IsFinite(Rate)
		? static_cast<float>(FMath::Clamp(1.0 / Rate, static_cast<double>(UE_SMALL_NUMBER), static_cast<double>(MAX_flt))) : 0.f;
	SuspendedContactFraction = Remaining;
	ContactDeadline = Now + EffectiveContactInterval * Remaining;
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	SchedulePreparedContact(0.f);
}

void ABaseEnemyCharacter::EvaluatePreparedContact()
{
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	if (!IsCombatReady() || bStunned || !PreparedAssetLease || EffectiveContactInterval <= 0.f)
	{
		return;
	}

	if (GetWorld()->GetTimeSeconds() + UE_SMALL_NUMBER < ContactDeadline)
	{
		SchedulePreparedContact(0.f);
		return;
	}

	// 순간 무적과 일시 차폐는 제한된 주기로 다시 확인
	AActor* Target = FindNearestAttackTarget();
	if (!Target)
	{
		SchedulePreparedContact(0.15f);
		return;
	}
	float Flat = 0.f;
	float Factor = 1.f;
	StatusEffectComp->GetStatAdjustment(ECombatStatusStat::AttackPower, Flat, Factor);
	FCombatAttackSpec Spec;
	Spec.AttackInstanceId = FGuid::NewGuid();
	Spec.DamageBeforeTargetModifiers = static_cast<float>(FMath::Clamp((static_cast<double>(PreparedContactDamage) + Flat)
		* Factor, 0.0, static_cast<double>(MAX_flt)));
	Spec.DamageContext.Origin = ECombatAttackOrigin::Contact;
	Spec.DamageContext.Element = PreparedContactElement;
	Spec.DamageContext.SourceActor = this;
	Spec.DamageContext.SourceController = GetController();
	FCombatHitRequest Request = FCombatHitRequest::Issue(FCombatTargetRef::Capture(Target), Spec.AttackInstanceId);
	Request.DamageCauser = this;
	if (!FCombatHitResolver::CanReceiveHit(Request, Spec))
	{
		SchedulePreparedContact(0.15f);
		return;
	}

	// 외부 수신 콜백이 실행되기 전에 현재 수명의 공격 시계 예약
	const uint32 Life = ActivationGeneration;
	ContactDeadline = GetWorld()->GetTimeSeconds() + EffectiveContactInterval;
	const FCombatHitResult Hit = FCombatHitResolver::ResolveHit(Request, Spec);
	if (IsCombatReady() && IsActiveEnemyGeneration(Life))
	{
		if (!Hit.bAcceptedHit)
		{
			ContactDeadline = 0.0;
		}
		SchedulePreparedContact(0.15f);
	}
}
