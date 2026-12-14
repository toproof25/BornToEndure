/**
 * @file EnemyCombatGameplayScenarios.cpp
 * @brief 실제 PIE에서 적 접촉, 전투 전달 및 보상 흐름을 단계별로 관찰합니다.
 */
#include "Tests/EnemyCombatFunctionalTest.h"

#include "Actors/EnemyGoldPickup.h"
#include "Actors/EnemySpawnDirector.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponAreaActor.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/Projectile/BulletProjectile.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "PlayerState/CombatPlayerState.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystem/WeaponAreaSubsystem.h"
#include "Tests/CombatExtensionFixture.h"

namespace
{
	FCombatAttackSpec MakeScenarioAttack(AActor& Source, AActor& Target, float Damage)
	{
		FCombatAttackSpec Attack;
		Attack.AttackInstanceId = FGuid::NewGuid();
		Attack.RootAttackId = Attack.AttackInstanceId;
		Attack.ProcAttackScopeId = Attack.RootAttackId;
		Attack.CascadeId = FGuid::NewGuid();
		Attack.DamageBeforeTargetModifiers = Damage;
		Attack.DamageContext.SourceActor = &Source;
		Attack.DamageContext.SourceSide = ICombatReceiver::GetSide(&Source);
		Attack.DamageContext.SourceInstanceId = FGuid::NewGuid();
		Attack.DamageContext.Target = FCombatTargetRef::Capture(&Target);
		Attack.DamageContext.CapturePlayerCredit(&Source);
		if (const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(&Source))
		{
			Attack.DamageContext.SourcePetRowName = Pet->GetPetRowName();
			Attack.DamageContext.SourcePetInstanceId = Pet->GetPetInstanceId();
		}
		return Attack;
	}

	FCombatHitResult DeliverScenarioHit(const FCombatAttackSpec& Attack, AActor& Target, AActor& Source)
	{
		FCombatHitRequest Request = FCombatHitRequest::Issue(FCombatTargetRef::Capture(&Target), Attack.AttackInstanceId);
		Request.DamageCauser = &Source;
		Request.ImpactPoint = Target.GetActorLocation();
		return FCombatHitResolver::ResolveHit(Request, Attack);
	}

	FWeaponEffectBinding BindScenarioEffect(UWeaponEffectDataAsset& Definition, FName Name)
	{
		FWeaponEffectBinding Binding;
		Binding.BindingId = Name;
		Binding.EffectId = Name;
		Binding.EffectDefinition = &Definition;
		Binding.Trigger = EWeaponEffectTrigger::OnDamageApplied;
		Binding.ProcScope = EWeaponProcScope::PerAttack;
		Binding.Chance = 1.f;
		return Binding;
	}

	UPlayerExperienceComponent* ExperienceOf(APlayerCharacter& Player)
	{
		const ACombatPlayerState* State = Player.GetPlayerState<ACombatPlayerState>();
		return State ? State->GetPlayerExperienceComponent() : nullptr;
	}
}

bool AEnemyCombatFunctionalTest::Require(bool bCondition, const TCHAR* Failure)
{
	if (!bCondition)
	{
		FinishTest(EFunctionalTestResult::Failed, FString::Printf(TEXT("Step=%d %s"), Step, Failure));
	}
	return bCondition;
}

void AEnemyCombatFunctionalTest::AdvanceStep()
{
	++Step;
	StepStarted = GetWorld()->GetTimeSeconds();
}

void AEnemyCombatFunctionalTest::StartGameplayScenario()
{
	Step = 0;
	Confirmations = 0;
	HitTimes.Reset();
	HitHealth.Reset();
	StepStarted = GetWorld()->GetTimeSeconds();
	Player = Cast<APlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Require(Player.IsValid() && Player->GetPlayerHealthComp(), TEXT("Gameplay Player 준비 실패")))
	{
		return;
	}
	bInitialInvincibility = Player->GetPlayerHealthComp()->GetIsInvincible();
	if (UPetManagerComponent* Manager = Player->GetPetManagerComp())
	{
		Pet = Manager->GetActivePet();
		if (!Pet.IsValid())
		{
			// 실제 Manager의 Pet 및 시작 무기 준비 요청 사용
			const TWeakObjectPtr<AEnemyCombatFunctionalTest> WeakTest(this);
			const TWeakObjectPtr<UPetManagerComponent> WeakManager(Manager);
			PendingPetSpawn = Manager->RequestSpawnAndAddPet(TEXT("Pet_01"), TSoftObjectPtr<UPetBaseDataAsset>(
				FSoftObjectPath(TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"))),
				[WeakTest, WeakManager](FGuid Request, APetCompanionCharacter* Spawned)
				{
					AEnemyCombatFunctionalTest* Test = WeakTest.Get();
					if (!Test || Request != Test->PendingPetSpawn || !Test->bOwnsRun)
					{
						if (Spawned && WeakManager.IsValid())
						{
							WeakManager->RemovePet(Spawned);
						}
						return;
					}
					Test->PendingPetSpawn.Invalidate();
					Test->Pet = Spawned;
					Test->bOwnsPet = IsValid(Spawned);
					Test->BeginGameplayScenario();
				});
			if (Require(PendingPetSpawn.IsValid(), TEXT("Pet 준비 요청을 등록할 수 없음")))
			{
				RequestPIECancellation(TEXT("Loading"));
			}
			return;
		}
	}
	BeginGameplayScenario();
}

void AEnemyCombatFunctionalTest::BeginGameplayScenario()
{
	if (!Require(Pet.IsValid() && Pet->IsPetAlive(), TEXT("실제 Pawn의 소유 Pet 준비 실패")))
	{
		return;
	}
	if (Scenario == EEnemyCombatScenario::Chain)
	{
		return;
	}
	if (Scenario == EEnemyCombatScenario::Contact)
	{
		Pet->SetActorLocation(FVector(0, 4400, 100));
		Pet->GetCharacterMovement()->DisableMovement();
	}
	Mode->StartGame();
	Require(Mode->SkipToNextWave(), TEXT("웨이브 시작 실패"));
}

bool AEnemyCombatFunctionalTest::RequestPIECancellation(const TCHAR* Phase)
{
	FString RequestedPhase;
	if (Scenario != EEnemyCombatScenario::Contact
		|| !FParse::Value(FCommandLine::Get(), TEXT("BTEEnemyCancel="), RequestedPhase) || RequestedPhase != Phase)
	{
		return false;
	}
	if (Require(GEditor && GEditor->PlayWorld == GetWorld(), TEXT("취소 대상 PIE 월드 불일치")))
	{
		AddAttemptEvidence(TEXT("CancelRequested"), TEXT("Running"), TEXT("Incomplete"), TEXT("NotRun"), Phase);
		GEditor->RequestEndPlayMap();
	}
	return true;
}

void AEnemyCombatFunctionalTest::TickGameplayScenario()
{
	if (PendingPetSpawn.IsValid())
	{
		return;
	}
	if (!Require(Player.IsValid() && Mode.IsValid(), TEXT("Gameplay 월드 준비 상태 유실")))
	{
		return;
	}
	const double Elapsed = GetWorld()->GetTimeSeconds() - StepStarted;
	if (Scenario == EEnemyCombatScenario::Chain)
	{
		TickChain(Elapsed);
		return;
	}
	if (!Subject.IsValid() && Step == 0)
	{
		for (TActorIterator<ABaseEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsCombatReady() && It->UsesPreparedPursuit())
			{
				Subject = *It;
				SubjectGeneration = It->GetActivationGeneration();
				FirstPosition = It->GetActorLocation();
				if (Scenario == EEnemyCombatScenario::Contact)
				{
					if (AEnemySpawnDirector* Director = Cast<AEnemySpawnDirector>(
						UGameplayStatics::GetActorOfClass(this, AEnemySpawnDirector::StaticClass())))
					{
						Director->StopWeaveSpawning();
					}
				}
				break;
			}
		}
		if (!Subject.IsValid())
		{
			return;
		}
	}
	if (Scenario == EEnemyCombatScenario::Contact)
	{
		TickContact(Elapsed);
	}
	else
	{
		TickRewards(Elapsed);
	}
}

void AEnemyCombatFunctionalTest::TickContact(double Elapsed)
{
	ABaseEnemyCharacter* Enemy = Subject.Get();
	UPlayerHealthComponent* Health = Player->GetPlayerHealthComp();
	if (!Require(Enemy && Enemy->IsActiveEnemyGeneration(SubjectGeneration), TEXT("접촉 적 세대 유실")))
	{
		return;
	}
	const auto PlacePlayer = [this, Enemy](const FVector& Offset)
	{
		Player->SetActorLocation(Enemy->GetActorLocation() + Offset, false, nullptr, ETeleportType::TeleportPhysics);
	};
	const double Reach = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius()
		+ Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + 4.0;
	switch (Step)
	{
	case 0:
		// 텔레포트 전 실제 추적 이동을 관찰
		if (FVector::Dist2D(FirstPosition, Enemy->GetActorLocation()) > 100.f
			&& FVector::Dist2D(Player->GetActorLocation(), Enemy->GetActorLocation())
				< FVector::Dist2D(Player->GetActorLocation(), FirstPosition))
		{
			PreviousHealth = Health->GetCurrentHealth();
			PlacePlayer(FVector(Reach, 0, 0));
			AdvanceStep();
		}
		break;
	case 1:
		if (Health->GetCurrentHealth() < PreviousHealth)
		{
			if (RequestPIECancellation(TEXT("ActiveContact")))
			{
				return;
			}
			PreviousHealth = Health->GetCurrentHealth();
			AdvanceStep();
		}
		break;
	case 2:
		if (Health->GetCurrentHealth() < PreviousHealth
			&& Require(Elapsed >= 2.25, TEXT("유지 접촉에서 공격 주기보다 이른 피해")))
		{
			PreviousHealth = Health->GetCurrentHealth();
			PlacePlayer(FVector(0, 0, 450));
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
			AdvanceStep();
		}
		break;
	case 3:
		if (Elapsed >= 3.1 && Require(Health->GetCurrentHealth() == PreviousHealth, TEXT("수직 이격 피해")))
		{
			AStaticMeshActor* Blocker = GetWorld()->SpawnActor<AStaticMeshActor>(
				Enemy->GetActorLocation() + FVector(Reach * 0.5, 0, 0), FRotator::ZeroRotator);
			if (!Require(Blocker != nullptr, TEXT("접촉 차폐 벽 생성 실패")))
			{
				return;
			}
			Wall = Blocker;
			FixtureActors.Add(Blocker);
			UStaticMeshComponent* Mesh = Blocker->GetStaticMeshComponent();
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
			Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Blocker->SetActorScale3D(FVector(0.08, 5, 4));
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			PlacePlayer(FVector(Reach, 0, 0));
			AdvanceStep();
		}
		break;
	case 4:
		if (Elapsed >= 0.45 && Require(Health->GetCurrentHealth() == PreviousHealth, TEXT("벽으로 차폐된 접촉 피해")))
		{
			Health->SetInvincible(true);
			Wall->Destroy();
			AdvanceStep();
		}
		break;
	case 5:
		if (Elapsed >= 0.45 && Require(Health->GetCurrentHealth() == PreviousHealth, TEXT("무적 중 피해")))
		{
			Health->SetInvincible(false);
			AdvanceStep();
		}
		break;
	case 6:
		if (Health->GetCurrentHealth() < PreviousHealth)
		{
			InitialSpeed = Enemy->GetCharacterMovement()->MaxWalkSpeed;
			PreviousHealth = Health->GetCurrentHealth();
			FCombatDamageContext StatusContext = MakeScenarioAttack(*Player.Get(), *Enemy, 0.f).DamageContext;
			FCombatStatusEffectSpec Slow;
			Slow.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Frostbite"));
			Slow.DurationSeconds = 0.55f;
			Slow.MoveSpeed.bEnabled = true;
			Slow.MoveSpeed.Reduction = 50.f;
			if (!Require(Enemy->TryApplyCombatStatus(Slow, StatusContext)
				&& FMath::IsNearlyEqual(Enemy->GetCharacterMovement()->MaxWalkSpeed, InitialSpeed - 50.f),
				TEXT("상태 효과 이동 속도 보정 실패")))
			{
				return;
			}
			FCombatStatusEffectSpec Stun;
			Stun.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Stunned"));
			Stun.DurationSeconds = 0.8f;
			if (Require(Enemy->TryApplyCombatStatus(Stun, StatusContext)
				&& Enemy->GetCharacterMovement()->MaxWalkSpeed == 0.f, TEXT("기절 중 이동 정지 실패")))
			{
				AdvanceStep();
			}
		}
		break;
	case 7:
		if (Elapsed >= 0.95 && Require(FMath::IsNearlyEqual(Enemy->GetCharacterMovement()->MaxWalkSpeed, InitialSpeed)
			&& Health->GetCurrentHealth() == PreviousHealth, TEXT("기절 해제 속도 또는 억제된 피해 불일치")))
		{
			AdvanceStep();
		}
		break;
	case 8:
		if (!Require(Pet.IsValid() && Pet->IsPetAlive(), TEXT("접촉 우선순위용 Pet 유실")))
		{
			return;
		}
		PreviousPetHealth = Pet->GetStatComponent()->GetCurrentHealth();
		PlacePlayer(FVector(Reach + 3, 0, 0));
		Pet->SetActorLocation(Enemy->GetActorLocation() - FVector(Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius()
			+ Pet->GetCapsuleComponent()->GetScaledCapsuleRadius() + 1.f, 0, 0));
		Pet->GetCharacterMovement()->DisableMovement();
		AdvanceStep();
		break;
	case 9:
		if (!Require(Pet.IsValid() && Health->GetCurrentHealth() == PreviousHealth, TEXT("가까운 Pet 대신 Player가 피해를 받음")))
		{
			return;
		}
		if (Pet->GetStatComponent()->GetCurrentHealth() < PreviousPetHealth)
		{
			const FCombatAttackSpec Lethal = MakeScenarioAttack(*Enemy, *Pet.Get(), 100000.f);
			if (Require(DeliverScenarioHit(Lethal, *Pet.Get(), *Enemy).AppliedDamage > 0.f
				&& Pet->GetLifeState() == EPetLifeState::Downed, TEXT("Pet Downed 전환 실패")))
			{
				AdvanceStep();
			}
		}
		break;
	case 10:
		if (Health->GetCurrentHealth() < PreviousHealth)
		{
			const FCombatAttackSpec Lethal = MakeScenarioAttack(*Enemy, *Player.Get(), 100000.f);
			DeliverScenarioHit(Lethal, *Player.Get(), *Enemy);
			if (Require(Health->GetIsDead() && Mode->GetGameState() == EGameState::GameOver,
				TEXT("Player 사망이나 Gameplay 런 종료 누락")))
			{
				FinishTest(EFunctionalTestResult::Succeeded,
					TEXT("Pursuit, entry, repeated contact, vertical and wall rejection, invincibility recovery, stun/resume, nearest Pet, Downed and Player death"));
			}
		}
		break;
	}
}

void AEnemyCombatFunctionalTest::TickRewards(double Elapsed)
{
	UPlayerExperienceComponent* Experience = ExperienceOf(*Player.Get());
	ACombatPlayerState* State = Player->GetPlayerState<ACombatPlayerState>();
	if (!Require(Experience && State && Pet.IsValid(), TEXT("실제 보상 수신자 또는 Pet 누락")))
	{
		return;
	}
	if (Step == 0 || Step == 2 || Step == 4)
	{
		if (Step != 0)
		{
			for (TActorIterator<ABaseEnemyCharacter> It(GetWorld()); It; ++It)
			{
				if (It->IsCombatReady() && It->UsesPreparedPursuit())
				{
					Subject = *It;
					SubjectGeneration = It->GetActivationGeneration();
					break;
				}
			}
		}
		ABaseEnemyCharacter* Enemy = Subject.Get();
		if (!Enemy || !Enemy->IsCombatReady())
		{
			return;
		}
		Confirmations = 0;
		bCompetingHitRejected = false;
		InitialExp = Experience->GetCurrentEXP() + Enemy->EnemyRewardPayload.ExpReward;
		InitialGold = Experience->GetCurrentGold() + Enemy->EnemyRewardPayload.GoldReward;
		InitialPetDamage = State->GetPetDamageStats().FindRef(Pet->GetPetRowName());
		ExpectedPetDamage = Step == 2 ? Enemy->GetManualDebugTargetHealth() : 0.f;
		Enemy->OnEnemyDeathConfirmed.AddWeakLambda(this, [this](ABaseEnemyCharacter* Dead, uint32 Generation)
		{
			if (Dead == Subject.Get() && Generation == SubjectGeneration && Player.IsValid())
			{
				++Confirmations;
				const FCombatAttackSpec Concurrent = MakeScenarioAttack(*Player.Get(), *Dead, 100000.f);
				bCompetingHitRejected = DeliverScenarioHit(Concurrent, *Dead, *Player.Get()).AppliedDamage == 0.f;
			}
		});
		if (Step == 2)
		{
			// 첫 DoT 틱의 치명 커밋 안에서 직접 공격을 재진입시켜 같은 프레임 경합 검증
			FCombatStatusEffectSpec Burn;
			Burn.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
			Burn.DurationSeconds = 1.f;
			Burn.PeriodicDamage.bEnabled = true;
			Burn.PeriodicDamage.Magnitude = 100000.f;
			Burn.PeriodicDamage.IntervalSeconds = 0.2f;
			Burn.PeriodicDamage.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
			if (!Require(Enemy->TryApplyCombatStatus(Burn, MakeScenarioAttack(*Pet.Get(), *Enemy, 0.f).DamageContext),
				TEXT("Pet 귀속 DoT 적용 실패")))
			{
				return;
			}
			AdvanceStep();
			return;
		}
		const FCombatAttackSpec Lethal = MakeScenarioAttack(*Player.Get(), *Enemy, 100000.f);
		if (Require(DeliverScenarioHit(Lethal, *Enemy, *Player.Get()).bKilled, TEXT("Player 치명 공격 실패")))
		{
			AdvanceStep();
		}
		return;
	}
	if (Step == 1 || Step == 3 || Step == 5)
	{
		if (Confirmations == 0 && Elapsed < 0.85)
		{
			return;
		}
		ABaseEnemyCharacter* Enemy = Subject.Get();
		if (!Require(Enemy && Confirmations == 1 && bCompetingHitRejected
			&& Enemy->WasGenerationKilled(SubjectGeneration) && !Enemy->IsActiveEnemyGeneration(SubjectGeneration)
			&& !Enemy->GetActorEnableCollision()
			&& FMath::IsNearlyEqual(Experience->GetCurrentEXP(), InitialExp)
			&& Experience->GetCurrentGold() == InitialGold
			&& FMath::IsNearlyEqual(State->GetPetDamageStats().FindRef(Pet->GetPetRowName()),
				InitialPetDamage + ExpectedPetDamage), TEXT("치명 확인, 시체 회수, XP/Gold 또는 Pet 집계 불일치")))
		{
			return;
		}
		Enemy->OnEnemyDeathConfirmed.RemoveAll(this);
		for (TActorIterator<AEnemyGoldPickup> It(GetWorld()); It; ++It)
		{
			if (It->GetActorEnableCollision())
			{
				Wall = *It;
				break;
			}
		}
		if (Step == 1)
		{
			AdvanceStep();
		}
		else if (Wall.IsValid())
		{
			Player->SetActorLocation(Wall->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			Step = 6;
			StepStarted = GetWorld()->GetTimeSeconds();
		}
		else
		{
			Subject.Reset();
			Step = 4;
		}
		return;
	}
	if (Elapsed >= 0.2 && Require(Experience->GetCurrentGold() == InitialGold + 5
		&& Wall.IsValid() && !Wall->GetActorEnableCollision(), TEXT("보너스 5 Gold 수집 또는 Pickup 회수 실패")))
	{
		const float ExpBeforeEnd = Experience->GetCurrentEXP();
		Mode->EndGame();
		if (Require(Experience->GetCurrentGold() == InitialGold + 5 && Experience->GetCurrentEXP() == ExpBeforeEnd,
			TEXT("런 정리 중 중복 또는 비정상 보상")))
		{
			FinishTest(EFunctionalTestResult::Succeeded,
				TEXT("Player and owned Pet DoT lethal paths, competing hit, exact XP and Gold, one confirmation, zero corpse, bonus pickup and Pet damage totals"));
		}
	}
}

void AEnemyCombatFunctionalTest::TickChain(double Elapsed)
{
	UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
	UWeaponAreaSubsystem* Areas = GetWorld()->GetSubsystem<UWeaponAreaSubsystem>();
	const FVector Center(0, 2800, 170);
	if (Step == 0)
	{
		ACombatExtensionReceiver* Target = GetWorld()->SpawnActor<ACombatExtensionReceiver>(Center, FRotator::ZeroRotator);
		Receiver = Target;
		FixtureActors.Add(Target);
		UClass* GameplayBullet = LoadClass<ABulletProjectile>(nullptr,
			TEXT("/Game/Bluepinrts/BP_BulletProjectile.BP_BulletProjectile_C"));
		Projectile = GameplayBullet ? Cast<ABaseProjectile>(Pool->RequestPoolActor(GameplayBullet)) : nullptr;
		if (!Require(Target && Projectile.IsValid(), TEXT("독립 수신자 또는 발사체 준비 실패")))
		{
			return;
		}
		Target->OnCommitted = [this]()
		{
			HitTimes.Add(GetWorld()->GetTimeSeconds());
			HitHealth.Add(Receiver->GetHealth());
		};
		Projectile->SetOwner(Player.Get());
		Projectile->ProjectileLifespan = 2.f;
		Projectile->SetActorLocation(Center - FVector(450, 0, 0));
		FPetAttackInfo Shot;
		Shot.AttackSpec = MakeScenarioAttack(*Player.Get(), *Target, 10.f);
		UPetFireWeaponItemDataAsset* WeaponDefinition = NewObject<UPetFireWeaponItemDataAsset>(this);
		UExplosionWeaponEffectDataAsset* Explosion = NewObject<UExplosionWeaponEffectDataAsset>(this);
		UStatusWeaponEffectDataAsset* Status = NewObject<UStatusWeaponEffectDataAsset>(this);
		UCombatStatusEffectDataAsset* Burn = NewObject<UCombatStatusEffectDataAsset>(this);
		FixtureDefinitions.Append({ WeaponDefinition, Explosion, Status, Burn });
		Burn->EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
		Burn->EffectSpec.DurationSeconds = 2.5f;
		Burn->EffectSpec.PeriodicDamage.bEnabled = true;
		Burn->EffectSpec.PeriodicDamage.Magnitude = 5.f;
		Burn->EffectSpec.PeriodicDamage.IntervalSeconds = 0.5f;
		Burn->EffectSpec.PeriodicDamage.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
		Status->StatusDefinition = Burn;
		Explosion->RadiusCm = 100.f;
		Explosion->OnHitEffects.Add(BindScenarioEffect(*Status, TEXT("Burn")));
		Shot.AttackSpec.EffectOwnerId = FSoftObjectPath(WeaponDefinition);
		Shot.AttackSpec.OnHitEffects.Add(BindScenarioEffect(*Explosion, TEXT("Explode")));
		Shot.RuntimeState = MakeShared<FRootAttackRuntimeState>(Shot.AttackSpec.CascadeId, 9, FCombatCascadeLimits{});
		if (Require(Projectile->TryFireProjectile(FProjectileData{}, Shot, FVector::ForwardVector), TEXT("실제 발사 실패")))
		{
			AdvanceStep();
		}
	}
	else if (Step == 1)
	{
		if (!HitTimes.IsEmpty() && GetWorld()->GetTimeSeconds() - HitTimes[0] >= 2.6)
		{
			if (!Require(HitHealth == TArray<float>{90.f, 80.f, 75.f, 70.f, 65.f, 60.f},
				TEXT("직격, 단일 폭발, 화상 틱 또는 루트 재발동 불일치")))
			{
				return;
			}
			for (int32 Index = 2; Index < HitTimes.Num(); ++Index)
			{
				if (!Require(FMath::IsNearlyEqual(HitTimes[Index] - HitTimes[0], (Index - 1) * 0.5, 0.09),
					TEXT("화상 틱 시각 불일치")))
				{
					return;
				}
			}
			// 첫 발이 반환된 실제 풀 인스턴스로 후속 발사를 검증
			ABaseProjectile* Reused = Projectile.IsValid() ? Cast<ABaseProjectile>(Pool->RequestPoolActor(Projectile->GetClass())) : nullptr;
			if (!Require(Reused && Reused == Projectile.Get() && Reused->GetOwner() == nullptr,
				TEXT("발사체 재사용 또는 소유자 초기화 실패")))
			{
				return;
			}
			Reused->SetActorLocation(Center - FVector(450, 0, 0));
			Reused->SetOwner(Player.Get());
			FPetAttackInfo PlainShot;
			PlainShot.AttackSpec = MakeScenarioAttack(*Player.Get(), *Receiver.Get(), 10.f);
			if (Require(Reused->TryFireProjectile(FProjectileData{}, PlainShot, FVector::ForwardVector), TEXT("재사용 발사 실패")))
			{
				AdvanceStep();
			}
		}
		else if (Elapsed > 2.2 && HitTimes.IsEmpty())
		{
			Require(false, TEXT("물리 발사체 충돌을 관찰하지 못함"));
		}
	}
	else if (Step == 2 && Elapsed >= 0.8)
	{
		if (!Require(HitHealth.Num() == 7 && Receiver->GetHealth() == 50.f, TEXT("재사용 발사에서 이전 폭발과 화상 재실행")))
		{
			return;
		}
		Pet->SetActorLocation(Center - FVector(240, 0, 0));
		Pet->GetCombatComponent()->SetActiveSkillOverride(TSoftObjectPtr<UPetActiveSkillDataAsset>(FSoftObjectPath(
			TEXT("/Game/Data/Pets/ActiveSkills/Test/DA_Skill_TestPowerShot.DA_Skill_TestPowerShot"))), TEXT("EnemyCombatChain"));
		AdvanceStep();
	}
	else if (Step == 3 && !Pet->GetCombatComponent()->IsActiveSkillLoading())
	{
		if (Require(Pet->GetCombatComponent()->TryUseActiveSkill(FCombatTargetRef::Capture(Receiver.Get())),
			TEXT("실제 Pet 액티브 스킬 시전 거부")))
		{
			AdvanceStep();
		}
	}
	else if (Step == 4 && HitHealth.Num() > 7)
	{
		if (!Require(Receiver->GetLastSource().SourcePetInstanceId == Pet->GetPetInstanceId()
			&& Receiver->GetHealth() < 50.f, TEXT("독립 수신자에 대한 Pet 스킬 피해 또는 소유 귀속 누락")))
		{
			return;
		}
		Receiver->ReuseLife();
		HitTimes.Reset();
		HitHealth.Reset();
		AActor* AreaSource = GetWorld()->SpawnActor<AActor>(Center + FVector(0, 300, 0), FRotator::ZeroRotator);
		Wall = AreaSource;
		FixtureActors.Add(AreaSource);
		if (!Require(AreaSource != nullptr, TEXT("장판 소유자 준비 실패")))
		{
			return;
		}
		UAreaWeaponEffectDataAsset* Area = NewObject<UAreaWeaponEffectDataAsset>(this);
		FixtureDefinitions.Add(Area);
		Area->RadiusCm = 100.f;
		Area->DurationSeconds = 1.5f;
		Area->TickIntervalSeconds = 0.5f;
		FCombatAttackSpec AreaAttack = MakeScenarioAttack(*AreaSource, *Receiver.Get(), 10.f);
		AreaAttack.DamageContext.SourceSide = ECombatSide::PlayerSide;
		if (Require(Areas->TryActivateArea(Center, *Area, AreaAttack, MakeShared<FWeaponEffectAssetLease>()),
			TEXT("실제 장판 가동 실패")))
		{
			AdvanceStep();
		}
	}
	else if (Step == 5)
	{
		if (HitHealth.Num() == 1 && Wall.IsValid())
		{
			Wall->Destroy();
		}
		if (Elapsed >= 1.75)
		{
			TArray<TWeakObjectPtr<AWeaponAreaActor>> ActiveAreas;
			Areas->GetActiveAreas(ActiveAreas);
			if (Require(HitHealth == TArray<float>{90.f, 80.f, 70.f} && ActiveAreas.IsEmpty() && !Wall.IsValid()
				&& FMath::IsNearlyEqual(HitTimes[0] - StepStarted, 0.5, 0.09)
				&& FMath::IsNearlyEqual(HitTimes[1] - StepStarted, 1.0, 0.09)
				&& FMath::IsNearlyEqual(HitTimes[2] - StepStarted, 1.5, 0.09),
				TEXT("장판 소유자 제거 후 틱 또는 만료/회수 불일치")))
			{
				FinishTest(EFunctionalTestResult::Succeeded,
					TEXT("Physical projectile, independent receiver, one explosion and timed burn, pool reuse, owned Pet skill and timed area after owner loss"));
			}
		}
	}
}

void AEnemyCombatFunctionalTest::CleanupGameplayScenario()
{
	PendingPetSpawn.Invalidate();
	if (Subject.IsValid())
	{
		Subject->OnEnemyDeathConfirmed.RemoveAll(this);
	}
	if (Receiver.IsValid())
	{
		Receiver->OnCommitted = nullptr;
	}
	if (Projectile.IsValid() && !Projectile->IsHidden())
	{
		GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->ReturnPoolActor(Projectile.Get());
	}
	if (Scenario == EEnemyCombatScenario::Chain && GetWorld())
	{
		TArray<TWeakObjectPtr<AWeaponAreaActor>> ActiveAreas;
		GetWorld()->GetSubsystem<UWeaponAreaSubsystem>()->GetActiveAreas(ActiveAreas);
		for (const TWeakObjectPtr<AWeaponAreaActor>& Area : ActiveAreas)
		{
			if (Area.IsValid())
			{
				GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->ReturnPoolActor(Area.Get());
			}
		}
	}
	if (Player.IsValid())
	{
		if (bOwnsPet && Pet.IsValid())
		{
			Player->GetPetManagerComp()->RemovePet(Pet.Get());
		}
		if (Player->GetPlayerHealthComp()->GetIsInvincible() != bInitialInvincibility)
		{
			Player->GetPlayerHealthComp()->SetInvincible(bInitialInvincibility);
		}
		if (Player->GetCharacterMovement()->MovementMode == MOVE_Flying)
		{
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}
	bOwnsPet = false;
	for (const TWeakObjectPtr<AActor>& Actor : FixtureActors)
	{
		if (Actor.IsValid())
		{
			Actor->Destroy();
		}
	}
	FixtureActors.Reset();
	FixtureDefinitions.Reset();
	Subject.Reset();
	Wall.Reset();
	Player.Reset();
	Pet.Reset();
	Receiver.Reset();
	Projectile.Reset();
}
