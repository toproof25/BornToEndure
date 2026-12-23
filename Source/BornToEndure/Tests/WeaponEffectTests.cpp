/**
 * @file WeaponEffectTests.cpp
 * @brief 무기 효과 설정, 피격 실행 순서와 루트 공격의 발동·예산 상태를 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Combat/CombatDamageMath.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Combat/WeaponAreaActor.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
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
#include "Subsystem/WeaponAreaSubsystem.h"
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
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "Misc/DataValidation.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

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

	// 확률 보정이 추첨을 생략하더라도 비활성 바인딩은 유지
	const TStrongObjectPtr<UCombatStatusEffectDataAsset> Poisoned(NewObject<UCombatStatusEffectDataAsset>());
	const TStrongObjectPtr<UStatusWeaponEffectDataAsset> PoisonEffect(NewObject<UStatusWeaponEffectDataAsset>());
	const FGameplayTag PoisonTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Poisoned"));
	Poisoned->EffectSpec.StatusTag = PoisonTag;
	Poisoned->EffectSpec.DurationSeconds = 5.f;
	PoisonEffect->StatusDefinition = Poisoned.Get();

	FCombatAttackSpec GuaranteedSpec = Spec;
	GuaranteedSpec.bGuaranteeEligibleHitEffects = true;
	GuaranteedSpec.OnHitEffects.Reset();
	auto& PoisonBinding = GuaranteedSpec.OnHitEffects.Add_GetRef(
		MakeBinding(TEXT("P08_Poison"), EWeaponEffectTrigger::OnHitConfirmed, PoisonEffect.Get()));
	PoisonBinding.Chance = 0.f;
	FRootAttackRuntimeState GuaranteedState(GuaranteedSpec.CascadeId, Seed, FCombatCascadeLimits{});
	Request.AttackId = FGuid::NewGuid();
	TestTrue(TEXT("확률 0인 바인딩의 타격은 접수"), FCombatHitResolver::ResolveHit(Request, GuaranteedSpec, &GuaranteedState).bAcceptedHit);
	TestFalse(TEXT("확률 보정도 비활성 바인딩은 미발동"), TargetStatus->HasStatus(PoisonTag));
	PoisonBinding.Chance = 0.01f;
	Request.AttackId = FGuid::NewGuid();
	TestTrue(TEXT("확률 보정의 타격은 접수"), FCombatHitResolver::ResolveHit(Request, GuaranteedSpec, &GuaranteedState).bAcceptedHit);
	TestTrue(TEXT("지원 상태이상 확률 보정 적용"), TargetStatus->HasStatus(PoisonTag));
	TestEqual(TEXT("보정과 확률 0은 추첨 생략"), GuaranteedState.GetRngDrawCount(), 0);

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
	Fixture->Weapon->AttackElement = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Lightning"));

	TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeaponFixture =
		InstallEffectlessWeaponFixture(*Fixture->Items->WeaponDataTable, TEXT("Weapon_Fire_01"));
	if (!TestNotNull(TEXT("동기 장착용 Fire DA 사본"), FireWeaponFixture.Get()))
	{
		return false;
	}

	TStrongObjectPtr<UPetFireWeaponItemDataAsset> WaterWeaponFixture =
		InstallEffectlessWeaponFixture(*Fixture->Items->WeaponDataTable, TEXT("Weapon_Water_01"));
	if (!TestNotNull(TEXT("동기 교체용 Water DA 사본"), WaterWeaponFixture.Get()))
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
			TestTrue(TEXT("시험 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Enemy), 1));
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
			TestEqual(TEXT("등록된 Lightning을 실제 발사에 유지"),
				Snapshot.AttackSpec.DamageContext.Element.GetTagName(), FName(TEXT("Combat.Element.Lightning")));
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
	// 비동기 검증이 끝날 때까지 시작 무기 사본 보유
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Done, FireWeaponFixture = MoveTemp(FireWeaponFixture), WaterWeaponFixture = MoveTemp(WaterWeaponFixture)]()
	{
		return *Done || (FPlatformTime::Seconds() >= Fixture->Deadline && !TestTrue(TEXT("공격 준비 완료 대기"), false));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFireBurningMigrationTest, "BornToEndure.Pet.P07.FireBurningMigration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFireBurningMigrationTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPreparedWeaponFixture> Fixture = MakeShared<FPreparedWeaponFixture>();
	if (!TestTrue(TEXT("운영 Fire 시험 월드 준비"), Fixture->Init()))
	{
		return false;
	}

	// 두 Pet의 운영 시작 무기 준비
	struct FSpawnResults
	{
		TWeakObjectPtr<APetCompanionCharacter> Pets[2];
		int32 Completed = 0;
	};
	const TSharedRef<FSpawnResults> Spawns = MakeShared<FSpawnResults>();
	const FName PetRows[] = {TEXT("Pet_01"), TEXT("Pet_02")};
	const TCHAR* PetPaths[] = {TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"), TestPetPath};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PetRows); ++Index)
	{
		const FGuid Request = Fixture->Manager->RequestSpawnAndAddPet(PetRows[Index],
			TSoftObjectPtr<UPetBaseDataAsset>(FSoftObjectPath(PetPaths[Index])),
			[Spawns, Index](FGuid, APetCompanionCharacter* Pet)
			{
				Spawns->Pets[Index] = Pet;
				++Spawns->Completed;
			});
		if (!TestTrue(TEXT("운영 Fire 준비 요청 등록"), Request.IsValid()))
		{
			return false;
		}
	}

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Spawns]()
	{
		if (Spawns->Completed < 2)
		{
			if (FPlatformTime::Seconds() < Fixture->Deadline)
			{
				return false;
			}
			AddError(TEXT("두 Pet의 운영 Fire 준비가 기한 안에 완료되지 않음"));
			return true;
		}

		APetCompanionCharacter* PetA = Spawns->Pets[0].Get();
		APetCompanionCharacter* PetB = Spawns->Pets[1].Get();
		if (!TestNotNull(TEXT("Pet A 운영 Fire 장착"), PetA) || !TestNotNull(TEXT("Pet B 운영 Fire 장착"), PetB))
		{
			return true;
		}
		if (!TestTrue(TEXT("두 Pet의 인스턴스와 보상 집계 행 구분"),
			PetA->GetPetInstanceId().IsValid() && PetB->GetPetInstanceId().IsValid()
			&& PetA->GetPetInstanceId() != PetB->GetPetInstanceId() && PetA->GetPetRowName() != PetB->GetPetRowName()))
		{
			return true;
		}

		// 격리 월드에서 재사용할 피격자와 수동 시간 진행
		UWorld* World = Fixture->World;
		TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
		World->GetTimerManager().Tick(0.f);
		const auto TickWorld = [World](int32 Frames, float Delta = 0.125f)
		{
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, Delta);
			}
		};
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
		if (!TestNotNull(TEXT("격리 적 생성"), Enemy))
		{
			return true;
		}
		UCombatStatusEffectComponent* Status = Enemy->FindComponentByClass<UCombatStatusEffectComponent>();
		UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
		if (!TestNotNull(TEXT("적 상태 컴포넌트"), Status) || !TestNotNull(TEXT("발사체 풀"), Pool))
		{
			return true;
		}
		const FGameplayTag FireTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
		const FGameplayTag BurningTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
		const auto PrepareEnemy = [this, Enemy, FireTag](float Health, float FireResistance = 0.f)
		{
			IPoolable::Execute_DeactivateActor(Enemy);
			IPoolable::Execute_ActivateActor(Enemy);
			FEnemyDataRow Row{};
			Row.Health = Health;
			Row.RewardExp = 10.f;
			Row.RewardGold = 20;
			if (FireResistance > 0.f)
			{
				FEnemyElementResistanceEntry& Entry = Row.ElementResistances.AddDefaulted_GetRef();
				Entry.ElementTag = FireTag;
				Entry.ResistanceValue = FireResistance;
			}
			return TestTrue(TEXT("적 활성 세대 초기화"),
				Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady());
		};
		if (!PrepareEnemy(100000.f))
		{
			return true;
		}

		// 실제 무기와 발사체에서 운영 DA 공격 스냅샷 확보
		const FSoftObjectPath FirePath(TEXT("/Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_Fire_01.DA_Weapon_Fire_01"));
		const FSoftObjectPath EffectPath(TEXT("/Game/Data/WeaponEffects/DA_WeaponEffect_ApplyBurning.DA_WeaponEffect_ApplyBurning"));
		const FSoftObjectPath StatusPath(TEXT("/Game/Data/Status/DA_Status_Burning.DA_Status_Burning"));
		const auto FireProjectile = [this, Enemy, Pool, &FirePath](APetCompanionCharacter* Pet)
			-> ABaseProjectile*
		{
			UPetCombatComponent* Combat = Pet->GetCombatComponent();
			const ABaseWeapon* Weapon = Combat->DefaultWeaponClassTest.Get();
			const FWeaponEffectAssetLease* Assets = Weapon ? Weapon->GetEffectAssetLease().Get() : nullptr;
			const UPetFireWeaponItemDataAsset* Data = Assets ? Cast<UPetFireWeaponItemDataAsset>(Assets->GetWeapon()) : nullptr;
			if (!TestTrue(TEXT("장착 무기 DA가 운영 Fire 경로"), Data && Assets->GetWeaponPath() == FirePath))
			{
				return nullptr;
			}
			Enemy->SetActorLocation(Pet->GetActorLocation() + FVector(200.f, 0.f, 0.f));
			TestTrue(TEXT("시험 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Enemy), 1));
			Combat->StopAttack();
			Combat->OnAttack(Enemy->GetActorLocation());
			Combat->ClearAttackTarget();
			if (const TArray<AActor*>* Projectiles = Pool->GetActorPools().Find(Data->ProjectileClass))
			{
				for (AActor* Actor : *Projectiles)
				{
					ABaseProjectile* Projectile = Cast<ABaseProjectile>(Actor);
					if (IsValid(Projectile) && !Projectile->IsHidden()
						&& Projectile->GetCurrentAttackInfo().AttackSpec.DamageContext.SourcePetInstanceId == Pet->GetPetInstanceId())
					{
						return Projectile;
					}
				}
			}
			AddError(TEXT("운영 Fire가 생성한 활성 발사체를 찾지 못함"));
			return nullptr;
		};
		ABaseProjectile* ProjectileA = FireProjectile(PetA);
		ABaseProjectile* ProjectileB = FireProjectile(PetB);
		if (!ProjectileA || !ProjectileB)
		{
			return true;
		}
		const FPetAttackInfo FireA = ProjectileA->GetCurrentAttackInfo();
		const FPetAttackInfo FireB = ProjectileB->GetCurrentAttackInfo();
		for (const FPetAttackInfo* Info : {&FireA, &FireB})
		{
			const FCombatAttackSpec& Spec = Info->AttackSpec;
			if (!TestTrue(TEXT("실제 발사체에 적중 효과 1개"),
				Info->RuntimeState && Spec.OnHitEffects.Num() == 1))
			{
				return true;
			}
			const FWeaponEffectBinding& Binding = Spec.OnHitEffects[0];
			TestTrue(TEXT("Fire 발사 스냅샷의 25% 바인딩 계약"),
				Binding.EffectId == TEXT("ApplyBurning") && Binding.BindingId == TEXT("DA_Weapon_Fire_01_ApplyBurning")
				&& Binding.Trigger == EWeaponEffectTrigger::OnDamageApplied && Binding.ProcScope == EWeaponProcScope::PerHitTarget
				&& Binding.Chance == 0.25f && Binding.CooldownSeconds == 0.f
				&& Binding.EffectDefinition.ToSoftObjectPath() == EffectPath);
		}
		const UStatusWeaponEffectDataAsset* Effect = Cast<UStatusWeaponEffectDataAsset>(FireA.AttackSpec.OnHitEffects[0].EffectDefinition.Get());
		const UCombatStatusEffectDataAsset* Definition = Effect ? Effect->StatusDefinition.Get() : nullptr;
		if (!TestTrue(TEXT("기존 Burning DA 참조와 화상 정의"),
			Definition && Effect->StatusDefinition.ToSoftObjectPath() == StatusPath && Effect->OnHitEffects.IsEmpty()
			&& Definition->EffectSpec.StatusTag == BurningTag && Definition->EffectSpec.DurationSeconds == 5.f
			&& Definition->EffectSpec.MaxStacks == 1 && Definition->EffectSpec.StackPolicy == ECombatStatusStackPolicy::Refresh
			&& Definition->EffectSpec.PeriodicDamage.bEnabled && Definition->EffectSpec.PeriodicDamage.IntervalSeconds == 1.f
			&& Definition->EffectSpec.PeriodicDamage.Mode == ECombatPeriodicDamageMode::Fixed
			&& Definition->EffectSpec.PeriodicDamage.Magnitude == 5.f && !Definition->EffectSpec.PeriodicDamage.bExecuteOnApply))
		{
			return true;
		}
		ProjectileA->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
		TestEqual(TEXT("실제 발사체 적중에서 25% 추첨 한 번"), FireA.RuntimeState->GetRngDrawCount(), 1);
		TestTrue(TEXT("실제 발사체 적중 후 풀 반환"), ProjectileA->IsHidden());
		Pool->ReturnPoolActor(ProjectileB);
		UE_LOG(LogTemp, Display, TEXT("[FFireBurningMigrationTest] [P07][M02][M02-3] 운영 탄 적중 공격=%s 적세대=%u Pet=%s 추첨=%d"),
			*FireA.AttackSpec.AttackInstanceId.ToString(), Enemy->GetActivationGeneration(),
			*PetA->GetPetInstanceId().ToString(), FireA.RuntimeState->GetRngDrawCount());

		// 발사 스냅샷을 재사용한 재현용 피해와 시드
		const auto FindSeed = [](bool bExpected) -> int32
		{
			for (int32 Seed = 0; Seed < 64; ++Seed)
			{
				FRandomStream Stream(Seed);
				if ((Stream.GetFraction() < 0.25f) == bExpected)
				{
					return Seed;
				}
			}
			return INDEX_NONE;
		};
		const int32 SuccessSeed = FindSeed(true);
		const int32 MissSeed = FindSeed(false);
		if (!TestTrue(TEXT("25% 성공·실패 재현 시드"), SuccessSeed != INDEX_NONE && MissSeed != INDEX_NONE))
		{
			return true;
		}
		int32 StatusNotifications = 0;
		const FDelegateHandle StatusHandle = Status->OnStatusChanged.AddLambda([&StatusNotifications, BurningTag](FGameplayTag Tag, int32)
		{
			if (Tag == BurningTag)
			{
				++StatusNotifications;
			}
		});
		ON_SCOPE_EXIT { Status->OnStatusChanged.Remove(StatusHandle); };

		const auto ReadBurning = [Status, BurningTag]()
		{
			const UCombatStatusEffectComponent::FActiveStatusEffect* Record = Status->ActiveEffects.Find(BurningTag);
			return Record ? *Record : UCombatStatusEffectComponent::FActiveStatusEffect{};
		};
		const auto Hit = [World, Status, &ReadBurning](const TCHAR* Case, const FPetAttackInfo& Fire, float Damage,
			float Chance, int32 Seed, const FCombatHitRequest& Request)
		{
			FCombatAttackSpec Spec = Fire.AttackSpec;
			Spec.DamageBeforeTargetModifiers = Damage;
			Spec.OnHitEffects[0].Chance = Chance;
			FRootAttackRuntimeState State(Spec.CascadeId, Seed, FCombatCascadeLimits());
			const FCombatHitResult Result = FCombatHitResolver::ResolveHit(Request, Spec, &State);
			const auto Record = ReadBurning();
			UE_LOG(LogTemp, Display, TEXT("[FFireBurningMigrationTest] [P07][M02][M02-3] 사례=%s 시드=%d 확률=%.2f 시각=%.3f 타격=%s 적세대=%u Pet=%s 실피해=%.2f 처치=%d 추첨=%d 상태수=%d 만료=%.3f 다음피해=%.3f 화상출처=%s"),
				Case, Seed, Chance, World->GetTimeSeconds(), *Request.AttackId.ToString(), Request.Target.ActivationGeneration,
				*Spec.DamageContext.SourcePetInstanceId.ToString(), Result.AppliedDamage, Result.bKilled, State.GetRngDrawCount(),
				Status->ActiveEffects.Num(), Record.ExpiresAt, Record.Revision != 0 ? Record.GetNextDamageAt() : 0.0,
				*Record.Source.SourcePetInstanceId.ToString());
			return TPair<FCombatHitResult, int32>(Result, State.GetRngDrawCount());
		};
		const auto NewHitRequest = [Enemy]()
		{
			FCombatHitRequest Request;
			Request.Target = FCombatTargetRef::Capture(Enemy);
			Request.AttackId = FGuid::NewGuid();
			return Request;
		};
		const auto CheckNoBurning = [this, Status, BurningTag](const TCHAR* Label)
		{
			return TestTrue(Label, !Status->HasStatus(BurningTag) && Status->ActiveEffects.IsEmpty());
		};
		const auto DamageBy = [Enemy](const APetCompanionCharacter* Pet)
		{
			return Enemy->EnemyRewardPayload.PetDamageMap.FindRef(Pet->GetPetRowName());
		};

		// 극단 확률의 피해·부착과 자연 만료 경계 검증
		if (!PrepareEnemy(100.f))
		{
			return true;
		}
		const auto ZeroChance = Hit(TEXT("0%"), FireA, 2.f, 0.f, SuccessSeed, NewHitRequest());
		TestEqual(TEXT("0%에서 실제 난수 소비 없음"), ZeroChance.Value, 0);
		CheckNoBurning(TEXT("0%에서 화상 없음"));
		const double StartedAt = World->GetTimeSeconds();
		const auto FullChance = Hit(TEXT("100%"), FireA, 2.f, 1.f, MissSeed, NewHitRequest());
		const auto Initial = ReadBurning();
		TestEqual(TEXT("100%에서 실제 난수 소비 없음"), FullChance.Value, 0);
		TestTrue(TEXT("100% 화상 1레코드, 만료 5초, 첫 틱 1초"),
			Status->ActiveEffects.Num() == 1 && Initial.Stacks == 1
			&& FMath::IsNearlyEqual(Initial.ExpiresAt, StartedAt + 5.0, 0.001)
			&& FMath::IsNearlyEqual(Initial.GetNextDamageAt(), StartedAt + 1.0, 0.001));
		TestEqual(TEXT("적용 즉시 지속 피해 없음"), DamageBy(PetA), 4.f);
		for (int32 Tick = 1; Tick <= 4; ++Tick)
		{
			TickWorld(Tick == 1 ? 9 : 8);
			TestEqual(TEXT("화상 틱당 5 피해 한 번"), DamageBy(PetA), 4.f + 5.f * Tick);
		}
		TickWorld(8);
		CheckNoBurning(TEXT("5초 경계 뒤 자연 만료"));
		TestEqual(TEXT("만료 경계에 다섯 번째 피해 없음"), DamageBy(PetA), 24.f);
		UE_LOG(LogTemp, Display, TEXT("[FFireBurningMigrationTest] [P07][M02][M02-3] 자연 만료 시각=%.3f 귀속피해=%.2f 상태수=%d"),
			World->GetTimeSeconds(), DamageBy(PetA), Status->ActiveEffects.Num());

		// 실피해 0·치명타격·중복 타격·이전 활성 세대 차단
		if (!PrepareEnemy(100.f, 1.f))
		{
			return true;
		}
		const FCombatHitRequest Stale = NewHitRequest();
		const auto Immune = Hit(TEXT("Fire면역"), FireA, 2.f, 0.25f, SuccessSeed, Stale);
		TestTrue(TEXT("저항 100% 유효 적중이지만 실피해·추첨 없음"),
			Immune.Key.bAcceptedHit && Immune.Key.AppliedDamage == 0.f && Immune.Value == 0);
		CheckNoBurning(TEXT("면역 적에게 화상 없음"));
		if (!PrepareEnemy(2.f))
		{
			return true;
		}
		const auto Lethal = Hit(TEXT("직격처치"), FireA, 2.f, 0.25f, SuccessSeed, NewHitRequest());
		TestTrue(TEXT("치명 직격 후 추가 효과 추첨 없음"), Lethal.Key.bKilled && Lethal.Value == 0);
		CheckNoBurning(TEXT("치명 직격 후 화상 없음"));
		if (!PrepareEnemy(100.f))
		{
			return true;
		}
		const auto Old = Hit(TEXT("이전세대"), FireA, 2.f, 0.25f, SuccessSeed, Stale);
		TestTrue(TEXT("이전 세대 타격 거부"), !Old.Key.bAcceptedHit && Old.Value == 0);
		CheckNoBurning(TEXT("이전 세대 타격으로 화상 없음"));
		const FCombatHitRequest Repeat = NewHitRequest();
		const auto First = Hit(TEXT("25성공"), FireA, 2.f, 0.25f, SuccessSeed, Repeat);
		const int32 BeforeRepeat = StatusNotifications;
		const auto Repeated = Hit(TEXT("같은타격"), FireA, 2.f, 0.25f, SuccessSeed, Repeat);
		TestTrue(TEXT("25% 첫 성공은 한 번 추첨, 중복 타격은 미접수"),
			First.Value == 1 && !Repeated.Key.bAcceptedHit && Repeated.Value == 0
			&& StatusNotifications == BeforeRepeat && ReadBurning().Source.AttackId == Repeat.AttackId);

		// 두 처리 순서를 실제 월드 타이머의 앞뒤에 재현
		for (bool bRefreshFirst : {true, false})
		{
			if (!PrepareEnemy(100.f))
			{
				return true;
			}
			Hit(TEXT("경계최초A"), FireA, 2.f, 0.25f, SuccessSeed, NewHitRequest());
			TickWorld(7);
			const auto Before = ReadBurning();
			bool bFired = false;
			const auto RefreshOnTick = [&](UWorld* TickedWorld, ELevelTick, float)
			{
				if (TickedWorld != World || bFired)
				{
					return;
				}
				bFired = true;
				const auto AtRefresh = ReadBurning();
				const auto Refresh = Hit(bRefreshFirst ? TEXT("틱전B") : TEXT("틱후B"),
					FireB, 2.f, 0.25f, SuccessSeed, NewHitRequest());
				const auto Refreshed = ReadBurning();
				TestTrue(TEXT("같은 프레임 B 갱신이 다음 피해 예약을 유지"),
					Refresh.Value == 1 && Status->ActiveEffects.Num() == 1 && Refreshed.Stacks == 1
					&& Refreshed.Revision != AtRefresh.Revision && Refreshed.GetNextDamageAt() == AtRefresh.GetNextDamageAt()
					&& FMath::IsNearlyEqual(Refreshed.ExpiresAt, World->GetTimeSeconds() + 5.0, 0.001)
					&& Refreshed.Source.SourcePetInstanceId == PetB->GetPetInstanceId());
				TestEqual(TEXT("갱신 직전 피해 순서"), AtRefresh.GetNextDamageAt(),
					Before.GetNextDamageAt() + (bRefreshFirst ? 0.0 : 1.0));
			};
			if (bRefreshFirst)
			{
				const FDelegateHandle Handle = FWorldDelegates::OnWorldPreActorTick.AddLambda(RefreshOnTick);
				TickWorld(1, 0.1875f);
				FWorldDelegates::OnWorldPreActorTick.Remove(Handle);
			}
			else
			{
				const FDelegateHandle Handle = FWorldDelegates::OnWorldPostActorTick.AddLambda(RefreshOnTick);
				TickWorld(1, 0.1875f);
				FWorldDelegates::OnWorldPostActorTick.Remove(Handle);
			}
			TestTrue(TEXT("지정된 틱 경계에서 재적용 실행"), bFired);
			TestEqual(TEXT("경계 틱의 A 귀속"), DamageBy(PetA), bRefreshFirst ? 2.f : 7.f);
			TestEqual(TEXT("경계 틱의 B 귀속"), DamageBy(PetB), bRefreshFirst ? 7.f : 2.f);
			TickWorld(8);
			TestEqual(TEXT("다음 주기에는 A 피해 동일"), DamageBy(PetA), bRefreshFirst ? 2.f : 7.f);
			TestEqual(TEXT("다음 주기에는 B 피해 5만 증가"), DamageBy(PetB), bRefreshFirst ? 12.f : 7.f);
			UE_LOG(LogTemp, Display, TEXT("[FFireBurningMigrationTest] [P07][M02][M02-3] 같은 프레임 갱신우선=%d A피해=%.2f B피해=%.2f 적세대=%u"),
				bRefreshFirst, DamageBy(PetA), DamageBy(PetB), Enemy->GetActivationGeneration());
		}

		// 갱신 성공과 실패에서 화상 처치, 보상 및 풀 재사용
		AActor* RewardOwner = Fixture->Manager->GetOwner();
		UPlayerExperienceComponent* Reward = NewObject<UPlayerExperienceComponent>(RewardOwner);
		RewardOwner->AddInstanceComponent(Reward);
		Reward->RegisterEnemyPayload(Enemy);
		for (bool bRefreshSuccess : {true, false})
		{
			if (!PrepareEnemy(9.f))
			{
				return true;
			}
			const uint32 Generation = Enemy->GetActivationGeneration();
			const int32 GoldBefore = Reward->GetCurrentGold();
			const float ExpBefore = Reward->GetCurrentEXP();
			const FCombatHitRequest FirstHit = NewHitRequest();
			Hit(TEXT("처치최초A"), FireA, 2.f, 0.25f, SuccessSeed, FirstHit);
			TickWorld(4);
			const auto Before = ReadBurning();
			const int32 BeforeRefresh = StatusNotifications;
			const FCombatHitRequest RefreshHit = NewHitRequest();
			const auto Second = Hit(bRefreshSuccess ? TEXT("처치갱신성공B") : TEXT("처치갱신실패B"),
				FireB, 2.f, 0.25f, bRefreshSuccess ? SuccessSeed : MissSeed, RefreshHit);
			const auto After = ReadBurning();
			const APetCompanionCharacter* ExpectedPet = bRefreshSuccess ? PetB : PetA;
			TestTrue(TEXT("재적용 한 번 추첨, 한 상태, 예약과 출처 확인"),
				Second.Value == 1 && Status->ActiveEffects.Num() == 1 && After.Stacks == 1 && Before.Revision != 0
				&& After.GetNextDamageAt() == Before.GetNextDamageAt()
				&& After.Source.SourcePetInstanceId == ExpectedPet->GetPetInstanceId()
				&& After.Source.SourcePetRowName == ExpectedPet->GetPetRowName()
				&& After.Source.AttackId == (bRefreshSuccess ? RefreshHit.AttackId : FirstHit.AttackId));
			if (bRefreshSuccess)
			{
				TestTrue(TEXT("성공은 만료·출처 갱신 및 상태 통지 한 번"),
					After.Revision != Before.Revision && FMath::IsNearlyEqual(After.ExpiresAt, Before.ExpiresAt + 0.5, 0.001)
					&& StatusNotifications == BeforeRefresh + 1);
			}
			else
			{
				TestTrue(TEXT("실패는 기존 만료·상태·출처 유지"),
					After.Revision == Before.Revision && After.ExpiresAt == Before.ExpiresAt
					&& After.Source.SourcePetInstanceId == Before.Source.SourcePetInstanceId && StatusNotifications == BeforeRefresh);
			}
			TestEqual(TEXT("직격 후 처치 보상 없음"), Reward->GetCurrentGold(), GoldBefore);
			TickWorld(5);
			TestTrue(TEXT("해당 세대가 화상으로 사망하고 풀 반환"), Enemy->IsHidden() && Enemy->GetActivationGeneration() != Generation);
			TestEqual(TEXT("마지막 성공 Pet 처치 귀속"), Enemy->EnemyRewardPayload.KillerPetId, ExpectedPet->GetPetRowName());
			TestEqual(TEXT("A 피해 귀속"), DamageBy(PetA), bRefreshSuccess ? 2.f : 7.f);
			TestEqual(TEXT("B 피해 귀속"), DamageBy(PetB), bRefreshSuccess ? 7.f : 2.f);
			TestEqual(TEXT("골드 지급 1회"), Reward->GetCurrentGold() - GoldBefore, 20);
			TestEqual(TEXT("EXP 지급 1회"), Reward->GetCurrentEXP() - ExpBefore, 10.f);
			CheckNoBurning(TEXT("처치 및 풀 반환 후 화상 없음"));
			UE_LOG(LogTemp, Display, TEXT("[FFireBurningMigrationTest] [P07][M02][M02-3] 화상 처치 갱신성공=%d 적세대=%u Pet=%s 행=%s A피해=%.2f B피해=%.2f EXP=%.2f 골드=%d"),
				bRefreshSuccess, Generation, *ExpectedPet->GetPetInstanceId().ToString(), *Enemy->EnemyRewardPayload.KillerPetId.ToString(),
				DamageBy(PetA), DamageBy(PetB), Reward->GetCurrentEXP() - ExpBefore, Reward->GetCurrentGold() - GoldBefore);
			if (!PrepareEnemy(9.f))
			{
				return true;
			}
			TickWorld(48);
			CheckNoBurning(TEXT("같은 적 재사용 후 이전 화상 없음"));
			TestEqual(TEXT("같은 적 재사용 후 이전 틱의 피해 없음"), Enemy->EnemyRewardPayload.TotalDamageReceiced, 0.f);
			TestEqual(TEXT("같은 적 재사용 후 추가 골드 없음"), Reward->GetCurrentGold() - GoldBefore, 20);
			TestEqual(TEXT("같은 적 재사용 후 추가 EXP 없음"), Reward->GetCurrentEXP() - ExpBefore, 10.f);
		}
		return true;
	}));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOperatingWeaponStatusMigrationTest, "BornToEndure.Pet.P07.OperatingWeaponStatusMigration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOperatingWeaponStatusMigrationTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPreparedWeaponFixture> Fixture = MakeShared<FPreparedWeaponFixture>();
	if (!TestTrue(TEXT("운영 무기 시험 월드 준비"), Fixture->Init()))
	{
		return false;
	}

	// 운영 무기를 순서대로 준비하는 동안 격리 월드 보유
	struct FProgress
	{
		TWeakObjectPtr<APetCompanionCharacter> Pet;
		int32 WeaponIndex = 0;
		bool bSpawnComplete = false;
		bool bRequested = false;
		bool bEquipped = false;
		bool bFailed = false;
	};
	const TSharedRef<FProgress> Progress = MakeShared<FProgress>();
	const FGuid Spawn = Fixture->Manager->RequestSpawnAndAddPet(TEXT("Pet_02"),
		TSoftObjectPtr<UPetBaseDataAsset>(FSoftObjectPath(TestPetPath)),
		[Progress](FGuid, APetCompanionCharacter* Pet)
		{
			Progress->Pet = Pet;
			Progress->bSpawnComplete = true;
		});
	if (!TestTrue(TEXT("운영 무기 시험 Pet 요청"), Spawn.IsValid()))
	{
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Progress]()
	{
		struct FWeaponCase
		{
			const TCHAR* Row;
			const TCHAR* Status;
			float Chance;
			int32 Duration;
			float SpeedMultiplier;
		};
		const FWeaponCase Cases[] = {
			{TEXT("Weapon_Water_01"), TEXT("Wet"), 0.50f, 5, 1.f},
			{TEXT("Weapon_Ice_01"), TEXT("Frostbite"), 0.25f, 4, 0.8f},
			{TEXT("Weapon_Lightning_01"), nullptr, 0.f, 0, 1.f},
			{TEXT("Weapon_Wind_01"), nullptr, 0.f, 0, 1.f}
		};
		if (Progress->bFailed || Progress->WeaponIndex == UE_ARRAY_COUNT(Cases))
		{
			return true;
		}
		if (FPlatformTime::Seconds() >= Fixture->Deadline)
		{
			AddError(TEXT("운영 무기 비동기 장착 검증 기한 초과"));
			return true;
		}
		if (!Progress->bSpawnComplete)
		{
			return false;
		}
		APetCompanionCharacter* Pet = Progress->Pet.Get();
		if (!TestNotNull(TEXT("운영 무기 시험 Pet 등록"), Pet))
		{
			return true;
		}

		const FWeaponCase& Case = Cases[Progress->WeaponIndex];
		const FName RowName(Case.Row);
		UPetManagerComponent* Manager = Fixture->Manager;
		if (!Progress->bRequested)
		{
			Progress->bRequested = true;
			const TWeakObjectPtr<UPetManagerComponent> WeakManager(Manager);
			const FGuid Request = Pet->GetItemComponent()->RequestWeaponPreparation(RowName,
				[this, Progress, WeakManager, RowName](FGuid Id, bool bPrepared)
				{
					UPetManagerComponent* Active = WeakManager.Get();
					Progress->bEquipped = bPrepared && Active
						&& Active->TryGivePreparedWeaponToPet(Progress->Pet.Get(), RowName, Id);
					Progress->bFailed = !TestTrue(TEXT("운영 무기 비동기 지급"), Progress->bEquipped);
				});
			return !TestTrue(TEXT("운영 무기 장착 요청"), Request.IsValid());
		}
		if (!Progress->bEquipped)
		{
			return false;
		}

		// 운영 DA에서 생성한 발사체와 실제 충돌 처리 경로 확인
		UPetCombatComponent* Combat = Pet->GetCombatComponent();
		const ABaseWeapon* Weapon = Combat->DefaultWeaponClassTest.Get();
		const auto Assets = Weapon ? Weapon->GetEffectAssetLease() : nullptr;
		const FWeaponItemDataRow* Row = Fixture->Items->GetWeaponItemDataRowByID(RowName);
		const UPetFireWeaponItemDataAsset* Data = Assets ? Cast<UPetFireWeaponItemDataAsset>(Assets->GetWeapon()) : nullptr;
		if (!TestTrue(TEXT("운영 DT 행이 가리키는 무기 장착"), Data && Row
			&& Row->WeaponItemDataAsset.ToSoftObjectPath() == Assets->GetWeaponPath()))
		{
			return true;
		}

		UWorld* World = Fixture->World;
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
		UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
		if (!TestNotNull(TEXT("운영 무기 시험 적"), Enemy) || !TestNotNull(TEXT("발사체 풀"), Pool))
		{
			return true;
		}
		ON_SCOPE_EXIT { Enemy->Destroy(); };
		UCombatStatusEffectComponent* Status = Enemy->FindComponentByClass<UCombatStatusEffectComponent>();
		if (!TestNotNull(TEXT("적 상태이상 컴포넌트"), Status))
		{
			return true;
		}

		const auto PrepareEnemy = [this, Enemy, Pet, Data](float Health, bool bImmune = false)
		{
			IPoolable::Execute_DeactivateActor(Enemy);
			IPoolable::Execute_ActivateActor(Enemy);
			Enemy->SetActorLocation(Pet->GetActorLocation() + FVector(200.f, 0.f, 0.f));
			FEnemyDataRow EnemyRow{};
			EnemyRow.Health = Health;
			EnemyRow.MovementSpeed = 300.f;
			if (bImmune)
			{
				FEnemyElementResistanceEntry& Resistance = EnemyRow.ElementResistances.AddDefaulted_GetRef();
				Resistance.ElementTag = Data->AttackElement;
				Resistance.ResistanceValue = 1.f;
			}
			return TestTrue(TEXT("운영 무기 피격자 준비"),
				Enemy->TryInitializeEnemy(EnemyRow, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady());
		};
		if (!PrepareEnemy(100000.f))
		{
			return true;
		}
		TestTrue(TEXT("시험 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Enemy), 1));
		Combat->StopAttack();
		Combat->OnAttack(Enemy->GetActorLocation());
		Combat->ClearAttackTarget();
		ABaseProjectile* Projectile = nullptr;
		if (const TArray<AActor*>* Actors = Pool->GetActorPools().Find(Data->ProjectileClass))
		{
			for (AActor* Actor : *Actors)
			{
				ABaseProjectile* Candidate = Cast<ABaseProjectile>(Actor);
				if (IsValid(Candidate) && !Candidate->IsHidden()
					&& Candidate->GetCurrentAttackInfo().AttackSpec.DamageContext.SourcePetInstanceId == Pet->GetPetInstanceId())
				{
					Projectile = Candidate;
					break;
				}
			}
		}
		if (!TestNotNull(TEXT("운영 무기가 생성한 발사체"), Projectile))
		{
			return true;
		}

		const FPetAttackInfo Shot = Projectile->GetCurrentAttackInfo();
		const bool bHasEffect = Case.Status != nullptr;
		const FGameplayTag ExpectedElement = BTECombatDamage::IsElement(Data->AttackElement) ? Data->AttackElement
			: FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));
		AddInfo(FString::Printf(TEXT("WeaponRow=%s AuthoredElement=%s ReleasedElement=%s"),
			*RowName.ToString(), *Data->AttackElement.ToString(), *Shot.AttackSpec.DamageContext.Element.ToString()));
		TestEqual(TEXT("운영 무기 발사 속성 또는 유효하지 않은 설정의 Normal 기본값"),
			Shot.AttackSpec.DamageContext.Element.GetTagName(), ExpectedElement.GetTagName());
		if (!TestTrue(TEXT("발사 스냅샷의 적중 효과 수"), Shot.AttackSpec.OnHitEffects.Num() == (bHasEffect ? 1 : 0)
			&& Shot.RuntimeState.IsValid() == bHasEffect))
		{
			return true;
		}
		Projectile->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
		TestTrue(TEXT("운영 발사체 실제 피해와 풀 반환"), Projectile->IsHidden() && Enemy->EnemyRewardPayload.TotalDamageReceiced > 0.f);
		if (!bHasEffect)
		{
			TestTrue(TEXT("빈 무기 DA의 적중·이벤트 배열 0개"),
				Data->OnHitEffects.IsEmpty() && Data->EventEffects.IsEmpty());
			for (const TCHAR* TagName : {TEXT("Combat.Status.Burning"), TEXT("Combat.Status.Wet"), TEXT("Combat.Status.Frostbite")})
			{
				TestFalse(TEXT("효과 없는 무기는 기존 상태이상 미부착"), Status->HasStatus(FGameplayTag::RequestGameplayTag(TagName)));
			}
			UE_LOG(LogTemp, Display, TEXT("[FOperatingWeaponStatusMigrationTest] [P07][M02][M02-4] 무기=%s 적중피해=%.2f 신규=0 구형=0 난수=0"),
				Case.Row, Enemy->EnemyRewardPayload.TotalDamageReceiced);
		}
		else
		{
			const FWeaponEffectBinding& Binding = Shot.AttackSpec.OnHitEffects[0];
			const FName EffectId(*FString::Printf(TEXT("Apply%s"), Case.Status));
			const FName BindingId(*FString::Printf(TEXT("DA_%s_Apply%s"), Case.Row, Case.Status));
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(*FString::Printf(TEXT("Combat.Status.%s"), Case.Status));
			const UStatusWeaponEffectDataAsset* Effect = Cast<UStatusWeaponEffectDataAsset>(Binding.EffectDefinition.Get());
			const UCombatStatusEffectDataAsset* Definition = Effect ? Effect->StatusDefinition.Get() : nullptr;
			const FSoftObjectPath StatusPath(FString::Printf(TEXT("/Game/Data/Status/DA_Status_%s.DA_Status_%s"), Case.Status, Case.Status));
			TestEqual(TEXT("운영 발사체 25% 또는 50% 추첨 한 번"), Shot.RuntimeState->GetRngDrawCount(), 1);
			if (!TestTrue(TEXT("운영 바인딩과 기존 상태이상 DA 계약"), Definition && Effect->StatusDefinition.ToSoftObjectPath() == StatusPath
				&& Effect->OnHitEffects.IsEmpty() && Binding.EffectId == EffectId && Binding.BindingId == BindingId
				&& Binding.Trigger == EWeaponEffectTrigger::OnDamageApplied && Binding.ProcScope == EWeaponProcScope::PerHitTarget
				&& Binding.Chance == Case.Chance && Binding.CooldownSeconds == 0.f && Definition->EffectSpec.StatusTag == Tag
				&& Definition->EffectSpec.DurationSeconds == Case.Duration && !Definition->EffectSpec.PeriodicDamage.bEnabled))
			{
				return true;
			}

			// 운영 스냅샷의 확률은 유지하고 테스트 시드와 피해만 고정
			const auto Hit = [Enemy, &Shot](int32 Seed)
			{
				FCombatAttackSpec Spec = Shot.AttackSpec;
				Spec.DamageBeforeTargetModifiers = 2.f;
				FCombatHitRequest Request;
				Request.Target = FCombatTargetRef::Capture(Enemy);
				Request.AttackId = FGuid::NewGuid();
				FRootAttackRuntimeState State(Spec.CascadeId, Seed, FCombatCascadeLimits());
				const FCombatHitResult Result = FCombatHitResolver::ResolveHit(Request, Spec, &State);
				return TPair<FCombatHitResult, int32>(Result, State.GetRngDrawCount());
			};
			const auto FindSeed = [Chance = Case.Chance](bool bSuccess) -> int32
			{
				for (int32 Seed = 0; Seed < 256; ++Seed)
				{
					FRandomStream Random(Seed);
					if ((Random.GetFraction() < Chance) == bSuccess)
					{
						return Seed;
					}
				}
				return INDEX_NONE;
			};
			const int32 SuccessSeed = FindSeed(true);
			const int32 MissSeed = FindSeed(false);
			if (!TestTrue(TEXT("운영 확률 성공·실패 시드 확보"), SuccessSeed != INDEX_NONE && MissSeed != INDEX_NONE))
			{
				return true;
			}

			TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
			World->GetTimerManager().Tick(0.f);
			const auto Advance = [World](int32 Frames)
			{
				for (int32 Index = 0; Index < Frames; ++Index)
				{
					++GFrameCounter;
					World->Tick(LEVELTICK_All, 0.125f);
				}
			};
			if (!PrepareEnemy(100.f))
			{
				return true;
			}
			const auto Miss = Hit(MissSeed);
			TestTrue(TEXT("유효 적중의 추첨 실패에서 상태 미부착"),
				Miss.Key.AppliedDamage == 2.f && Miss.Value == 1 && !Status->HasStatus(Tag));
			if (!PrepareEnemy(100.f))
			{
				return true;
			}
			const auto Success = Hit(SuccessSeed);
			TestTrue(TEXT("운영 확률 성공과 상태 한 번 적용"),
				Success.Key.AppliedDamage == 2.f && Success.Value == 1 && Status->HasStatus(Tag));
			TestTrue(TEXT("젖음 또는 동상의 이동속도 배율"),
				FMath::IsNearlyEqual(Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f * Case.SpeedMultiplier, 0.01f));
			Advance(Case.Duration * 8 - 1);
			TestTrue(TEXT("설정된 만료 직전 상태 유지"), Status->HasStatus(Tag));
			Advance(2);
			TestTrue(TEXT("상태 만료와 이속 원복"), !Status->HasStatus(Tag)
				&& FMath::IsNearlyEqual(Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f, 0.01f));
			TestEqual(TEXT("젖음·동상 주기 추가 피해 없음"), Enemy->EnemyRewardPayload.TotalDamageReceiced, 2.f);

			if (!PrepareEnemy(100.f, true))
			{
				return true;
			}
			const auto Immune = Hit(SuccessSeed);
			TestTrue(TEXT("실피해 0이면 추첨과 상태 적용 없음"),
				Immune.Key.bAcceptedHit && Immune.Key.AppliedDamage == 0.f && Immune.Value == 0 && !Status->HasStatus(Tag));
			if (!PrepareEnemy(2.f))
			{
				return true;
			}
			const auto Lethal = Hit(SuccessSeed);
			TestTrue(TEXT("직격 처치 시 추첨과 상태 적용 없음"), Lethal.Key.bKilled && Lethal.Value == 0 && !Status->HasStatus(Tag));
			UE_LOG(LogTemp, Display, TEXT("[FOperatingWeaponStatusMigrationTest] [P07][M02][M02-4] 무기=%s 상태=%s 확률=%.2f 성공시드=%d 실패시드=%d 지속=%d 이속배율=%.2f 면역추첨=%d 처치추첨=%d"),
				Case.Row, Case.Status, Case.Chance, SuccessSeed, MissSeed, Case.Duration, Case.SpeedMultiplier, Immune.Value, Lethal.Value);
		}

		++Progress->WeaponIndex;
		Progress->bRequested = false;
		Progress->bEquipped = false;
		return false;
	}));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponExplosionTest, "BornToEndure.Pet.P07.WeaponExplosion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponExplosionTest::RunTest(const FString& Parameters)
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
	if (!TestTrue(TEXT("격리 폭발 월드의 게임 모드 설정"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	// 쿼리 수와 실제 벽 Trace 수를 토글별로 비교
	class FExplosionQueryLog : public FOutputDevice
	{
	public:
		TArray<FString> Queries;

		// 각 타격 직후 조회 수를 검사하므로 발행 스레드에서 즉시 수신
		virtual bool CanBeUsedOnMultipleThreads() const override
		{
			return true;
		}

		virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (IsInGameThread() && Category == TEXT("LogTemp") && FCString::Strstr(Message, TEXT("[P07][M03][A1] 폭발 범위 조회")))
			{
				Queries.Emplace(Message);
			}
		}
	};
	FExplosionQueryLog QueryLog;
	GLog->AddOutputDevice(&QueryLog);
	ON_SCOPE_EXIT { GLog->RemoveOutputDevice(&QueryLog); };

	IConsoleVariable* DebugQueries = IConsoleManager::Get().FindConsoleVariable(TEXT("p.BornToEndure.DebugWeaponEffectQueries"));
	const FFloatProperty* Health = FindFProperty<FFloatProperty>(ABaseEnemyCharacter::StaticClass(), TEXT("CurrentHealth"));
	if (!TestNotNull(TEXT("디버그 쿼리 토글"), DebugQueries) || !TestNotNull(TEXT("Enemy 현재 체력 프로퍼티"), Health))
	{
		return false;
	}
	const int32 PreviousDebugValue = DebugQueries->GetInt();
	const EConsoleVariableFlags PreviousDebugPriority = static_cast<EConsoleVariableFlags>(DebugQueries->GetFlags() & ECVF_SetByMask);
	ON_SCOPE_EXIT { DebugQueries->Set(PreviousDebugValue, PreviousDebugPriority); };

	// 메모리에서 폭발, 하위 화상, 원본 무기 효과 구성
	const TStrongObjectPtr<UPetWeaponItemDataAsset> Weapon(NewObject<UPetWeaponItemDataAsset>());
	const TStrongObjectPtr<UExplosionWeaponEffectDataAsset> Explosion(NewObject<UExplosionWeaponEffectDataAsset>());
	const TStrongObjectPtr<UStatusWeaponEffectDataAsset> BurnEffect(NewObject<UStatusWeaponEffectDataAsset>());
	const TStrongObjectPtr<UStatusWeaponEffectDataAsset> WetEffect(NewObject<UStatusWeaponEffectDataAsset>());
	const TStrongObjectPtr<UCombatStatusEffectDataAsset> Burning(NewObject<UCombatStatusEffectDataAsset>());
	const TStrongObjectPtr<UCombatStatusEffectDataAsset> Wet(NewObject<UCombatStatusEffectDataAsset>());
	const TStrongObjectPtr<UWeaponDamageModifierEffectDataAsset> Modifier(NewObject<UWeaponDamageModifierEffectDataAsset>());
	const FGameplayTag FireTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	Burning->EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
	Burning->EffectSpec.DurationSeconds = 5.f;
	Burning->EffectSpec.PeriodicDamage.bEnabled = true;
	Burning->EffectSpec.PeriodicDamage.Magnitude = 1.f;
	Wet->EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Wet"));
	Wet->EffectSpec.DurationSeconds = 5.f;
	BurnEffect->StatusDefinition = Burning.Get();
	WetEffect->StatusDefinition = Wet.Get();
	Modifier->DamageMultiplier = 2.f;
	Explosion->OnHitEffects.Add(MakeBinding(TEXT("Burn"), EWeaponEffectTrigger::OnDamageApplied, BurnEffect.Get()));

	FWeaponEffectBinding ExplosionBinding = MakeBinding(TEXT("Explosion"), EWeaponEffectTrigger::OnDamageApplied, Explosion.Get());
	TArray<FString> Errors;
	TestFalse(TEXT("폭발 반경 0 또는 PerHitTarget 바인딩 거부"),
		UWeaponEffectDataAsset::ValidateLoadedBindings(*Weapon, MakeArrayView(&ExplosionBinding, 1), {}, Errors));
	TestEqual(TEXT("폭발 데이터와 발동 범위 오류 각각 진단"), Errors.Num(), 2);

	Explosion->RadiusCm = 1000.f;
	Explosion->KnockbackSpeedCmPerSecond = 300.f;
	Explosion->bRequireClearPath = true;
	ExplosionBinding.ProcScope = EWeaponProcScope::PerAttack;
	Errors.Reset();
	TestTrue(TEXT("OnDamageApplied / PerAttack 폭발과 하위 화상 설정 허용"),
		UWeaponEffectDataAsset::ValidateLoadedBindings(*Weapon, MakeArrayView(&ExplosionBinding, 1), {}, Errors));

	const auto SpawnEnemy = [this, World, FireTag](const FVector& Location, float MaxHealth, float FireResistance = 0.f)
		-> ABaseEnemyCharacter*
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>(Location, FRotator::ZeroRotator, Spawn);
		FEnemyDataRow Row{};
		Row.Health = MaxHealth;
		if (FireResistance > 0.f)
		{
			FEnemyElementResistanceEntry& Entry = Row.ElementResistances.AddDefaulted_GetRef();
			Entry.ElementTag = FireTag;
			Entry.ResistanceValue = FireResistance;
		}
		if (!TestTrue(TEXT("격리 적 생성 및 전투 준비"),
			Enemy && Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady()))
		{
			return nullptr;
		}
		Enemy->GetCapsuleComponent()->SetCollisionObjectType(ECC_GameTraceChannel3);
		Enemy->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		return Enemy;
	};

	// 토글 OFF/ON은 같은 구성으로, 마지막은 직격 처치와 범위 상한을 검증
	for (int32 Scenario = 0; Scenario < 3; ++Scenario)
	{
		const bool bLethal = Scenario == 2;
		DebugQueries->Set(Scenario == 1 ? 1 : 0, PreviousDebugPriority);
		const FVector Center(100.0, Scenario * 4000.0, 100.0);
		ABaseEnemyCharacter* Direct = SpawnEnemy(Center - FVector(100, 0, 0), bLethal ? 12.f : 100.f);
		ABaseEnemyCharacter* Near = SpawnEnemy(Center + FVector(220, 0, 0), 100.f);
		ABaseEnemyCharacter* Far = SpawnEnemy(Center + FVector(590, 0, 0), 100.f);
		ABaseEnemyCharacter* Blocked = SpawnEnemy(Center + FVector(0, 150, 0), 100.f);
		ABaseEnemyCharacter* Outside = SpawnEnemy(Center + FVector(1200, 0, 0), 100.f);
		ABaseEnemyCharacter* Immune = SpawnEnemy(Center + FVector(1400, 0, 0), 100.f, 1.f);
		AActor* Wall = World->SpawnActor<AActor>();
		if (!Direct || !Near || !Far || !Blocked || !Outside || !Immune || !TestNotNull(TEXT("정적 차단 벽 Actor"), Wall))
		{
			return false;
		}

		UBoxComponent* WallBox = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(WallBox);
		WallBox->InitBoxExtent(FVector(75, 12, 160));
		WallBox->SetCollisionObjectType(ECC_WorldStatic);
		WallBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		WallBox->SetCollisionResponseToAllChannels(ECR_Block);
		WallBox->SetWorldLocation(Center + FVector(0, 85, 0));
		WallBox->RegisterComponent();

		UBoxComponent* Duplicate = NewObject<UBoxComponent>(Near);
		Duplicate->SetupAttachment(Near->GetRootComponent());
		Duplicate->InitBoxExtent(FVector(12));
		Duplicate->SetCollisionObjectType(ECC_GameTraceChannel3);
		Duplicate->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Duplicate->RegisterComponent();

		FCombatAttackSpec Spec;
		Spec.DamageBeforeTargetModifiers = 10.f;
		Spec.DamageContext.Element = FireTag;
		Spec.DamageContext.SourcePetInstanceId = FGuid::NewGuid();
		Spec.DamageContext.SourcePetRowName = TEXT("ExplosionTestPet");
		Spec.RootAttackId = FGuid::NewGuid();
		Spec.AttackInstanceId = Spec.RootAttackId;
		Spec.ProcAttackScopeId = Spec.RootAttackId;
		Spec.CascadeId = Spec.RootAttackId;
		Spec.EffectOwnerId = FSoftObjectPath(Weapon.Get());
		Spec.BeforeDamageEffects.Add(MakeBinding(TEXT("Double"), EWeaponEffectTrigger::BeforeDamage, Modifier.Get()));
		Spec.OnHitEffects.Add(MakeBinding(TEXT("Wet"), EWeaponEffectTrigger::OnDamageApplied, WetEffect.Get()));
		Spec.OnHitEffects.Add(ExplosionBinding);

		FCombatCascadeLimits Limits;
		Limits.MaxTargetsPerAreaQuery = bLethal ? 1 : 3;
		FRootAttackRuntimeState State(Spec.CascadeId, 42, Limits);
		const auto Hit = [&Spec](ABaseEnemyCharacter* Enemy, FRootAttackRuntimeState& Runtime, TOptional<FVector> Impact)
		{
			FCombatHitRequest Request;
			Request.Target = FCombatTargetRef::Capture(Enemy);
			Request.AttackId = FGuid::NewGuid();
			Request.ImpactPoint = Impact;
			return FCombatHitResolver::ResolveHit(Request, Spec, &Runtime);
		};

		const int32 QueryStart = QueryLog.Queries.Num();
		if (Scenario == 0)
		{
			Spec.OnHitEffects.Last().Chance = 0.f;
			FRootAttackRuntimeState FailedRollState(Spec.CascadeId, 42, Limits);
			TestEqual(TEXT("0%는 직격 피해만 적용"), Hit(Outside, FailedRollState, Center).AppliedDamage, 20.f);
			Spec.OnHitEffects.Last().Chance = 1.f;
			TestEqual(TEXT("좌표가 없으면 폭발 생략"), Hit(Outside, State, {}).AppliedDamage, 20.f);
			const FCombatHitResult ImmuneHit = Hit(Immune, State, Center);
			TestTrue(TEXT("면역은 명중 처리 후 실피해 0"), ImmuneHit.bAcceptedHit && ImmuneHit.AppliedDamage == 0.f);
			TestEqual(TEXT("0%, 좌표 없음, 실피해 0에서 범위 조회 없음"), QueryLog.Queries.Num() - QueryStart, 0);
		}

		const int32 ActorCount = World->GetActorCount();
		const FCombatHitResult DirectHit = Hit(Direct, State, Center);
		TestEqual(TEXT("직격 피해"), DirectHit.AppliedDamage, bLethal ? 12.f : 20.f);
		TestEqual(TEXT("직격 처치 여부"), DirectHit.bKilled, bLethal);
		TestEqual(TEXT("구체 조회는 한 번"), QueryLog.Queries.Num() - QueryStart, 1);
		if (QueryLog.Queries.Num() > QueryStart)
		{
			const FString ExpectedCounts = bLethal ? TEXT("차단검사=2 유효명중=1") : TEXT("차단검사=4 유효명중=3");
			TestTrue(TEXT("실제 반경, 차단 검사와 유효 대상 수"), QueryLog.Queries.Last().Contains(TEXT("반경=1000.0"))
				&& QueryLog.Queries.Last().Contains(ExpectedCounts));
		}
		TestEqual(TEXT("중복 컴포넌트가 있는 적에 스냅샷 피해 1회"), Health->GetPropertyValue_InContainer(Near), 90.f);
		TestEqual(TEXT("먼 적은 상한 안에서만 피해"), Health->GetPropertyValue_InContainer(Far), bLethal ? 100.f : 90.f);
		TestEqual(TEXT("벽 뒤 피해 없음"), Health->GetPropertyValue_InContainer(Blocked), 100.f);
		TestEqual(TEXT("반경 밖 폭발 피해 없음"), Health->GetPropertyValue_InContainer(Outside), Scenario == 0 ? 60.f : 100.f);
		TestEqual(TEXT("폭발 Actor 생성 없음"), World->GetActorCount(), ActorCount);
		TestTrue(TEXT("생존 적 수평 넉백 300cm/s"), Near->GetCharacterMovement()->PendingLaunchVelocity.Equals(FVector(300, 0, 0)));
		TestTrue(TEXT("벽 뒤 넉백 없음"), Blocked->GetCharacterMovement()->PendingLaunchVelocity.IsZero());

		UCombatStatusEffectComponent* Status = Near->FindComponentByClass<UCombatStatusEffectComponent>();
		TestTrue(TEXT("폭발 하위 화상 적용 및 원본 무기 젖음 상속 차단"),
			Status && Status->HasStatus(Burning->EffectSpec.StatusTag) && !Status->HasStatus(Wet->EffectSpec.StatusTag));
		if (!bLethal)
		{
			TestEqual(TEXT("직격 생존 적에 폭발 추가 피해 1회"), Health->GetPropertyValue_InContainer(Direct), 70.f);
		}

		TestEqual(TEXT("같은 공격의 다른 적중에 직격 피해만 발생"), Hit(Outside, State, Center).AppliedDamage, 20.f);
		TestEqual(TEXT("같은 공격의 두 번째 적중에 재조회 없음"), QueryLog.Queries.Num() - QueryStart, 1);
		UE_LOG(LogTemp, Display, TEXT("[FWeaponExplosionTest] [P07][M03][A1] 디버그=%d 직격처치=%d 조회=%d 인접체력=%.1f"),
			DebugQueries->GetInt(), bLethal, QueryLog.Queries.Num() - QueryStart, Health->GetPropertyValue_InContainer(Near));
	}

	return true;
}

namespace
{
struct FWeaponAreaTestWorld
{
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	UWorld* World = nullptr;
	UWeaponAreaSubsystem* Areas = nullptr;
	UObjectPoolSubsystem* Pool = nullptr;
	uint64 TestFrame = GFrameCounter;

	bool Initialize()
	{
		Instance->AddToRoot();
		Instance->InitializeStandalone();
		World = Instance->GetWorld();
		const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
		if (!World || !World->SetGameMode(URL))
		{
			return false;
		}
		World->CreateAISystem();
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
		Areas = World->GetSubsystem<UWeaponAreaSubsystem>();
		Pool = World->GetSubsystem<UObjectPoolSubsystem>();
		return Areas && Pool;
	}

	~FWeaponAreaTestWorld()
	{
		if (World)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		Instance->RemoveFromRoot();
	}

	void Advance(float Seconds, float Step = 0.125f)
	{
		TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
		float& FrameLimit = World->GetWorldSettings()->MaxUndilatedFrameTime;
		TGuardValue<float> RestoreFrameLimit(FrameLimit, FMath::Max(FrameLimit, Step));
		for (float Elapsed = 0.f; Elapsed < Seconds; Elapsed += Step)
		{
			GFrameCounter = ++TestFrame;
			World->Tick(LEVELTICK_All, FMath::Min(Step, Seconds - Elapsed));
		}
	}

	TArray<TWeakObjectPtr<AWeaponAreaActor>> GetAreas() const
	{
		TArray<TWeakObjectPtr<AWeaponAreaActor>> Result;
		Areas->GetActiveAreas(Result);
		return Result;
	}

	ABaseEnemyCharacter* SpawnEnemy(const FVector& Position) const
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>(Position, FRotator::ZeroRotator, Spawn);
		FEnemyDataRow Row{};
		Row.Health = 100.f;
		if (!Enemy || !Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Enemy->MarkEnemyCombatReady())
		{
			return nullptr;
		}
		Enemy->GetCapsuleComponent()->SetCollisionObjectType(ECC_GameTraceChannel3);
		Enemy->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Enemy->GetCharacterMovement()->DisableMovement();
		return Enemy;
	}
};

FCombatAttackSpec MakeAreaAttack()
{
	FCombatAttackSpec Attack;
	Attack.DamageBeforeTargetModifiers = 1.f;
	Attack.DamageContext.SourcePetInstanceId = FGuid::NewGuid();
	Attack.DamageContext.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	Attack.RootAttackId = FGuid::NewGuid();
	Attack.AttackInstanceId = FGuid::NewGuid();
	Attack.ProcAttackScopeId = FGuid::NewGuid();
	Attack.CascadeId = FGuid::NewGuid();
	return Attack;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponAreaLifecycleTest, "BornToEndure.Pet.P07.WeaponAreaLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponAreaLifecycleTest::RunTest(const FString& Parameters)
{
	FWeaponAreaTestWorld TestWorld;
	if (!TestTrue(TEXT("장판 격리 월드 준비"), TestWorld.Initialize()))
	{
		return false;
	}
	const TStrongObjectPtr<UAreaWeaponEffectDataAsset> Area(NewObject<UAreaWeaponEffectDataAsset>());
	Area->RadiusCm = 500.f;
	const FVector Center(0, 0, 100);
	ABaseEnemyCharacter* Enemy = TestWorld.SpawnEnemy(Center);
	const FFloatProperty* Health = FindFProperty<FFloatProperty>(ABaseEnemyCharacter::StaticClass(), TEXT("CurrentHealth"));
	if (!Enemy || !Health)
	{
		AddError(TEXT("장판 피해 측정 대상 준비 실패"));
		return false;
	}

	FCombatAttackSpec Attack = MakeAreaAttack();
	TSharedPtr<const FWeaponEffectAssetLease> Lease = MakeShared<FWeaponEffectAssetLease>();
	const TWeakPtr<const FWeaponEffectAssetLease> WeakLease = Lease;
	if (!TestTrue(TEXT("30초 장판 시작"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease)))
	{
		return false;
	}
	AWeaponAreaActor* Actor = TestWorld.GetAreas()[0].Get();
	FWeaponAreaDebugState InitialState;
	Actor->GetDebugState(InitialState);
	Lease.Reset();
	Attack.DamageBeforeTargetModifiers = 20.f;
	TestTrue(TEXT("외부 장착 참조 해제 후 장판 Lease 유지"), WeakLease.IsValid());
	TestWorld.Advance(0.875f);
	TestEqual(TEXT("생성 직후부터 첫 예약 전 피해 0"), Health->GetPropertyValue_InContainer(Enemy), 100.f);
	// 타이머 매니저의 프레임 경계 처리 여유를 두고 첫 공격 확인
	TestWorld.Advance(0.375f);
	TestEqual(TEXT("첫 예약 후 최초 스냅샷으로 피해 적용"), Health->GetPropertyValue_InContainer(Enemy), 99.f);
	TestWorld.Advance(28.f);
	TestEqual(TEXT("29번째 공격"), Health->GetPropertyValue_InContainer(Enemy), 71.f);
	TestWorld.Advance(1.f);
	TestEqual(TEXT("30번째 공격 후 종료"), Health->GetPropertyValue_InContainer(Enemy), 70.f);
	TestEqual(TEXT("자연 종료 후 슬롯 0"), TestWorld.GetAreas().Num(), 0);
	TestFalse(TEXT("자연 종료 후 마지막 Lease 해제"), WeakLease.IsValid());
	TestWorld.Advance(1.f);
	TestEqual(TEXT("31초 추가 피해 없음"), Health->GetPropertyValue_InContainer(Enemy), 70.f);

	// 같은 Actor를 반복 회수하고 이전 장판 ID가 되살아나지 않는지 확인
	Lease = MakeShared<FWeaponEffectAssetLease>();
	TSet<FGuid> UsedIds{InitialState.AreaInstanceId};
	for (int32 Cycle = 0; Cycle < 100; ++Cycle)
	{
		if (!TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease))
		{
			AddError(TEXT("반복 풀 재사용 실패"));
			return false;
		}
		AWeaponAreaActor* Reused = TestWorld.GetAreas()[0].Get();
		FWeaponAreaDebugState State;
		Reused->GetDebugState(State);
		TestTrue(TEXT("동일 Actor와 신규 ID, 초기 틱 0"),
			Reused == Actor && State.AreaInstanceId.IsValid() && !UsedIds.Contains(State.AreaInstanceId)
			&& State.AttackTickIndex == 0);
		UsedIds.Add(State.AreaInstanceId);
		TestWorld.Pool->ReturnPoolActor(Reused);
	}
	TestEqual(TEXT("100회 중도 회수 후 잔류 0"), TestWorld.GetAreas().Num(), 0);
	TestWorld.Advance(1.f);
	TestEqual(TEXT("회수한 이전 타이머에서 추가 피해 없음"), Health->GetPropertyValue_InContainer(Enemy), 70.f);

	Area->DurationSeconds = 2.f;
	TestTrue(TEXT("지연 검증용 장판 시작"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));
	TestWorld.Advance(0.125f);
	TestWorld.Advance(5.f, 5.f);
	TestEqual(TEXT("만료를 넘긴 지연에서 누락 공격을 몰아서 실행하지 않음"), Health->GetPropertyValue_InContainer(Enemy), 70.f);
	TestEqual(TEXT("지연 종료 후 슬롯 0"), TestWorld.GetAreas().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponAreaDamageTest, "BornToEndure.Pet.P07.WeaponAreaDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponAreaDamageTest::RunTest(const FString& Parameters)
{
	FWeaponAreaTestWorld TestWorld;
	if (!TestTrue(TEXT("장판 격리 월드 준비"), TestWorld.Initialize()))
	{
		return false;
	}
	const TStrongObjectPtr<UAreaWeaponEffectDataAsset> Area(NewObject<UAreaWeaponEffectDataAsset>());
	const TStrongObjectPtr<UStatusWeaponEffectDataAsset> Effect(NewObject<UStatusWeaponEffectDataAsset>());
	const TStrongObjectPtr<UCombatStatusEffectDataAsset> Burning(NewObject<UCombatStatusEffectDataAsset>());
	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
	Burning->EffectSpec.StatusTag = Tag;
	Burning->EffectSpec.StackPolicy = ECombatStatusStackPolicy::Refresh;
	Burning->EffectSpec.DurationSeconds = 10.f;
	Burning->EffectSpec.PeriodicDamage.bEnabled = true;
	Burning->EffectSpec.PeriodicDamage.IntervalSeconds = 5.f;
	Burning->EffectSpec.PeriodicDamage.Magnitude = 1.f;
	Effect->StatusDefinition = Burning.Get();
	Area->RadiusCm = 10000.f;
	Area->OnHitEffects.Add(MakeBinding(TEXT("AreaBurning"), EWeaponEffectTrigger::OnDamageApplied, Effect.Get()));
	const FVector Center(0, 0, 100);
	ABaseEnemyCharacter* Near = nullptr;
	ABaseEnemyCharacter* Far = nullptr;
	for (int32 Index = 0; Index < 65; ++Index)
	{
		ABaseEnemyCharacter* Enemy = TestWorld.SpawnEnemy(Center + FVector(Index * 120.0, 0, 0));
		if (!TestNotNull(TEXT("범위 피해 측정 대상"), Enemy))
		{
			return false;
		}
		if (Index == 0)
		{
			Near = Enemy;
		}
		Far = Enemy;
	}
	UBoxComponent* Duplicate = NewObject<UBoxComponent>(Near);
	Duplicate->SetupAttachment(Near->GetRootComponent());
	Duplicate->InitBoxExtent(FVector(12));
	Duplicate->SetCollisionObjectType(ECC_GameTraceChannel3);
	Duplicate->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Duplicate->RegisterComponent();

	const TSharedPtr<const FWeaponEffectAssetLease> Lease = MakeShared<FWeaponEffectAssetLease>();
	const FCombatAttackSpec Attack = MakeAreaAttack();
	for (int32 Index = 0; Index < 2; ++Index)
	{
		TestTrue(TEXT("겹친 장판 시작"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));
	}
	TestWorld.Advance(1.25f);
	for (const TWeakObjectPtr<AWeaponAreaActor>& Actor : TestWorld.GetAreas())
	{
		FWeaponAreaDebugState State;
		Actor->GetDebugState(State);
		TestEqual(TEXT("중복 컴포넌트 제외 후보 65명"), State.LastTickResult.CandidateCount, 65);
		TestEqual(TEXT("각 장판에서 독립적으로 피해 상한 64명"), State.LastTickResult.AcceptedCount, 64);
	}
	const FFloatProperty* Health = FindFProperty<FFloatProperty>(ABaseEnemyCharacter::StaticClass(), TEXT("CurrentHealth"));
	if (!TestNotNull(TEXT("대상 체력 프로퍼티"), Health))
	{
		return false;
	}
	TestEqual(TEXT("겹친 두 장판의 직접 피해는 각각 한 번"), Health->GetPropertyValue_InContainer(Near), 98.f);
	TestEqual(TEXT("상한을 초과한 가장 먼 대상 피해 0"), Health->GetPropertyValue_InContainer(Far), 100.f);
	UCombatStatusEffectComponent* Status = Near->FindComponentByClass<UCombatStatusEffectComponent>();
	double ExpiresAt = 0.0;
	double NextDotAt = 0.0;
	if (!TestTrue(TEXT("첫 틱에 화상 적용"), Status && Status->GetActiveStatusTiming(Tag, ExpiresAt, NextDotAt)))
	{
		return false;
	}
	TestWorld.Advance(1.f);
	double RefreshExpiresAt = 0.0;
	double RefreshDotAt = 0.0;
	TestTrue(TEXT("재적용 성공은 만료만 연장하고 다음 DoT 시각 보존"),
		Status->GetActiveStatusTiming(Tag, RefreshExpiresAt, RefreshDotAt)
		&& RefreshExpiresAt > ExpiresAt && RefreshDotAt == NextDotAt);

	// 실제 확률 사용 시 이미 화상인 대상도 장판별로 다시 추첨
	for (const TWeakObjectPtr<AWeaponAreaActor>& Actor : TestWorld.GetAreas())
	{
		TestWorld.Pool->ReturnPoolActor(Actor.Get());
	}
	Area->OnHitEffects[0].Chance = 0.20f;
	TestTrue(TEXT("확률 장판 A 시작"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));
	TestTrue(TEXT("확률 장판 B 시작"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));
	TestWorld.Advance(1.25f);
	for (const TWeakObjectPtr<AWeaponAreaActor>& Actor : TestWorld.GetAreas())
	{
		FWeaponAreaDebugState State;
		Actor->GetDebugState(State);
		TestEqual(TEXT("활성 화상 대상 포함 장판별 새 추첨 64회"), State.LastTickResult.RngDrawCount, 64);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponAreaCapacityTest, "BornToEndure.Pet.P07.WeaponAreaCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponAreaCapacityTest::RunTest(const FString& Parameters)
{
	FWeaponAreaTestWorld TestWorld;
	if (!TestTrue(TEXT("장판 격리 월드 준비"), TestWorld.Initialize()))
	{
		return false;
	}
	const TStrongObjectPtr<UAreaWeaponEffectDataAsset> Area(NewObject<UAreaWeaponEffectDataAsset>());
	Area->RadiusCm = 500.f;
	const TSharedPtr<const FWeaponEffectAssetLease> Lease = MakeShared<FWeaponEffectAssetLease>();
	FCombatAttackSpec Attack = MakeAreaAttack();
	const TStrongObjectPtr<UPetWeaponItemDataAsset> Weapon(NewObject<UPetWeaponItemDataAsset>());
	Attack.EffectOwnerId = FSoftObjectPath(Weapon.Get());
	const FVector Center(0, 0, 100);
	TestFalse(TEXT("예약 후 Lease 없는 초기화 실패"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, nullptr));
	TestEqual(TEXT("초기화 실패 후 잔류 슬롯 0"), TestWorld.GetAreas().Num(), 0);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		TestTrue(TEXT("동일 Pet 장판 슬롯 확보"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));
	}
	TestFalse(TEXT("동일 Pet의 네 번째 장판 거부"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));

	// 실피해 진입점에서 바닥이 있어도 상한 도달 시 30% 추첨을 건너뜀
	AActor* Floor = TestWorld.World->SpawnActor<AActor>();
	ABaseEnemyCharacter* Enemy = TestWorld.SpawnEnemy(Center);
	if (!Floor || !Enemy)
	{
		AddError(TEXT("상한 검증용 바닥 및 대상 생성 실패"));
		return false;
	}
	UBoxComponent* FloorBox = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(FloorBox);
	FloorBox->InitBoxExtent(FVector(500, 500, 10));
	FloorBox->SetCollisionObjectType(ECC_WorldStatic);
	FloorBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FloorBox->SetCollisionResponseToAllChannels(ECR_Block);
	FloorBox->SetWorldLocation(FVector(0, 0, -10));
	FloorBox->RegisterComponent();
	FHitResult FloorHit;
	const bool bFloorFound = TestWorld.World->LineTraceSingleByObjectType(FloorHit, Center + FVector(0, 0, 10),
		Center - FVector(0, 0, 500), FCollisionObjectQueryParams(ECC_WorldStatic));
	if (!TestTrue(TEXT("상한 검사 전에 유효한 설치 바닥 확인"),
		bFloorFound && FloorHit.GetActor() == Floor && !FloorHit.bStartPenetrating && FloorHit.ImpactNormal.Z > 0.0))
	{
		return false;
	}
	FWeaponEffectBinding Binding = MakeBinding(TEXT("PlaceArea"), EWeaponEffectTrigger::OnDamageApplied, Area.Get());
	Binding.Chance = 0.30f;
	Binding.ProcScope = EWeaponProcScope::PerAttack;
	Attack.OnHitEffects.Add(Binding);
	FCombatHitRequest Request;
	Request.Target = FCombatTargetRef::Capture(Enemy);
	Request.AttackId = FGuid::NewGuid();
	Request.ImpactPoint = Center;
	Request.AssetLease = Lease;
	FRootAttackRuntimeState CappedState(Attack.CascadeId, 42, FCombatCascadeLimits{});
	TestEqual(TEXT("상한에서 직격 피해 유지"), FCombatHitResolver::ResolveHit(Request, Attack, &CappedState).AppliedDamage, 1.f);
	TestEqual(TEXT("상한에서 장판 RNG 추첨 생략"), CappedState.GetRngDrawCount(), 0);
	TestEqual(TEXT("기존 장판 3개 보존"), TestWorld.GetAreas().Num(), 3);
	TestWorld.Pool->ReturnPoolActor(TestWorld.GetAreas().Last().Get());
	int32 SuccessSeed = 0;
	while (FRandomStream(SuccessSeed).GetFraction() >= Binding.Chance)
	{
		++SuccessSeed;
	}
	Request.AttackId = FGuid::NewGuid();
	FRootAttackRuntimeState OpenState(Attack.CascadeId, SuccessSeed, FCombatCascadeLimits{});
	FCombatHitResolver::ResolveHit(Request, Attack, &OpenState);
	TestEqual(TEXT("슬롯이 열리면 30% 난수 한 번 사용"), OpenState.GetRngDrawCount(), 1);
	if (!TestEqual(TEXT("바닥과 슬롯이 유효하면 실제 피격에서 장판 생성"), TestWorld.GetAreas().Num(), 3))
	{
		return false;
	}

	for (int32 Index = 3; Index < 48; ++Index)
	{
		Attack.DamageContext.SourcePetInstanceId = FGuid::NewGuid();
		TestTrue(TEXT("월드 장판 슬롯 확보"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));
	}
	Attack.DamageContext.SourcePetInstanceId = FGuid::NewGuid();
	TestFalse(TEXT("49번째 월드 장판 거부"), TestWorld.Areas->TryActivateArea(Center, *Area, Attack, Lease));
	TestEqual(TEXT("기존 월드 장판 48개 보존"), TestWorld.GetAreas().Num(), 48);

	for (const TWeakObjectPtr<AWeaponAreaActor>& Actor : TestWorld.GetAreas())
	{
		Actor->Destroy();
	}
	TestEqual(TEXT("EndPlay에서 월드 슬롯 전량 회수"), TestWorld.GetAreas().Num(), 0);

	// 실제 장착 준비에서 받은 Lease로 장판을 만들고 교체와 Downed 이후 피해 확인
	const TSharedRef<FPreparedWeaponFixture> Fixture = MakeShared<FPreparedWeaponFixture>();
	if (!TestTrue(TEXT("장판 무기 준비 테스트 초기화"), Fixture->Init() && Fixture->MakeWeaponData()))
	{
		return false;
	}
	const TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeaponFixture = InstallEffectlessWeaponFixture(*Fixture->Items->WeaponDataTable, TEXT("Weapon_Fire_01"));
	APetCompanionCharacter* Pet = FireWeaponFixture ? Fixture->Manager->SpawnAndAddPet(TEXT("Pet_02"),
		TSoftObjectPtr<UPetBaseDataAsset>(FSoftObjectPath(TestPetPath))) : nullptr;
	if (!TestNotNull(TEXT("장판 출처 Pet 준비"), Pet))
	{
		return false;
	}
	const TSharedRef<bool> Done = MakeShared<bool>(false);
	const TWeakPtr<FPreparedWeaponFixture> WeakFixture = Fixture;
	const FGuid PrepareId = Pet->GetItemComponent()->RequestWeaponPreparation(TEXT("P07_Prepared"),
		[this, WeakFixture, Pet, Done](FGuid RequestId, bool bPrepared)
	{
		const TSharedPtr<FPreparedWeaponFixture> Active = WeakFixture.Pin();
		if (!Active || !TestTrue(TEXT("Lease를 가진 무기 장착"),
			bPrepared && Active->Manager->TryGivePreparedWeaponToPet(Pet, TEXT("P07_Prepared"), RequestId)))
		{
			*Done = true;
			return;
		}
		UWorld* World = Active->World;
		UWeaponAreaSubsystem* Areas = World->GetSubsystem<UWeaponAreaSubsystem>();
		ABaseWeapon* Equipped = Pet->GetCombatComponent()->DefaultWeaponClassTest.Get();
		UAreaWeaponEffectDataAsset* PreparedArea = NewObject<UAreaWeaponEffectDataAsset>();
		PreparedArea->RadiusCm = 500.f;
		const FVector Center(0, 0, 300);
		FCombatAttackSpec Snapshot = MakeAreaAttack();
		Snapshot.DamageContext.SourceActor = Pet;
		Snapshot.DamageContext.SourcePetInstanceId = Pet->GetPetInstanceId();
		Snapshot.DamageContext.SourcePetRowName = TEXT("Pet_02");
		const TWeakPtr<const FWeaponEffectAssetLease> PreviousLease = Equipped->GetEffectAssetLease();
		if (!TestTrue(TEXT("실제 장착 Lease로 장판 활성화"), PreviousLease.IsValid()
			&& Areas->TryActivateArea(Center, *PreparedArea, Snapshot, Equipped->GetEffectAssetLease())))
		{
			*Done = true;
			return;
		}
		const FGuid SwapId = Pet->GetItemComponent()->RequestWeaponPreparation(TEXT("Weapon_Water_01"),
			[this, WeakFixture, Pet, PreviousLease, Done, Center](FGuid Id, bool bReady)
		{
			const TSharedPtr<FPreparedWeaponFixture> Swapping = WeakFixture.Pin();
			if (!Swapping || !TestTrue(TEXT("준비 완료 후 다른 무기로 교체"),
				bReady && Swapping->Manager->TryGivePreparedWeaponToPet(Pet, TEXT("Weapon_Water_01"), Id)))
			{
				*Done = true;
				return;
			}
			const FDamageEvent Damage;
			Pet->TakeDamage(100000.f, Damage, nullptr, nullptr);
			TestFalse(TEXT("장판 출처 Pet Downed"), Pet->IsPetAlive());
			TestTrue(TEXT("교체 및 Downed 뒤 이전 Lease 유지"), PreviousLease.IsValid());

			// 스트리머 콜백이 끝난 뒤 격리 월드에서 첫 틱을 실행
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
				[this, WeakFixture, PreviousLease, Done, Center](float)
			{
				const TSharedPtr<FPreparedWeaponFixture> Current = WeakFixture.Pin();
				if (!Current)
				{
					*Done = true;
					return false;
				}
				UWorld* TickWorld = Current->World;
				ABaseEnemyCharacter* Enemy = TickWorld->SpawnActor<ABaseEnemyCharacter>(Center, FRotator::ZeroRotator);
				FEnemyDataRow Row{};
				Row.Health = 100.f;
				if (TestTrue(TEXT("Downed 이후 피해 측정 대상 준비"),
					Enemy && Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady()))
				{
					Enemy->GetCapsuleComponent()->SetCollisionObjectType(ECC_GameTraceChannel3);
					Enemy->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
					Enemy->GetCharacterMovement()->DisableMovement();
					TGuardValue<uint64> RestoreFrameCounter(GFrameCounter, GFrameCounter);
					for (int32 Frame = 0; Frame < 12; ++Frame)
					{
						++GFrameCounter;
						TickWorld->Tick(LEVELTICK_All, 0.125f);
					}
					TestEqual(TEXT("Downed 이후 장판 피해의 Pet 귀속"),
						Enemy->EnemyRewardPayload.PetDamageMap.FindRef(TEXT("Pet_02")), 1.f);
				}
				TArray<TWeakObjectPtr<AWeaponAreaActor>> Areas;
				TickWorld->GetSubsystem<UWeaponAreaSubsystem>()->GetActiveAreas(Areas);
				TestEqual(TEXT("교체와 Downed 이후 장판 유지"), Areas.Num(), 1);
				for (const TWeakObjectPtr<AWeaponAreaActor>& Actor : Areas)
				{
					TickWorld->GetSubsystem<UObjectPoolSubsystem>()->ReturnPoolActor(Actor.Get());
				}
				TestFalse(TEXT("회수 후 이전 장착 Lease 해제"), PreviousLease.IsValid());
				*Done = true;
				return false;
			}));
		});
		if (!TestTrue(TEXT("교체 무기 준비 요청 등록"), SwapId.IsValid()))
		{
			*Done = true;
		}
	});
	TestTrue(TEXT("장판 무기 준비 요청 등록"), PrepareId.IsValid());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Done, FireWeaponFixture]()
	{
		return *Done || (FPlatformTime::Seconds() >= Fixture->Deadline
			&& !TestTrue(TEXT("장판 무기 교체 및 Downed 검사 대기"), false));
	}));
	return true;
}

#endif
