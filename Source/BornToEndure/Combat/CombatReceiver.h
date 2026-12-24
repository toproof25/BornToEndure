/**
 * @file CombatReceiver.h
 * @brief 수신자 생명과 동기 피해 확정의 네이티브 계약입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Data/CombatDamageEvent.h"
#include "UObject/Interface.h"
#include "CombatReceiver.generated.h"

struct FCombatStatusEffectSpec;
struct FCombatHitResolver;
struct FCombatHitDispatch;
struct FPresentationCue;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UCombatReceiver : public UInterface
{
	GENERATED_BODY()
};

class BORNTOENDURE_API ICombatReceiver
{
	GENERATED_BODY()

public:
	virtual uint32 GetCombatGeneration() const = 0;
	virtual bool IsCombatLifeReady() const = 0;
	virtual ECombatSide GetCombatSide() const = 0;
	virtual bool WasCombatGenerationKilled(uint32 Generation) const { return false; }
	virtual bool TryApplyCombatStatus(const FCombatStatusEffectSpec& Spec, const FCombatDamageContext& Context) { return false; }
	/** 선택적 지속·주기 틱 연출 큐를 함께 전달해 상태이상을 적용합니다. */
	virtual bool TryApplyCombatStatusWithCues(
		const FCombatStatusEffectSpec& Spec,
		const FCombatDamageContext& Context,
		const FPresentationCue* LoopCue,
		const FPresentationCue* TickCue)
	{
		return TryApplyCombatStatus(Spec, Context);
	}
	virtual bool SupportsCombatStatus() const { return false; }
	static ECombatSide GetSide(const AActor* Actor);

	/** 레거시 수신 기록은 현재 생명에만 귀속되며, 포화 시 해당 경로를 닫습니다. */
	static constexpr int32 MaxLegacyCombatHits = 1024;
	bool IsCombatHitInProgress() const { return bCombatHitInProgress; }

protected:
	void ResetLegacyCombatHits() { LegacyCombatHits.Reset(); }
	bool CanAcceptLegacyCombatId(const FGuid& AttackId) const;

private:
	friend struct FCombatHitResolver;

	/** 게임 스레드에서 외부 콜백 없이 해당 생명의 HP 쓰기 가능 여부를 반환합니다. */
	virtual bool CanWriteCombatHealth(const FCombatDamageContext& Context,
		AController* EventInstigator, AActor* DamageCauser) const = 0;

	/** 입장이 예약된 타격의 실제 HP와 상태를 확정하고, 확정된 값으로 통지합니다. */
	virtual FCombatHitResult CommitCombatHit(float Amount, const FCombatDamageContext& Context,
		const FDamageEvent& Notification, AController* EventInstigator, AActor* DamageCauser) = 0;

	virtual void FinishCombatHit(const FCombatHitResult& Hit) {}

	bool bCombatHitInProgress = false;
	FCombatHitDispatch* PendingCombatDispatch = nullptr;
	TSet<FGuid> LegacyCombatHits;
};
