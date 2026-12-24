/**
 * @file WeaponAreaActor.cpp
 * @brief 장판의 틱 공격을 예약하고 풀 반환이나 월드 종료 시 슬롯과 리소스를 정리합니다.
 */
#include "Combat/WeaponAreaActor.h"

#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Components/AudioComponent.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Subsystem/EffectSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystem/WeaponAreaSubsystem.h"
#include "TimerManager.h"

AWeaponAreaActor::AWeaponAreaActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);

	// 피해 중심 좌표와 연출 오프셋·스케일을 분리하기 위해 전용 루트 사용
	USceneComponent* AreaRoot = CreateDefaultSubobject<USceneComponent>(TEXT("AreaRoot"));
	SetRootComponent(AreaRoot);

	AreaFx = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AreaFx"));
	AreaFx->SetAutoActivate(false);
	AreaFx->SetupAttachment(AreaRoot);

	AreaAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("AreaAudio"));
	AreaAudio->SetAutoActivate(false);
	AreaAudio->SetupAttachment(AreaRoot);
}

void AWeaponAreaActor::ActivateActor_Implementation()
{
	if (++ActivationGeneration == 0)
	{
		++ActivationGeneration;
	}
	SetActorHiddenInGame(false);
}

bool AWeaponAreaActor::InitializeArea(FGuid AreaId, const FVector& Center, const UAreaWeaponEffectDataAsset& Area,
	const FCombatAttackSpec& Snapshot, TSharedPtr<const FWeaponEffectAssetLease> InAssetLease)
{
	// 풀 획득과 장착 준비 상태 확인
	UWorld* World = GetWorld();
	const FPresentationCue AreaCue = Area.ResolveAreaCue();
	const double Damage = static_cast<double>(Snapshot.DamageBeforeTargetModifiers) * Area.DamageMultiplier;
	if (!World || World->bIsTearingDown || IsHidden() || AreaInstanceId.IsValid() || !AreaId.IsValid()
		|| !Area.HasValidParameters() || Center.ContainsNaN() || (!InAssetLease && !Snapshot.ActiveSkillAssetLease)
		|| Snapshot.EffectDepth < 0 || Snapshot.EffectDepth >= FCombatCascadeLimits::SupportedDepth || !FMath::IsFinite(Damage)
		|| Damage > MAX_flt || static_cast<float>(Damage) <= 0.f || !SetActorLocation(Center))
	{
		return false;
	}

	// 스냅샷·Lease·게임 시간 초기화
	AreaInstanceId = AreaId;
	DeliveryLifetime = MakeShared<FCombatDeliveryLifetime>();
	AreaDefinition = &Area;
	AttackSnapshot = FWeaponEffectExecutor::MakeChildSpec(Snapshot, Snapshot.DamageContext, Area,
		static_cast<float>(Damage), ECombatAttackOrigin::AreaTick);
	if (!AttackSnapshot.Continuation)
	{
		FRootAttackRuntimeState DirectAreaRoot(AreaId, 0, FCombatCascadeLimits{});
		AttackSnapshot.Continuation = DirectAreaRoot.ReserveDelayedEmitter(*World);
	}
	AssetLease = MoveTemp(InAssetLease);
	SpawnWorldTime = World->GetTimeSeconds();
	ExpireAt = SpawnWorldTime + Area.DurationSeconds;
	MaxTicks = FMath::RoundToInt32(static_cast<double>(Area.DurationSeconds) / Area.TickIntervalSeconds);

	// 연출 및 첫 공격 예약
	const uint32 Generation = ActivationGeneration;
	if (UEffectSubsystem::AreCombatCuesEnabled(World))
	{
		UEffectSubsystem::ApplyCueToComponents(AreaCue, AreaFx, AreaAudio, true);
		if (AreaFx && IsValid(AreaFx->GetAsset()))
		{
			AreaFx->Activate(true);
		}
		if (AreaAudio && IsValid(AreaAudio->Sound) && AreaCue.GetSafeVolumeMultiplier() > 0.f)
		{
			AreaAudio->Play();
		}
	}
	if (AreaInstanceId != AreaId || ActivationGeneration != Generation)
	{
		return false;
	}
	World->GetTimerManager().SetTimer(AttackTimerHandle,
		FTimerDelegate::CreateUObject(this, &AWeaponAreaActor::ProcessAttackTick, Generation),
		Area.TickIntervalSeconds, false);
	return true;
}

void AWeaponAreaActor::ProcessAttackTick(uint32 ExpectedGeneration)
{
	// 풀 재사용 또는 월드 종료로 무효화된 콜백 제외
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || !AreaDefinition || !AreaInstanceId.IsValid()
		|| ExpectedGeneration != ActivationGeneration)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const double Interval = AreaDefinition->TickIntervalSeconds;
	UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
	if (Now >= ExpireAt + Interval || (Now > ExpireAt && AttackTickIndex < MaxTicks - 1))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[AWeaponAreaActor] [P07][M03][B1] 지연으로 장판 종료 ID=%s 틱=%d"),
			*AreaInstanceId.ToString(), AttackTickIndex);
		Pool->ReturnPoolActor(this);
		return;
	}

	// 지연된 틱은 건너뛰고 현재 시각에 해당하는 공격만 처리
	const int32 DueTick = static_cast<int32>(FMath::Min<double>(MaxTicks, FMath::FloorToDouble((Now - SpawnWorldTime) / Interval)));
	if (DueTick > AttackTickIndex)
	{
		AttackTickIndex = DueTick;
		// 피격 콜백에서 이 Actor를 회수하더라도 현재 호출 동안 효과 애셋 유지
		const TSharedPtr<const FWeaponEffectAssetLease> TickLease = AssetLease;
		FAreaTickResult Result = FWeaponEffectExecutor::ExecuteAreaTick(*World, *this, GetActorLocation(), *AreaDefinition,
			AttackSnapshot, TickLease);
		if (ExpectedGeneration != ActivationGeneration || !AreaInstanceId.IsValid())
		{
			return;
		}
		LastTickResult = MoveTemp(Result);
	}

	if (AttackTickIndex == MaxTicks)
	{
		Pool->ReturnPoolActor(this);
		return;
	}

	const double NextTickAt = SpawnWorldTime + (static_cast<double>(AttackTickIndex) + 1.0) * Interval;
	World->GetTimerManager().SetTimer(AttackTimerHandle,
		FTimerDelegate::CreateUObject(this, &AWeaponAreaActor::ProcessAttackTick, ExpectedGeneration),
		static_cast<float>(FMath::Max(NextTickAt - Now, static_cast<double>(UE_SMALL_NUMBER))), false);
}

void AWeaponAreaActor::DeactivateActor_Implementation()
{
	ResetArea();
	SetActorHiddenInGame(true);
}

void AWeaponAreaActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetArea();
	Super::EndPlay(EndPlayReason);
}

void AWeaponAreaActor::ResetArea()
{
	// 콜백 무효화 후 타이머와 월드 슬롯 회수
	const FGuid PreviousAreaId = AreaInstanceId;
	AreaInstanceId.Invalidate();
	DeliveryLifetime.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackTimerHandle);
		if (UWeaponAreaSubsystem* Areas = World->GetSubsystem<UWeaponAreaSubsystem>())
		{
			Areas->ReleaseArea(PreviousAreaId, ActivationGeneration);
		}
	}

	// 연출 종료 후 스냅샷과 리소스·컴포넌트 보정값 초기화
	if (AreaFx)
	{
		if (AreaFx->GetAsset())
		{
			AreaFx->DeactivateImmediate();
			AreaFx->SetAsset(nullptr);
		}
		AreaFx->SetRelativeLocation(FVector::ZeroVector);
		AreaFx->SetRelativeScale3D(FVector::OneVector);
	}
	if (AreaAudio)
	{
		AreaAudio->Stop();
		AreaAudio->SetSound(nullptr);
		AreaAudio->SetVolumeMultiplier(1.0f);
		AreaAudio->SetPitchMultiplier(1.0f);
	}
	AreaDefinition = nullptr;
	AttackSnapshot = FCombatAttackSpec{};
	AssetLease.Reset();
	LastTickResult = FAreaTickResult{};
	AttackTickIndex = 0;
	MaxTicks = 0;
	SpawnWorldTime = 0.0;
	ExpireAt = 0.0;
}

void AWeaponAreaActor::GetDebugState(FWeaponAreaDebugState& OutState) const
{
	OutState.AreaInstanceId = AreaInstanceId;
	OutState.AttackTickIndex = AttackTickIndex;
	OutState.RemainingSeconds = FMath::Max(0.0, ExpireAt - GetWorld()->GetTimeSeconds());
	OutState.LastTickResult = LastTickResult;
}
