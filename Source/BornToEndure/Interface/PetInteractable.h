/**
 * @file PetInteractable.h
 * @brief Pet 직접 상호작용 대상의 자격 조회, 단일 소유 예약, 1회 시작 및 취소 계약을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AI/Pet/PetCommandPolicy.h"
#include "PetInteractable.generated.h"

class APetCompanionCharacter;

/** Pet 직접 상호작용의 종료 결과 분류입니다. */
UENUM(BlueprintType)
enum class EPetInteractionResultKind : uint8
{
	Succeeded = 0,
	Failed,
	TargetLost,
	Cancelled
};

/** Pet 상호작용 대상의 현재 자격, 수명 토큰, 접근 위치 및 취소 가능성 스냅샷입니다. */
struct BORNTOENDURE_API FPetInteractionQuery
{
	bool bEligible = false;
	uint64 LifetimeToken = 0;
	FVector ApproachLocation = FVector::ZeroVector;
	float InteractionRangeCm = 120.f;
	bool bCancellableAfterStart = true;
};

/** Pet 상호작용 1회 실행에 대한 세대·실행 ID 고정 종료 결과입니다. */
struct BORNTOENDURE_API FPetInteractionResult
{
	uint64 ExecutionId = 0;
	uint64 LifetimeToken = 0;
	FGuid PetId;
	EPetInteractionResultKind Kind = EPetInteractionResultKind::Failed;
	EPetCommandReason Reason = EPetCommandReason::EffectFailed;
};

/** Pet 상호작용 대상이 비동기·동기 종료 시 Controller에 통지하는 단일 콜백입니다. */
DECLARE_DELEGATE_OneParam(FOnPetInteractionFinished, const FPetInteractionResult&);

UINTERFACE(MinimalAPI)
class UPetInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * 런타임 Pet AI가 구체 시험 액터나 콘텐츠 구현에 의존하지 않고 상호작용 대상을 제어하기 위한 최소 계약입니다.
 */
class BORNTOENDURE_API IPetInteractable
{
	GENERATED_BODY()

public:
	/** 지정 Pet 기준 현재 상호작용 자격, 수명 토큰, 접근 지점 및 사거리를 조회합니다. */
	virtual bool QueryPetInteraction(const APetCompanionCharacter* Pet, FPetInteractionQuery& OutQuery) const = 0;

	/** 예상 수명 토큰과 일치할 때 단일 소유자 예약을 획득합니다. */
	virtual bool TryReservePetInteraction(const APetCompanionCharacter* Pet, uint64 ExpectedLifetimeToken, uint64& OutReservationId) = 0;

	/** 지정 Pet의 예약 ID와 수명 토큰이 현재 유효한지 검증합니다. */
	virtual bool HasValidPetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken) const = 0;

	/**
	 * 예약된 상호작용 실행을 ExecutionId당 1회 시작합니다.
	 * 동기 완료 시 OutImmediateResult를 채우고, 지연 완료 시 OnFinished를 1회 호출합니다.
	 */
	virtual bool TryStartPetInteraction(APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken,
		uint64 ExecutionId, const FOnPetInteractionFinished& OnFinished, bool& bOutIsCancellable,
		TOptional<FPetInteractionResult>& OutImmediateResult) = 0;

	/** 취소 가능 구간에서 대상 측 안전 취소 확인과 예약 해제를 요청합니다. */
	virtual bool TryCancelPetInteraction(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExecutionId) = 0;

	/** 접근 취소·실패 시 시작 전 획득한 예약을 해제합니다. */
	virtual void ReleasePetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId) = 0;
};
