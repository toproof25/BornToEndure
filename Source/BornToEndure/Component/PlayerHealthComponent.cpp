/**
 * @file PlayerHealthComponent.cpp
 * @brief Player HP와 사망을 확정하고 기존 체력·사망 이벤트를 전달합니다.
 */
#include "Component/PlayerHealthComponent.h"

#include "Character/Player/PlayerCharacter.h"
#include "Combat/CombatDamageMath.h"

UPlayerHealthComponent::UPlayerHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlayerHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	CurrentHealth = MaxHealth;
}

float UPlayerHealthComponent::HealthTakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	// 기존 C++ 진입점 역시 대상의 입장 검사를 거칩니다.
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
	return Player ? Player->TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser) : 0.f;
}

FCombatHitResult UPlayerHealthComponent::CommitCombatDamage(float Amount, const FCombatDamageContext& Context)
{
	FCombatHitResult Result;
	Result.Target = Context.Target;
	Result.AttackId = Context.AttackId;
	Result.bAcceptedHit = true;

	// 무적과 생존 검사가 끝난 뒤 실제로 저장된 HP 차이를 확정합니다.
	const float Previous = CurrentHealth;
	CurrentHealth = Previous - BTECombatDamage::Calculate(Amount, 0.f, 0.0, Previous);
	Result.AppliedDamage = Previous - CurrentHealth;
	bIsDead = CurrentHealth <= 0.f;
	Result.bKilled = bIsDead;
	return Result;
}

void UPlayerHealthComponent::NotifyCombatDamage(const FCombatHitResult& Result)
{
	if (Result.AppliedDamage <= 0.f)
	{
		return;
	}

	// 체력 콜백에서 Actor가 파괴돼도 확정된 사망 통지를 잃지 않습니다.
	const FOnPlayerDeath DeathListeners = Result.bKilled ? OnPlayerDeath : FOnPlayerDeath{};
	OnPlayerHealthUpdate.Broadcast(CurrentHealth, MaxHealth);
	if (Result.bKilled)
	{
		DeathListeners.Broadcast();
	}
}

void UPlayerHealthComponent::SetInvincible(bool bInvincible)
{
	bIsInvincible = bInvincible;
	UE_LOG(LogTemp, Verbose, TEXT("[UPlayerHealthComponent] 무적 상태 변경 활성=%s"), bIsInvincible ? TEXT("true") : TEXT("false"));
}

