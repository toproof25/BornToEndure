/**
 * @file StarterPlayProbe.cpp
 * @brief 실제 게임 모드와 플레이어 컴포넌트에서 전투 관찰값을 읽습니다.
 */
#include "StarterPlayProbe.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PlayerExperienceComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Core/DefaultPlayerController.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "PlayerState/CombatPlayerState.h"

FString UStarterPlayProbe::SampleStarterPlay(bool bStart, bool bSkip)
{
	// 로비와 자동화 월드 제외
	UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
	if (!World || !World->IsGameWorld() || World->WorldType != EWorldType::PIE ||
		UGameplayStatics::GetCurrentLevelName(World) != TEXT("PetTest") || GIsAutomationTesting || (bStart && bSkip))
	{
		return TEXT("Unavailable");
	}

	auto* Mode = World->GetAuthGameMode<ABornToEndureGameModeBase>();
	auto* Player = Cast<APlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	auto* State = Player ? Player->GetPlayerState<ACombatPlayerState>() : nullptr;
	auto* Exp = State ? State->GetPlayerExperienceComponent() : nullptr;
	if (!Mode || !Exp || !Player->GetPlayerHealthComp())
	{
		return TEXT("Not ready");
	}

	// 게임 디버그 버튼과 동일한 게임 모드 진입점 사용
	if (bStart && Mode->GetGameState() == EGameState::WatingToStart)
	{
		Mode->StartGame();
	}
	const bool bSkipped = bSkip && Mode->CanSkipToNextWave() && Mode->SkipToNextWave();

	// 풀 대기 개체 제외
	int32 Active = 0;
	int32 Moving = 0;
	for (TActorIterator<ABaseEnemyCharacter> It(World); It; ++It)
	{
		const uint32 Generation = It->GetActivationGeneration();
		if (It->IsActiveEnemyGeneration(Generation))
		{
			++Active;
			Moving += !It->GetVelocity().IsNearlyZero();
		}
	}
	return FString::Printf(TEXT("t=%.2f wave=%d skip=%d over=%d hp=%.1f level=%d xp=%.1f gold=%d active=%d moving=%d"),
		World->GetTimeSeconds() - Mode->GetStartPlayTime(), Mode->GetCurrentWave(), bSkipped,
		Mode->GetGameState() == EGameState::GameOver, Player->GetPlayerHealthComp()->GetCurrentHealth(),
		Exp->GetCurrentLevel(), Exp->GetCurrentEXP(), Exp->GetCurrentGold(), Active, Moving);
}

FString UStarterPlayProbe::InspectProgress(FName Action, int32 Amount)
{
	// 기존 관찰 경로로 월드 및 플레이어 준비 상태 확인
	const FString Snapshot = SampleStarterPlay(false, false);
	if (!Snapshot.StartsWith(TEXT("t=")))
	{
		return Snapshot;
	}

	UWorld* World = GEditor->PlayWorld;
	auto* Controller = Cast<ADefaultPlayerController>(UGameplayStatics::GetPlayerController(World, 0));
	auto* Player = Controller ? Cast<APlayerCharacter>(Controller->GetPawn()) : nullptr;
	auto* Manager = Player ? Player->FindComponentByClass<UPetManagerComponent>() : nullptr;
	auto* Pet = Manager && Manager->GetPetList().Num() == 1 ? Manager->GetPetList()[0].Get() : nullptr;
	if (!IsValid(Pet) || !Pet->GetItemComponent())
	{
		return TEXT("Single starter required");
	}

	// 디버그 지급과 실제 상점 구매 경로 분리
	auto* Exp = Player->GetPlayerState<ACombatPlayerState>()->GetPlayerExperienceComponent();
	if (Action == TEXT("Prepare"))
	{
		Player->GetPlayerHealthComp()->SetInvincible(true);
		Exp->TryAddDebugExperience(Exp->GetMaxExpForLevelUp() - Exp->GetCurrentEXP() - 0.5f);
	}
	else if (Action == TEXT("Gold"))
	{
		Exp->TryAddDebugGold(Amount);
	}
	else if (Action == TEXT("Shop"))
	{
		Controller->HandleMerchantInteraction();
	}
	else if (Action == TEXT("Buy"))
	{
		Controller->PurchaseStoreItem(Amount);
	}
	else if (Action == TEXT("Close"))
	{
		Controller->CloseItemStore();
	}
	else if (Action == TEXT("Vulnerable"))
	{
		Player->GetPlayerHealthComp()->SetInvincible(false);
	}

	// 지급된 실제 아이템 행과 게임 중단 상태 확인
	FString Result = SampleStarterPlay(false, false);
	Result += FString::Printf(TEXT(" paused=%d items="), UGameplayStatics::IsGamePaused(World));
	for (const auto& Item : Pet->GetItemComponent()->GetOwnedItemRowHandles())
	{
		Result += Item.ItemRowName.ToString() + TEXT(",");
	}
	return Result;
}
