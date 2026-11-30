/**
* @file GameDebugActor.h
* @brief 게임 진행과 플레이어·Pet 상태를 확인하고 조작하는 디버그 액터입니다.
*/
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ImGuiDelegates.h"
#include "GameDebugActor.generated.h"

class ABornToEndureGameModeBase;
class UPetDebugComponent;

UCLASS()
class BORNTOENDURE_API AGameDebugActor : public AActor
{
	GENERATED_BODY()

public:
	AGameDebugActor();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TObjectPtr<UPetDebugComponent> PetDebugComponent = nullptr;

#if !UE_BUILD_SHIPPING
	// Debug requests only; this is not a copy of the game's runtime state.
	enum class EGameDebugAction : uint8
	{
		None,
		StartGame,
		EndGame,
		SkipToNextWave,
		EnableInvincibility,
		DisableInvincibility
	};

	void DrawDebugWindow();
	EGameDebugAction DrawGameFlowTab(ABornToEndureGameModeBase* GameMode);
	EGameDebugAction DrawPlayerTab();
	void DrawGameStatus(ABornToEndureGameModeBase* GameMode);
	void ExecuteGameAction(EGameDebugAction Action);

	FDelegateHandle ImGuiDelegateHandle;
	FString WindowTitle;
	FString LastActionMessage;
#endif

};
