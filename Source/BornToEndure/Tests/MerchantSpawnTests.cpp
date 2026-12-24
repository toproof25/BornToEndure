/**
 * @file MerchantSpawnTests.cpp
 * @brief 주기적 상인 스폰·퇴장 수명 주기, 위치 선택 전략, 상점 UI 및 포커스 안전성을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Actors/Merchant.h"
#include "Actors/MerchantSpawnPoint.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/InteractionComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Core/DefaultPlayerController.h"
#include "Core/MerchantSpawnLocationResolver.h"
#include "Core/MerchantSpawnTypes.h"

struct FMerchantSpawnTestAccess
{
	static void SimulateOpenStoreForMerchant(ADefaultPlayerController& PC, AMerchant* Merchant)
	{
		PC.bStoreOpen = true;
		PC.ActiveStoreMerchant = Merchant;
		PC.bStoreBoundToMerchantActor = (Merchant != nullptr);
		PC.StoreOffers.Add({EItemType::Stat, TEXT("Test_Stat")});
		PC.StoreSold.Add(false);
	}

	static void SetFocusedInteractable(UInteractionComponent& Comp, AActor* Target)
	{
		Comp.FocusedInteractableActor = Target;
	}
};

namespace
{
struct FMerchantTestWorld
{
	UGameInstance* GameInstance = nullptr;
	UWorld* World = nullptr;
	FWorldContext* WorldContext = nullptr;

	FMerchantTestWorld()
	{
		GameInstance = NewObject<UGameInstance>(GEngine);
		GameInstance->AddToRoot();
		GameInstance->InitializeStandalone();

		World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("MerchantSpawnTestWorld"));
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

	~FMerchantTestWorld()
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

	void AdvanceTime(float TotalSeconds, float StepSeconds = 0.05f) const
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(TotalSeconds / StepSeconds));
		uint64 TestFrame = GFrameCounter;
		for (int32 i = 0; i < Steps; ++i)
		{
			TGuardValue<uint64> FrameGuard(GFrameCounter, ++TestFrame);
			World->Tick(LEVELTICK_All, StepSeconds);
		}
	}
};

class FScriptedMerchantLocationProvider final : public IMerchantSpawnLocationProvider
{
public:
	TArray<FVector> Locations;
	int32 FailCountBeforeSuccess = 0;
	mutable int32 AttemptCount = 0;
	mutable int32 SuccessCount = 0;

	virtual bool TryResolveSpawnTransform(
		UWorld& World,
		const FMerchantSpawnSettings& Settings,
		const AActor* ReferenceActor,
		const AMerchantSpawnPoint* LastSelectedPoint,
		FMerchantSpawnCandidateResult& OutResult) const override
	{
		++AttemptCount;
		if (AttemptCount <= FailCountBeforeSuccess || Locations.IsEmpty())
		{
			return false;
		}

		const FVector Loc = Locations[SuccessCount % Locations.Num()];
		++SuccessCount;
		OutResult.bFound = true;
		OutResult.SpawnTransform = FTransform(FRotator::ZeroRotator, Loc, FVector::OneVector);
		OutResult.ResolvedMode = EMerchantSpawnLocationMode::RandomReachable;
		return true;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMerchantPeriodicLifecycleTest, "BornToEndure.Merchant.PeriodicLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMerchantPeriodicLifecycleTest::RunTest(const FString& Parameters)
{
	FMerchantTestWorld Env;

	// 1. 기본값(비활성)에서는 상인이 스폰되지 않고 맵 배치 상인이 그대로 유지됨
	AMerchant* MapPlaced = Env.World->SpawnActor<AMerchant>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator);
	ABornToEndureGameModeBase* DisabledMode = Env.World->SpawnActor<ABornToEndureGameModeBase>();
	if (!TestNotNull(TEXT("MapPlaced Merchant"), MapPlaced) || !TestNotNull(TEXT("DisabledMode"), DisabledMode))
	{
		return false;
	}
	TestFalse(TEXT("기본값은 주기적 상인 비활성"), DisabledMode->IsPeriodicMerchantEnabled());
	TestTrue(TEXT("비활성 시 맵 배치 상인 상호작용 유지"), MapPlaced->CanInteract());
	DisabledMode->StartGame();
	Env.AdvanceTime(0.3f);
	TestNull(TEXT("비활성 시 동적 상인 미스폰"), DisabledMode->GetActiveSpawnedMerchant());
	DisabledMode->Destroy();
	MapPlaced->Destroy();

	// 2. 주기적 상인 활성화 + Playing 게이팅 + 재시도 + 스폰·퇴장·재등장 + EndGame 정리
	ABornToEndureGameModeBase* Mode = Env.World->SpawnActorDeferred<ABornToEndureGameModeBase>(
		ABornToEndureGameModeBase::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Periodic Mode"), Mode))
	{
		return false;
	}

	FMerchantSpawnSettings Settings;
	Settings.bEnablePeriodicMerchant = true;
	Settings.MerchantClass = AMerchant::StaticClass();
	Settings.InitialSpawnDelaySeconds = 0.15f;
	Settings.SpawnIntervalSeconds = 0.20f;
	Settings.ActiveDurationSeconds = 0.25f;
	Settings.RetryDelayOnPlacementFailureSeconds = 0.10f;
	Settings.bBroadcastAnnouncements = true;
	Mode->ConfigurePeriodicMerchantForTest(Settings);

	TSharedPtr<FScriptedMerchantLocationProvider> Provider = MakeShared<FScriptedMerchantLocationProvider>();
	Provider->FailCountBeforeSuccess = 1;
	Provider->Locations = { FVector(500.f, 100.f, 0.f), FVector(-400.f, 300.f, 0.f) };
	Mode->SetMerchantSpawnLocationProvider(Provider);

	int32 SpawnEventCount = 0;
	int32 DespawnEventCount = 0;
	int32 MerchantAnnouncements = 0;
	Mode->OnMerchantSpawnStateChanged.AddLambda([&](AMerchant* Merchant, bool bSpawned)
	{
		if (bSpawned)
		{
			++SpawnEventCount;
		}
		else
		{
			++DespawnEventCount;
		}
	});
	Mode->OnGameAnnouncement.AddLambda([&](const FGameAnnouncementData& Notice)
	{
		if (Notice.Kind == EGameAnnouncementKind::MerchantEvent)
		{
			++MerchantAnnouncements;
		}
	});

	Mode->FinishSpawning(FTransform::Identity);

	// WatingToStart 동안에는 스폰되지 않음
	Env.AdvanceTime(0.35f);
	TestEqual(TEXT("시작 전에는 스폰 시도 0"), Provider->AttemptCount, 0);
	TestFalse(TEXT("시작 전 활성 상인 없음"), Mode->HasActiveSpawnedMerchant());

	// StartGame -> 0.15s 첫 시도 실패 (+1틱 Pending 승격 여유) -> 0.10s 재시도 성공
	Mode->StartGame();
	Env.AdvanceTime(0.25f);
	TestEqual(TEXT("첫 시도 실패 기록"), Provider->AttemptCount, 1);
	TestFalse(TEXT("첫 실패 직후 활성 상인 없음"), Mode->HasActiveSpawnedMerchant());

	Env.AdvanceTime(0.20f);
	TestTrue(TEXT("재시도 후 상인 스폰 성공"), Mode->HasActiveSpawnedMerchant());
	TestEqual(TEXT("1세대 상인 스폰"), Mode->GetMerchantSpawnGeneration(), 1u);
	TestEqual(TEXT("스폰 이벤트 1회"), SpawnEventCount, 1);
	TestEqual(TEXT("상인 등장 안내 1회"), MerchantAnnouncements, 1);
	AMerchant* FirstMerchant = Mode->GetActiveSpawnedMerchant();
	TestTrue(TEXT("동적 상인 플래그 설정"), FirstMerchant && FirstMerchant->IsDynamicallySpawned());
	TestEqual(TEXT("첫 스폰 좌표 일치"), Mode->GetLastMerchantSpawnLocation(), FVector(500.f, 100.f, 0.f));

	// 유지 시간(0.25s) 만료 후 자동 퇴장 및 퇴장 안내
	Env.AdvanceTime(0.35f);
	TestFalse(TEXT("유지 시간 만료 후 상인 퇴장"), Mode->HasActiveSpawnedMerchant());
	TestEqual(TEXT("퇴장 이벤트 1회"), DespawnEventCount, 1);
	TestEqual(TEXT("상인 등장+퇴장 안내 2회"), MerchantAnnouncements, 2);

	// 간격(0.20s) 경과 후 2세대 상인 재등장
	Env.AdvanceTime(0.30f);
	TestTrue(TEXT("간격 후 2세대 상인 재등장"), Mode->HasActiveSpawnedMerchant());
	TestEqual(TEXT("2세대 상인"), Mode->GetMerchantSpawnGeneration(), 2u);
	TestEqual(TEXT("두 번째 스폰 좌표 일치"), Mode->GetLastMerchantSpawnLocation(), FVector(-400.f, 300.f, 0.f));

	// EndGame 시 즉시 퇴장 및 추가 스폰 중단
	Mode->EndGame();
	TestFalse(TEXT("EndGame 후 활성 상인 없음"), Mode->HasActiveSpawnedMerchant());
	TestEqual(TEXT("EndGame 후 다음 스폰 타이머 0"), Mode->GetMerchantNextSpawnRemaining(), 0.f);
	Env.AdvanceTime(0.40f);
	TestFalse(TEXT("EndGame 이후 재스폰 없음"), Mode->HasActiveSpawnedMerchant());

	Mode->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMerchantLocationStrategiesTest, "BornToEndure.Merchant.LocationStrategies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMerchantLocationStrategiesTest::RunTest(const FString& Parameters)
{
	FMerchantTestWorld Env;

	// 고정 후보 포인트 3개 생성 (활성 2개 + 비활성 1개)
	AMerchantSpawnPoint* PointA = Env.World->SpawnActor<AMerchantSpawnPoint>(FVector(1000.f, 0.f, 0.f), FRotator(0.f, 45.f, 0.f));
	AMerchantSpawnPoint* PointB = Env.World->SpawnActor<AMerchantSpawnPoint>(FVector(-1000.f, 200.f, 0.f), FRotator(0.f, 180.f, 0.f));
	AMerchantSpawnPoint* PointDisabled = Env.World->SpawnActor<AMerchantSpawnPoint>(FVector(0.f, 1500.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("PointA"), PointA) || !TestNotNull(TEXT("PointB"), PointB) || !TestNotNull(TEXT("PointDisabled"), PointDisabled))
	{
		return false;
	}
	PointA->PointId = TEXT("North");
	PointA->Weight = 1.0f;
	PointB->PointId = TEXT("South");
	PointB->Weight = 1.0f;
	PointDisabled->PointId = TEXT("Disabled");
	PointDisabled->bEnabled = false;
	PointDisabled->Weight = 100.0f;

	FMerchantSpawnSettings Settings;
	Settings.LocationMode = EMerchantSpawnLocationMode::FixedCandidatePoints;
	Settings.bValidateClearanceOnFixedPoints = false;
	Settings.GroundZOffsetCm = 25.0f;

	FDefaultMerchantSpawnLocationProvider Provider;

	// 비활성 포인트는 절대 선택되지 않고, LastSelectedPoint는 2개 이상 후보 시 연속 회피됨
	FMerchantSpawnCandidateResult FirstResult;
	TestTrue(TEXT("고정 후보 1차 선택 성공"), Provider.TryResolveSpawnTransform(*Env.World, Settings, nullptr, nullptr, FirstResult));
	TestEqual(TEXT("고정 후보 모드로 확정"), FirstResult.ResolvedMode, EMerchantSpawnLocationMode::FixedCandidatePoints);
	TestTrue(TEXT("활성 후보 A 또는 B 선택"), FirstResult.SelectedPoint.Get() == PointA || FirstResult.SelectedPoint.Get() == PointB);
	TestNotEqual(TEXT("비활성 포인트 제외"), FirstResult.SelectedPoint.Get(), PointDisabled);
	TestEqual(TEXT("GroundZOffset 적용"), FirstResult.SpawnTransform.GetLocation().Z, 25.0);

	AMerchantSpawnPoint* ExpectedNext = (FirstResult.SelectedPoint.Get() == PointA) ? PointB : PointA;
	FMerchantSpawnCandidateResult SecondResult;
	TestTrue(TEXT("고정 후보 2차 선택 성공"), Provider.TryResolveSpawnTransform(*Env.World, Settings, nullptr, FirstResult.SelectedPoint.Get(), SecondResult));
	TestEqual(TEXT("연속 중복 회피로 다른 활성 포인트 선택"), SecondResult.SelectedPoint.Get(), ExpectedNext);

	// 가중치 0인 포인트도 제외
	PointB->Weight = 0.0f;
	FMerchantSpawnCandidateResult ThirdResult;
	TestTrue(TEXT("유일한 양수 가중치 포인트 A 선택"), Provider.TryResolveSpawnTransform(*Env.World, Settings, nullptr, PointA, ThirdResult));
	TestEqual(TEXT("가중치 0 포인트 제외 후 A 선택"), ThirdResult.SelectedPoint.Get(), PointA);

	// 모든 포인트 비활성화 시 FixedCandidatePoints는 실패 반환
	PointA->bEnabled = false;
	FMerchantSpawnCandidateResult EmptyResult;
	TestFalse(TEXT("유효 후보 없으면 FixedCandidatePoints 실패"), Provider.TryResolveSpawnTransform(*Env.World, Settings, nullptr, nullptr, EmptyResult));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMerchantStoreAndFocusSafetyTest, "BornToEndure.Merchant.StoreAndFocusSafety",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMerchantStoreAndFocusSafetyTest::RunTest(const FString& Parameters)
{
	FMerchantTestWorld Env;

	// 맵 배치 상인, 플레이어 컨트롤러, 상호작용 컴포넌트 구성
	AMerchant* MapPlaced = Env.World->SpawnActor<AMerchant>(FVector(200.f, 0.f, 0.f), FRotator::ZeroRotator);
	ADefaultPlayerController* PC = Env.World->SpawnActor<ADefaultPlayerController>();
	APlayerCharacter* Player = Env.World->SpawnActor<APlayerCharacter>();
	UInteractionComponent* InteractionComp = Player ? NewObject<UInteractionComponent>(Player) : nullptr;
	if (!TestNotNull(TEXT("MapPlaced"), MapPlaced) || !TestNotNull(TEXT("PC"), PC)
		|| !TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("InteractionComp"), InteractionComp))
	{
		return false;
	}
	Player->AddInstanceComponent(InteractionComp);
	InteractionComp->RegisterComponent();
	PC->Possess(Player);

	// 주기적 상인 GameMode 설정: 맵 배치 상인은 숨김·비활성화되되 파괴되지 않음
	ABornToEndureGameModeBase* Mode = Env.World->SpawnActorDeferred<ABornToEndureGameModeBase>(
		ABornToEndureGameModeBase::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Mode"), Mode))
	{
		return false;
	}

	FMerchantSpawnSettings Settings;
	Settings.bEnablePeriodicMerchant = true;
	Settings.MerchantClass = AMerchant::StaticClass();
	Settings.InitialSpawnDelaySeconds = 0.0f;
	Settings.SpawnIntervalSeconds = 10.0f;
	Settings.ActiveDurationSeconds = 10.0f;
	Settings.bSuppressMapPlacedMerchantsWhenPeriodicEnabled = true;
	Mode->ConfigurePeriodicMerchantForTest(Settings);

	TSharedPtr<FScriptedMerchantLocationProvider> Provider = MakeShared<FScriptedMerchantLocationProvider>();
	Provider->Locations = { FVector(800.f, 0.f, 0.f) };
	Mode->SetMerchantSpawnLocationProvider(Provider);
	Mode->FinishSpawning(FTransform::Identity);

	TestTrue(TEXT("맵 배치 상인 생존 유지(미파괴)"), IsValid(MapPlaced) && !MapPlaced->IsActorBeingDestroyed());
	TestFalse(TEXT("주기적 모드에서 맵 배치 상인 상호작용 차단"), MapPlaced->CanInteract());
	TestTrue(TEXT("맵 배치 상인 숨김 처리"), MapPlaced->IsHidden());

	// 비활성 맵 배치 상인에 직접 상호작용 시도해도 상점이 열리지 않음
	IInteractable::Execute_Interact(MapPlaced, Player, PC);
	TestFalse(TEXT("비활성 상인 상호작용 시 상점 미오픈"), PC->IsItemStoreOpen());

	// StartGame -> 동적 상인 즉시 스폰
	Mode->StartGame();
	AMerchant* DynamicMerchant = Mode->GetActiveSpawnedMerchant();
	if (!TestNotNull(TEXT("DynamicMerchant"), DynamicMerchant))
	{
		return false;
	}
	TestTrue(TEXT("동적 상인 상호작용 가능"), DynamicMerchant->CanInteract());

	// 동적 상인에 열린 상점 + PetCommandFocus + InteractionComponent 포커스 연결
	FMerchantSpawnTestAccess::SimulateOpenStoreForMerchant(*PC, DynamicMerchant);
	PC->SetFocusTarget(DynamicMerchant);
	FMerchantSpawnTestAccess::SetFocusedInteractable(*InteractionComp, DynamicMerchant);

	TestTrue(TEXT("퇴장 전 상점 열림"), PC->IsItemStoreOpen());
	TestEqual(TEXT("퇴장 전 상점 상인 연결"), PC->GetActiveStoreMerchant(), DynamicMerchant);
	TestTrue(TEXT("퇴장 전 PetCommandFocus 설정"), PC->CaptureFocusTarget().IsSet());
	TestEqual(TEXT("퇴장 전 상호작용 포커스 설정"), InteractionComp->GetFocusedInteractableActor(), static_cast<AActor*>(DynamicMerchant));

	// 동적 상인 퇴장 시 상점 UI, 포커스 모두 안전 정리 + 맵 배치 상인은 그대로 보존
	TestTrue(TEXT("동적 상인 수동 퇴장 성공"), Mode->DespawnActiveMerchant(EMerchantDespawnReason::DurationExpired));
	TestFalse(TEXT("퇴장 후 상점 자동 종료"), PC->IsItemStoreOpen());
	TestNull(TEXT("퇴장 후 상점 상인 참조 해제"), PC->GetActiveStoreMerchant());
	TestTrue(TEXT("퇴장 후 상품 목록 초기화"), PC->GetStoreOffers().IsEmpty());
	TestFalse(TEXT("퇴장 후 PetCommandFocus 해제"), PC->CaptureFocusTarget().IsSet());
	TestNull(TEXT("퇴장 후 상호작용 포커스 해제"), InteractionComp->GetFocusedInteractableActor());
	TestTrue(TEXT("동적 상인 퇴장 후에도 맵 배치 상인은 파괴되지 않음"), IsValid(MapPlaced) && !MapPlaced->IsActorBeingDestroyed());

	// 외부 파괴 시 GameMode 활성 참조 정리 및 재예약 확인
	TestTrue(TEXT("재소환 성공"), Mode->TrySpawnPeriodicMerchantNow());
	AMerchant* ThirdMerchant = Mode->GetActiveSpawnedMerchant();
	if (!TestNotNull(TEXT("ThirdMerchant"), ThirdMerchant))
	{
		return false;
	}
	FMerchantSpawnTestAccess::SimulateOpenStoreForMerchant(*PC, ThirdMerchant);
	ThirdMerchant->Destroy();
	TestFalse(TEXT("외부 파괴 시 GameMode 활성 상인 해제"), Mode->HasActiveSpawnedMerchant());
	TestFalse(TEXT("외부 파괴 시 상점 자동 종료"), PC->IsItemStoreOpen());
	TestTrue(TEXT("외부 파괴 후 다음 스폰 타이머 재예약"), Mode->GetMerchantNextSpawnRemaining() > 0.f);

	Mode->Destroy();
	return true;
}

#endif
