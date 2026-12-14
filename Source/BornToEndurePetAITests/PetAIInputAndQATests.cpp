/**
 * @file PetAIInputAndQATests.cpp
 * @brief P08 게임플레이 입력, UI/ImGui 포커스 격리, Guard 마커 HUD 수명, Focus/Attack 분리 및 PetTest QA 배치 제어를 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Core/DefaultPlayerController.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/GameTypes.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "DebugCode/PetDebugComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "NavigationSystem.h"
#include "PetAIWorldScenario.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "UI/PlayerHUDWidget.h"
#include "Widgets/Input/SEditableText.h"
#include "imgui.h"

namespace
{
constexpr EAutomationTestFlags P08TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

struct FP08IsolatedWorldFixture
{
	UGameInstance* Instance = nullptr;
	UWorld* World = nullptr;
	ADefaultPlayerController* PC = nullptr;
	APlayerCharacter* PlayerChar = nullptr;
	UPetManagerComponent* Manager = nullptr;
	TStrongObjectPtr<UPlayerHUDWidget> HUD;
	TStrongObjectPtr<UPetBaseDataAsset> PetData;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> Weapon;
	TArray<TStrongObjectPtr<UPetActiveSkillDataAsset>> KeptSkills;

	bool Initialize(FAutomationTestBase& Test)
	{
		Instance = NewObject<UGameInstance>(GEngine);
		Instance->AddToRoot();
		Instance->InitializeStandalone();
		World = Instance->GetWorld();
		const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
		if (!World || !World->SetGameMode(URL))
		{
			Test.AddError(TEXT("격리 World GameMode 설정 실패"));
			return false;
		}
		World->CreateAISystem();
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();

		UDataTable* Source = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
		UItemPoolSubsystem* Items = Instance->GetSubsystem<UItemPoolSubsystem>();
		UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
			TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
		UPetBaseDataAsset* SourcePetData = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"));
		if (!Source || !Items || !PetClass || !SourcePetData)
		{
			Test.AddError(TEXT("P08 시험 기본 에셋 로드 실패"));
			return false;
		}
		PetData.Reset(DuplicateObject<UPetBaseDataAsset>(SourcePetData, GetTransientPackage()));
		if (!PetData.Get())
		{
			Test.AddError(TEXT("P08 PetData 메모리 복제 실패"));
			return false;
		}
		// 저장된 StateTree 구성으로 공통 입력 및 HUD 계약 검증
		if (!PetData->UsesStateTreeExecutor() || PetData->StateTree.IsNull())
		{
			Test.AddError(TEXT("P08 시험의 StateTree 구성 누락"));
			return false;
		}
		PetData->DefaultActiveSkill.Reset();

		UDataTable* WeaponTable = DuplicateObject<UDataTable>(Source, Instance);
		Weapon = InstallEffectlessWeaponFixture(*WeaponTable, PetData->StartWeaponID);
		if (!Weapon.Get())
		{
			Test.AddError(TEXT("P08 무효과 무기 픽스처 설치 실패"));
			return false;
		}
		Items->InitializeItemPoolSubsystem(WeaponTable, 1);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		PlayerChar = World->SpawnActor<APlayerCharacter>(APlayerCharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
		PC = World->SpawnActor<ADefaultPlayerController>(ADefaultPlayerController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (!IsValid(PlayerChar) || !IsValid(PC) || !IsValid(PlayerChar->GetPetManagerComp()))
		{
			Test.AddError(TEXT("P08 PlayerCharacter 또는 DefaultPlayerController 스폰 실패"));
			return false;
		}
		PC->Possess(PlayerChar);
		Manager = PlayerChar->GetPetManagerComp();
		Manager->DefaultPetClass = PetClass;

		HUD.Reset(NewObject<UPlayerHUDWidget>(PC));
		FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, HUD.Get());
		HUD->InitializeWidget(PlayerChar);
		return true;
	}

	APetCompanionCharacter* SpawnPet() const
	{
		return Manager->SpawnAndAddPet(TEXT("Pet_01"), PetData.Get());
	}

	ABaseEnemyCharacter* SpawnEnemy(const FVector& Location) const
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>(
			ABaseEnemyCharacter::StaticClass(), Location, FRotator::ZeroRotator, Params);
		FEnemyDataRow Row{};
		Row.Health = 1000.f;
		Row.MovementSpeed = 0.f;
		Row.RewardExp = 10.f;
		Row.RewardGold = 10;
		if (!Enemy || !Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Enemy->MarkEnemyCombatReady())
		{
			return nullptr;
		}
		return Enemy;
	}

	UPetActiveSkillDataAsset* DuplicateSkill(FName SkillId, float CastSeconds, float CooldownSeconds, float RangeCm)
	{
		UPetActiveSkillDataAsset* Source = LoadObject<UPetActiveSkillDataAsset>(
			nullptr, TEXT("/Game/Data/Pets/ActiveSkills/Test/DA_Skill_TestPowerShot.DA_Skill_TestPowerShot"));
		if (!Source)
		{
			return nullptr;
		}
		UPetActiveSkillDataAsset* Copy = DuplicateObject<UPetActiveSkillDataAsset>(Source, GetTransientPackage());
		if (!Copy)
		{
			return nullptr;
		}
		Copy->SkillId = SkillId;
		Copy->CastSeconds = CastSeconds;
		Copy->CooldownSeconds = CooldownSeconds;
		Copy->CastRangeCm = RangeCm;
		KeptSkills.Emplace(Copy);
		return Copy;
	}

	bool AreSkillsLoaded(TConstArrayView<APetCompanionCharacter*> ExpectedSkillPets) const
	{
		for (const APetCompanionCharacter* Pet : ExpectedSkillPets)
		{
			const UPetCombatComponent* Combat = IsValid(Pet) ? Pet->GetCombatComponent() : nullptr;
			if (!Combat || Combat->IsActiveSkillLoading() || !Combat->GetEffectiveActiveSkill())
			{
				return false;
			}
		}
		return true;
	}

	~FP08IsolatedWorldFixture()
	{
		if (HUD.IsValid())
		{
			HUD->NativeDestruct();
			HUD.Reset();
		}
		if (IsValid(PC))
		{
			FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, nullptr);
			PC->UnPossess();
		}
		KeptSkills.Reset();
		if (World)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
		}
		if (Instance)
		{
			Instance->Shutdown();
			if (GEngine && World)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
			}
			Instance->RemoveFromRoot();
		}
	}
};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP08SelectionAndSkillDispatchTest,
	"BornToEndure.PetAI.P08.T08a.SelectionAndSkillDispatch", P08TestFlags)

bool FPetP08SelectionAndSkillDispatchTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FP08IsolatedWorldFixture> Fixture = MakeShared<FP08IsolatedWorldFixture>();
	if (!Fixture->Initialize(*this))
	{
		return false;
	}

	APetCompanionCharacter* Pet1 = Fixture->SpawnPet();
	APetCompanionCharacter* Pet2 = Fixture->SpawnPet();
	APetCompanionCharacter* Pet3 = Fixture->SpawnPet();
	APetCompanionCharacter* Pet4 = Fixture->SpawnPet();
	if (!TestNotNull(TEXT("4슬롯 Pet 스폰"), Pet4))
	{
		return false;
	}

	UPetActiveSkillDataAsset* CastSkill = Fixture->DuplicateSkill(TEXT("P08_Skill"), 0.5f, 0.1f, 900.f);
	UPetActiveSkillDataAsset* CooldownSkill = Fixture->DuplicateSkill(TEXT("P08_Skill"), 0.0f, 5.0f, 900.f);
	if (!TestNotNull(TEXT("테스트 스킬 복제"), CastSkill) || !TestNotNull(TEXT("쿨다운 스킬 복제"), CooldownSkill))
	{
		return false;
	}

	Pet1->GetCombatComponent()->InitializeActiveSkill(CastSkill);
	Pet2->GetCombatComponent()->InitializeActiveSkill(CastSkill);
	Pet3->GetCombatComponent()->InitializeActiveSkill(CooldownSkill);
	Pet4->GetCombatComponent()->InitializeActiveSkill(CastSkill);

	const double Deadline = FPlatformTime::Seconds() + 10.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Pet1, Pet2, Pet3, Pet4, Deadline]()
	{
		if (!Fixture->AreSkillsLoaded({ Pet1, Pet2, Pet3, Pet4 }))
		{
			if (FPlatformTime::Seconds() < Deadline)
			{
				return false;
			}
			AddError(TEXT("T08a 스킬 비동기 로드 시간 초과"));
			return true;
		}

		ABaseEnemyCharacter* Enemy = Fixture->SpawnEnemy(FVector(250.f, 0.f, 0.f));
		if (!TestNotNull(TEXT("적 스폰"), Enemy))
		{
			return true;
		}

		// Pet 2 Downed, Pet 3 쿨다운 소진, Pet 1 시전 보호 진입
		Pet2->TakeDamage(999999.f, FDamageEvent(), nullptr, nullptr);
		TestFalse(TEXT("Pet 2 Downed"), Pet2->IsPetAlive());
		TestTrue(TEXT("Pet 3 쿨다운 소진"), Pet3->GetCombatComponent()->TryUseActiveSkill(FCombatTargetRef::Capture(Enemy)));

		TestTrue(TEXT("Focus 지정"), Fixture->PC->TryIssuePetFocusTarget(Enemy).IsSet());
		TestTrue(TEXT("슬롯 1 선택"), Fixture->PC->HandlePetSelectSlotInput(1));
		const TArray<FPetCommandDispatchResult> FirstRes = Fixture->PC->HandlePetUseSkillInput();
		if (!TestEqual(TEXT("개별 UseSkill 결과 수"), FirstRes.Num(), 1)
			|| !TestEqual(TEXT("슬롯 1 수락"), FirstRes[0].Result.Outcome, EPetCommandOutcome::Accepted)
			|| !TestTrue(TEXT("슬롯 1 활성 명령 존재"), Pet1->GetCommandState().Active.IsSet()))
		{
			return true;
		}
		TestTrue(TEXT("Pet 1 Casting 보호 단계 진입"),
			Pet1->EnterActiveSkillCasting(FirstRes[0].Result.OrderSequence, Pet1->GetCommandState().LifeGeneration,
				Pet1->GetCommandState().Active->ActionGeneration));

		// 전체 선택 후 UseSkill → Deferred / Downed / SkillUnavailable / Accepted 혼합 결과
		TestTrue(TEXT("전체 슬롯 선택"), Fixture->PC->HandlePetSelectAllInput());
		const TArray<FPetCommandDispatchResult> AllRes = Fixture->PC->HandlePetUseSkillInput();
		TestEqual(TEXT("전체 UseSkill 수신 슬롯 수"), AllRes.Num(), 4);
		if (AllRes.Num() == 4)
		{
			TestEqual(TEXT("슬롯 1 Deferred"), AllRes[0].Result.Outcome, EPetCommandOutcome::Deferred);
			TestEqual(TEXT("슬롯 2 Rejected"), AllRes[1].Result.Outcome, EPetCommandOutcome::Rejected);
			TestEqual(TEXT("슬롯 2 Downed 사유"), AllRes[1].Result.Reason, EPetCommandReason::Downed);
			TestEqual(TEXT("슬롯 3 Rejected"), AllRes[2].Result.Outcome, EPetCommandOutcome::Rejected);
			TestEqual(TEXT("슬롯 3 SkillUnavailable 사유"), AllRes[2].Result.Reason, EPetCommandReason::SkillUnavailable);
			TestEqual(TEXT("슬롯 4 Accepted"), AllRes[3].Result.Outcome, EPetCommandOutcome::Accepted);
		}

		// HUD 스냅샷과 Manager 마지막 발령 결과 1:1 일치
		const TArray<FPetCommandDispatchResult>& HudResults = Fixture->HUD->GetLatestCommandResultSnapshots();
		TestEqual(TEXT("HUD 결과 수 일치"), HudResults.Num(), AllRes.Num());
		if (HudResults.Num() == AllRes.Num())
		{
			for (int32 Index = 0; Index < AllRes.Num(); ++Index)
			{
				TestEqual(TEXT("HUD 슬롯 일치"), HudResults[Index].SlotNumber, AllRes[Index].SlotNumber);
				TestEqual(TEXT("HUD 순번 일치"), HudResults[Index].Result.OrderSequence, AllRes[Index].Result.OrderSequence);
				TestEqual(TEXT("HUD 결과 일치"), HudResults[Index].Result.Outcome, AllRes[Index].Result.Outcome);
				TestEqual(TEXT("HUD 사유 일치"), HudResults[Index].Result.Reason, AllRes[Index].Result.Reason);
			}
		}

		// 빈 슬롯 선택 시 선택 해제 및 0건 발령 + 상점 선택 독립성 유지
		Fixture->Manager->RemovePet(Pet3);
		TestFalse(TEXT("빈 슬롯 3 선택 시 해제"), Fixture->PC->HandlePetSelectSlotInput(3));
		TestEqual(TEXT("선택 슬롯 0"), Fixture->Manager->GetSelectedSlot(), 0);
		TestFalse(TEXT("전체 선택 해제"), Fixture->Manager->IsAllSlotsSelected());
		TestTrue(TEXT("빈 선택 상태에서 UseSkill 발령 0건"), Fixture->PC->HandlePetUseSkillInput().IsEmpty());
		return true;
	}));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP08GuardMarkerLifecycleTest,
	"BornToEndure.PetAI.P08.T08b.GuardMarkerLifecycle", P08TestFlags)

bool FPetP08GuardMarkerLifecycleTest::RunTest(const FString& Parameters)
{
	FP08IsolatedWorldFixture Fixture;
	if (!Fixture.Initialize(*this))
	{
		return false;
	}

	APetCompanionCharacter* Pet1 = Fixture.SpawnPet();
	APetCompanionCharacter* Pet2 = Fixture.SpawnPet();
	if (!TestNotNull(TEXT("Pet 1 스폰"), Pet1) || !TestNotNull(TEXT("Pet 2 스폰"), Pet2))
	{
		return false;
	}

	// 실제 Nav와 Guard 마커 복원은 대응 PIE 시나리오가 검증
	Fixture.HUD->NativeDestruct();
	TestTrue(TEXT("파괴 후 마커 스냅샷 0"), Fixture.HUD->GetGuardMarkerSnapshots().IsEmpty());
	TestFalse(TEXT("파괴 후 Selection 델리게이트 잔류 0"), Fixture.Manager->OnPetCommandSelectionChanged.IsBound());
	TestFalse(TEXT("파괴 후 Dispatch 델리게이트 잔류 0"), Fixture.Manager->OnPetCommandDispatched.IsBound());
	TestFalse(TEXT("파괴 후 Focus 델리게이트 잔류 0"), Fixture.PC->OnPetCommandFocusChanged.IsBound());
	TestFalse(TEXT("파괴 후 Pet1 결과 델리게이트 잔류 0"), Pet1->OnPetCommandResults.IsBound());
	TestFalse(TEXT("파괴 후 Pet2 결과 델리게이트 잔류 0"), Pet2->OnPetCommandResults.IsBound());

	TStrongObjectPtr<UPlayerHUDWidget> RecreatedHUD(NewObject<UPlayerHUDWidget>(Fixture.PC));
	FPetP08InputTestAccess::SetPlayerHUDWidget(*Fixture.PC, RecreatedHUD.Get());
	RecreatedHUD->InitializeWidget(Fixture.PlayerChar);
	TestTrue(TEXT("재생성 HUD의 Selection 구독 복원"), Fixture.Manager->OnPetCommandSelectionChanged.IsBound());
	TestTrue(TEXT("재생성 HUD의 Pet 결과 구독 복원"), Pet1->OnPetCommandResults.IsBound());

	RecreatedHUD->NativeDestruct();
	RecreatedHUD.Reset();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP08InputIsolationAndAssetsTest,
	"BornToEndure.PetAI.P08.T08c.InputIsolationAndAssets", P08TestFlags)

bool FPetP08InputIsolationAndAssetsTest::RunTest(const FString& Parameters)
{
	// 1. 저장된 16개 키·액션 대응과 BP_PlayerCharacter CDO 참조 검증
	const UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
		nullptr, TEXT("/Game/EnhacedInput/IMC_PlayerInputMappingContext.IMC_PlayerInputMappingContext"));
	const UBlueprint* PlayerBP = LoadObject<UBlueprint>(
		nullptr, TEXT("/Game/Bluepinrts/BP_PlayerCharacter.BP_PlayerCharacter"));
	if (TestNotNull(TEXT("IMC_PlayerInputMappingContext 로드"), IMC)
		&& TestNotNull(TEXT("BP_PlayerCharacter 로드"), PlayerBP)
		&& TestNotNull(TEXT("BP_PlayerCharacter GeneratedClass"), PlayerBP->GeneratedClass.Get()))
	{
		TestTrue(TEXT("IMC 기존 매핑과 Pet 매핑 수 유지 (최소 26)"), IMC->GetMappings().Num() >= 26);
		const APlayerCharacter* CDO = Cast<APlayerCharacter>(PlayerBP->GeneratedClass->GetDefaultObject());
		if (TestNotNull(TEXT("BP_PlayerCharacter CDO"), CDO))
		{
			FPetP08InputTestAccess::VerifyPlayerCharacterBindings(*CDO, *IMC, *this);
		}
	}

	// 2. UI/텍스트/ImGui 포커스 입력 격리 및 복귀 후 HUD 결과 ID 일치 검증
	FP08IsolatedWorldFixture Fixture;
	if (!Fixture.Initialize(*this))
	{
		return false;
	}
	APetCompanionCharacter* Pet = Fixture.SpawnPet();
	if (!TestNotNull(TEXT("Pet 스폰"), Pet))
	{
		return false;
	}

	TestTrue(TEXT("정상 게임플레이 명령 허용"), Fixture.PC->CanProcessGameplayPetCommands());

	Fixture.PC->SetPause(true);
	TestFalse(TEXT("일시정지 중 명령 차단"), Fixture.PC->CanProcessGameplayPetCommands());
	TestTrue(TEXT("일시정지 중 입력 0건"), Fixture.PC->HandlePetTacticFreeInput().IsEmpty());
	Fixture.PC->SetPause(false);

	FPetP08InputTestAccess::SetStoreOpen(*Fixture.PC, true);
	TestFalse(TEXT("상점 열림 중 명령 차단"), Fixture.PC->CanProcessGameplayPetCommands());
	FPetP08InputTestAccess::SetStoreOpen(*Fixture.PC, false);

	FPetP08InputTestAccess::SetPetDetailVisible(*Fixture.HUD, true);
	TestFalse(TEXT("Pet 상세 열림 중 명령 차단"), Fixture.PC->CanProcessGameplayPetCommands());
	FPetP08InputTestAccess::SetPetDetailVisible(*Fixture.HUD, false);

	FPetP08InputTestAccess::SetForceLevelUpOpen(*Fixture.HUD, true);
	TestFalse(TEXT("레벨업 보상 열림 중 명령 차단"), Fixture.PC->CanProcessGameplayPetCommands());
	FPetP08InputTestAccess::SetForceLevelUpOpen(*Fixture.HUD, false);

	FPetP08InputTestAccess::SetForceImGuiCapture(*Fixture.PC, true);
	TestFalse(TEXT("ImGui 키보드 캡처 중 명령 차단"), Fixture.PC->CanProcessGameplayPetCommands());
	FPetP08InputTestAccess::SetForceImGuiCapture(*Fixture.PC, false);

	if (FSlateApplication::IsInitialized())
	{
		const TSharedRef<SEditableText> EditableText = SNew(SEditableText);
		FSlateApplication::Get().SetKeyboardFocus(EditableText, EFocusCause::SetDirectly);
		if (FSlateApplication::Get().GetKeyboardFocusedWidget() == EditableText)
		{
			TestFalse(TEXT("Slate SEditableText 포커스 중 명령 차단"), Fixture.PC->CanProcessGameplayPetCommands());
		}
		FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::SetDirectly);
	}

	const TArray<FPetCommandDispatchResult> Res = Fixture.PC->HandlePetTacticFreeInput();
	TestEqual(TEXT("게임 복귀 후 명령 1건 발령"), Res.Num(), 1);
	if (Res.Num() == 1 && Fixture.HUD->GetLatestCommandResultSnapshots().Num() == 1)
	{
		TestEqual(TEXT("HUD/컨트롤러/Manager OrderSequence 일치"),
			Fixture.HUD->GetLatestCommandResultSnapshots()[0].Result.OrderSequence,
			Fixture.Manager->GetLastOrderSequence());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP08FocusAttackIndependenceTest,
	"BornToEndure.PetAI.P08.T08g.FocusAttackIndependence", P08TestFlags)

bool FPetP08FocusAttackIndependenceTest::RunTest(const FString& Parameters)
{
	// 직접 지시가 없는 자율 행동과 이전 실행 키 전환 상태 구분
	FPetCommandState AutonomousState;
	AutonomousState.LifeGeneration = 1;
	AutonomousState.Tactic = EPetTactic::Free;
	FPetAIExecutionKey AutonomousKey;
	AutonomousKey.LifeGeneration = AutonomousState.LifeGeneration;
	AutonomousKey.Action = EPetAIAction::Roaming;
	const auto RoamingOverlay = UPetDebugComponent::BuildCommandOverlayLines(AutonomousState, &AutonomousKey, true, true);
	TestTrue(TEXT("Free 전술과 지시 없는 자율 순찰 표시"),
		RoamingOverlay.Tactic.Contains(TEXT("Free")) && RoamingOverlay.Order.Contains(TEXT("지시 없음 · 자율 순찰 중")));
	AutonomousKey.OrderSequence = 2;
	const auto PreviousOrder = UPetDebugComponent::BuildCommandOverlayLines(AutonomousState, &AutonomousKey, true, true);
	TestEqual(TEXT("끝난 직접 지시의 실행을 자율 행동으로 표시하지 않음"),
		PreviousOrder.Order, FString(TEXT("지시 없음 · 전환 중")));

	const TSharedRef<FP08IsolatedWorldFixture> Fixture = MakeShared<FP08IsolatedWorldFixture>();
	if (!Fixture->Initialize(*this))
	{
		return false;
	}

	APetCompanionCharacter* Pet1 = Fixture->SpawnPet();
	APetCompanionCharacter* Pet2 = Fixture->SpawnPet();
	if (!TestNotNull(TEXT("2마리 Pet 스폰"), Pet2))
	{
		return false;
	}

	UPetActiveSkillDataAsset* SkillB = Fixture->DuplicateSkill(TEXT("P08_T08g"), 0.2f, 0.5f, 900.f);
	Pet2->GetCombatComponent()->InitializeActiveSkill(SkillB);

	const double Deadline = FPlatformTime::Seconds() + 10.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Pet1, Pet2, Deadline]()
	{
		if (!Fixture->AreSkillsLoaded({ Pet2 }))
		{
			if (FPlatformTime::Seconds() < Deadline)
			{
				return false;
			}
			AddError(TEXT("T08g 스킬 비동기 로드 시간 초과"));
			return true;
		}

		ABaseEnemyCharacter* EnemyA = Fixture->SpawnEnemy(FVector(240.f, 0.f, 0.f));
		ABaseEnemyCharacter* EnemyB = Fixture->SpawnEnemy(FVector(0.f, 260.f, 0.f));
		if (!TestNotNull(TEXT("적 A 스폰"), EnemyA) || !TestNotNull(TEXT("적 B 스폰"), EnemyB))
		{
			return true;
		}

		// 1. Focus A 지정만으로는 Pet 명령 발령 0건
		const uint64 BaselineSeq = Fixture->Manager->GetLastOrderSequence();
		TestTrue(TEXT("Focus A 단독 지정"), Fixture->PC->TryIssuePetFocusTarget(EnemyA).IsSet());
		TestEqual(TEXT("Focus 단독 지정 시 명령 발령 0건"), Fixture->Manager->GetLastOrderSequence(), BaselineSeq);

		// 2. Attack A 발령 → Focus만 B로 전환해도 Pet 1 활성 명령은 Enemy A 유지
		const TArray<FPetCommandDispatchResult> AttackARes = Fixture->PC->TryIssuePetAttackFromCurrentFocus();
		TestEqual(TEXT("Pet 1 Attack A 수락"), AttackARes.Num(), 1);
		TestTrue(TEXT("Focus B 전환"), Fixture->PC->TryIssuePetFocusTarget(EnemyB).IsSet());
		TestTrue(TEXT("Focus B 전환 후에도 Pet 1 활성 대상 A 유지"),
			Pet1->GetCommandState().Active.IsSet() && Pet1->GetCommandState().Active->Command.Enemy.Actor.Get() == EnemyA);

		// 3. Pet 2 선택 후 UseSkill → B Payload 독립 수신
		TestTrue(TEXT("Pet 2 선택"), Fixture->PC->HandlePetSelectSlotInput(2));
		const TArray<FPetCommandDispatchResult> SkillBRes = Fixture->PC->HandlePetUseSkillInput();
		TestEqual(TEXT("Pet 2 B 스킬 수락"), SkillBRes.Num(), 1);
		if (SkillBRes.Num() == 1)
		{
			TestEqual(TEXT("Pet 2 B 스킬 Accepted"), SkillBRes[0].Result.Outcome, EPetCommandOutcome::Accepted);
		}
		TestTrue(TEXT("Pet 2 활성 명령 대상 B 일치"),
			Pet2->GetCommandState().Active.IsSet() && Pet2->GetCommandState().Active->Command.Enemy.Actor.Get() == EnemyB);

		// 공용 Focus가 바뀌어도 오버레이는 펫별 명령 스냅샷을 표시
		const FPetCommandState AttackState = Pet1->GetCommandState();
		FPetCommandState SkillState = Pet2->GetCommandState();
		if (AttackState.Active.IsSet() && SkillState.Active.IsSet())
		{
			FPetAIExecutionKey AttackKey;
			AttackKey.LifeGeneration = AttackState.LifeGeneration;
			AttackKey.OrderSequence = AttackState.Active->Command.OrderSequence;
			AttackKey.ActionGeneration = AttackState.Active->ActionGeneration;
			AttackKey.Action = EPetAIAction::Approaching;
			const auto AttackOverlay = UPetDebugComponent::BuildCommandOverlayLines(AttackState, &AttackKey, true, true);
			TestTrue(TEXT("Pet 1 오버레이는 Enemy A 접근 표시"),
				AttackOverlay.Order.Contains(EnemyA->GetActorNameOrLabel().Right(6))
				&& AttackOverlay.Order.Contains(TEXT("접근 중")));

			FPetAIExecutionKey SkillKey;
			SkillKey.LifeGeneration = SkillState.LifeGeneration;
			SkillKey.OrderSequence = SkillState.Active->Command.OrderSequence;
			SkillKey.ActionGeneration = SkillState.Active->ActionGeneration;
			SkillKey.Action = EPetAIAction::Casting;
			SkillState.Tactic = EPetTactic::Guard;
			SkillState.bStop = true;
			SkillState.bAutoSkill = false;
			SkillState.Pending.Emplace().Kind = EPetCommandKind::Recall;
			SkillState.Resume.Emplace().Kind = EPetCommandKind::Attack;
			const auto SkillOverlay = UPetDebugComponent::BuildCommandOverlayLines(SkillState, &SkillKey, true, true);
			TestTrue(TEXT("Pet 2 오버레이는 Enemy B 시전 및 Guard·정지 설정 표시"),
				SkillOverlay.Order.Contains(EnemyB->GetActorNameOrLabel().Right(6))
				&& SkillOverlay.Order.Contains(TEXT("시전 중"))
				&& SkillOverlay.Tactic.Contains(TEXT("Guard · 정지 켜짐 · 자동 스킬 꺼짐")));
			TestEqual(TEXT("대기 지시와 재개 후보의 줄 분리"), SkillOverlay.Queue, FString(TEXT("대기  귀환 · 재개 후보  공격")));

			++SkillKey.ActionGeneration;
			const auto Switching = UPetDebugComponent::BuildCommandOverlayLines(SkillState, &SkillKey, true, true);
			TestTrue(TEXT("이전 실행 세대는 시전 대신 전환으로 표시"), Switching.Order.EndsWith(TEXT("전환 중")));
			const auto Downed = UPetDebugComponent::BuildCommandOverlayLines(SkillState, &SkillKey, true, false);
			TestEqual(TEXT("다운 표시가 활성 지시보다 우선"), Downed.Order, FString(TEXT("지시  다운")));
			TestTrue(TEXT("다운 상태에서 대기 줄 숨김"), Downed.Queue.IsEmpty());
		}

		// 4. 실패한 복합 Focus+Attack 입력 → 기존 Focus B 재사용 금지 및 명령 발령 0건
		const uint64 SeqBeforeFail = Fixture->Manager->GetLastOrderSequence();
		TestTrue(TEXT("nullptr 복합 입력 발령 0건"), Fixture->PC->TryIssuePetCombinedFocusAttack(nullptr).IsEmpty());
		TestEqual(TEXT("실패 복합 입력 시 OrderSequence 불변"), Fixture->Manager->GetLastOrderSequence(), SeqBeforeFail);

		EnemyB->DeactivateActor_Implementation();
		if (SkillState.Active.IsSet())
		{
			const auto LostTarget = UPetDebugComponent::BuildCommandOverlayLines(SkillState, nullptr, true, true);
			TestTrue(TEXT("비활성 적은 마지막 대상 이름 대신 대상 상실 표시"), LostTarget.Order.EndsWith(TEXT("대상 상실")));
		}
		TestTrue(TEXT("비활성 적 복합 입력 발령 0건"), Fixture->PC->TryIssuePetCombinedFocusAttack(EnemyB).IsEmpty());
		TestEqual(TEXT("비활성 적 복합 입력 시 OrderSequence 불변"), Fixture->Manager->GetLastOrderSequence(), SeqBeforeFail);
		return true;
	}));

	return true;
}

#endif
