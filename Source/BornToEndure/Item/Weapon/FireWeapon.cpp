/**
 * @file FireWeapon.cpp
 * @brief Pet의 발사체 무기 데이터와 공유 발사체 풀 등록 수명을 관리합니다.
 */
#include "Item/Weapon/FireWeapon.h"

#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Data/CombatTypes.h"

#include "Item/Projectile/BaseProjectile.h"
#include "Subsystem/ObjectPoolSubsystem.h"

void AFireWeapon::OnAttack(const FPetAttackInfo& AtkInfo, const FVector& TargetLocation)
{
	const FCombatAttackSpec& AttackSpec = AtkInfo.AttackSpec;
	UE_LOG(LogBaseWeapon, Log, TEXT("[AFireWeapon] [P07][M01] 발사 요청 루트=%s 피해=%.2f 치명타=%d 배율=%.2f"),
		*AttackSpec.RootAttackId.ToString(), AttackSpec.DamageBeforeTargetModifiers, AtkInfo.bIsCritical, AtkInfo.CriticalMultiplier);

	UWorld* World = GetWorld();
	if (!World) return;
	UObjectPoolSubsystem* PoolSubsystem = World->GetSubsystem<UObjectPoolSubsystem>();
	if (!PoolSubsystem) return;

	AActor* Projetile = PoolSubsystem->RequestPoolActor(ProjectileClass);
	if (!Projetile) return;
	ABaseProjectile* AttackProjectile = Cast<ABaseProjectile>(Projetile);
	if (!AttackProjectile)
	{
		PoolSubsystem->ReturnPoolActor(Projetile);
		return;
	}

	// 발사 위치와 발사 방향
	const FVector Origin = GetActorLocation();
	const FVector Direction = (TargetLocation - Origin).GetSafeNormal();

	// 발사체에 대한 소유자와 주체자 초기화
	AttackProjectile->SetOwner(GetOwner());
	AttackProjectile->SetInstigator(Cast<APawn>(GetOwner()));
	AttackProjectile->SetActorLocationAndRotation(Origin, Direction.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
	AttackProjectile->SetActorScale3D(FVector(ProjectileData.ProjectileSize));
	AttackProjectile->ApplyPresentationOverrides(ProjectilePresentation);
	if (!AttackProjectile->TryFireProjectile(ProjectileData, AtkInfo, Direction))
	{
		PoolSubsystem->ReturnPoolActor(AttackProjectile);
		UE_LOG(LogBaseWeapon, Warning, TEXT("[AFireWeapon] [P07][M01] 발사 실패 후보 반환 루트=%s"), *AttackSpec.RootAttackId.ToString());
		return;
	}

	OnAttackSoundAndNiagara(GetActorLocation());
}


bool AFireWeapon::TryInitializeWeapon(const UPetWeaponItemDataAsset& ItemData)
{
	const UPetFireWeaponItemDataAsset* FireData = Cast<UPetFireWeaponItemDataAsset>(&ItemData);
	if (!FireData || !FireData->ProjectileClass || FireData->ProjectileClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogBaseWeapon, Warning, TEXT("[AFireWeapon] [P01][TryInitializeWeapon] 검증 실패 무기=%s DA=%s"),
			*GetName(), *ItemData.GetPathName());
		return false;
	}
	const bool bReady = Super::TryInitializeWeapon(ItemData) && RegisteredProjectileClass == FireData->ProjectileClass;
	UE_LOG(LogBaseWeapon, Display, TEXT("[AFireWeapon] [P01][TryInitializeWeapon] 발사체 준비 무기=%s 클래스=%s 성공=%d"),
		*GetName(), *GetNameSafe(RegisteredProjectileClass.Get()), bReady);
	return bReady;
}

void AFireWeapon::BeginPlay()
{
	Super::BeginPlay();
}

void AFireWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseProjectilePool();
	Super::EndPlay(EndPlayReason);
}


void AFireWeapon::OnInitalizeWeapon(const UPetWeaponItemDataAsset& ItemData)
{
	const UPetFireWeaponItemDataAsset* FireData = Cast<UPetFireWeaponItemDataAsset>(&ItemData);
	if (!FireData || !FireData->ProjectileClass || FireData->ProjectileClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogBaseWeapon, Warning, TEXT("[AFireWeapon] [P01][OnInitalizeWeapon] 데이터 거부 무기=%s"), *GetName());
		return;
	}
	SetProjectileClass(FireData->ProjectileClass);
	UpdateProjectileData(FireData->ProjectileData);
	ProjectilePresentation = FireData->ProjectilePresentation;
}


void AFireWeapon::SetProjectileClass(TSubclassOf<ABaseProjectile> InProjectileClass)
{
	if (RegisteredProjectileClass && RegisteredProjectileClass != InProjectileClass)
	{
		ReleaseProjectilePool();
	}
	ProjectileClass = InProjectileClass;
	InitializeProjectilePool();
}


void AFireWeapon::UpdateProjectileData(const FProjectileData& InProjectileData)
{
	ProjectileData = InProjectileData;
}

bool AFireWeapon::InitializeProjectilePool()
{
	if (RegisteredProjectileClass == ProjectileClass && RegisteredProjectileClass)
	{
		UE_LOG(LogBaseWeapon, Display, TEXT("[AFireWeapon] [P01][InitializeProjectilePool] 기존 등록 재사용 무기=%s 클래스=%s"),
			*GetName(), *GetNameSafe(RegisteredProjectileClass.Get()));
		return true;
	}
	UWorld* World = GetWorld();
	UObjectPoolSubsystem* Pool = World ? World->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
	if (!Pool || !ProjectileClass || ProjectileClass->HasAnyClassFlags(CLASS_Abstract))
	{
		return false;
	}

	const int32 Before = Pool->GetPoolUseCount(ProjectileClass);
	Pool->InitializePoolForClass(ProjectileClass, 20);
	RegisteredProjectileClass = ProjectileClass;
	int32 Total = 0;
	int32 Active = 0;
	int32 Inactive = 0;
	Pool->GetPoolStats(ProjectileClass, Total, Active, Inactive);
	if (Total == 0)
	{
		ReleaseProjectilePool();
		UE_LOG(LogBaseWeapon, Warning, TEXT("[AFireWeapon] [P01][InitializeProjectilePool] 빈 풀 등록 회수 무기=%s"), *GetName());
		return false;
	}
	UE_LOG(LogBaseWeapon, Display, TEXT("[AFireWeapon] [P01][InitializeProjectilePool] 풀 등록 무기=%s 클래스=%s 참조=%d→%d Actor=%d"),
		*GetName(), *GetNameSafe(RegisteredProjectileClass.Get()), Before, Pool->GetPoolUseCount(RegisteredProjectileClass), Total);
	return true;
}

void AFireWeapon::ReleaseProjectilePool()
{
	if (!RegisteredProjectileClass)
	{
		return;
	}
	const TSubclassOf<ABaseProjectile> ClassToRelease = RegisteredProjectileClass;
	RegisteredProjectileClass = nullptr;
	UWorld* World = GetWorld();
	UObjectPoolSubsystem* Pool = World ? World->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
	if (!Pool)
	{
		UE_LOG(LogBaseWeapon, Display, TEXT("[AFireWeapon] [P01][ReleaseProjectilePool] 월드 종료로 풀 접근 생략 무기=%s 클래스=%s"),
			*GetName(), *GetNameSafe(ClassToRelease.Get()));
		return;
	}

	const int32 Before = Pool->GetPoolUseCount(ClassToRelease);
	Pool->RemovePoolActor(ClassToRelease);
	int32 Total = 0;
	int32 Active = 0;
	int32 Inactive = 0;
	Pool->GetPoolStats(ClassToRelease, Total, Active, Inactive);
	UE_LOG(LogBaseWeapon, Display, TEXT("[AFireWeapon] [P01][ReleaseProjectilePool] 풀 해제 무기=%s 클래스=%s 참조=%d→%d Actor잔류=%d 활성=%d 대기=%d"),
		*GetName(), *GetNameSafe(ClassToRelease.Get()), Before, Pool->GetPoolUseCount(ClassToRelease), Total, Active, Inactive);
}
