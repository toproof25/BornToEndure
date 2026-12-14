/**
 * @file EnemyGoldPickup.cpp
 * @brief 플레이어 수집과 만료를 동일한 보너스 청구로 처리합니다.
 */
#include "Actors/EnemyGoldPickup.h"

#include "Character/Player/PlayerCharacter.h"
#include "Component/PlayerExperienceComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "TimerManager.h"

AEnemyGoldPickup::AEnemyGoldPickup()
{
	PrimaryActorTick.bCanEverTick = false;
	PickupRange = CreateDefaultSubobject<USphereComponent>(TEXT("PickupRange"));
	SetRootComponent(PickupRange);
	PickupRange->InitSphereRadius(75.f);
	PickupRange->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupRange->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupRange->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	PickupRange->OnComponentBeginOverlap.AddDynamic(this, &AEnemyGoldPickup::OnPickupOverlap);
	CoinMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoinMesh"));
	CoinMesh->SetupAttachment(PickupRange);
	CoinMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorEnableCollision(false);
}

void AEnemyGoldPickup::ActivateActor_Implementation()
{
	++Generation;
	SetActorHiddenInGame(false);
}

void AEnemyGoldPickup::DeactivateActor_Implementation()
{
	++Generation;
	SpawnSequence = 0;
	RunId.Invalidate();
	Experience.Reset();
	GetWorldTimerManager().ClearTimer(Expiry);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	CoinMesh->SetStaticMesh(nullptr);
}

void AEnemyGoldPickup::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(Expiry);
	Super::EndPlay(Reason);
}

void AEnemyGoldPickup::Open(UPlayerExperienceComponent& Recipient, const FGuid& Run, uint64 Sequence,
	const FVector& Location, UStaticMesh* Mesh, float Lifetime)
{
	Experience = &Recipient;
	RunId = Run;
	SpawnSequence = Sequence;
	CoinMesh->SetStaticMesh(Mesh);
	SetActorLocation(Location);
	GetWorldTimerManager().SetTimer(Expiry, this, &AEnemyGoldPickup::Claim, Lifetime, false);
	SetActorEnableCollision(true);
}

void AEnemyGoldPickup::OnPickupOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	const APlayerCharacter* Player = Cast<APlayerCharacter>(Other);
	const UPlayerExperienceComponent* Recipient = Experience.Get();
	if (Player && Recipient && Player->GetPlayerState() == Recipient->GetOwner())
	{
		Claim();
	}
}

void AEnemyGoldPickup::Claim()
{
	if (!HasAuthority() || SpawnSequence == 0)
	{
		return;
	}

	// 사용자 콜백이나 만료가 다시 들어오기 전에 이번 수집을 닫음
	const uint32 Life = Generation;
	const uint64 Sequence = SpawnSequence;
	SpawnSequence = 0;
	const FGuid Run = RunId;
	GetWorldTimerManager().ClearTimer(Expiry);
	SetActorEnableCollision(false);
	if (UPlayerExperienceComponent* Recipient = Experience.Get())
	{
		Recipient->TryClaimEnemyBonus(Run, Sequence);
	}
	if (IsValid(this) && !IsActorBeingDestroyed() && Generation == Life)
	{
		if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
		{
			Pool->ReturnPoolActor(this);
		}
	}
}
