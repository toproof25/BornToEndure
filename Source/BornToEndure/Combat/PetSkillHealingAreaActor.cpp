/**
 * @file PetSkillHealingAreaActor.cpp
 * @brief 소유 펫의 회복 범위, 주기, 연출과 종료를 처리합니다.
 */
#include "Combat/PetSkillHealingAreaActor.h"

#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PetManagerComponent.h"
#include "Data/PetActiveSkillEffectTypes.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Subsystem/EffectSubsystem.h"
#include "Sound/SoundBase.h"

APetSkillHealingAreaActor::APetSkillHealingAreaActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("AreaRoot")));
}

bool APetSkillHealingAreaActor::InitializeArea(APetCompanionCharacter& Source, const FVector& Center,
	const FPetSkillHealingAreaEffect& Effect, TSharedPtr<const FPetActiveSkillAssetLease> AssetLease)
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || !HasAuthority() || SourcePet.IsValid() || !Source.IsPetAlive()
		|| Source.GetWorld() != World || Center.ContainsNaN() || !AssetLease || !SetActorLocation(Center))
	{
		return false;
	}

	// 고정 위치와 회복 일정 보관
	SourcePet = &Source;
	SkillAssetLease = MoveTemp(AssetLease);
	RadiusCm = Effect.RadiusCm;
	HealPerTick = Effect.HealPerTick;
	IntervalSeconds = Effect.TickIntervalSeconds;
	const double Now = World->GetTimeSeconds();
	ExpiresAt = Now + Effect.DurationSeconds;
	NextHealAt = Now + IntervalSeconds;
	GetWorldTimerManager().SetTimer(HealTimer, this, &APetSkillHealingAreaActor::ProcessHealTick, IntervalSeconds, false);

	// 장판 연출과 시전 완료 사운드
	if (!UEffectSubsystem::AreCombatCuesEnabled(World))
	{
		return true;
	}
	if (UNiagaraSystem* Niagara = Effect.Niagara.Get())
	{
		AreaFx = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Niagara, Center);
	}
	if (USoundBase* Sound = Effect.Sound.Get())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Center);
	}
	return true;
}

void APetSkillHealingAreaActor::ProcessHealTick()
{
	UWorld* World = GetWorld();
	APetCompanionCharacter* Source = SourcePet.Get();
	// 시전 펫의 추적 플레이어와 관리 목록 재확인
	const APlayerCharacter* FollowPlayer = Source ? Cast<APlayerCharacter>(Source->GetFollowPawn()) : nullptr;
	const UPetManagerComponent* Manager = IsValid(FollowPlayer) ? FollowPlayer->GetPetManagerComp() : nullptr;
	if (!World || World->bIsTearingDown || !Source || !Source->IsPetAlive()
		|| !IsValid(Manager) || !Manager->GetPetList().Contains(Source))
	{
		StopArea();
		return;
	}

	// 회복 콜백이 펫 목록을 변경할 수 있으므로 대상은 약한 참조로 고정
	const double Now = World->GetTimeSeconds();
	if (NextHealAt <= ExpiresAt && Now < ExpiresAt + IntervalSeconds)
	{
		TArray<TWeakObjectPtr<APetCompanionCharacter>> Targets;
		const FVector Center = GetActorLocation();
		const double RadiusSquared = FMath::Square(static_cast<double>(RadiusCm));
		for (APetCompanionCharacter* Pet : Manager->GetPetList())
		{
			if (IsValid(Pet) && Pet->IsPetAlive() && FVector::DistSquared(Center, Pet->GetActorLocation()) <= RadiusSquared)
			{
				Targets.Add(Pet);
			}
		}
		for (const TWeakObjectPtr<APetCompanionCharacter>& Target : Targets)
		{
			if (IsActorBeingDestroyed())
			{
				return;
			}
			APetCompanionCharacter* Pet = Target.Get();
			if (Pet && !Pet->IsActorBeingDestroyed() && Pet->IsPetAlive()
				&& Pet->GetFollowPawn() == FollowPlayer && Manager->GetPetList().Contains(Pet)
				&& FVector::DistSquared(Center, Pet->GetActorLocation()) <= RadiusSquared)
			{
				Pet->Heal(HealPerTick);
			}
		}
	}
	if (IsActorBeingDestroyed())
	{
		return;
	}

	// 지연된 주기는 한 번만 처리하고 만료 시간을 넘기지 않음
	if (Now >= ExpiresAt)
	{
		StopArea();
		return;
	}
	const double Elapsed = FMath::Max(0.0, Now - NextHealAt);
	NextHealAt += (1.0 + FMath::FloorToDouble(Elapsed / IntervalSeconds)) * IntervalSeconds;
	const float Delay = static_cast<float>(FMath::Max(UE_SMALL_NUMBER, FMath::Min(NextHealAt, ExpiresAt) - Now));
	GetWorldTimerManager().SetTimer(HealTimer, this, &APetSkillHealingAreaActor::ProcessHealTick, Delay, false);
}

void APetSkillHealingAreaActor::StopArea()
{
	Destroy();
}

void APetSkillHealingAreaActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(HealTimer);
	if (IsValid(AreaFx))
	{
		AreaFx->DestroyComponent();
	}
	SkillAssetLease.Reset();
	Super::EndPlay(EndPlayReason);
}
