/**
 * @file CombatDamageEvent.cpp
 * @brief 피해 문맥과 동기 결과 기록을 연결하고 대상 활성화 세대의 유효성을 판정합니다.
 */
#include "Data/CombatDamageEvent.h"
#include "Combat/CombatReceiver.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerState.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Engine/World.h"

ECombatSide ICombatReceiver::GetSide(const AActor* Actor)
{
	const ICombatReceiver* Receiver = Cast<ICombatReceiver>(Actor);
	return Receiver ? Receiver->GetCombatSide() : ECombatSide::Unspecified;
}

void FCombatDamageContext::CapturePlayerCredit(const AActor* Source)
{
	if (CreditRunId.IsValid() || CreditPlayerState.IsValid() || CreditPlayerState.IsStale())
	{
		return;
	}
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(Source);
	const APlayerCharacter* Player = Cast<APlayerCharacter>(Pet ? Pet->GetFollowPawn() : Source);
	if (IsValid(Player) && Player->GetWorld())
	{
		const ABornToEndureGameModeBase* Mode = Player->GetWorld()->GetAuthGameMode<ABornToEndureGameModeBase>();
		if (Mode && Mode->GetGameState() == EGameState::Playing)
		{
			CreditPlayerState = Player->GetPlayerState();
			CreditRunId = Mode->GetEnemyRewardRunId();
		}
	}
}

ECombatSide FCombatDamageContext::GetSourceSide() const
{
	if (SourcePetInstanceId.IsValid())
	{
		return ECombatSide::PlayerSide;
	}
	if (SourceSide != ECombatSide::Unspecified)
	{
		return SourceSide;
	}
	const ECombatSide ActorSide = ICombatReceiver::GetSide(SourceActor.Get());
	const AController* Controller = SourceController.Get();
	return ActorSide == ECombatSide::Unspecified && Controller
		? ICombatReceiver::GetSide(Controller->GetPawn()) : ActorSide;
}

FCombatTargetRef FCombatTargetRef::Capture(AActor* InActor)
{
	FCombatTargetRef Result;
	Result.Actor = InActor;
	if (const ICombatReceiver* Receiver = Cast<ICombatReceiver>(InActor))
	{
		Result.ActivationGeneration = Receiver->GetCombatGeneration();
	}
	return Result;
}

bool FCombatTargetRef::IsCurrent() const
{
	const AActor* Target = Actor.Get();
	if (!IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->CanBeDamaged())
	{
		return false;
	}
	if (const ICombatReceiver* Receiver = Cast<ICombatReceiver>(Target))
	{
		return Receiver->IsCombatLifeReady() && ActivationGeneration == Receiver->GetCombatGeneration();
	}
	return true;
}

bool FCombatTargetRef::WasKilled() const
{
	const ICombatReceiver* Receiver = Cast<ICombatReceiver>(Actor.Get(true));
	return Receiver && Receiver->WasCombatGenerationKilled(ActivationGeneration);
}

FCombatDamageEvent::FCombatDamageEvent(const FCombatDamageContext& InContext)
	: Context(InContext)
{
}

FCombatDamageEvent::FCombatDamageEvent(FCombatDamageContext&& InContext, bool bInInternalDispatch)
	: Context(MoveTemp(InContext))
	, bInternalDispatch(bInInternalDispatch)
{
}

int32 FCombatDamageEvent::GetTypeID() const
{
	return ClassID;
}

bool FCombatDamageEvent::IsOfType(int32 InID) const
{
	return InID == ClassID || FDamageEvent::IsOfType(InID);
}
