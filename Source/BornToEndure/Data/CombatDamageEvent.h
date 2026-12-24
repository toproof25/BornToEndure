/**
 * @file CombatDamageEvent.h
 * @brief 공격 출처와 대상 활성화 세대 및 피격 결과를 보존하는 공통 피해 계약입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DamageEvents.h"
#include "GameplayTagContainer.h"
#include "Data/CombatStatisticsTypes.h"

class AActor;
class ABaseEnemyCharacter;
class AController;
class APlayerState;
struct FCombatHitResolver;

enum class ECombatSide : uint8
{
	Unspecified,
	PlayerSide,
	Enemy
};

enum class ECombatAttackOrigin : uint8
{
	BasicAttack,
	Direct,
	Area,
	DamageOverTime,
	EffectChild,
	AreaTick,
	Contact
};

/** 풀 재사용 이전에 캡처한 대상은 같은 Actor라도 다시 유효해지지 않습니다. */
struct BORNTOENDURE_API FCombatTargetRef
{
	TWeakObjectPtr<AActor> Actor;
	uint32 ActivationGeneration = 0;

	static FCombatTargetRef Capture(AActor* InActor);
	bool IsCurrent() const;
	bool WasKilled() const;
};

/** 발사 시 생성한 Pet 식별자는 원본 Actor가 사라진 뒤에도 피해 귀속에 사용합니다. */
struct BORNTOENDURE_API FCombatDamageContext
{
	FGuid AttackId;
	TWeakObjectPtr<AActor> SourceActor;
	TWeakObjectPtr<AController> SourceController;
	/** 발사 시 캡처하며, 원본 Pet이 사라져도 같은 런의 수신자와 대조합니다. */
	TWeakObjectPtr<APlayerState> CreditPlayerState;
	FGuid CreditRunId;

	void CapturePlayerCredit(const AActor* Source);
	FName SourcePetRowName = NAME_None;
	FText SourcePetDisplayName;
	FGuid SourcePetInstanceId;
	/** 발사 시 고정한 진영과 Pet 이외의 출처 인스턴스입니다. */
	ECombatSide SourceSide = ECombatSide::Unspecified;
	FGuid SourceInstanceId;
	FGameplayTag Element;
	ECombatAttackOrigin Origin = ECombatAttackOrigin::BasicAttack;
	/** 통계 집계를 위한 피해 출처 분류·식별자·표시 이름입니다. */
	ECombatDamageSourceCategory DamageSourceCategory = ECombatDamageSourceCategory::Unknown;
	FName DamageSourceId = NAME_None;
	FText DamageSourceDisplayName;
	FCombatTargetRef Target;

	ECombatSide GetSourceSide() const;
	FGuid GetSourceInstanceId() const { return SourcePetInstanceId.IsValid() ? SourcePetInstanceId : SourceInstanceId; }
};

/** 대상의 활성화 세대와 수신자가 확정한 피해·처치 결과입니다. */
struct BORNTOENDURE_API FCombatHitResult
{
	FCombatTargetRef Target;
	FGuid AttackId;
	float AppliedDamage = 0.f;

	/** 실피해가 0이어도 수신자가 유효한 타격을 처리하면 true입니다. */
	bool bAcceptedHit = false;
	bool bKilled = false;
	bool bDowned = false;
};

/** TakeDamage 호출 동안 소유하는 불변 문맥이며 UObject 수명을 연장하지 않습니다. */
struct BORNTOENDURE_API FCombatDamageEvent : public FDamageEvent
{
	static constexpr int32 ClassID = 0x42544503;
	const FCombatDamageContext Context;

	explicit FCombatDamageEvent(const FCombatDamageContext& InContext);
	virtual int32 GetTypeID() const override;
	virtual bool IsOfType(int32 InID) const override;

private:
	friend struct FCombatHitResolver;

	/** 내부 이벤트 사본도 외부 타격으로 정규화할 수 없습니다. */
	FCombatDamageEvent(FCombatDamageContext&& InContext, bool bInInternalDispatch);
	const bool bInternalDispatch = false;
};
