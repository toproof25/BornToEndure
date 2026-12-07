/**
 * @file BornToEndurePetAITestsModule.cpp
 * @brief L_PetCommands와 PetTest PIE 월드의 Pet AI Functional Test 실행 및 진단 대시보드 모듈입니다.
 */
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "ImGuiDelegates.h"
#include "ImGuiModule.h"
#include "Modules/ModuleManager.h"
#include "PetQABatchController.h"

class FBornToEndurePetAITestsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		WorldTickHandle = FWorldDelegates::OnWorldTickStart.AddRaw(this, &FBornToEndurePetAITestsModule::OnWorldTickStart);
		WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddRaw(this, &FBornToEndurePetAITestsModule::OnWorldCleanup);
		UE_LOG(LogTemp, Display, TEXT("[FBornToEndurePetAITestsModule] Pet AI 에디터 시험 모듈 로드 완료"));
	}

	virtual void ShutdownModule() override
	{
		FWorldDelegates::OnWorldTickStart.Remove(WorldTickHandle);
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		for (auto& Entry : Panels)
		{
			UWorld* World = Entry.Key.Get();
			FPetQABatchController::CleanupPanel(World, Entry.Value);
			if (FImGuiModule::IsAvailable() && IsValid(World))
			{
				FImGuiDelegates::OnWorldDebug(World).Remove(Entry.Value.DrawHandle);
			}
		}
		Panels.Reset();
		UE_LOG(LogTemp, Display, TEXT("[FBornToEndurePetAITestsModule] Pet AI 에디터 시험 모듈 언로드 완료"));
	}

private:
	void OnWorldTickStart(UWorld* World, ELevelTick, float DeltaSeconds)
	{
		if (!IsValid(World) || World->WorldType != EWorldType::PIE || World->bIsTearingDown
			|| World->GetNetMode() == NM_Client || World->GetNetMode() == NM_DedicatedServer)
		{
			return;
		}

		const TWeakObjectPtr<UWorld> WeakWorld(World);
		FPetQABatchController::FPanelState* Panel = Panels.Find(WeakWorld);
		if (!Panel)
		{
			if (FPetQABatchController::ClassifyWorld(World) == EPetQAWorldKind::Unsupported
				|| !FImGuiModule::IsAvailable())
			{
				return;
			}
			Panel = &Panels.Add(WeakWorld);
			FPetQABatchController::InitializePanel(World, *Panel);
			Panel->DrawHandle = FImGuiDelegates::OnWorldDebug(World).AddRaw(this, &FBornToEndurePetAITestsModule::DrawPanel, WeakWorld);
		}

		FPetQABatchController::TickPanel(World, *Panel, DeltaSeconds);
	}

	void DrawPanel(TWeakObjectPtr<UWorld> WeakWorld)
	{
		if (FPetQABatchController::FPanelState* Panel = Panels.Find(WeakWorld))
		{
			FPetQABatchController::DrawPanel(WeakWorld.Get(), *Panel);
		}
	}

	void OnWorldCleanup(UWorld* World, bool, bool)
	{
		const TWeakObjectPtr<UWorld> WeakWorld(World);
		if (FPetQABatchController::FPanelState* Panel = Panels.Find(WeakWorld))
		{
			FPetQABatchController::CleanupPanel(World, *Panel);
			if (FImGuiModule::IsAvailable() && IsValid(World))
			{
				FImGuiDelegates::OnWorldDebug(World).Remove(Panel->DrawHandle);
			}
			Panels.Remove(WeakWorld);
		}
	}

	TMap<TWeakObjectPtr<UWorld>, FPetQABatchController::FPanelState> Panels;
	FDelegateHandle WorldTickHandle;
	FDelegateHandle WorldCleanupHandle;
};

IMPLEMENT_MODULE(FBornToEndurePetAITestsModule, BornToEndurePetAITests)
