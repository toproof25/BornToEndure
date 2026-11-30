/**
 * @file WeaponEffectTests.cpp
 * @brief 무기 효과 설정, 피격 실행 순서와 루트 공격의 발동·예산 상태를 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Containers/Ticker.h"
#include "Component/PlayerExperienceComponent.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Engine/DataTable.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Item/Weapon/BaseWeapon.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "TimerManager.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/CombatTypes.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
FWeaponEffectBinding MakeBinding(FName BindingId, EWeaponEffectTrigger Trigger, UWeaponEffectDataAsset* Definition)
{
	FWeaponEffectBinding Binding;
	Binding.EffectId = FName(TEXT("P07_TestEffect"));
	Binding.BindingId = BindingId;
	Binding.Trigger = Trigger;
	Binding.EffectDefinition = Definition;
	return Binding;
}

bool HasValidationIssue(const FDataValidationContext& Context, const TCHAR* Text)
{
	return Context.GetIssues().ContainsByPredicate([Text](const FDataValidationContext::FIssue& Issue)
	{
		return Issue.Message.ToString().Contains(Text);
	});
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponEffectValidationTest, "BornToEndure.Pet.P07.WeaponEffectValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponEffectValidationTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UPetWeaponItemDataAsset> Weapon(NewObject<UPetWeaponItemDataAsset>());
	const TStrongObjectPtr<UCombatStatusEffectDataAsset> Wet(NewObject<UCombatStatusEffectDataAsset>());
	const TStrongObjectPtr<UStatusWeaponEffectDataAsset> Status(NewObject<UStatusWeaponEffectDataAsset>());
	const TStrongObjectPtr<UWeaponDamageModifierEffectDataAsset> Modifier(NewObject<UWeaponDamageModifierEffectDataAsset>());
	Wet->EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Wet"));
	Wet->EffectSpec.DurationSeconds = 5.f;
	Status->StatusDefinition = Wet.Get();
	Weapon->OnHitEffects.Add(MakeBinding(TEXT("WetOnHit"), EWeaponEffectTrigger::OnHitConfirmed, Status.Get()));
	Weapon->OnHitEffects.Add(MakeBinding(TEXT("WetOnDamage"), EWeaponEffectTrigger::OnDamageApplied, Status.Get()));
	Weapon->EventEffects.Add(MakeBinding(TEXT("Scale"), EWeaponEffectTrigger::BeforeDamage, Modifier.Get()));

	// 공유 말단, 허용 배열과 트리거 검증
	FDataValidationContext SharedLeaf;
	TestTrue(TEXT("서로 다른 바인딩의 공유 말단 및 BeforeDamage 허용"), Weapon->IsDataValid(SharedLeaf) == EDataValidationResult::Valid);
	TestEqual(TEXT("공유 참조 순환 오인 없음"), SharedLeaf.GetNumErrors(), uint32(0));

	Weapon->OnHitEffects[0].Trigger = EWeaponEffectTrigger::OnEquip;
	Weapon->EventEffects[0].BindingId = Weapon->OnHitEffects[0].BindingId;
	Weapon->OnHitEffects[1].EffectDefinition.Reset();
	Status->StatusDefinition.Reset();
	Status->OnHitEffects.Add(MakeBinding(TEXT("Cycle"), EWeaponEffectTrigger::OnHitConfirmed, Status.Get()));

	// 배열·트리거·참조·순환 진단 확인
	FDataValidationContext Invalid;
	TestTrue(TEXT("무기 바인딩 구성 거부"), Weapon->IsDataValid(Invalid) == EDataValidationResult::Invalid);
	TestTrue(TEXT("잘못된 배열 진단"), HasValidationIssue(Invalid, TEXT("효과 배열과 트리거 불일치")));
	TestTrue(TEXT("정의가 지원하지 않는 트리거 진단"), HasValidationIssue(Invalid, TEXT("효과 정의가 트리거를 지원하지 않음")));
	TestTrue(TEXT("두 배열의 중복 ID 진단"), HasValidationIssue(Invalid, TEXT("바인딩 ID 누락 또는 중복")));
	TestTrue(TEXT("효과 정의 누락 진단"), HasValidationIssue(Invalid, TEXT("효과 정의 참조 누락")));
	TestTrue(TEXT("상태 정의 누락 진단"), HasValidationIssue(Invalid, TEXT("상태이상 정의 누락")));
	TestTrue(TEXT("말단의 하위 효과 진단"), HasValidationIssue(Invalid, TEXT("말단 효과에 하위 적중 목록")));
	TestTrue(TEXT("순환 참조 진단"), HasValidationIssue(Invalid, TEXT("효과 정의 순환 참조")));
	UE_LOG(LogTemp, Display, TEXT("[FWeaponEffectValidationTest] [P07][M01] 효과 그래프 검증 정상오류=%u 무효오류=%u"),
		SharedLeaf.GetNumErrors(), Invalid.GetNumErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponEffectDispatchTest, "BornToEndure.Pet.P07.WeaponEffectDispatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponEffectDispatchTest::RunTest(const FString& Parameters)
{
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	Instance->AddToRoot();
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::EndPlayInEditor);
		Instance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		Instance->RemoveFromRoot();
	};

	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	if (!TestTrue(TEXT("격리 월드의 게임 모드 설정"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	const FGameplayTag Fire = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	const FGameplayTag WetTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Wet"));
	ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
	FEnemyDataRow Row {};
	Row.Health = 1200.f;
	FEnemyElementResistanceEntry Resistance {};
	Resistance.ElementTag = Fire;
	Resistance.ResistanceValue = .25f;
	Row.ElementResistances.Add(Resistance);
	if (!TestNotNull(TEXT("테스트 대상 생성"), Enemy)
		|| !TestTrue(TEXT("테스트 대상 준비"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady()))
	{
		return false;
	}
	UCombatStatusEffectComponent* TargetStatus = Enemy->FindComponentByClass<UCombatStatusEffectComponent>();
	if (!TestNotNull(TEXT("상태이상 수신 컴포넌트"), TargetStatus))
	{
		return false;
	}

	// 발사 시 보정된 피해와 로드된 바인딩으로 피격 요청 구성
	const TStrongObjectPtr<UPetWeaponItemDataAsset> Weapon(NewObject<UPetWeaponItemDataAsset>());
	const TStrongObjectPtr<UWeaponDamageModifierEffectDataAsset> Modifier(NewObject<UWeaponDamageModifierEffectDataAsset>());
	const TStrongObjectPtr<UStatusWeaponEffectDataAsset> Status(NewObject<UStatusWeaponEffectDataAsset>());
	const TStrongObjectPtr<UCombatStatusEffectDataAsset> Wet(NewObject<UCombatStatusEffectDataAsset>());
	Modifier->DamageMultiplier = 3.f;
	Wet->EffectSpec.StatusTag = WetTag;
	Wet->EffectSpec.DurationSeconds = 5.f;
	Status->StatusDefinition = Wet.Get();

	constexpr int32 Seed = 42;
	FCombatAttackSpec Spec;
	Spec.DamageBeforeTargetModifiers = 220.f;
	Spec.DamageContext.Element = Fire;
	Spec.RootAttackId = FGuid::NewGuid();
	Spec.ProcAttackScopeId = Spec.RootAttackId;
	Spec.CascadeId = Spec.RootAttackId;
	Spec.EffectOwnerId = FSoftObjectPath(Weapon.Get());
	Spec.BeforeDamageEffects.Add(MakeBinding(TEXT("Scale"), EWeaponEffectTrigger::BeforeDamage, Modifier.Get()));
	FWeaponEffectBinding& StatusBinding = Spec.OnHitEffects.Add_GetRef(MakeBinding(TEXT("Wet"), EWeaponEffectTrigger::OnDamageApplied, Status.Get()));
	StatusBinding.ProcScope = EWeaponProcScope::PerAttack;
	StatusBinding.Chance = (1.f + FRandomStream(Seed).GetFraction()) * .5f;
	FRootAttackRuntimeState State(Spec.CascadeId, Seed, FCombatCascadeLimits());
	FCombatHitRequest Request;
	Request.Target = FCombatTargetRef::Capture(Enemy);
	Request.AttackId = FGuid::NewGuid();

	const FCombatHitResult Hit = FCombatHitResolver::ResolveHit(Request, Spec, &State);
	TestTrue(TEXT("정상 피격"), Hit.bAcceptedHit);
	TestEqual(TEXT("스냅샷220 × 배율3 × Fire 저항 후 75%"), Hit.AppliedDamage, 495.f);
	TestTrue(TEXT("실피해에 상태 적용"), TargetStatus->HasStatus(WetTag));
	TestEqual(TEXT("상태이상 발동 추첨 한 번"), State.GetRngDrawCount(), 1);
	Spec.BeforeDamageEffects[0].Chance = .5f;
	TestFalse(TEXT("같은 타격 재요청 거부"), FCombatHitResolver::ResolveHit(Request, Spec, &State).bAcceptedHit);

	// 재활성화 이전 세대 요청과 실피해 없는 유효 명중 구분
	IPoolable::Execute_DeactivateActor(Enemy);
	IPoolable::Execute_ActivateActor(Enemy);
	Row.ElementResistances[0].ResistanceValue = 1.f;
	if (!TestTrue(TEXT("면역 세대 준비"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady()))
	{
		return false;
	}
	Request.AttackId = FGuid::NewGuid();
	TestFalse(TEXT("이전 세대 요청 거부"), FCombatHitResolver::ResolveHit(Request, Spec, &State).bAcceptedHit);
	Spec.BeforeDamageEffects[0].Chance = 1.f;
	StatusBinding.ProcScope = EWeaponProcScope::PerHitTarget;
	Request.Target = FCombatTargetRef::Capture(Enemy);
	const FCombatHitResult Resisted = FCombatHitResolver::ResolveHit(Request, Spec, &State);
	TestTrue(TEXT("저항 100%여도 명중 확정"), FWeaponEffectExecutor::MatchesHitTrigger(EWeaponEffectTrigger::OnHitConfirmed, Resisted));
	TestEqual(TEXT("저항 100% 실피해"), Resisted.AppliedDamage, 0.f);
	TestFalse(TEXT("실피해 트리거 미발동"), FWeaponEffectExecutor::MatchesHitTrigger(EWeaponEffectTrigger::OnDamageApplied, Resisted));
	TestFalse(TEXT("실피해 없는 타격에는 상태 없음"), TargetStatus->HasStatus(WetTag));
	TestEqual(TEXT("중복·이전 세대·실피해 0은 추가 난수를 소비하지 않음"), State.GetRngDrawCount(), 1);

	StatusBinding.Trigger = EWeaponEffectTrigger::OnHitConfirmed;
	StatusBinding.ProcScope = EWeaponProcScope::PerAttack;
	Request.AttackId = FGuid::NewGuid();
	TestTrue(TEXT("명중 트리거의 0 피해 처리"), FCombatHitResolver::ResolveHit(Request, Spec, &State).bAcceptedHit);
	TestTrue(TEXT("피해 0에도 명중 트리거로 상태 적용"), TargetStatus->HasStatus(WetTag));
	TestEqual(TEXT("동일 공격 범위의 발동 결과 재사용"), State.GetRngDrawCount(), 1);

	Spec.DamageContext.Element = FGameplayTag();
	Spec.DamageBeforeTargetModifiers = 1000.f;
	Request.AttackId = FGuid::NewGuid();
	const FCombatHitResult Lethal = FCombatHitResolver::ResolveHit(Request, Spec, &State);
	TestTrue(TEXT("사망 처리로 처치 트리거 확정"), FWeaponEffectExecutor::MatchesHitTrigger(EWeaponEffectTrigger::OnKill, Lethal));
	TestFalse(TEXT("사망한 세대에 상태 잔류 없음"), TargetStatus->HasStatus(WetTag));

	// 기본 피해 보존과 파생 타격 제한을 실제 수신 경로에서 확인
	IPoolable::Execute_ActivateActor(Enemy);
	if (!TestTrue(TEXT("파생 타격 테스트 세대 준비"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady()))
	{
		return false;
	}
	Spec.DamageBeforeTargetModifiers = 20.f;
	Spec.OnHitEffects.Reset();
	FCombatCascadeLimits TightLimits;
	TightLimits.MaxHitRequestsPerCascade = 1;
	FRootAttackRuntimeState TightState(Spec.CascadeId, Seed, TightLimits);
	Request.Target = FCombatTargetRef::Capture(Enemy);
	Request.AttackId = FGuid::NewGuid();
	TestEqual(TEXT("한도 내 원본 피해"), FCombatHitResolver::ResolveHit(Request, Spec, &TightState).AppliedDamage, 60.f);
	Spec.EffectDepth = 1;
	Spec.DamageContext.Origin = ECombatAttackOrigin::EffectChild;
	Request.AttackId = FGuid::NewGuid();
	TestTrue(TEXT("파생 스펙 예약"), TightState.CascadeBudget.TryBeginDerivedSpec(Spec.EffectDepth));
	TestFalse(TEXT("한도 초과 파생 타격 거부"), FCombatHitResolver::ResolveHit(Request, Spec, &TightState).bAcceptedHit);
	TestFalse(TEXT("상태 부재 파생 타격 거부"), FCombatHitResolver::ResolveHit(Request, Spec).bAcceptedHit);
	Spec.EffectDepth = 0;
	Spec.DamageContext.Origin = ECombatAttackOrigin::BasicAttack;
	TestEqual(TEXT("거부했던 ID로 추가 기본 타격 처리"), FCombatHitResolver::ResolveHit(Request, Spec, &TightState).AppliedDamage, 60.f);
	UE_LOG(LogTemp, Display, TEXT("[FWeaponEffectDispatchTest] [P07][M01] 피격 흐름 검증 실피해=%.2f 면역피해=%.2f 처치=%d 추첨=%d"),
		Hit.AppliedDamage, Resisted.AppliedDamage, Lethal.bKilled, State.GetRngDrawCount());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponEffectRuntimeTest, "BornToEndure.Pet.P07.WeaponEffectRuntime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponEffectRuntimeTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 317;
	FRandomStream Expected(Seed);
	const float First = Expected.GetFraction();
	const float Second = Expected.GetFraction();
	const float Chance = (First + Second) * .5f;
	const FGuid CascadeId = FGuid::NewGuid();
	FCombatCascadeLimits Limits;
	Limits.MaxCascadeDepth = 2;
	Limits.MaxDerivedAttackSpecsPerCascade = 2;
	Limits.MaxHitRequestsPerCascade = 2;
	FRootAttackRuntimeState State(CascadeId, Seed, Limits);
	const FWeaponProcKey Key{FGuid::NewGuid(), FSoftObjectPath(TEXT("/Game/P07/DA_WeaponA.DA_WeaponA")), TEXT("BindingA")};
	FWeaponProcKey OtherBinding = Key;
	OtherBinding.BindingId = TEXT("BindingB");

	// 같은 효과 정의를 공유해도 바인딩별 성공과 실패는 따로 저장
	const bool bFirst = State.TryRoll(Key, EWeaponProcScope::PerAttack, Chance);
	const bool bSecond = State.TryRoll(OtherBinding, EWeaponProcScope::PerAttack, Chance);
	TestEqual(TEXT("첫 바인딩의 시드 결과"), bFirst, First < Chance);
	TestEqual(TEXT("다른 바인딩 독립 추첨"), bSecond, Second < Chance);
	TestTrue(TEXT("실패와 성공을 각각 추첨"), bFirst != bSecond);
	for (int32 ExtraHit = 0; ExtraHit < 2; ++ExtraHit)
	{
		TestEqual(TEXT("첫 바인딩 결과 공유"), State.TryRoll(Key, EWeaponProcScope::PerAttack, Chance), bFirst);
		TestEqual(TEXT("두 번째 바인딩 결과 공유"), State.TryRoll(OtherBinding, EWeaponProcScope::PerAttack, Chance), bSecond);
	}
	TestEqual(TEXT("바인딩별 난수 한 번"), State.GetRngDrawCount(), 2);

	FWeaponProcKey OtherOwner = Key;
	OtherOwner.EffectOwnerId = FSoftObjectPath(TEXT("/Game/P07/DA_WeaponB.DA_WeaponB"));
	FWeaponProcKey OtherScope = Key;
	OtherScope.ProcAttackScopeId = FGuid::NewGuid();
	TestEqual(TEXT("다른 소유자의 추첨"), State.TryRoll(OtherOwner, EWeaponProcScope::PerAttack, Chance), Expected.GetFraction() < Chance);
	TestEqual(TEXT("다른 공격 범위의 추첨"), State.TryRoll(OtherScope, EWeaponProcScope::PerAttack, Chance), Expected.GetFraction() < Chance);
	TestEqual(TEXT("대상별 첫 추첨"), State.TryRoll(Key, EWeaponProcScope::PerHitTarget, Chance), Expected.GetFraction() < Chance);
	TestEqual(TEXT("대상별 두 번째 추첨"), State.TryRoll(Key, EWeaponProcScope::PerHitTarget, Chance), Expected.GetFraction() < Chance);
	TestFalse(TEXT("0% 거부"), State.TryRoll(Key, EWeaponProcScope::PerHitTarget, 0.f));
	TestTrue(TEXT("100% 성공"), State.TryRoll(Key, EWeaponProcScope::PerHitTarget, 1.f));
	TestFalse(TEXT("장착 인스턴스 없는 무기 쿨다운 거부"), State.TryRoll(Key, EWeaponProcScope::PerWeaponCooldown, 1.f));
	TestEqual(TEXT("경계 확률은 난수 소비 없음"), State.GetRngDrawCount(), 6);

	// 예산 초과 시 원본을 보존하고 새 연쇄에는 한도를 다시 적용
	TestEqual(TEXT("연쇄 ID"), State.CascadeBudget.GetCascadeId(), CascadeId);
	TestEqual(TEXT("공간 쿼리 기본 상한"), State.CascadeBudget.GetMaxTargetsPerAreaQuery(), 64);
	TestFalse(TEXT("깊이 상한 초과"), State.CascadeBudget.TryBeginDerivedSpec(3));
	TestTrue(TEXT("첫 파생 허용"), State.CascadeBudget.TryBeginDerivedSpec(1));
	TestTrue(TEXT("상한과 같은 깊이 허용"), State.CascadeBudget.TryBeginDerivedSpec(2));
	TestFalse(TEXT("세 번째 파생 거부"), State.CascadeBudget.TryBeginDerivedSpec(1));
	TestTrue(TEXT("원본 타격 허용"), State.CascadeBudget.TryConsumeHitRequest(false));
	TestTrue(TEXT("남은 예산의 파생 타격 허용"), State.CascadeBudget.TryConsumeHitRequest(true));
	TestFalse(TEXT("예산 소진 후 파생 타격 거부"), State.CascadeBudget.TryConsumeHitRequest(true));
	TestTrue(TEXT("예산 소진 후 원본 타격 유지"), State.CascadeBudget.TryConsumeHitRequest(false));

	FRootAttackRuntimeState Fresh(FGuid::NewGuid(), Seed, Limits);
	TestTrue(TEXT("새 연쇄의 파생 스펙 독립"), Fresh.CascadeBudget.TryBeginDerivedSpec(1));
	TestTrue(TEXT("새 연쇄의 파생 타격 독립"), Fresh.CascadeBudget.TryConsumeHitRequest(true));
	TestEqual(TEXT("새 연쇄의 난수 흐름 독립"), Fresh.TryRoll(Key, EWeaponProcScope::PerAttack, Chance), bFirst);
	TestEqual(TEXT("새 연쇄의 캐시 독립"), Fresh.GetRngDrawCount(), 1);
	UE_LOG(LogTemp, Display, TEXT("[FWeaponEffectRuntimeTest] [P07][M01] 확률·파생 예산 검증 시드=%d 성공=%d 실패=%d 추첨=%d"),
		Seed, bFirst || bSecond, !bFirst || !bSecond, State.GetRngDrawCount());
	return true;
}

namespace
{
constexpr double PreparationTimeoutSeconds = 20.0;

struct FPreparedWeaponFixture
{
	UGameInstance* Instance = nullptr;
	UWorld* World = nullptr;
	UPetManagerComponent* Manager = nullptr;
	UItemPoolSubsystem* Items = nullptr;
	TSharedPtr<FWeaponEffectAssetPreloader> Work;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> Weapon;
	TStrongObjectPtr<UStatusWeaponEffectDataAsset> Effect;
	TStrongObjectPtr<UCombatStatusEffectDataAsset> Wet;
	TStrongObjectPtr<UWeaponDamageModifierEffectDataAsset> Modifier;
	const double Deadline = FPlatformTime::Seconds() + PreparationTimeoutSeconds;

	bool Init()
	{
		Instance = NewObject<UGameInstance>(GEngine);
		Instance->AddToRoot();
		Instance->InitializeStandalone();
		World = Instance->GetWorld();
		const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
		if (!World->SetGameMode(URL))
		{
			return false;
		}
		World->CreateAISystem();
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
		World->GetTimerManager().Tick(0.f);

		UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
		UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr, TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
		Items = Instance->GetSubsystem<UItemPoolSubsystem>();
		APawn* Owner = World->SpawnActor<APawn>();
		if (!Items || !Table || !PetClass || !Owner)
		{
			return false;
		}
		Items->InitializeItemPoolSubsystem(DuplicateObject<UDataTable>(Table, Instance), 1);
		Manager = NewObject<UPetManagerComponent>(Owner);
		Owner->AddInstanceComponent(Manager);
		Manager->RegisterComponent();
		Manager->DefaultPetClass = PetClass;
		return true;
	}

	bool MakeWeaponData()
	{
		const FWeaponItemDataRow* FireRow = Items->GetWeaponItemDataRowByID(TEXT("Weapon_Fire_01"));
		const UPetFireWeaponItemDataAsset* Fire = FireRow
			? Cast<UPetFireWeaponItemDataAsset>(FireRow->WeaponItemDataAsset.LoadSynchronous()) : nullptr;
		if (!Fire)
		{
			return false;
		}
		Weapon.Reset(NewObject<UPetFireWeaponItemDataAsset>());
		Effect.Reset(NewObject<UStatusWeaponEffectDataAsset>());
		Wet.Reset(NewObject<UCombatStatusEffectDataAsset>());
		Modifier.Reset(NewObject<UWeaponDamageModifierEffectDataAsset>());
		Weapon->WeaponClass = Fire->WeaponClass;
		Weapon->ProjectileClass = Fire->ProjectileClass;
		Weapon->ProjectileData = Fire->ProjectileData;
		Weapon->AttackElement = Fire->AttackElement;
		Weapon->WeaponPrimaryAssetIds = Fire->WeaponPrimaryAssetIds;
		Wet->EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Wet"));
		Wet->EffectSpec.DurationSeconds = 5.f;
		Effect->StatusDefinition = Wet.Get();
		Modifier->DamageMultiplier = 2.f;
		Weapon->OnHitEffects.Add(MakeBinding(TEXT("Wet"), EWeaponEffectTrigger::OnDamageApplied, Effect.Get()));
		Weapon->OnHitEffects[0].ProcScope = EWeaponProcScope::PerAttack;
		Weapon->EventEffects.Add(MakeBinding(TEXT("Scale"), EWeaponEffectTrigger::BeforeDamage, Modifier.Get()));
		FWeaponItemDataRow Row = *FireRow;
		Row.WeaponItemDataAsset = Weapon.Get();
		Items->WeaponDataTable->AddRow(TEXT("P07_Prepared"), Row);
		return true;
	}

	~FPreparedWeaponFixture()
	{
		if (Work)
		{
			Work->Cancel();
		}
		if (Instance)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			Instance->RemoveFromRoot();
		}
	}
};

const TCHAR* TestPetPath = TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponPreparationTest, "BornToEndure.Pet.P07.WeaponPreparation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponPreparationTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPreparedWeaponFixture> Fixture = MakeShared<FPreparedWeaponFixture>();
	if (!TestTrue(TEXT("준비 테스트 초기화"), Fixture->Init() && Fixture->MakeWeaponData()))
	{
		return false;
	}
	Fixture->Weapon->OnHitEffects.Add(MakeBinding(TEXT("SharedWet"), EWeaponEffectTrigger::OnHitConfirmed, Fixture->Effect.Get()));
	FSoftObjectPath StatusPath(TEXT("/Game/Data/Status/DA_Status_Wet.DA_Status_Wet"));
	for (const TCHAR* Alternative : {TEXT("/Game/Data/Status/DA_Status_Plague.DA_Status_Plague"),
		TEXT("/Game/Data/Status/DA_Status_Frostbite.DA_Status_Frostbite")})
	{
		if (!StatusPath.ResolveObject())
		{
			break;
		}
		StatusPath = FSoftObjectPath(Alternative);
	}
	Fixture->Effect->StatusDefinition = TSoftObjectPtr<UCombatStatusEffectDataAsset>(StatusPath);
	const bool bColdStatus = !StatusPath.ResolveObject();

	struct FState
	{
		int32 Completed = 0;
		bool bReturned = false;
	};
	const TSharedRef<FState> State = MakeShared<FState>();
	const TWeakPtr<FPreparedWeaponFixture> WeakFixture = Fixture;
	const FSoftObjectPath Path(Fixture->Weapon.Get());
	Fixture->Work = FWeaponEffectAssetPreloader::Request(Path, {},
		[this, State, WeakFixture, Path, StatusPath, bColdStatus](TSharedPtr<const FWeaponEffectAssetLease> Lease, FString Error)
		{
			TestTrue(TEXT("요청 반환 후 비동기 완료"), State->bReturned);
			TestTrue(TEXT("공유 말단 준비 성공"), Lease && Error.IsEmpty());
			const bool bStatusLoaded = IsValid(Cast<UCombatStatusEffectDataAsset>(StatusPath.ResolveObject()));
			TestTrue(TEXT("하위 디스크 상태이상 DA가 준비 후 해소됨"), bStatusLoaded);
			UE_LOG(LogTemp, Display, TEXT("[FWeaponPreparationTest] [P07][M01][C1] 디스크 하위 리소스 경로=%s 요청전미로드=%d 완료후로드=%d"),
				*StatusPath.ToString(), bColdStatus, bStatusLoaded);
			const TSharedPtr<FPreparedWeaponFixture> Active = WeakFixture.Pin();
			if (!Active)
			{
				return;
			}
			Active->Effect->OnHitEffects.Add(MakeBinding(TEXT("Cycle"), EWeaponEffectTrigger::OnHitConfirmed, Active->Effect.Get()));
			Active->Work = FWeaponEffectAssetPreloader::Request(Path, {},
				[this, State, WeakFixture](TSharedPtr<const FWeaponEffectAssetLease> Cyclic, FString CycleError)
				{
					TestTrue(TEXT("런타임 순환 거부"), !Cyclic && CycleError.Contains(TEXT("순환")));
					const TSharedPtr<FPreparedWeaponFixture> Current = WeakFixture.Pin();
					if (!Current)
					{
						return;
					}
					Current->Work = FWeaponEffectAssetPreloader::Request({}, {},
						[this, State](TSharedPtr<const FWeaponEffectAssetLease> Invalid, FString MissingError)
						{
							TestTrue(TEXT("누락 리소스 준비 실패"), !Invalid && !MissingError.IsEmpty());
							++State->Completed;
						});
				});
		});
	State->bReturned = true;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, State]()
	{
		return State->Completed == 1 || (FPlatformTime::Seconds() >= Fixture->Deadline && !TestTrue(TEXT("준비 완료 대기"), false));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponPreparedCommitTest, "BornToEndure.Pet.P07.WeaponPreparedCommit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponPreparedCommitTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPreparedWeaponFixture> Fixture = MakeShared<FPreparedWeaponFixture>();
	if (!TestTrue(TEXT("지급 테스트 초기화"), Fixture->Init() && Fixture->MakeWeaponData()))
	{
		return false;
	}
	struct FState
	{
		bool bFinished = false;
		int32 Grants = 0;
		int32 Cancelled = 0;
	};
	const TSharedRef<FState> State = MakeShared<FState>();
	const TWeakPtr<FPreparedWeaponFixture> WeakFixture = Fixture;
	const FGuid SpawnRequest = Fixture->Manager->RequestSpawnAndAddPet(TEXT("Pet_02"),
		TSoftObjectPtr<UPetBaseDataAsset>(FSoftObjectPath(TestPetPath)),
		[this, State, WeakFixture](FGuid, APetCompanionCharacter* Pet)
		{
			const TSharedPtr<FPreparedWeaponFixture> Active = WeakFixture.Pin();
			if (!Active || !TestNotNull(TEXT("시작 무기 준비 후 Pet 등록"), Pet))
			{
				State->bFinished = true;
				return;
			}
			TestTrue(TEXT("시작 무기 Lease 보유"), Pet->GetCombatComponent()->DefaultWeaponClassTest->GetEffectAssetLease().IsValid());
			UPetItemComponent* Item = Pet->GetItemComponent();
			UPetManagerComponent* Manager = Active->Manager;
			Manager->OnPetItemReceived.AddLambda([State](APetCompanionCharacter*) { ++State->Grants; });
			UPlayerExperienceComponent* Money = NewObject<UPlayerExperienceComponent>(Manager->GetOwner());
			Manager->GetOwner()->AddInstanceComponent(Money);
			FEnemyRewardPayload Reward;
			Reward.GoldReward = 40;
			Money->OnEnemyKilledHandler(Reward);
			ABaseWeapon* InitialWeapon = Pet->GetCombatComponent()->DefaultWeaponClassTest.Get();
			const FGuid Superseded = Item->RequestWeaponPreparation(TEXT("Weapon_Fire_01"),
				[this, State](FGuid, bool bReady)
				{
					TestFalse(TEXT("대체된 요청 지급 불가"), bReady);
					++State->Cancelled;
				});
			const FGuid Latest = Item->RequestWeaponPreparation(TEXT("P07_Prepared"),
				[this, State, Manager, Pet, Money, InitialWeapon, Superseded](FGuid Id, bool bReady)
				{
					TestTrue(TEXT("최신 요청 준비"), bReady);
					TestEqual(TEXT("준비 중 골드 유지"), Money->GetCurrentGold(), 40);
					TestEqual(TEXT("준비 중 장착 유지"), Pet->GetCombatComponent()->DefaultWeaponClassTest.Get(), InitialWeapon);
					TestFalse(TEXT("대체된 요청 지급 거부와 골드 복구"), Money->TrySpendGoldForPurchase(10, [&]()
					{
						return Manager->TryGivePreparedWeaponToPet(Pet, TEXT("Weapon_Fire_01"), Superseded);
					}));
					TestEqual(TEXT("실패 후 골드 유지"), Money->GetCurrentGold(), 40);
					TestTrue(TEXT("최신 무기 지급과 골드 확정"), Money->TrySpendGoldForPurchase(10, [&]()
					{
						return Manager->TryGivePreparedWeaponToPet(Pet, TEXT("P07_Prepared"), Id);
					}));
					TestFalse(TEXT("같은 요청 재커밋 거부"), Manager->TryGivePreparedWeaponToPet(Pet, TEXT("P07_Prepared"), Id));
					TestEqual(TEXT("성공한 요청의 지급 통지 한 번"), State->Grants, 1);
					TestEqual(TEXT("성공한 요청만 차감"), Money->GetCurrentGold(), 30);

					const FGuid Removed = Pet->GetItemComponent()->RequestWeaponPreparation(TEXT("Weapon_Fire_01"),
						[this, State](FGuid, bool bAfterRemoval)
						{
							TestFalse(TEXT("Pet 제거 뒤 준비 결과 무효"), bAfterRemoval);
							State->bFinished = true;
						});
					if (!TestTrue(TEXT("제거 전 요청 등록"), Removed.IsValid()))
					{
						State->bFinished = true;
					}
					Manager->RemovePet(Pet);
				});
			TestTrue(TEXT("두 지급 요청 등록"), Superseded.IsValid() && Latest.IsValid());
		});
	TestTrue(TEXT("시작 Pet 준비 요청 등록"), SpawnRequest.IsValid());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, State]()
	{
		return (State->bFinished && State->Cancelled == 1)
			|| (FPlatformTime::Seconds() >= Fixture->Deadline && !TestTrue(TEXT("지급 완료 및 취소 통지 대기"), false));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponAttackLeaseTest, "BornToEndure.Pet.P07.WeaponAttackLease",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponAttackLeaseTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPreparedWeaponFixture> Fixture = MakeShared<FPreparedWeaponFixture>();
	if (!TestTrue(TEXT("공격 리소스 테스트 초기화"), Fixture->Init() && Fixture->MakeWeaponData()))
	{
		return false;
	}
	APetCompanionCharacter* Pet = Fixture->Manager->SpawnAndAddPet(TEXT("Pet_02"), TSoftObjectPtr<UPetBaseDataAsset>(FSoftObjectPath(TestPetPath)));
	if (!TestNotNull(TEXT("공격 테스트 Pet"), Pet))
	{
		return false;
	}
	const TSharedRef<bool> Done = MakeShared<bool>(false);
	UPetManagerComponent* Manager = Fixture->Manager;
	const TWeakPtr<FPreparedWeaponFixture> WeakFixture = Fixture;
	const FGuid Request = Pet->GetItemComponent()->RequestWeaponPreparation(TEXT("P07_Prepared"),
		[this, WeakFixture, Pet, Manager, Done](FGuid Id, bool bPrepared)
		{
			const TSharedPtr<FPreparedWeaponFixture> Active = WeakFixture.Pin();
			if (!Active || !TestTrue(TEXT("효과 무기 장착"), bPrepared && Manager->TryGivePreparedWeaponToPet(Pet, TEXT("P07_Prepared"), Id)))
			{
				*Done = true;
				return;
			}
			UWorld* World = Active->World;
			UPetCombatComponent* Combat = Pet->GetCombatComponent();
			UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
			const TSubclassOf<ABaseProjectile> Bullet = Active->Weapon->ProjectileClass;
			ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
			FEnemyDataRow Row {};
			Row.Health = 10000.f;
			Enemy->SetActorLocation(Pet->GetActorLocation() + FVector(200.f, 0.f, 0.f));
			if (!TestTrue(TEXT("피격자 준비"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady()))
			{
				*Done = true;
				return;
			}

			// 실제 무기 발사와 동일 스냅샷으로 만든 두 번째 전달체
			Combat->SetAttackTarget(Enemy);
			Combat->StopAttack();
			Combat->OnAttack(Enemy->GetActorLocation());
			ABaseProjectile* First = nullptr;
			if (const TArray<AActor*>* Bullets = Pool->GetActorPools().Find(Bullet))
			{
				for (AActor* Actor : *Bullets)
				{
					if (IsValid(Actor) && !Actor->IsHidden())
					{
						First = Cast<ABaseProjectile>(Actor);
						break;
					}
				}
			}
			ABaseProjectile* Second = Cast<ABaseProjectile>(Pool->RequestPoolActor(Bullet));
			if (!TestNotNull(TEXT("실제 발사체"), First) || !TestNotNull(TEXT("공유 스냅샷 발사체"), Second))
			{
				*Done = true;
				return;
			}
			const FPetAttackInfo& Snapshot = First->GetCurrentAttackInfo();
			TWeakPtr<const FWeaponEffectAssetLease> Lease = Snapshot.AssetLease;
			if (!TestTrue(TEXT("실제 공격의 효과 스냅샷과 상태"), Lease.IsValid() && Snapshot.RuntimeState.IsValid()
				&& Snapshot.AttackSpec.OnHitEffects.Num() == 1 && Snapshot.AttackSpec.BeforeDamageEffects.Num() == 1)
				|| !TestTrue(TEXT("같은 공격 스냅샷 재사용"), Second->TryFireProjectile(Active->Weapon->ProjectileData, Snapshot, FVector::ForwardVector)))
			{
				*Done = true;
				return;
			}
			const float ExpectedDamage = Snapshot.AttackSpec.DamageBeforeTargetModifiers * 2.f;
			TestTrue(TEXT("두 탄은 실행 상태와 Lease 공유"),
				Snapshot.RuntimeState == Second->GetCurrentAttackInfo().RuntimeState && Snapshot.AssetLease == Second->GetCurrentAttackInfo().AssetLease);
			TestTrue(TEXT("비행 중 다른 무기로 교체"), Manager->TryGiveItemToPet(Pet, {EItemType::Weapon, TEXT("Weapon_Water_01")}));
			TestTrue(TEXT("교체 뒤 이전 공격 Lease 보유"), Lease.IsValid());

			First->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
			TestTrue(TEXT("첫 타격 뒤 두 번째 탄의 Lease 유지"), Lease.IsValid());
			TestFalse(TEXT("반환된 탄의 Lease 초기화"), First->GetCurrentAttackInfo().AssetLease.IsValid());
			TestEqual(TEXT("기존 탄에 발사 당시 피해 배율 적용"), Enemy->EnemyRewardPayload.TotalDamageReceiced, ExpectedDamage);
			TestTrue(TEXT("기존 탄에 발사 당시 상태 적용"), Enemy->FindComponentByClass<UCombatStatusEffectComponent>()->HasStatus(Active->Wet->EffectSpec.StatusTag));
			Second->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
			TestEqual(TEXT("두 번째 탄의 개별 피해"), Enemy->EnemyRewardPayload.TotalDamageReceiced, ExpectedDamage * 2.f);
			TestFalse(TEXT("마지막 탄 처리 뒤 이전 Lease 해제"), Lease.IsValid());

			// 장착 인스턴스별 쿨다운 공유 및 만료
			const FWeaponProcKey Key{FGuid::NewGuid(), FSoftObjectPath(Active->Weapon.Get()), TEXT("Cooldown")};
			const TSharedRef<FWeaponCooldownState> Shared = MakeShared<FWeaponCooldownState>();
			FRootAttackRuntimeState One(FGuid::NewGuid(), 17, FCombatCascadeLimits());
			FRootAttackRuntimeState Two(FGuid::NewGuid(), 17, FCombatCascadeLimits());
			FRootAttackRuntimeState Other(FGuid::NewGuid(), 17, FCombatCascadeLimits());
			One.BindWeaponCooldownState(Shared, World);
			Two.BindWeaponCooldownState(Shared, World);
			Other.BindWeaponCooldownState(MakeShared<FWeaponCooldownState>(), World);
			TestTrue(TEXT("첫 무기 발동"), One.TryRoll(Key, EWeaponProcScope::PerWeaponCooldown, 1.f, 0.05f));
			TestFalse(TEXT("같은 장착 인스턴스 두 번째 공격 쿨다운"), Two.TryRoll(Key, EWeaponProcScope::PerWeaponCooldown, 0.5f, 0.05f));
			TestEqual(TEXT("쿨다운 거부 난수 소비 없음"), Two.GetRngDrawCount(), 0);
			TestTrue(TEXT("다른 장착 인스턴스 독립"), Other.TryRoll(Key, EWeaponProcScope::PerWeaponCooldown, 1.f, 0.05f));
			// 스트리머 콜백을 끝낸 뒤 격리 월드 시간 진행
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
				[this, WeakFixture, Done, Key, Two = MoveTemp(Two)](float) mutable
				{
					if (const TSharedPtr<FPreparedWeaponFixture> Current = WeakFixture.Pin())
					{
						Current->World->Tick(LEVELTICK_TimeOnly, 0.1f);
						TestTrue(TEXT("월드 시간 기준 만료 후 발동"), Two.TryRoll(Key, EWeaponProcScope::PerWeaponCooldown, 1.f, 0.05f));
						*Done = true;
					}
					return false;
				}));
			UE_LOG(LogTemp, Display, TEXT("[FWeaponAttackLeaseTest] [P07][M01][C3] 실제 공격 스냅샷 검증 실피해=%.2f 리소스해제=%d"),
				Enemy->EnemyRewardPayload.TotalDamageReceiced, !Lease.IsValid());
		});
	TestTrue(TEXT("공격 준비 요청 등록"), Request.IsValid());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Done]()
	{
		return *Done || (FPlatformTime::Seconds() >= Fixture->Deadline && !TestTrue(TEXT("공격 준비 완료 대기"), false));
	}));
	return true;
}

#endif
