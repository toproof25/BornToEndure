/**
* @file GameDebugActor.h
* @brief 게임 종합 디버그의 진행·플레이어·Pet 조작과 Enemy 상태 표시를 총괄합니다.
*/
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ImGuiDelegates.h"
#include "GameDebugActor.generated.h"

class ABornToEndureGameModeBase;
class ABaseEnemyCharacter;
class APlayerCharacter;
class APlayerController;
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
		SpawnMerchantNow,
		DespawnMerchantNow,
		BroadcastTestAnnouncement,
		EnableInvincibility,
		DisableInvincibility,
		LevelUp,
		AddExperienceSmall,
		AddExperience,
		AddGold,
#if WITH_EDITOR
		SpawnManualEnemy,
		RemoveManualEnemy,
#endif
	};

	void DrawDebugWindow();
	void DrawEnemyStatusOverlays(APlayerController* PlayerController) const;
	EGameDebugAction DrawGameFlowTab(ABornToEndureGameModeBase* GameMode);
	EGameDebugAction DrawPlayerTab();
	void DrawStoreStatus() const;
	void DrawActiveWorldEnemies() const;
	void DrawNearbyEnemies(const APlayerCharacter& Player) const;
	void DrawOwnedPets(const APlayerCharacter& Player) const;
	void DrawGameStatus(ABornToEndureGameModeBase* GameMode);
	void ExecuteGameAction(EGameDebugAction Action);

#if WITH_EDITOR
	EGameDebugAction DrawEnemyTab();
	void ExecuteManualEnemyAction(EGameDebugAction Action);

	TWeakObjectPtr<ABaseEnemyCharacter> ManualEnemyTarget;
	FString ManualEnemyMessage;
#endif

	FDelegateHandle ImGuiDelegateHandle;
	FString WindowTitle;
	FString LastActionMessage;
	bool bShowEnemyStatusOverlays = false;
#endif

};
