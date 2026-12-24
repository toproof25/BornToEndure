/**
 * @file GameplayCycleFoundationTests.cpp
 * @brief C01~C03 1사이클 자동 시작·안내 배너·경험치 커브·혼합 풀·선택적 FX 풀 복구 계약을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/CurveTable.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundWave.h"
#include "BrainComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponAreaActor.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/CombatTypes.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/EnemyDataAsset.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetActiveSkillEffectTypes.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PresentationCueTypes.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Item/Projectile/BulletProjectile.h"
#include "PlayerState/CombatPlayerState.h"
#include "Subsystem/EffectSubsystem.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"
#include <limits>

namespace
{
struct FGameplayCycleTestWorld
{
	UGameInstance* GameInstance = nullptr;
	UWorld* World = nullptr;
	FWorldContext* WorldContext = nullptr;

	FGameplayCycleTestWorld()
	{
		GameInstance = NewObject<UGameInstance>(GEngine);
		GameInstance->AddToRoot();
		GameInstance->InitializeStandalone();

		World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("GameplayCycleTestWorld"));
		World->SetGameInstance(GameInstance);
		WorldContext = &GEngine->CreateNewWorldContext(EWorldType::Game);
		WorldContext->SetCurrentWorld(World);
		WorldContext->OwningGameInstance = GameInstance;
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		if (AWorldSettings* Settings = World->GetWorldSettings())
		{
			Settings->NotifyBeginPlay();
		}
	}

	~FGameplayCycleTestWorld()
	{
		if (World)
		{
			if (World->HasBegunPlay())
			{
				World->EndPlay(EEndPlayReason::Destroyed);
			}
			World->DestroyWorld(false);
		}
		if (WorldContext && GEngine)
		{
			GEngine->DestroyWorldContext(World);
		}
		if (GameInstance)
		{
			GameInstance->Shutdown();
			GameInstance->RemoveFromRoot();
		}
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleAutoStartAnnouncementTest, "BornToEndure.GameplayCycle.C01.AutoStartAndAnnouncement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleAutoStartAnnouncementTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;

	// 기본값(bAutoStartGameOnBeginPlay=false)은 시작 대기 상태 유지
	ABornToEndureGameModeBase* ManualMode = Env.World->SpawnActor<ABornToEndureGameModeBase>();
	TestNotNull(TEXT("수동 GameMode 생성"), ManualMode);
	if (!ManualMode)
	{
		return false;
	}
	TestEqual(TEXT("기본 상태는 시작 대기"), ManualMode->GetGameState(), EGameState::WatingToStart);
	TestFalse(TEXT("기본값은 자동 시작 카운트다운 비활성"), ManualMode->IsPreStartCountdownActive());
	ManualMode->Destroy();

	// 자동 시작 활성화 시 지연 후 Playing 전환 및 GameStart 안내 방송 검증
	ABornToEndureGameModeBase* AutoMode = Env.World->SpawnActorDeferred<ABornToEndureGameModeBase>(
		ABornToEndureGameModeBase::StaticClass(), FTransform::Identity);
	TestNotNull(TEXT("자동 시작 GameMode 생성"), AutoMode);
	if (!AutoMode)
	{
		return false;
	}
	AutoMode->ConfigureAutoStartForTest(true, 0.2f);
	TArray<EGameAnnouncementKind> ReceivedKinds;
	AutoMode->OnGameAnnouncement.AddLambda([&ReceivedKinds](const FGameAnnouncementData& Data)
	{
		ReceivedKinds.Add(Data.Kind);
	});
	AutoMode->FinishSpawning(FTransform::Identity);

	TestTrue(TEXT("자동 시작 카운트다운 활성"), AutoMode->IsPreStartCountdownActive());
	TestEqual(TEXT("카운트다운 중에는 시작 대기"), AutoMode->GetGameState(), EGameState::WatingToStart);

	// Pending -> Active 승격 및 0.2초 경과를 프레임 카운터와 함께 진행시켜 자동 시작 확인
	uint64 TestFrame = GFrameCounter;
	for (int32 Step = 0; Step < 5; ++Step)
	{
		TGuardValue<uint64> FrameGuard(GFrameCounter, ++TestFrame);
		Env.World->Tick(LEVELTICK_All, 0.1f);
	}
	TestEqual(TEXT("지연 경과 후 Playing 전환"), AutoMode->GetGameState(), EGameState::Playing);
	TestTrue(TEXT("GameStart 안내 방송 수신"), ReceivedKinds.Contains(EGameAnnouncementKind::GameStart));

	// 공용 이벤트 안내(상점·보스 등) 방송 확인
	FGameAnnouncementData BossNotice;
	BossNotice.Title = FText::FromString(TEXT("보스 출현"));
	BossNotice.Kind = EGameAnnouncementKind::BossWarning;
	AutoMode->BroadcastAnnouncement(BossNotice);
	TestTrue(TEXT("BossWarning 안내 방송 수신"), ReceivedKinds.Contains(EGameAnnouncementKind::BossWarning));

	AutoMode->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleExpCurveTest, "BornToEndure.GameplayCycle.C01.ExpCurveAndFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleExpCurveTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;

	ACombatPlayerState* PlayerState = Env.World->SpawnActor<ACombatPlayerState>();
	TestNotNull(TEXT("PlayerState 생성"), PlayerState);
	UPlayerExperienceComponent* ExpComp = PlayerState ? PlayerState->GetPlayerExperienceComponent() : nullptr;
	TestNotNull(TEXT("PlayerExperienceComponent 존재"), ExpComp);
	if (!ExpComp)
	{
		return false;
	}

	// 커브 미지정 시 기존 기본값 6000 유지
	TestEqual(TEXT("커브 미지정 시 기본 임계치"), ExpComp->GetMaxExpForLevelUpFloat(), 6000.f);
	TestFalse(TEXT("커브 미지정 상태"), ExpComp->HasLevelExpCurve());

	// 레벨별 상승 커브 테이블 구성 (Lv1=20, Lv2=40, Lv3=80)
	UCurveTable* CurveTable = NewObject<UCurveTable>(GetTransientPackage());
	FSimpleCurve& Curve = CurveTable->AddSimpleCurve(TEXT("RequiredExp"));
	Curve.AddKey(1.f, 20.f);
	Curve.AddKey(2.f, 40.f);
	Curve.AddKey(3.f, 80.f);

	TestTrue(TEXT("커브 적용 성공"), ExpComp->SetLevelExpCurve(CurveTable, TEXT("RequiredExp")));
	TestEqual(TEXT("레벨 1 필요 EXP"), ExpComp->GetMaxExpForLevelUpFloat(), 20.f);

	// 25 EXP 획득 -> 레벨 2, 잔여 5, 다음 임계치 40
	FEnemyRewardPayload Reward1;
	Reward1.ExpReward = 25.f;
	Reward1.GoldReward = 10;
	ExpComp->OnEnemyKilledHandler(Reward1);
	TestEqual(TEXT("레벨 2 도달"), ExpComp->GetCurrentLevel(), 2);
	TestEqual(TEXT("레벨 2 잔여 EXP"), ExpComp->GetCurrentEXP(), 5.f);
	TestEqual(TEXT("레벨 2 필요 EXP 갱신"), ExpComp->GetMaxExpForLevelUpFloat(), 40.f);

	// 40 EXP 추가 획득 -> 레벨 3, 잔여 5, 다음 임계치 80
	FEnemyRewardPayload Reward2;
	Reward2.ExpReward = 40.f;
	Reward2.GoldReward = 10;
	ExpComp->OnEnemyKilledHandler(Reward2);
	TestEqual(TEXT("레벨 3 도달"), ExpComp->GetCurrentLevel(), 3);
	TestEqual(TEXT("레벨 3 잔여 EXP"), ExpComp->GetCurrentEXP(), 5.f);
	TestEqual(TEXT("레벨 3 필요 EXP 갱신"), ExpComp->GetMaxExpForLevelUpFloat(), 80.f);

	// 잘못된 커브 행 지정 시 기본값으로 안전 폴백
	ExpComp->SetLevelExpCurve(CurveTable, TEXT("InvalidRow"));
	TestEqual(TEXT("잘못된 행 폴백"), ExpComp->GetMaxExpForLevelUpFloat(), 6000.f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleMixedPoolTest, "BornToEndure.GameplayCycle.C02.MixedPoolAndStatFilter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleMixedPoolTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;
	UItemPoolSubsystem* Pool = Env.GameInstance->GetSubsystem<UItemPoolSubsystem>();
	TestNotNull(TEXT("ItemPoolSubsystem 존재"), Pool);
	if (!Pool)
	{
		return false;
	}

	// 스탯 테이블: 일반 2종 + 음수가격 1종 + 디버그전용 1종
	UDataTable* StatTable = NewObject<UDataTable>(GetTransientPackage());
	StatTable->RowStruct = FStatItemDataRow::StaticStruct();
	auto AddStatRow = [StatTable](FName Id, int32 Cost, bool bDebugOnly)
	{
		FStatItemDataRow Row;
		Row.ItemID = Id;
		Row.ItemType = EItemType::Stat;
		Row.ItemCost = Cost;
		Row.bDebugOnly = bDebugOnly;
		StatTable->AddRow(Id, Row);
	};
	AddStatRow(TEXT("Stat_A"), 15, false);
	AddStatRow(TEXT("Stat_B"), 25, false);
	AddStatRow(TEXT("Stat_Negative"), -5, false);
	AddStatRow(TEXT("Stat_Debug"), 10, true);

	// 무기 테이블: 일반 1종 + 디버그전용 1종
	UDataTable* WeaponTable = NewObject<UDataTable>(GetTransientPackage());
	WeaponTable->RowStruct = FWeaponItemDataRow::StaticStruct();
	auto AddWeaponRow = [WeaponTable](FName Id, int32 Cost, bool bDebugOnly)
	{
		FWeaponItemDataRow Row;
		Row.ItemID = Id;
		Row.ItemType = EItemType::Weapon;
		Row.ItemCost = Cost;
		Row.bDebugOnly = bDebugOnly;
		WeaponTable->AddRow(Id, Row);
	};
	AddWeaponRow(TEXT("Weapon_A"), 20, false);
	AddWeaponRow(TEXT("Weapon_Debug"), 20, true);

	// 재초기화 시 중복 누적 방지 및 bDebugOnly 필터 확인
	Pool->InitializeItemPoolSubsystem(StatTable, 0);
	Pool->InitializeItemPoolSubsystem(StatTable, 0);
	Pool->InitializeItemPoolSubsystem(WeaponTable, 1);

	TestEqual(TEXT("재초기화 후 스탯 후보 수(디버그 제외)"), Pool->StatItemDataList.Num(), 3);
	TestNotNull(TEXT("디버그 스탯 행도 직접 조회 가능"), Pool->GetStatItemDataRowByID(TEXT("Stat_Debug")));

	// 통합 추첨: 스탯 3 + 무기 1 = 4, 중복 없음, 디버그 행 제외
	const TArray<FItemDataHandle> Mixed = Pool->GetRandomItemData(10);
	TestEqual(TEXT("혼합 추첨 개수"), Mixed.Num(), 4);
	bool bHasStat = false;
	bool bHasWeapon = false;
	bool bHasDebug = false;
	for (const FItemDataHandle& Handle : Mixed)
	{
		bHasStat |= (Handle.ItemType == EItemType::Stat);
		bHasWeapon |= (Handle.ItemType == EItemType::Weapon);
		bHasDebug |= (Handle.ItemRowName == TEXT("Stat_Debug") || Handle.ItemRowName == TEXT("Weapon_Debug"));
	}
	TestTrue(TEXT("혼합 추첨에 스탯 포함"), bHasStat);
	TestTrue(TEXT("혼합 추첨에 무기 포함"), bHasWeapon);
	TestFalse(TEXT("혼합 추첨에서 디버그 행 제외"), bHasDebug);

	// 상점 추첨: 음수 가격 행 추가 제외 (스탯 2 + 무기 1 = 3)
	const TArray<FItemDataHandle> StoreOffers = Pool->GetRandomStoreItemData(10);
	TestEqual(TEXT("상점 추첨 개수(음수 가격 제외)"), StoreOffers.Num(), 3);
	const bool bHasNegative = StoreOffers.ContainsByPredicate([](const FItemDataHandle& Handle)
	{
		return Handle.ItemRowName == TEXT("Stat_Negative");
	});
	TestFalse(TEXT("상점 추첨에서 음수 가격 제외"), bHasNegative);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleOptionalFXTest, "BornToEndure.GameplayCycle.C03.OptionalFXAndProjectilePoolReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleOptionalFXTest::RunTest(const FString& Parameters)
{
	// 신규 선택적 FX 필드가 모두 비어 있는 스킬 DA 검증 통과 확인
	UPetActiveSkillDataAsset* Skill = NewObject<UPetActiveSkillDataAsset>(GetTransientPackage());
	Skill->SkillId = TEXT("Skill_OptionalFX_Test");
	Skill->Target = EPetActiveSkillTarget::Self;
	Skill->CooldownSeconds = 5.f;
	FPetSkillAreaDamageEffect AreaEffect;
	AreaEffect.RadiusCm = 250.f;
	AreaEffect.Damage = 50.f;
	Skill->Effects.Add(FInstancedStruct::Make(AreaEffect));
	TArray<FString> Errors;
	TestTrue(TEXT("FX 미지정 스킬 DA 검증 통과"), Skill->ValidateDefinition(Errors));
	TestEqual(TEXT("오류 없음"), Errors.Num(), 0);

	// 발사체 DA 메시 오버라이드 적용 후 풀 반환 시 기본 메시 복구 검증
	FGameplayCycleTestWorld Env;
	UStaticMesh* DefaultMesh = NewObject<UStaticMesh>(GetTransientPackage());
	UStaticMesh* OverrideMesh = NewObject<UStaticMesh>(GetTransientPackage());
	ABulletProjectile* Projectile = Env.World->SpawnActorDeferred<ABulletProjectile>(
		ABulletProjectile::StaticClass(), FTransform::Identity);
	TestNotNull(TEXT("테스트 발사체 생성"), Projectile);
	if (!Projectile || !Projectile->ProjectileMesh)
	{
		return false;
	}
	Projectile->ProjectileMesh->SetStaticMesh(DefaultMesh);
	Projectile->FinishSpawning(FTransform::Identity);

	// BeginPlay 스냅샷 이후 메시·비행 큐(오프셋/스케일/음량/피치) 오버라이드 적용
	UNiagaraComponent* NiagaraComp = Projectile->FindComponentByClass<UNiagaraComponent>();
	UAudioComponent* AudioComp = Projectile->FindComponentByClass<UAudioComponent>();
	if (!TestNotNull(TEXT("발사체 NiagaraComp"), NiagaraComp) || !TestNotNull(TEXT("발사체 AudioComp"), AudioComp))
	{
		return false;
	}
	UNiagaraSystem* OverrideNiagara = NewObject<UNiagaraSystem>(GetTransientPackage());
	USoundWave* OverrideSound = NewObject<USoundWave>(GetTransientPackage());
	const FVector DefaultNiagaraLoc = NiagaraComp->GetRelativeLocation();
	const FVector DefaultNiagaraScale = NiagaraComp->GetRelativeScale3D();
	const float DefaultVolume = AudioComp->VolumeMultiplier;
	const float DefaultPitch = AudioComp->PitchMultiplier;

	FProjectilePresentationOverrides Overrides;
	Overrides.MeshOverride = OverrideMesh;
	Overrides.TravelCueOverride.Niagara = OverrideNiagara;
	Overrides.TravelCueOverride.Sound = OverrideSound;
	Overrides.TravelCueOverride.LocationOffset = FVector(12.f, -8.f, 24.f);
	Overrides.TravelCueOverride.NiagaraScale = 2.5f;
	Overrides.TravelCueOverride.VolumeMultiplier = 0.45f;
	Overrides.TravelCueOverride.PitchMultiplier = 1.35f;
	Projectile->ApplyPresentationOverrides(Overrides);

	TestEqual(TEXT("오버라이드 메시 적용"), Projectile->ProjectileMesh->GetStaticMesh().Get(), OverrideMesh);
	TestEqual(TEXT("오버라이드 비행 Niagara 적용"), NiagaraComp->GetAsset(), OverrideNiagara);
	TestEqual(TEXT("오버라이드 비행 위치 오프셋 적용"), NiagaraComp->GetRelativeLocation(), FVector(12.f, -8.f, 24.f));
	TestEqual(TEXT("오버라이드 비행 스케일 적용"), NiagaraComp->GetRelativeScale3D(), FVector(2.5f));
	TestEqual(TEXT("오버라이드 비행 사운드 적용"), AudioComp->Sound.Get(), static_cast<USoundBase*>(OverrideSound));
	TestEqual(TEXT("오버라이드 비행 음량 배율 적용"), AudioComp->VolumeMultiplier, 0.45f);
	TestEqual(TEXT("오버라이드 비행 피치 배율 적용"), AudioComp->PitchMultiplier, 1.35f);

	// 풀 반환(Deactivate) 시 기본 메시·트랜스폼·음향 원복 확인
	IPoolable::Execute_DeactivateActor(Projectile);
	TestEqual(TEXT("풀 반환 후 기본 메시 원복"), Projectile->ProjectileMesh->GetStaticMesh().Get(), DefaultMesh);
	TestNull(TEXT("풀 반환 후 기본 비행 Niagara 원복"), NiagaraComp->GetAsset());
	TestEqual(TEXT("풀 반환 후 기본 비행 위치 원복"), NiagaraComp->GetRelativeLocation(), DefaultNiagaraLoc);
	TestEqual(TEXT("풀 반환 후 기본 비행 스케일 원복"), NiagaraComp->GetRelativeScale3D(), DefaultNiagaraScale);
	TestNull(TEXT("풀 반환 후 기본 비행 사운드 원복"), AudioComp->Sound.Get());
	TestEqual(TEXT("풀 반환 후 기본 음량 원복"), AudioComp->VolumeMultiplier, DefaultVolume);
	TestEqual(TEXT("풀 반환 후 기본 피치 원복"), AudioComp->PitchMultiplier, DefaultPitch);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnifiedPresentationCueContractTest, "BornToEndure.GameplayCycle.C03.UnifiedPresentationCueContracts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FUnifiedPresentationCueContractTest::RunTest(const FString& Parameters)
{
	// 1. FPresentationCue 기본값·비정상 값 보정·채널별 폴백 병합·경로 중복 제거 검증
	FPresentationCue InvalidCue;
	InvalidCue.LocationOffset = FVector(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0);
	InvalidCue.NiagaraScale = -2.f;
	InvalidCue.VolumeMultiplier = std::numeric_limits<float>::quiet_NaN();
	InvalidCue.PitchMultiplier = 0.f;
	TestEqual(TEXT("NaN 오프셋 안전 보정"), InvalidCue.GetSafeLocationOffset(), FVector::ZeroVector);
	TestEqual(TEXT("음수 스케일 안전 보정"), InvalidCue.GetSafeNiagaraScale(), 1.0f);
	TestEqual(TEXT("NaN 음량 안전 보정"), InvalidCue.GetSafeVolumeMultiplier(), 1.0f);
	TestEqual(TEXT("0 피치 안전 보정"), InvalidCue.GetSafePitchMultiplier(), 1.0f);

	UNiagaraSystem* PrimaryNiagara = NewObject<UNiagaraSystem>(GetTransientPackage());
	UNiagaraSystem* LegacyNiagara = NewObject<UNiagaraSystem>(GetTransientPackage());
	USoundWave* LegacySound = NewObject<USoundWave>(GetTransientPackage());

	UExplosionWeaponEffectDataAsset* Explosion = NewObject<UExplosionWeaponEffectDataAsset>(GetTransientPackage());
	Explosion->ExplosionNiagara = LegacyNiagara;
	Explosion->ExplosionSound = LegacySound;
	Explosion->ExplosionCue.Niagara = PrimaryNiagara;
	Explosion->ExplosionCue.NiagaraScale = 1.75f;
	const FPresentationCue ResolvedExplosion = Explosion->ResolveExplosionCue();
	TestEqual(TEXT("폭발 Niagara는 통합 슬롯 우선"), ResolvedExplosion.GetLoadedNiagara(), PrimaryNiagara);
	TestEqual(TEXT("폭발 Sound는 빈 통합 슬롯에서 레거시 폴백"), ResolvedExplosion.GetLoadedSound(), static_cast<USoundBase*>(LegacySound));
	TestEqual(TEXT("폭발 스케일 유지"), ResolvedExplosion.GetSafeNiagaraScale(), 1.75f);

	TArray<FSoftObjectPath> OptionalPaths;
	Explosion->AppendOptionalAssetPaths(OptionalPaths);
	TestEqual(TEXT("폭발 선택 경로 2개 수집"), OptionalPaths.Num(), 2);

	// 2. 스킬 4단계 큐 + 레거시 Sustained 폴백 수집 확인
	FPetSkillAreaDamageEffect SkillEffect;
	SkillEffect.Niagara = LegacyNiagara;
	SkillEffect.CastCue.Sound = LegacySound;
	SkillEffect.HitCue.Niagara = PrimaryNiagara;
	const FPresentationCue ResolvedSkillSustained = SkillEffect.ResolveSustainedCue();
	TestEqual(TEXT("스킬 SustainedCue 비어 있으면 레거시 Niagara 폴백"), ResolvedSkillSustained.GetLoadedNiagara(), LegacyNiagara);
	TArray<FSoftObjectPath> SkillPaths;
	SkillEffect.AppendOptionalCuePaths(SkillPaths);
	TestEqual(TEXT("스킬 전체 단계 중복 제거 경로 3개"), SkillPaths.Num(), 3);

	// 3. 적 DA 선택 연출 경로 수집 (통합 큐 + 레거시 PrimaryAssetId)
	UEnemyDataAsset* EnemyDA = NewObject<UEnemyDataAsset>(GetTransientPackage());
	EnemyDA->HitCue.Niagara = PrimaryNiagara;
	EnemyDA->DeathCue.Sound = LegacySound;
	EnemyDA->HitEnemySoundId = FPrimaryAssetId(FPrimaryAssetType(TEXT("SoundDataAsset")), TEXT("DA_TestEnemyHitSound"));
	TArray<FSoftObjectPath> EnemyPaths;
	EnemyDA->AppendOptionalCuePaths(EnemyPaths);
	TestTrue(TEXT("적 통합 HitCue 경로 포함"), EnemyPaths.Contains(EnemyDA->HitCue.Niagara.ToSoftObjectPath()));
	TestTrue(TEXT("적 통합 DeathCue 경로 포함"), EnemyPaths.Contains(EnemyDA->DeathCue.Sound.ToSoftObjectPath()));
	TestTrue(TEXT("적 레거시 HitEnemySoundId 경로 포함"), EnemyPaths.Num() >= 3);

	// 4. 장판 액터 루트 좌표 보존 + 연출 오프셋/스케일/음향 적용 및 풀 리셋 검증
	FGameplayCycleTestWorld Env;
	UEffectSubsystem* Effects = Env.World->GetSubsystem<UEffectSubsystem>();
	if (!TestNotNull(TEXT("EffectSubsystem"), Effects))
	{
		return false;
	}

	UAreaWeaponEffectDataAsset* AreaDA = NewObject<UAreaWeaponEffectDataAsset>(GetTransientPackage());
	AreaDA->RadiusCm = 150.f;
	AreaDA->DamageMultiplier = 1.f;
	AreaDA->DurationSeconds = 2.f;
	AreaDA->TickIntervalSeconds = 1.f;
	AreaDA->MaxActivePerSourceAndEffect = 3;
	AreaDA->AreaCue.Niagara = PrimaryNiagara;
	AreaDA->AreaCue.Sound = LegacySound;
	AreaDA->AreaCue.LocationOffset = FVector(0.f, 0.f, 45.f);
	AreaDA->AreaCue.NiagaraScale = 2.25f;
	AreaDA->AreaCue.VolumeMultiplier = 0.6f;
	AreaDA->AreaCue.PitchMultiplier = 1.2f;

	AWeaponAreaActor* AreaActor = Env.World->SpawnActor<AWeaponAreaActor>();
	if (!TestNotNull(TEXT("WeaponAreaActor 생성"), AreaActor))
	{
		return false;
	}
	UNiagaraComponent* AreaFx = AreaActor->FindComponentByClass<UNiagaraComponent>();
	UAudioComponent* AreaAudio = AreaActor->FindComponentByClass<UAudioComponent>();
	if (!TestNotNull(TEXT("장판 AreaFx"), AreaFx) || !TestNotNull(TEXT("장판 AreaAudio"), AreaAudio))
	{
		return false;
	}
	IPoolable::Execute_ActivateActor(AreaActor);
	FCombatAttackSpec AreaSpec;
	AreaSpec.DamageBeforeTargetModifiers = 10.f;
	AreaSpec.RootAttackId = FGuid::NewGuid();
	AreaSpec.AttackInstanceId = FGuid::NewGuid();
	AreaSpec.CascadeId = FGuid::NewGuid();
	const FVector AreaCenter(300.f, -200.f, 15.f);
	const TSharedPtr<const FWeaponEffectAssetLease> DummyLease = MakeShared<FWeaponEffectAssetLease>();
	TestTrue(TEXT("장판 초기화 성공"), AreaActor->InitializeArea(FGuid::NewGuid(), AreaCenter, *AreaDA, AreaSpec, DummyLease));
	TestEqual(TEXT("장판 루트 좌표가 오프셋에 오염되지 않음"), AreaActor->GetActorLocation(), AreaCenter);
	TestEqual(TEXT("장판 AreaFx 오프셋 적용"), AreaFx->GetRelativeLocation(), FVector(0.f, 0.f, 45.f));
	TestEqual(TEXT("장판 AreaFx 스케일 적용"), AreaFx->GetRelativeScale3D(), FVector(2.25f));
	TestEqual(TEXT("장판 AreaAudio 음량 적용"), AreaAudio->VolumeMultiplier, 0.6f);
	TestEqual(TEXT("장판 AreaAudio 피치 적용"), AreaAudio->PitchMultiplier, 1.2f);

	IPoolable::Execute_DeactivateActor(AreaActor);
	TestNull(TEXT("장판 풀 반환 후 AreaFx 애셋 초기화"), AreaFx->GetAsset());
	TestEqual(TEXT("장판 풀 반환 후 AreaFx 오프셋 초기화"), AreaFx->GetRelativeLocation(), FVector::ZeroVector);
	TestEqual(TEXT("장판 풀 반환 후 AreaFx 스케일 초기화"), AreaFx->GetRelativeScale3D(), FVector::OneVector);
	TestNull(TEXT("장판 풀 반환 후 AreaAudio 사운드 초기화"), AreaAudio->Sound.Get());
	TestEqual(TEXT("장판 풀 반환 후 AreaAudio 음량 초기화"), AreaAudio->VolumeMultiplier, 1.0f);
	TestEqual(TEXT("장판 풀 반환 후 AreaAudio 피치 초기화"), AreaAudio->PitchMultiplier, 1.0f);

	// 5. 상태이상 선택 큐(ApplyCue/LoopCue/TickCue) 경로 중복 제거 검증
	UCombatStatusEffectDataAsset* StatusDA = NewObject<UCombatStatusEffectDataAsset>(GetTransientPackage());
	StatusDA->ApplyCue.Niagara = PrimaryNiagara;
	StatusDA->LoopCue.Niagara = PrimaryNiagara; // ApplyCue와 중복
	StatusDA->LoopCue.Sound = LegacySound;
	StatusDA->TickCue.Niagara = LegacyNiagara;
	TArray<FSoftObjectPath> StatusCuePaths;
	StatusDA->AppendOptionalCuePaths(StatusCuePaths);
	TestEqual(TEXT("상태이상 선택 큐 경로 중복 제거 후 3개"), StatusCuePaths.Num(), 3);
	TestTrue(TEXT("Apply/Loop 공용 Niagara 포함"), StatusCuePaths.Contains(PrimaryNiagara));
	TestTrue(TEXT("Loop Sound 포함"), StatusCuePaths.Contains(LegacySound));
	TestTrue(TEXT("Tick Niagara 포함"), StatusCuePaths.Contains(LegacyNiagara));

	// 6. 상태이상 LoopCue 부착·재사용·교체·독립 만료·풀 재사용·억제 검증
	ABaseEnemyCharacter* StatusEnemy = Env.World->SpawnActorDeferred<ABaseEnemyCharacter>(
		ABaseEnemyCharacter::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("상태 연출 테스트 적"), StatusEnemy))
	{
		return false;
	}
	StatusEnemy->AutoPossessAI = EAutoPossessAI::Disabled;
	StatusEnemy->FinishSpawning(FTransform::Identity);
	UCombatStatusEffectComponent* StatusComp = StatusEnemy->FindComponentByClass<UCombatStatusEffectComponent>();
	if (!TestNotNull(TEXT("상태 컴포넌트"), StatusComp))
	{
		return false;
	}
	FEnemyDataRow EnemyRow{};
	EnemyRow.Health = 500.f;
	EnemyRow.MovementSpeed = 300.f;
	EnemyRow.RewardGold = 10;
	const auto ResetStatusEnemy = [StatusEnemy, &EnemyRow]()
	{
		IPoolable::Execute_DeactivateActor(StatusEnemy);
		IPoolable::Execute_ActivateActor(StatusEnemy);
		return StatusEnemy->TryInitializeEnemy(EnemyRow, FWaveDifficultyValues()) && StatusEnemy->MarkEnemyCombatReady();
	};
	if (!TestTrue(TEXT("상태 연출 테스트 적 준비"), ResetStatusEnemy()))
	{
		return false;
	}

	const FGameplayTag BurningTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
	const FGameplayTag PoisonedTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Poisoned"));
	const FGameplayTag NormalElement = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));

	// 무기 적중 경로(UStatusWeaponEffectDataAsset::ExecuteOnHit)를 통한 LoopCue 부착·갱신 재사용 검증
	UCombatStatusEffectDataAsset* BurnDA = NewObject<UCombatStatusEffectDataAsset>(GetTransientPackage());
	BurnDA->EffectSpec.StatusTag = BurningTag;
	BurnDA->EffectSpec.DurationSeconds = 0.25f;
	BurnDA->EffectSpec.MaxStacks = 3;
	BurnDA->EffectSpec.StackPolicy = ECombatStatusStackPolicy::AddUpToCap;
	BurnDA->EffectSpec.PeriodicDamage.bEnabled = true;
	BurnDA->EffectSpec.PeriodicDamage.Mode = ECombatPeriodicDamageMode::Fixed;
	BurnDA->EffectSpec.PeriodicDamage.Magnitude = 5.f;
	BurnDA->EffectSpec.PeriodicDamage.IntervalSeconds = 0.1f;
	BurnDA->LoopCue.Niagara = PrimaryNiagara;
	BurnDA->LoopCue.LocationOffset = FVector(0.f, 0.f, 40.f);
	BurnDA->LoopCue.NiagaraScale = 1.35f;
	BurnDA->TickCue.Niagara = LegacyNiagara;

	UStatusWeaponEffectDataAsset* BurnWeaponEffect = NewObject<UStatusWeaponEffectDataAsset>(GetTransientPackage());
	BurnWeaponEffect->StatusDefinition = BurnDA;

	const auto ResolveStatusHit = [StatusEnemy, NormalElement](UStatusWeaponEffectDataAsset* EffectDA)
	{
		FCombatAttackSpec Attack;
		Attack.DamageBeforeTargetModifiers = 1.f;
		Attack.RootAttackId = FGuid::NewGuid();
		Attack.AttackInstanceId = Attack.RootAttackId;
		Attack.ProcAttackScopeId = Attack.RootAttackId;
		Attack.CascadeId = Attack.RootAttackId;
		Attack.EffectOwnerId = FSoftObjectPath(EffectDA);
		Attack.DamageContext.Element = NormalElement;

		FWeaponEffectBinding& Binding = Attack.OnHitEffects.AddDefaulted_GetRef();
		Binding.EffectId = TEXT("LoopCueTest");
		Binding.BindingId = Binding.EffectId;
		Binding.Chance = 1.f;
		Binding.EffectDefinition = EffectDA;

		FCombatHitRequest Request;
		Request.Target = FCombatTargetRef::Capture(StatusEnemy);
		Request.AttackId = FGuid::NewGuid();
		FRootAttackRuntimeState Runtime(Attack.CascadeId, 7, FCombatCascadeLimits());
		return FCombatHitResolver::ResolveHit(Request, Attack, &Runtime);
	};

	TestTrue(TEXT("Burning 1회 적중 성공"), ResolveStatusHit(BurnWeaponEffect).bAcceptedHit);
	TestTrue(TEXT("Burning 상태 활성"), StatusComp->HasStatus(BurningTag));
	TestEqual(TEXT("Burning 지속 Niagara 1개 부착"), StatusComp->GetActiveLoopComponentCount(), 1);
	UNiagaraComponent* BurnLoopComp = StatusComp->GetActiveLoopComponent(BurningTag);
	if (!TestNotNull(TEXT("Burning 루프 컴포넌트 존재"), BurnLoopComp))
	{
		return false;
	}
	TestEqual(TEXT("Burning 루프 컴포넌트가 메시 부착"), BurnLoopComp->GetAttachParent(), static_cast<USceneComponent*>(StatusEnemy->GetMesh()));
	TestEqual(TEXT("Burning 루프 오프셋 반영"), BurnLoopComp->GetRelativeLocation(), FVector(0.f, 0.f, 40.f));
	TestEqual(TEXT("Burning 루프 스케일 반영"), BurnLoopComp->GetRelativeScale3D(), FVector(1.35f));

	// 동일 시스템 재적용/중첩 시 기존 컴포넌트 재사용(중복 생성 없음)
	TestTrue(TEXT("Burning 2회 중첩 적중"), ResolveStatusHit(BurnWeaponEffect).bAcceptedHit);
	TestEqual(TEXT("중첩 후에도 지속 Niagara 1개 유지"), StatusComp->GetActiveLoopComponentCount(), 1);
	TestEqual(TEXT("동일 시스템 중첩 시 기존 컴포넌트 포인터 재사용"), StatusComp->GetActiveLoopComponent(BurningTag), BurnLoopComp);

	// 다른 시스템으로 변경 갱신 시 기존 컴포넌트 정리 후 단일 교체
	UNiagaraSystem* AlternateNiagara = NewObject<UNiagaraSystem>(GetTransientPackage());
	BurnDA->LoopCue.Niagara = AlternateNiagara;
	TestTrue(TEXT("Burning 다른 시스템으로 갱신"), ResolveStatusHit(BurnWeaponEffect).bAcceptedHit);
	TestEqual(TEXT("시스템 교체 후에도 1개 유지"), StatusComp->GetActiveLoopComponentCount(), 1);
	UNiagaraComponent* ReplacedBurnComp = StatusComp->GetActiveLoopComponent(BurningTag);
	TestNotNull(TEXT("교체된 Burning 컴포넌트 존재"), ReplacedBurnComp);
	TestTrue(TEXT("교체된 Burning 컴포넌트가 새 에셋 사용"), ReplacedBurnComp && ReplacedBurnComp != BurnLoopComp && ReplacedBurnComp->GetAsset() == AlternateNiagara);

	// 두 번째 독립 상태(Poisoned, 지속 1.0초) 동시 부착 및 독립 만료 검증
	FCombatStatusEffectSpec PoisonSpec;
	PoisonSpec.StatusTag = PoisonedTag;
	PoisonSpec.DurationSeconds = 1.0f;
	PoisonSpec.StackPolicy = ECombatStatusStackPolicy::Refresh;
	PoisonSpec.MoveSpeed.bEnabled = true;
	PoisonSpec.MoveSpeed.Mode = ECombatMoveSpeedReductionMode::Fraction;
	PoisonSpec.MoveSpeed.Reduction = 0.2f;
	FPresentationCue PoisonLoopCue;
	PoisonLoopCue.Niagara = LegacyNiagara;
	PoisonLoopCue.LocationOffset = FVector(0.f, 0.f, 20.f);
	PoisonLoopCue.NiagaraScale = 0.9f;

	FCombatDamageContext PoisonCtx;
	PoisonCtx.Target = FCombatTargetRef::Capture(StatusEnemy);
	PoisonCtx.AttackId = FGuid::NewGuid();
	TestTrue(TEXT("Poisoned 동시 부착 성공"), StatusEnemy->TryApplyCombatStatusWithCues(PoisonSpec, PoisonCtx, &PoisonLoopCue, nullptr));
	TestEqual(TEXT("Burning + Poisoned 동시 지속 Niagara 2개"), StatusComp->GetActiveLoopComponentCount(), 2);
	UNiagaraComponent* PoisonLoopComp = StatusComp->GetActiveLoopComponent(PoisonedTag);
	TestNotNull(TEXT("Poisoned 루프 컴포넌트 존재"), PoisonLoopComp);

	// Burning 만료(0.25s) 경과 후 Burning만 제거되고 Poisoned 루프 컴포넌트 유지
	uint64 LoopTestFrame = GFrameCounter;
	for (int32 Step = 0; Step < 4; ++Step)
	{
		TGuardValue<uint64> FrameGuard(GFrameCounter, ++LoopTestFrame);
		Env.World->Tick(LEVELTICK_All, 0.1f);
	}
	TestFalse(TEXT("Burning 만료 확인"), StatusComp->HasStatus(BurningTag));
	TestNull(TEXT("Burning 만료 후 루프 컴포넌트 제거"), StatusComp->GetActiveLoopComponent(BurningTag));
	TestTrue(TEXT("Poisoned 유지 확인"), StatusComp->HasStatus(PoisonedTag));
	TestEqual(TEXT("Poisoned 루프 컴포넌트 보존"), StatusComp->GetActiveLoopComponent(PoisonedTag), PoisonLoopComp);
	TestEqual(TEXT("남은 지속 Niagara 1개"), StatusComp->GetActiveLoopComponentCount(), 1);

	// ClearAllEffects 및 풀 비활성화/재활성화 후 잔여 컴포넌트 0개 검증
	StatusComp->ClearAllEffects();
	TestEqual(TEXT("ClearAllEffects 후 지속 Niagara 0개"), StatusComp->GetActiveLoopComponentCount(), 0);

	PoisonCtx.AttackId = FGuid::NewGuid();
	TestTrue(TEXT("풀 반환 테스트용 Poisoned 재부착"), StatusEnemy->TryApplyCombatStatusWithCues(PoisonSpec, PoisonCtx, &PoisonLoopCue, nullptr));
	TestEqual(TEXT("풀 반환 전 지속 Niagara 1개"), StatusComp->GetActiveLoopComponentCount(), 1);
	const uint32 PrevGen = StatusEnemy->GetActivationGeneration();
	TestTrue(TEXT("풀 Deactivate->Activate 재준비"), ResetStatusEnemy());
	TestTrue(TEXT("재활성화 세대 증가"), StatusEnemy->GetActivationGeneration() > PrevGen);
	TestEqual(TEXT("풀 재활성화 후 잔여 지속 Niagara 0개"), StatusComp->GetActiveLoopComponentCount(), 0);
	TestNull(TEXT("풀 재활성화 후 Poisoned 컴포넌트 없음"), StatusComp->GetActiveLoopComponent(PoisonedTag));
	TArray<UNiagaraComponent*> LeftoverNiagaraComps;
	StatusEnemy->GetComponents<UNiagaraComponent>(LeftoverNiagaraComps);
	int32 LiveActorNiagaraCount = 0;
	for (const UNiagaraComponent* Comp : LeftoverNiagaraComps)
	{
		if (IsValid(Comp) && !Comp->IsBeingDestroyed())
		{
			++LiveActorNiagaraCount;
		}
	}
	TestEqual(TEXT("풀 재활성화 후 액터 내 잔여 Niagara 컴포넌트 0개"), LiveActorNiagaraCount, 0);

	// 7. AreCombatCuesEnabled 억제 검증 (지속 큐·부착 Niagara·상태 LoopCue 생략, 게임플레이 유지) 및 Deinitialize 정리 검증
#if WITH_EDITOR && UE_BUILD_DEVELOPMENT
	Effects->bSuppressCombatCues = true;
	TestFalse(TEXT("전투 연출 억제 활성화"), UEffectSubsystem::AreCombatCuesEnabled(Env.World));
	FPresentationCue PersistentCue;
	PersistentCue.Niagara = PrimaryNiagara;
	TestNull(TEXT("억제 중 지속 큐 스폰 생략"), UEffectSubsystem::SpawnPersistentCueAtLocation(Env.World, PersistentCue, AreaCenter));
	TestNull(TEXT("억제 중 부착 Niagara 스폰 생략"), UEffectSubsystem::SpawnAttachedNiagara(AreaActor->GetRootComponent(), PrimaryNiagara));

	PoisonCtx.Target = FCombatTargetRef::Capture(StatusEnemy);
	PoisonCtx.AttackId = FGuid::NewGuid();
	TestTrue(TEXT("억제 중 Poisoned 적용 성공"), StatusEnemy->TryApplyCombatStatusWithCues(PoisonSpec, PoisonCtx, &PoisonLoopCue, nullptr));
	TestTrue(TEXT("억제 중에도 Poisoned 상태 활성"), StatusComp->HasStatus(PoisonedTag));
	TestTrue(TEXT("억제 중에도 이동속도 둔화 정상 반영"), FMath::IsNearlyEqual(StatusEnemy->GetCharacterMovement()->MaxWalkSpeed, 240.f));
	TestEqual(TEXT("억제 중 지속 Niagara 생성 안 함"), StatusComp->GetActiveLoopComponentCount(), 0);
	TestNull(TEXT("억제 중 Poisoned 루프 컴포넌트 nullptr"), StatusComp->GetActiveLoopComponent(PoisonedTag));

	Effects->bSuppressCombatCues = false;
	TestTrue(TEXT("전투 연출 억제 해제"), UEffectSubsystem::AreCombatCuesEnabled(Env.World));
#endif

	StatusEnemy->Destroy();
	TestEqual(TEXT("EndPlay 후 지속 Niagara 0개"), StatusComp->GetActiveLoopComponentCount(), 0);

	const FPrimaryAssetId TestSoundId(FPrimaryAssetType(TEXT("SoundDataAsset")), TEXT("DA_TestEnemyHitSound"));
	Effects->PreloadEffectAssets(TestSoundId);
	TestTrue(TEXT("레거시 프리로드 등록 확인"), Effects->GetPreloadAssetCounts().Contains(TestSoundId));
	Effects->Deinitialize();
	TestTrue(TEXT("Deinitialize 후 프리로드 맵 비움"), Effects->GetPreloadAssetCounts().IsEmpty());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleStoreStatTransactionTest, "BornToEndure.GameplayCycle.C02.StoreStatPurchaseAndRefund",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleStoreStatTransactionTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;
	UItemPoolSubsystem* Pool = Env.GameInstance->GetSubsystem<UItemPoolSubsystem>();
	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr, TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	UDataTable* SourceWeapons = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
	UPetBaseDataAsset* PetData = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02"));
	if (!TestNotNull(TEXT("ItemPoolSubsystem"), Pool) || !TestNotNull(TEXT("PetClass"), PetClass)
		|| !TestNotNull(TEXT("DT_WeaponItem"), SourceWeapons) || !TestNotNull(TEXT("DA_Pet_Test_02"), PetData))
	{
		return false;
	}

	// 동기 소환용 무효과 무기 복제 테이블 및 스탯 테이블 준비
	UDataTable* WeaponTable = DuplicateObject<UDataTable>(SourceWeapons, Env.GameInstance);
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> StarterWeapon = InstallEffectlessWeaponFixture(*WeaponTable, TEXT("Weapon_Fire_01"));
	if (!TestNotNull(TEXT("StarterWeapon fixture"), StarterWeapon.Get()))
	{
		return false;
	}
	Pool->InitializeItemPoolSubsystem(WeaponTable, 1);

	UDataTable* StatTable = NewObject<UDataTable>(Env.GameInstance);
	StatTable->RowStruct = FStatItemDataRow::StaticStruct();
	FStatItemDataRow GoodStat;
	GoodStat.ItemID = TEXT("C02_Stat_Good");
	GoodStat.ItemType = EItemType::Stat;
	GoodStat.ItemCost = 20;
	FStatModifier AtkMod;
	AtkMod.StatType = EPetStatType::AttackPower;
	AtkMod.ModType = EStatModifierType::Additive;
	AtkMod.Value = 25.f;
	GoodStat.StatModifiers.Add(AtkMod);
	StatTable->AddRow(GoodStat.ItemID, GoodStat);

	FStatItemDataRow BadStat;
	BadStat.ItemID = TEXT("C02_Stat_NaN");
	BadStat.ItemType = EItemType::Stat;
	BadStat.ItemCost = 20;
	FStatModifier NaNMod = AtkMod;
	NaNMod.Value = std::numeric_limits<float>::quiet_NaN();
	BadStat.StatModifiers.Add(NaNMod);
	StatTable->AddRow(BadStat.ItemID, BadStat);
	Pool->InitializeItemPoolSubsystem(StatTable, 0);

	// 플레이어 재화 및 펫 준비
	ACombatPlayerState* PS = Env.World->SpawnActor<ACombatPlayerState>();
	UPlayerExperienceComponent* ExpComp = PS ? PS->GetPlayerExperienceComponent() : nullptr;
	APawn* OwnerPawn = Env.World->SpawnActor<APawn>();
	UPetManagerComponent* Manager = OwnerPawn ? NewObject<UPetManagerComponent>(OwnerPawn) : nullptr;
	if (!TestNotNull(TEXT("ExpComp"), ExpComp) || !TestNotNull(TEXT("PetManager"), Manager))
	{
		return false;
	}
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;
	APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_02"), PetData);
	if (!TestNotNull(TEXT("Spawned Pet"), Pet))
	{
		return false;
	}
	if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController()); AI && AI->GetBrainComponent())
	{
		AI->GetBrainComponent()->StopLogic(TEXT("C02 테스트 고정"));
	}

	// 골드 50 지급 후 정상 스탯 아이템 동기 구매 검증
	FEnemyRewardPayload SeedGold;
	SeedGold.GoldReward = 50;
	ExpComp->OnEnemyKilledHandler(SeedGold);
	const float InitialAtk = Pet->GetStatComponent()->GetFinalStat(EPetStatType::AttackPower);
	const int32 InitialItems = Pet->GetItemComponent()->GetOwnedItems().Num();

	bool bSoldFlag = false;
	const bool bBoughtGood = ExpComp->TrySpendGoldForPurchase(GoodStat.ItemCost, [&]()
	{
		bSoldFlag = true;
		const bool bGranted = Manager->TryGiveItemToPet(Pet, {EItemType::Stat, GoodStat.ItemID});
		if (!bGranted)
		{
			bSoldFlag = false;
		}
		return bGranted;
	});
	TestTrue(TEXT("정상 스탯 아이템 구매 성공"), bBoughtGood);
	TestTrue(TEXT("정상 구매 후 품절 플래그 유지"), bSoldFlag);
	TestEqual(TEXT("정상 구매 후 잔액 30"), ExpComp->GetCurrentGold(), 30);
	TestEqual(TEXT("스탯 아이템 공격력 +25 반영"), Pet->GetStatComponent()->GetFinalStat(EPetStatType::AttackPower), InitialAtk + 25.f);
	TestEqual(TEXT("보유 아이템 1 증가"), Pet->GetItemComponent()->GetOwnedItems().Num(), InitialItems + 1);

	// 실패하는 스탯 아이템(NaN) 구매 시 골드 100% 환불 및 품절 원복 검증
	bool bBadSoldFlag = false;
	const bool bBoughtBad = ExpComp->TrySpendGoldForPurchase(BadStat.ItemCost, [&]()
	{
		bBadSoldFlag = true;
		const bool bGranted = Manager->TryGiveItemToPet(Pet, {EItemType::Stat, BadStat.ItemID});
		if (!bGranted)
		{
			bBadSoldFlag = false;
		}
		return bGranted;
	});
	TestFalse(TEXT("잘못된 스탯 아이템 구매 실패"), bBoughtBad);
	TestFalse(TEXT("실패 구매 품절 플래그 원복"), bBadSoldFlag);
	TestEqual(TEXT("실패 구매 골드 100% 환불(30 유지)"), ExpComp->GetCurrentGold(), 30);
	TestEqual(TEXT("실패 구매 후 공격력 불변"), Pet->GetStatComponent()->GetFinalStat(EPetStatType::AttackPower), InitialAtk + 25.f);
	TestEqual(TEXT("실패 구매 후 보유 아이템 수 불변"), Pet->GetItemComponent()->GetOwnedItems().Num(), InitialItems + 1);

	return true;
}

#endif
