/**
 * @file BaseWeapon.cpp
 * @brief Pet 무기의 공통 외형과 공격 효과 데이터를 초기화합니다.
 */
#include "Item/Weapon/BaseWeapon.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Data/CombatStatusEffectDataAsset.h"

#include "Subsystem/EffectSubsystem.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "UObject/PrimaryAssetId.h"

DEFINE_LOG_CATEGORY(LogBaseWeapon);

ABaseWeapon::ABaseWeapon()
{
	PrimaryActorTick.bCanEverTick = false;

	WeaponStaticMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponStaticMesh"));
	RootComponent = WeaponStaticMesh;

	// 현재는 Mesh를 소유하지만, 추후 Actor Component로 변경할 수 있기에 없는 것 처럼 설정
	WeaponStaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponStaticMesh->SetSimulatePhysics(false);
	WeaponStaticMesh->SetCollisionProfileName(TEXT("IgnoreAll"));
	WeaponStaticMesh->SetVisibility(false);
}


bool ABaseWeapon::TryInitializeWeapon(const UPetWeaponItemDataAsset& ItemData)
{
	if (IsActorBeingDestroyed() || (EffectAssetLease && EffectAssetLease->GetWeapon() != &ItemData)
		|| (!EffectAssetLease && (!ItemData.OnHitEffects.IsEmpty() || !ItemData.EventEffects.IsEmpty())))
	{
		return false;
	}
	InitializeWeapon(ItemData);
	const bool bReady = !IsActorBeingDestroyed();
	UE_LOG(LogBaseWeapon, Display, TEXT("[ABaseWeapon] [P01][TryInitializeWeapon] 공통 초기화 무기=%s DA=%s 성공=%d"),
		*GetName(), *ItemData.GetPathName(), bReady);
	return bReady;
}

bool ABaseWeapon::TryInitializePreparedWeapon(TSharedPtr<const FWeaponEffectAssetLease> Lease)
{
	const UPetWeaponItemDataAsset* Data = Lease ? Lease->GetWeapon() : nullptr;
	if (!IsValid(Data) || EffectAssetLease || IsActorBeingDestroyed())
	{
		return false;
	}

	EffectAssetLease = MoveTemp(Lease);
	WeaponCooldownState = MakeShared<FWeaponCooldownState>();
	if (!TryInitializeWeapon(*Data))
	{
		EffectAssetLease.Reset();
		WeaponCooldownState.Reset();
		return false;
	}
	UE_LOG(LogBaseWeapon, Display, TEXT("[ABaseWeapon] [P07][M01][C2] 장착 리소스 보유 무기=%s DA=%s 참조=%p"),
		*GetName(), *Data->GetPathName(), EffectAssetLease.Get());
	return true;
}

void ABaseWeapon::InitializeWeapon(const UPetWeaponItemDataAsset& ItemData)
{
	WeaponStaticMesh->SetStaticMesh(EffectAssetLease ? ItemData.WeaponStaticMesh.Get() : ItemData.WeaponStaticMesh.LoadSynchronous());
	WeaponStaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponStaticMesh->SetSimulatePhysics(false);
	WeaponStaticMesh->SetCollisionProfileName(TEXT("IgnoreAll"));
	WeaponStaticMesh->SetVisibility(false);

	WeaponType = EWeaponType::Fire;
	AttackElement = ItemData.AttackElement;
	const FGameplayTag ElementRoot = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element"));
	if (!AttackElement.IsValid() || !AttackElement.MatchesTag(ElementRoot)
		|| (AttackElement.GetTagName() != TEXT("Combat.Element.Normal")
			&& AttackElement.GetTagName() != TEXT("Combat.Element.Fire")
			&& AttackElement.GetTagName() != TEXT("Combat.Element.Water")
			&& AttackElement.GetTagName() != TEXT("Combat.Element.Ice")
			&& AttackElement.GetTagName() != TEXT("Combat.Element.Poison")
			&& AttackElement.GetTagName() != TEXT("Combat.Element.Bleed")))
	{
		AttackElement = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));
	}
	UE_LOG(LogBaseWeapon, Display, TEXT("[ABaseWeapon] [P03][InitializeWeapon] 속성 적용 무기=%s 속성=%s"),
		*GetName(), *AttackElement.ToString());

	// 장착 시 검증된 효과 정의를 값으로 보관
	ResolvedOnDamageStatusEffects.Reset();
	TSet<FGameplayTag> ResolvedTags;
	for (const FWeaponStatusApplication& Application : ItemData.OnDamageStatusEffects)
	{
		if (!Application.Effect || !Application.Effect->IsEffectSpecValid()
			|| !FMath::IsFinite(Application.Chance) || Application.Chance < 0.f || Application.Chance > 1.f)
		{
			UE_LOG(LogBaseWeapon, Warning, TEXT("[ABaseWeapon] [P05][InitializeWeapon] 무효한 명중 상태이상 설정 제외 무기=%s"), *GetName());
			continue;
		}
		const FCombatStatusEffectSpec& Spec = Application.Effect->EffectSpec;
		if (ResolvedTags.Contains(Spec.StatusTag))
		{
			UE_LOG(LogBaseWeapon, Warning, TEXT("[ABaseWeapon] [P05][InitializeWeapon] 중복 명중 상태이상 설정 제외 무기=%s 상태=%s"), *GetName(), *Spec.StatusTag.ToString());
			continue;
		}
		ResolvedTags.Add(Spec.StatusTag);
		FCombatStatusApplication& Resolved = ResolvedOnDamageStatusEffects.AddDefaulted_GetRef();
		Resolved.EffectSpec = Spec;
		Resolved.Chance = Application.Chance;
		UE_LOG(LogBaseWeapon, Display, TEXT("[ABaseWeapon] [P05][InitializeWeapon] 명중 효과 설정 무기=%s DA=%s 상태=%s 확률=%.3f"),
			*GetName(), *ItemData.GetPathName(), *Spec.StatusTag.ToString(), Application.Chance);
	}

	SpawnSoundId = ItemData.WeaponPrimaryAssetIds.SpawnSoundId;
	SpawnNiagaraId = ItemData.WeaponPrimaryAssetIds.SpawnNiagaraId;
	AttackSoundId = ItemData.WeaponPrimaryAssetIds.AttackSoundId;
	AttackNiagaraId = ItemData.WeaponPrimaryAssetIds.AttackNiagaraId;

	UE_LOG(LogBaseWeapon, Log, TEXT("ABaseWeapon::InitializeWeapon - SpawnSoundId: %s, SpawnNiagaraId: %s, AttackSoundId: %s, AttackNiagaraId: %s"),
		*SpawnSoundId.ToString(),
		*SpawnNiagaraId.ToString(),
		*AttackSoundId.ToString(),
		*AttackNiagaraId.ToString()
	);

	// 자식 클래스 데이터 설정
	OnInitalizeWeapon(ItemData);
}

void ABaseWeapon::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	check(World);
	UEffectSubsystem* EffectSubsystem = GetWorld()->GetSubsystem<UEffectSubsystem>();
	check(EffectSubsystem);

	SoundDelegate.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnSoundAtLocation);
	NiagaraDelegate.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnNiagaraAtLocation);
}

void ABaseWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 사용하던 사운드 애셋, 나이아가라 제거
	if (UWorld* World = GetWorld())
	{
		if (UEffectSubsystem* EffectSubsystem = World->GetSubsystem<UEffectSubsystem>(); EffectSubsystem && !EffectAssetLease)
		{
			// 기존 초기화 경로의 효과 해제
			EffectSubsystem->UnloadEffectAssets(SpawnSoundId);
			EffectSubsystem->UnloadEffectAssets(SpawnNiagaraId);

			EffectSubsystem->UnloadEffectAssets(AttackSoundId);
			EffectSubsystem->UnloadEffectAssets(AttackNiagaraId);
		}
	}

	EffectAssetLease.Reset();
	WeaponCooldownState.Reset();
	Super::EndPlay(EndPlayReason);
}

void ABaseWeapon::OnSpawnSoundAndNiagara(const FVector& SpawnLocation) const
{
	UWorld* World = GetWorld();
	if (!World) return;
	UEffectSubsystem* EffectSubsystem = World->GetSubsystem<UEffectSubsystem>();
	if (!EffectSubsystem) return;

	EffectSubsystem->SpawnSoundAtLocation(SpawnSoundId.PrimaryAssetName, SpawnLocation);
	EffectSubsystem->SpawnNiagaraAtLocation(SpawnNiagaraId.PrimaryAssetName, SpawnLocation);
}

void ABaseWeapon::OnAttackSoundAndNiagara(const FVector& SpawnLocation) const
{
	UWorld* World = GetWorld();
	if (!World) return;
	UEffectSubsystem* EffectSubsystem = World->GetSubsystem<UEffectSubsystem>();
	if (!EffectSubsystem) return;

	EffectSubsystem->SpawnSoundAtLocation(AttackSoundId.PrimaryAssetName, SpawnLocation);
	EffectSubsystem->SpawnNiagaraAtLocation(AttackNiagaraId.PrimaryAssetName, SpawnLocation);
}
