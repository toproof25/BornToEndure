/**
 * @file PetAIInputAndQATests.cpp
 * @brief P08 게임플레이 입력, UI/ImGui 포커스 격리, Guard 마커 HUD 수명, Focus/Attack 분리 및 PetTest QA 배치 제어를 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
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
#include "PetQABatchController.h"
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
		APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_01"), PetData.Get());
		if (IsValid(Pet))
		{
			FPetP08InputTestAccess::EnablePetCommands(*Pet);
		}
		return Pet;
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

	UPetActiveSkillDataAsset* CastSkill = Fixture->DuplicateSkill(TEXT("P08_Skill"), 0.5f, 0.0f, 900.f);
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
	if (!TestNotNull(TEXT("2마리 Pet 스폰"), Pet2))
	{
		return false;
	}

	// bSupportsPetCommandsForTest 경로로 Guard 위치 지정 및 슬롯별 마커 생성 검증
	const FVector PointA(100.f, 200.f, 0.f);
	const FVector PointB(350.f, -120.f, 0.f);
	Fixture.Manager->SelectAllPetSlots();
	FPetCommand GuardCmdA;
	GuardCmdA.Kind = EPetCommandKind::SetTactic;
	GuardCmdA.Tactic = EPetTactic::Guard;
	GuardCmdA.GuardLocation = PointA;
	TestEqual(TEXT("2마리 동일 좌표 Guard 수락"), Fixture.Manager->DispatchSelected(GuardCmdA).Num(), 2);

	const TArray<FPetGuardMarkerSnapshot>& MarkersA = Fixture.HUD->GetGuardMarkerSnapshots();
	TestEqual(TEXT("동일 좌표 Guard 마커 2개 분리 유지"), MarkersA.Num(), 2);
	if (MarkersA.Num() == 2)
	{
		TestEqual(TEXT("마커 1 슬롯"), MarkersA[0].SlotNumber, 1);
		TestEqual(TEXT("마커 2 슬롯"), MarkersA[1].SlotNumber, 2);
		TestEqual(TEXT("마커 1 PetId"), MarkersA[0].PetId, Pet1->GetPetInstanceId());
		TestEqual(TEXT("마커 2 PetId"), MarkersA[1].PetId, Pet2->GetPetInstanceId());
		TestTrue(TEXT("마커 1 좌표 일치"), MarkersA[0].Location.Equals(PointA, 0.1f));
	}

	// 좌표 변경 후 HUD 파괴 → 재생성 시 스냅샷 복원 및 잔류 델리게이트 0 검증
	FPetCommand GuardCmdB = GuardCmdA;
	GuardCmdB.GuardLocation = PointB;
	Fixture.Manager->DispatchSelected(GuardCmdB);

	Fixture.HUD->NativeDestruct();
	TestTrue(TEXT("파괴 후 마커 스냅샷 0"), Fixture.HUD->GetGuardMarkerSnapshots().IsEmpty());
	TestFalse(TEXT("파괴 후 Selection 델리게이트 잔류 0"), Fixture.Manager->OnPetCommandSelectionChanged.IsBound());
	TestFalse(TEXT("파괴 후 Dispatch 델리게이트 잔류 0"), Fixture.Manager->OnPetCommandDispatched.IsBound());
	TestFalse(TEXT("파괴 후 Focus 델리게이트 잔류 0"), Fixture.PC->OnPetCommandFocusChanged.IsBound());
	TestFalse(TEXT("파괴 후 Pet1 결과 델리게이트 잔류 0"), Pet1->OnPetCommandResults.IsBound());

	TStrongObjectPtr<UPlayerHUDWidget> RecreatedHUD(NewObject<UPlayerHUDWidget>(Fixture.PC));
	FPetP08InputTestAccess::SetPlayerHUDWidget(*Fixture.PC, RecreatedHUD.Get());
	RecreatedHUD->InitializeWidget(Fixture.PlayerChar);
	TestEqual(TEXT("재생성 HUD Guard 마커 2개 복원"), RecreatedHUD->GetGuardMarkerSnapshots().Num(), 2);
	if (RecreatedHUD->GetGuardMarkerSnapshots().Num() == 2)
	{
		TestTrue(TEXT("재생성 마커 좌표 B 복원"), RecreatedHUD->GetGuardMarkerSnapshots()[0].Location.Equals(PointB, 0.1f));
	}

	// 무효 지면(NavSystem 없음/실패) 시 기존 마커 보존
	TestTrue(TEXT("Nav 미지원 지점 Guard 거부"), Fixture.PC->TryIssuePetGuardAtLocation(PointA).IsEmpty());
	TestEqual(TEXT("거부 후 기존 마커 2개 보존"), RecreatedHUD->GetGuardMarkerSnapshots().Num(), 2);

	// Reset 및 제거 후 잔류 0
	Fixture.PC->HandlePetResetInput();
	TestTrue(TEXT("Reset 후 Guard 마커 잔류 0"), RecreatedHUD->GetGuardMarkerSnapshots().IsEmpty());

	RecreatedHUD->NativeDestruct();
	RecreatedHUD.Reset();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP08InputIsolationAndAssetsTest,
	"BornToEndure.PetAI.P08.T08c.InputIsolationAndAssets", P08TestFlags)

bool FPetP08InputIsolationAndAssetsTest::RunTest(const FString& Parameters)
{
	// 1. P08 SetupAssets 산출물 (16개 InputAction, IMC 기존 10 + 신규 16, BP_PlayerCharacter CDO 바인딩) 검증
	const UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
		nullptr, TEXT("/Game/EnhacedInput/IMC_PlayerInputMappingContext.IMC_PlayerInputMappingContext"));
	const UBlueprint* PlayerBP = LoadObject<UBlueprint>(
		nullptr, TEXT("/Game/Bluepinrts/BP_PlayerCharacter.BP_PlayerCharacter"));
	if (TestNotNull(TEXT("IMC_PlayerInputMappingContext 로드"), IMC)
		&& TestNotNull(TEXT("BP_PlayerCharacter 로드"), PlayerBP)
		&& TestNotNull(TEXT("BP_PlayerCharacter GeneratedClass"), PlayerBP->GeneratedClass.Get()))
	{
		TestTrue(TEXT("IMC 매핑 수 >= 26 (기존 10 + P08 16)"), IMC->GetMappings().Num() >= 26);
		if (const APlayerCharacter* CDO = Cast<APlayerCharacter>(PlayerBP->GeneratedClass->GetDefaultObject()))
		{
			FPetP08InputTestAccess::VerifyPlayerCharacterBindings(*CDO, *this);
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

		// 4. 실패한 복합 Focus+Attack 입력 → 기존 Focus B 재사용 금지 및 명령 발령 0건
		const uint64 SeqBeforeFail = Fixture->Manager->GetLastOrderSequence();
		TestTrue(TEXT("nullptr 복합 입력 발령 0건"), Fixture->PC->TryIssuePetCombinedFocusAttack(nullptr).IsEmpty());
		TestEqual(TEXT("실패 복합 입력 시 OrderSequence 불변"), Fixture->Manager->GetLastOrderSequence(), SeqBeforeFail);

		EnemyB->DeactivateActor_Implementation();
		TestTrue(TEXT("비활성 적 복합 입력 발령 0건"), Fixture->PC->TryIssuePetCombinedFocusAttack(EnemyB).IsEmpty());
		TestEqual(TEXT("비활성 적 복합 입력 시 OrderSequence 불변"), Fixture->Manager->GetLastOrderSequence(), SeqBeforeFail);
		return true;
	}));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP08PetTestBatchAndEligibilityTests,
	"BornToEndure.PetAI.P08.T08eh.PetTestBatchController", P08TestFlags)

bool FPetP08PetTestBatchAndEligibilityTests::RunTest(const FString& Parameters)
{
	// 1. T08e: 환경 자격 분류 및 PetTest 대시보드 행 구성 검증
	TestEqual(TEXT("T03b는 PetTest 안전"),
		FPetQABatchController::GetScenarioEligibility(TEXT("T03b_IdleDowned")),
		EPetQAEnvironmentEligibility::SafeInPetTestAndIsolated);
	TestEqual(TEXT("T04cd는 격리 레벨 전용"),
		FPetQABatchController::GetScenarioEligibility(TEXT("T04cd_DisconnectedAndOffset")),
		EPetQAEnvironmentEligibility::IsolatedLevelOnly);
	TestEqual(TEXT("T08a는 PetTest 안전"),
		FPetQABatchController::GetScenarioEligibility(TEXT("T08a_SelectionAndSkillKeys")),
		EPetQAEnvironmentEligibility::SafeInPetTestAndIsolated);
	TestEqual(TEXT("T08d는 격리 레벨 전용"),
		FPetQABatchController::GetScenarioEligibility(TEXT("T08d_FixtureReuseAndCleanupLatch")),
		EPetQAEnvironmentEligibility::IsolatedLevelOnly);

	// 2. T08e / T08h: 표시 필터 독립성, 중복 배치 거부, Skipped 라우팅, Cleanup 실패 잠금 및 재초기화 검증
	FPetQABatchController::FPanelState Panel;
	Panel.WorldKind = EPetQAWorldKind::PetTest;
	for (const FPetQAScenarioSpec& Spec : FPetQABatchController::GetRegisteredScenarioSpecs())
	{
		FPetQABatchController::FTestEntry Entry;
		Entry.ActorName = Spec.ActorName;
		Entry.ScenarioId = Spec.ScenarioId;
		Entry.Phase = Spec.Phase;
		Entry.ShortId = Spec.ShortId;
		Entry.Title = Spec.Title;
		Entry.Eligibility = Spec.Eligibility;
		Panel.Entries.Add(MoveTemp(Entry));
	}

	// 표시/검색 필터를 걸어도 RunAll 대상 수는 전체와 동일해야 함
	Panel.PhaseFilter = TEXT("P08");
	Panel.StatusFilter = GameQA::EStatusFilter::Failed;
	FCStringAnsi::Strcpy(Panel.Search, "NonExistentSearchString");

	GameQA::FGameQADashboardAction RunAllAction;
	RunAllAction.Command = GameQA::EGameQADashboardCommand::RunAll;
	TestTrue(TEXT("RunAll 수락"), FPetQABatchController::ApplyDashboardAction(Panel, RunAllAction, false));
	TestTrue(TEXT("배치 실행 상태 진입"), Panel.bBatchRunning);
	TestEqual(TEXT("표시 필터와 무관하게 전체 시나리오 큐잉"), Panel.BatchTargets.Num(), Panel.Entries.Num());

	// 실행 중 중복 RunAll / RunSelected / RetryFailed 거부 및 기존 배치 보존
	const int32 ExpectedTargets = Panel.BatchTargets.Num();
	TestFalse(TEXT("중복 RunAll 거부"), FPetQABatchController::ApplyDashboardAction(Panel, RunAllAction, false));
	TestFalse(TEXT("중복 요청 오류 메시지 존재"), Panel.RequestError.IsEmpty());

	GameQA::FGameQADashboardAction RunSelectedAction;
	RunSelectedAction.Command = GameQA::EGameQADashboardCommand::RunSelected;
	RunSelectedAction.EntryIndex = 0;
	TestFalse(TEXT("배치 중 RunSelected 거부"), FPetQABatchController::ApplyDashboardAction(Panel, RunSelectedAction, false));
	TestEqual(TEXT("중복 거부 후 기존 배치 대상 보존"), Panel.BatchTargets.Num(), ExpectedTargets);

	// T08f: Abort 요청 시 배치 즉시 종료 확인
	GameQA::FGameQADashboardAction AbortAction;
	AbortAction.Command = GameQA::EGameQADashboardCommand::Abort;
	TestTrue(TEXT("Abort 요청 수락"), FPetQABatchController::ApplyDashboardAction(Panel, AbortAction, false));
	TestTrue(TEXT("Abort 플래그 설정"), Panel.bAbortQueued);

	// T08h: 유효 Game World 컨텍스트에서 PetTest 미지원 시나리오 Skipped 처리 및 Cleanup 실패 잠금 검증
	UGameInstance* DummyInstance = NewObject<UGameInstance>(GEngine);
	DummyInstance->AddToRoot();
	DummyInstance->InitializeStandalone();
	UWorld* DummyWorld = DummyInstance->GetWorld();
	Panel.bBatchRunning = false;
	Panel.bAbortQueued = false;
	Panel.QueuedStartIndex = INDEX_NONE;
	Panel.BatchTargets.Reset();
	Panel.BatchResults.Reset();
	Panel.BatchIndex = INDEX_NONE;

	// 격리 전용 항목 하나가 RetryFailed 대상(Failed)으로 남아 있고, 다른 안전 항목은 Passed(Cleanup 실패)로 설정
	const int32 IsolatedIndex = Panel.Entries.IndexOfByPredicate([](const FPetQABatchController::FTestEntry& E)
	{
		return E.Eligibility == EPetQAEnvironmentEligibility::IsolatedLevelOnly;
	});
	TestTrue(TEXT("격리 전용 항목 존재"), IsolatedIndex != INDEX_NONE);
	Panel.Entries[IsolatedIndex].Diagnostic.LastStage = GameQA::EGameQATestState::Failed;

	GameQA::FGameQADashboardAction RetryAction;
	RetryAction.Command = GameQA::EGameQADashboardCommand::RetryFailed;
	TestTrue(TEXT("RetryFailed 수락"), FPetQABatchController::ApplyDashboardAction(Panel, RetryAction, false));
	TestEqual(TEXT("RetryFailed 대상에 Failed 항목 포함"), Panel.BatchTargets.Num(), 1);

	FPetQABatchController::TickPanel(DummyWorld, Panel, 0.016f);
	TestEqual(TEXT("PetTest에서 격리 전용 시나리오 Skipped 기록"),
		Panel.Entries[IsolatedIndex].Diagnostic.LastStage, GameQA::EGameQATestState::Skipped);
	TestTrue(TEXT("Skipped 사유에 L_PetCommands 안내 포함"),
		Panel.Entries[IsolatedIndex].Diagnostic.Summary.Contains(TEXT("/Game/Tests/PetAI/L_PetCommands")));
	TestFalse(TEXT("Skipped 완료 후 배치 종료"), Panel.bBatchRunning);

	// Cleanup 실패 주입 시 후속 실행 모두 차단 및 Reset 후에도 잠금 유지 확인
	Panel.bBatchRunning = true;
	Panel.BatchTargets = { IsolatedIndex, 0 };
	Panel.BatchResults.Reset();
	Panel.BatchIndex = 0;
	Panel.Entries[IsolatedIndex].Diagnostic.LastStage = GameQA::EGameQATestState::Passed;
	Panel.Entries[IsolatedIndex].Diagnostic.bCleanupSucceeded = false;

	FPetQABatchController::TickPanel(DummyWorld, Panel, 0.016f);
	TestTrue(TEXT("Cleanup 실패 후 재초기화 잠금 활성화"), Panel.bWorldRequiresReinit);
	TestFalse(TEXT("Cleanup 실패 후 배치 즉시 중단"), Panel.bBatchRunning);
	TestEqual(TEXT("Cleanup 실패 후 후속 시나리오 시작 0건"), Panel.BatchResults.Num(), 1);
	TestFalse(TEXT("잠금 상태에서 RunAll 차단"), FPetQABatchController::ApplyDashboardAction(Panel, RunAllAction, false));
	TestFalse(TEXT("잠금 상태에서 RunSelected 차단"), FPetQABatchController::ApplyDashboardAction(Panel, RunSelectedAction, false));

	GameQA::FGameQADashboardAction ResetAction;
	ResetAction.Command = GameQA::EGameQADashboardCommand::Reset;
	TestTrue(TEXT("Reset 요청 수락"), FPetQABatchController::ApplyDashboardAction(Panel, ResetAction, false));
	FPetQABatchController::TickPanel(DummyWorld, Panel, 0.016f);
	TestTrue(TEXT("Reset 후에도 Cleanup 실패 잠금 유지"), Panel.bWorldRequiresReinit);
	TestFalse(TEXT("Reset 후에도 RunAll 계속 차단"), FPetQABatchController::ApplyDashboardAction(Panel, RunAllAction, false));

	// 새 월드 재초기화 시 잠금 해제 확인
	FPetQABatchController::FPanelState FreshPanel;
	FPetQABatchController::InitializePanel(DummyWorld, FreshPanel);
	TestFalse(TEXT("새 월드 초기화 시 잠금 없음"), FreshPanel.bWorldRequiresReinit);

	DummyInstance->Shutdown();
	if (GEngine && DummyWorld)
	{
		GEngine->DestroyWorldContext(DummyWorld);
		DummyWorld->DestroyWorld(false);
	}
	DummyInstance->RemoveFromRoot();
	return true;
}
#endif
