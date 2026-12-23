/**
 * @file EnemyDensityTests.cpp
 * @brief 격리 PIE에서 적, 발사체와 영역의 동시 부하 및 정리를 관찰합니다.
 */
#include "Actors/EnemySpawnDirector.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/WeaponAreaActor.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Component/PlayerExperienceComponent.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Item/Projectile/BulletProjectile.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PlayerState/CombatPlayerState.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "Scalability.h"
#include "UnrealClient.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystem/WeaponAreaSubsystem.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/CombatExtensionFixture.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	constexpr TCHAR DensityMap[] = TEXT("/Game/Tests/Enemies/L_EnemyCombat");
	const FIntVector Tiers[] = {{30, 50, 5}, {100, 200, 15}, {300, 500, 30}};

	class FEnemyDensityRun
	{
	public:
		FEnemyDensityRun(FIntVector InTarget, double InWarmup, double InDuration, bool bInRenderAreaCue = false)
			: Target(InTarget), Warmup(InWarmup), Duration(InDuration), bRenderAreaCue(bInRenderAreaCue)
		{
		}

		~FEnemyDensityRun() { Stop(); }

		FString Start(UWorld& World)
		{
			if (World.WorldType != EWorldType::PIE || UWorld::RemovePIEPrefix(World.GetPackage()->GetName()) != DensityMap)
			{
				return TEXT("Density requires a fresh PIE of L_EnemyCombat");
			}
			Mode = World.GetAuthGameMode<ABornToEndureGameModeBase>();
			Player = Cast<APlayerCharacter>(World.GetFirstPlayerController() ? World.GetFirstPlayerController()->GetPawn() : nullptr);
			Director = Cast<AEnemySpawnDirector>(UGameplayStatics::GetActorOfClass(&World, AEnemySpawnDirector::StaticClass()));
			const ACombatPlayerState* State = Player.IsValid() ? Player->GetPlayerState<ACombatPlayerState>() : nullptr;
			Experience = State ? State->GetPlayerExperienceComponent() : nullptr;
			BulletClass = TStrongObjectPtr<UClass>(LoadClass<ABulletProjectile>(nullptr,
				TEXT("/Game/Bluepinrts/BP_BulletProjectile.BP_BulletProjectile_C")));
			bool bHasFinal = false;
			const FSpawnEnemyDataRow* Row = Director.IsValid() ? Director->FindWaveRow(3, bHasFinal) : nullptr;
			if (!Mode.IsValid() || Mode->GetGameState() != EGameState::WatingToStart || !Experience.IsValid()
				|| !Row || !BulletClass.IsValid())
			{
				return TEXT("Density requires the saved director, wave, player and gameplay projectile");
			}

			// 영역의 소스별 상한을 실제 독립 액터와 인스턴스 ID로 준수
			WorldPtr = &World;
			Pool()->InitializePoolForClass(BulletClass.Get(), Target.Y);
			Receiver = World.SpawnActor<ACombatExtensionReceiver>(FVector(0, 0, 1500), FRotator::ZeroRotator);
			if (!Receiver.IsValid())
			{
				return TEXT("Density delivery fixture could not spawn");
			}
			Receiver->SetActorEnableCollision(false);
			Area = TStrongObjectPtr<UAreaWeaponEffectDataAsset>(NewObject<UAreaWeaponEffectDataAsset>());
			Area->RadiusCm = 150.f;
			Area->DurationSeconds = 4.f;
			Area->TickIntervalSeconds = 0.5f;
			Area->MaxActivePerSourceAndEffect = 1;
			if (bRenderAreaCue)
			{
				const FSoftObjectPath CuePath(TEXT("/Game/FX/Combat/Area/Fire/NS_EmberFireNova_Loop.NS_EmberFireNova_Loop"));
				AreaCue = TStrongObjectPtr<UObject>(CuePath.TryLoad());
				if (!AreaCue.IsValid())
				{
					return TEXT("Density area Niagara cue could not load");
				}
				Area->AreaNiagara = TSoftObjectPtr<UNiagaraSystem>(CuePath);
			}
			for (int32 Index = 0; Index < Target.Z; ++Index)
			{
				const FVector Position(-2100 + (Index % 10) * 420, 650 + (Index / 10) * 420, 110);
				AActor* Source = World.SpawnActor<AActor>(Position, FRotator::ZeroRotator);
				if (!Source)
				{
					return TEXT("Density delivery fixture could not spawn");
				}
				Sources.Add({Source, FGuid::NewGuid(), {}});
			}

			// 저장된 최종 혼합과 Director의 준비 경로 사용. 임시 행에만 부하 설정 적용.
			FSpawnEnemyDataRow Scenario = *Row;
			Scenario.MaxAliveEnemies = Target.X;
			Scenario.WaveDuration = 180.f;
			Scenario.SpawnInterval = 0.0125f;
			FWaveDifficultyValues Difficulty;
			Difficulty.AttackMultiplier = 0.f;
			Difficulty.ExpMultiplier = 0.f;
			Mode->StartGame();
			Director->SetSpawnEnemies(1, Scenario, Difficulty);
			Mode->StartWave();
			bStartedMode = true;
			StartedAt = PreviousTime = FPlatformTime::Seconds();
			NextKill = StartedAt + 5.;
			NextMemorySample = StartedAt + Warmup;
			InitialGold = Experience->GetCurrentGold();
			return {};
		}

		bool Tick()
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(BTEEnemyDensityDriver);
			UWorld* World = WorldPtr.Get();
			if (!World || World->bIsTearingDown || !Mode.IsValid() || !Player.IsValid() || !Receiver.IsValid()
				|| !Experience.IsValid() || Mode->GetGameState() != EGameState::Playing)
			{
				Failure = TEXT("Density PIE or production run ended during the sample");
				return true;
			}

			const double Now = FPlatformTime::Seconds();
			const double Elapsed = Now - StartedAt;
			const double FrameMs = (Now - PreviousTime) * 1000.;
			PreviousTime = Now;
			TArray<ABaseEnemyCharacter*> Enemies;
			for (TActorIterator<ABaseEnemyCharacter> It(World); It; ++It)
			{
				if (It->IsCombatReady() && It->UsesPreparedPursuit())
				{
					Enemies.Add(*It);
					const TWeakObjectPtr<ABaseEnemyCharacter> Key(*It);
					uint32& Generation = Lives.FindOrAdd(Key);
					if (Generation != It->GetActivationGeneration())
					{
						Reuses += Generation != 0;
						++NewLives;
						Generation = It->GetActivationGeneration();
					}
				}
			}

			Projectiles.RemoveAllSwap([](const TWeakObjectPtr<ABaseProjectile>& Projectile)
			{
				return !Projectile.IsValid() || Projectile->IsHidden();
			}, EAllowShrinking::No);
			TArray<TWeakObjectPtr<AWeaponAreaActor>> Areas;
			World->GetSubsystem<UWeaponAreaSubsystem>()->GetActiveAreas(Areas);
			if (Elapsed >= Warmup)
			{
				if (Samples.IsEmpty())
				{
					TRACE_BOOKMARK(TEXT("BTE Enemy Density sample start"));
				}
				uint64 UsedPhysical = 0;
				if (Now >= NextMemorySample)
				{
					NextMemorySample = Now + 1.;
					UsedPhysical = FPlatformMemory::GetStats().UsedPhysical;
				}
				Samples.Add({Elapsed - Warmup, FrameMs, FIntVector(Enemies.Num(), Projectiles.Num(), Areas.Num()), UsedPhysical});
			}
			if (Elapsed >= Warmup + Duration)
			{
				TRACE_BOOKMARK(TEXT("BTE Enemy Density sample end"));
				return true;
			}

			// 수명 만료와 처치로 생긴 슬롯만 다시 채우고 실제 수를 다음 프레임에서 관찰
			const int32 ShotsToFire = FMath::Min(32, Target.Y - Projectiles.Num());
			for (int32 Index = 0; Index < ShotsToFire; ++Index)
			{
				Fire();
			}
			FillAreas(*World, Areas.Num());
			if (Now >= NextKill && Enemies.Num() >= Target.X)
			{
				NextKill = Now + 0.5;
				Kill(*Enemies.Last());
			}
			return false;
		}

		bool Stop()
		{
			UWorld* World = WorldPtr.Get();
			if (!World || World->bIsTearingDown)
			{
				return false;
			}
			Gold = Experience.IsValid() ? Experience->GetCurrentGold() - InitialGold : 0;
			if (bStartedMode && Mode.IsValid())
			{
				Mode->EndGame();
			}
			UObjectPoolSubsystem* ObjectPool = Pool();
			for (const TWeakObjectPtr<ABaseProjectile>& Projectile : Projectiles)
			{
				if (Projectile.IsValid() && !Projectile->IsHidden())
				{
					ObjectPool->ReturnPoolActor(Projectile.Get());
				}
			}
			TArray<TWeakObjectPtr<AWeaponAreaActor>> Areas;
			UWeaponAreaSubsystem* AreaSystem = World->GetSubsystem<UWeaponAreaSubsystem>();
			AreaSystem->GetActiveAreas(Areas);
			for (const TWeakObjectPtr<AWeaponAreaActor>& Active : Areas)
			{
				if (Active.IsValid())
				{
					ObjectPool->ReturnPoolActor(Active.Get());
				}
			}
			AreaSystem->GetActiveAreas(Areas);
			int32 PoolTotal = 0;
			int32 PoolActive = 0;
			int32 PoolIdle = 0;
			ObjectPool->GetPoolStats(BulletClass.Get(), PoolTotal, PoolActive, PoolIdle);
			ObjectPool->RemovePoolActor(BulletClass.Get());
			for (const FSource& Source : Sources)
			{
				if (Source.Actor.IsValid())
				{
					Source.Actor->Destroy();
				}
			}
			if (Receiver.IsValid())
			{
				Receiver->Destroy();
			}
			bool bNoLiveEnemies = true;
			for (TActorIterator<ABaseEnemyCharacter> It(World); It; ++It)
			{
				bNoLiveEnemies &= !It->IsCombatReady();
			}
			WorldPtr.Reset();
			return Areas.IsEmpty() && PoolActive == 0 && bNoLiveEnemies;
		}

		bool CheckLifecycle() const
		{
			return Failure.IsEmpty() && Samples.ContainsByPredicate([this](const FSample& Sample) { return Sample.Counts == Target; })
				&& NewLives > Target.X && Reuses > 0 && Kills > 0 && Gold >= ExpectedGold
				&& FailedKills == 0 && ShotAdmissions > Target.Y && AreaAdmissions > Target.Z;
		}

		FString Describe() const
		{
			const FIntVector Highest = Peak();
			return FString::Printf(TEXT("Target=%s Peak=%s Frames=%d Lives=%d Reuses=%d Shots=%d ShotRejects=%d Areas=%d AreaRejects=%d Kills=%d FailedKills=%d Gold=%d ExpectedBaseGold=%d %s"),
				*Target.ToString(), *Highest.ToString(), Samples.Num(), NewLives, Reuses,
				ShotAdmissions, ShotRejections, AreaAdmissions, AreaRejections, Kills, FailedKills, Gold, ExpectedGold, *Failure);
		}

		bool Export(const FGuid& Attempt, bool bCleanup) const
		{
			const FString Stem = FPaths::ProfilingDir() / (TEXT("EnemyDensity-") + Attempt.ToString(EGuidFormats::Digits));
			FString Csv(TEXT("sample_seconds,frame_ms,enemies,projectiles,areas,used_physical_bytes_or_zero\n"));
			for (const FSample& Sample : Samples)
			{
				Csv += FString::Printf(TEXT("%.6f,%.6f,%d,%d,%d,%llu\n"), Sample.Elapsed, Sample.FrameMs,
					Sample.Counts.X, Sample.Counts.Y, Sample.Counts.Z, static_cast<unsigned long long>(Sample.UsedPhysical));
			}
			const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
			const FString Summary = FString::Printf(TEXT("%s Cleanup=%d UsedPhysicalBytes=%llu\n"),
				*Describe(), bCleanup, static_cast<unsigned long long>(Memory.UsedPhysical));
			return FFileHelper::SaveStringToFile(Csv, *(Stem + TEXT(".csv")))
				&& FFileHelper::SaveStringToFile(Summary, *(Stem + TEXT(".txt")));
		}

	private:
		struct FSource
		{
			TWeakObjectPtr<AActor> Actor;
			FGuid Id;
			double LastSpawn;
		};
		struct FSample
		{
			double Elapsed;
			double FrameMs;
			FIntVector Counts;
			uint64 UsedPhysical;
		};

		UObjectPoolSubsystem* Pool() const { return WorldPtr->GetSubsystem<UObjectPoolSubsystem>(); }

		FIntVector Peak() const
		{
			FIntVector Highest(0);
			for (const FSample& Sample : Samples)
			{
				Highest.X = FMath::Max(Highest.X, Sample.Counts.X);
				Highest.Y = FMath::Max(Highest.Y, Sample.Counts.Y);
				Highest.Z = FMath::Max(Highest.Z, Sample.Counts.Z);
			}
			return Highest;
		}

		FCombatAttackSpec Attack(AActor& Source, FGuid SourceId, AActor& TargetActor, float Damage) const
		{
			FCombatAttackSpec Spec;
			Spec.AttackInstanceId = FGuid::NewGuid();
			Spec.RootAttackId = Spec.AttackInstanceId;
			Spec.ProcAttackScopeId = Spec.RootAttackId;
			Spec.CascadeId = FGuid::NewGuid();
			Spec.DamageBeforeTargetModifiers = Damage;
			Spec.DamageContext.SourceActor = &Source;
			Spec.DamageContext.SourceSide = ECombatSide::PlayerSide;
			Spec.DamageContext.SourceInstanceId = SourceId;
			Spec.DamageContext.Target = FCombatTargetRef::Capture(&TargetActor);
			Spec.DamageContext.CapturePlayerCredit(&Source);
			return Spec;
		}

		void Fire()
		{
			ABaseProjectile* Bullet = Cast<ABaseProjectile>(Pool()->RequestPoolActor(BulletClass.Get()));
			if (!Bullet)
			{
				++ShotRejections;
				return;
			}
			Bullet->SetOwner(Player.Get());
			Bullet->ProjectileLifespan = 3.f + static_cast<float>(ShotAdmissions % 64) / 32.f;
			Bullet->SetActorLocation(FVector(-2800, -1800 + (ShotAdmissions % 64) * 55, 550), false, nullptr, ETeleportType::TeleportPhysics);
			FPetAttackInfo Shot;
			Shot.AttackSpec = Attack(*Player.Get(), PlayerSourceId, *Receiver.Get(), 1.f);
			if (Bullet->TryFireProjectile(FProjectileData{}, Shot, FVector::ForwardVector))
			{
				Projectiles.Add(Bullet);
				++ShotAdmissions;
				return;
			}
			++ShotRejections;
			Pool()->ReturnPoolActor(Bullet);
		}

		void FillAreas(UWorld& World, int32 Active)
		{
			const double Now = World.GetTimeSeconds();
			for (FSource& Source : Sources)
			{
				if (Active >= Target.Z)
				{
					break;
				}
				if (Source.LastSpawn > 0. && Now - Source.LastSpawn < 4.)
				{
					continue;
				}
				if (AActor* Actor = Source.Actor.Get())
				{
					const FCombatAttackSpec Spec = Attack(*Actor, Source.Id, *Receiver.Get(), 0.01f);
					if (World.GetSubsystem<UWeaponAreaSubsystem>()->TryActivateArea(Actor->GetActorLocation(),
						*Area.Get(), Spec, MakeShared<FWeaponEffectAssetLease>()))
					{
						Source.LastSpawn = Now;
						++AreaAdmissions;
						++Active;
					}
					else
					{
						++AreaRejections;
					}
				}
			}
		}

		void Kill(ABaseEnemyCharacter& Enemy)
		{
			const int32 BaseGold = Enemy.EnemyRewardPayload.GoldReward;
			const FCombatAttackSpec Spec = Attack(*Player.Get(), PlayerSourceId, Enemy, 100000.f);
			FCombatHitRequest Request = FCombatHitRequest::Issue(FCombatTargetRef::Capture(&Enemy), Spec.AttackInstanceId);
			Request.DamageCauser = Player.Get();
			Request.ImpactPoint = Enemy.GetActorLocation();
			const uint32 Generation = Enemy.GetActivationGeneration();
			FCombatHitResolver::ResolveHit(Request, Spec);
			if (Enemy.WasGenerationKilled(Generation))
			{
				++Kills;
				ExpectedGold += BaseGold;
				return;
			}
			++FailedKills;
		}

		FIntVector Target;
		double Warmup;
		double Duration;
		TWeakObjectPtr<UWorld> WorldPtr;
		TWeakObjectPtr<ABornToEndureGameModeBase> Mode;
		TWeakObjectPtr<APlayerCharacter> Player;
		TWeakObjectPtr<UPlayerExperienceComponent> Experience;
		TWeakObjectPtr<AEnemySpawnDirector> Director;
		TWeakObjectPtr<ACombatExtensionReceiver> Receiver;
		TStrongObjectPtr<UClass> BulletClass;
		TStrongObjectPtr<UAreaWeaponEffectDataAsset> Area;
		TStrongObjectPtr<UObject> AreaCue;
		TArray<FSource> Sources;
		TArray<TWeakObjectPtr<ABaseProjectile>> Projectiles;
		TMap<TWeakObjectPtr<ABaseEnemyCharacter>, uint32> Lives;
		TArray<FSample> Samples;
		FGuid PlayerSourceId = FGuid::NewGuid();
		FString Failure;
		double StartedAt = 0.;
		double PreviousTime = 0.;
		double NextKill = 0.;
		double NextMemorySample = 0.;
		int32 InitialGold = 0;
		int32 Gold = 0;
		int32 ExpectedGold = 0;
		int32 NewLives = 0;
		int32 Reuses = 0;
		int32 ShotAdmissions = 0;
		int32 ShotRejections = 0;
		int32 AreaAdmissions = 0;
		int32 AreaRejections = 0;
		int32 Kills = 0;
		int32 FailedKills = 0;
		bool bStartedMode = false;
		bool bRenderAreaCue;
	};

	class FVerifyEnemyDensity final : public IAutomationLatentCommand
	{
	public:
		explicit FVerifyEnemyDensity(FAutomationTestBase& InTest) : Test(InTest) {}

		bool Update() override
		{
			if (FPlatformTime::Seconds() - Started > 45.)
			{
				const bool bCleanup = Run && Run->Stop();
				Test.AddError(FString::Printf(TEXT("Density deadline exceeded. Cleanup=%s"), bCleanup ? TEXT("Passed") : TEXT("Unknown")));
				return true;
			}
			if (!Run)
			{
				UWorld* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
				if (!World || !World->HasBegunPlay())
				{
					return false;
				}
				Run = MakeUnique<FEnemyDensityRun>(Tiers[0], 12., 6.);
				const FString Failure = Run->Start(*World);
				if (!Failure.IsEmpty())
				{
					Test.AddError(Failure);
					return true;
				}
				return false;
			}
			if (!Run->Tick())
			{
				return false;
			}
			const bool bCleanup = Run->Stop();
			Test.AddInfo(FString::Printf(TEXT("%s Cleanup=%s"), *Run->Describe(), bCleanup ? TEXT("Passed") : TEXT("Failed")));
			Test.TestTrue(TEXT("Density achieved simultaneous peaks and recycled all delivery types"), Run->CheckLifecycle());
			Test.TestTrue(TEXT("Density returned to idle"), bCleanup);
			return true;
		}

	private:
		FAutomationTestBase& Test;
		TUniquePtr<FEnemyDensityRun> Run;
		double Started = FPlatformTime::Seconds();
	};

	void StartDensityMeasurement(const TArray<FString>& Arguments, UWorld* World)
	{
		static TWeakPtr<FEnemyDensityRun> ActiveRun;
		int32 Tier = 0;
		if (!World || Arguments.Num() != 1 || !LexTryParseString(Tier, *Arguments[0])
			|| Tier < 0 || Tier >= UE_ARRAY_COUNT(Tiers) || ActiveRun.IsValid() || GIsAutomationTesting)
		{
			UE_LOG(LogTemp, Warning, TEXT("[StartDensityMeasurement] 격리 PIE에서 등급 0, 1, 2 중 하나 필요"));
			return;
		}
		const UGameViewportClient* Client = World->GetGameViewport();
		const IConsoleVariable* ScreenPercentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		const IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync"));
		const Scalability::FQualityLevels Quality = Scalability::GetQualityLevels();
		const int32 Groups[] = { Quality.ViewDistanceQuality, Quality.AntiAliasingQuality, Quality.ShadowQuality,
			Quality.GlobalIlluminationQuality, Quality.ReflectionQuality, Quality.PostProcessQuality,
			Quality.TextureQuality, Quality.EffectsQuality, Quality.FoliageQuality, Quality.ShadingQuality, Quality.LandscapeQuality };
		const bool bHigh = !TConstArrayView<int32>(Groups).ContainsByPredicate([](int32 Level) { return Level != 2; });
		if (!Client || !Client->Viewport || Client->Viewport->GetSizeXY() != FIntPoint(1920, 1080)
			|| !ScreenPercentage || !FMath::IsNearlyEqual(ScreenPercentage->GetFloat(), 100.f) || !VSync || VSync->GetInt() != 0
			|| !bHigh || !World->GetAudioDeviceRaw())
		{
			UE_LOG(LogTemp, Warning, TEXT("[StartDensityMeasurement] 1920x1080 PIE, High, 100%%, VSync 끔, 오디오 장치 필요"));
			return;
		}
		TSharedRef<FEnemyDensityRun> Run = MakeShared<FEnemyDensityRun>(Tiers[Tier], 30., 60., true);
		const FString Failure = Run->Start(*World);
		if (!Failure.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[StartDensityMeasurement] 측정 시작 실패: %s"), *Failure);
			return;
		}
		ActiveRun = Run;
		const FGuid Attempt = FGuid::NewGuid();
		UE_LOG(LogTemp, Display, TEXT("[StartDensityMeasurement] 측정 시작 ID=%s 등급=%d"), *Attempt.ToString(), Tier);
		FTSTicker::GetCoreTicker().AddTicker(TEXT("BTEEnemyDensity"), 0.f, [Run, Attempt](float)
		{
			if (!Run->Tick())
			{
				return true;
			}
			const bool bCleanup = Run->Stop();
			const bool bExport = Run->Export(Attempt, bCleanup);
			UE_LOG(LogTemp, Display, TEXT("[StartDensityMeasurement] 측정 종료 ID=%s Cleanup=%d Export=%d %s"),
				*Attempt.ToString(), bCleanup, bExport, *Run->Describe());
			return false;
		});
	}

	FAutoConsoleCommandWithWorldAndArgs DensityCommand(TEXT("BTE.Enemy.Density"),
		TEXT("Run one 30s warmup + 60s sample in fresh L_EnemyCombat PIE. Tier 0, 1, or 2."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartDensityMeasurement));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTEEnemyDensityTest, "BornToEndure.Enemy.Density",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTEEnemyDensityTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("Density requires an Editor without an active PIE world"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		DensityMap, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FVerifyEnemyDensity(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
