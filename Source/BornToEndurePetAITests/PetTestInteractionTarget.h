/**
 * @file PetTestInteractionTarget.h
 * @brief P07 직접 상호작용 검증을 위한 에디터 전용 IPetInteractable 시험 액터를 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/PetInteractable.h"
#include "TimerManager.h"
#include "PetTestInteractionTarget.generated.h"

class USceneComponent;

/**
 * 단일 소유자 예약, 실행 ID 중복 차단, 취소 가능/불가 구간,
 * 대상 상실 및 지연 콜백 주입을 계측하는 에디터 전용 시험 액터입니다.
 */
UCLASS()
class BORNTOENDUREPETAITESTS_API APetTestInteractionTarget : public AActor, public IPetInteractable
{
	GENERATED_BODY()

public:
	APetTestInteractionTarget();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// IPetInteractable 구현
	virtual bool QueryPetInteraction(const APetCompanionCharacter* Pet, FPetInteractionQuery& OutQuery) const override;
	virtual bool TryReservePetInteraction(const APetCompanionCharacter* Pet, uint64 ExpectedLifetimeToken, uint64& OutReservationId) override;
	virtual bool HasValidPetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken) const override;
	virtual bool TryStartPetInteraction(APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken,
		uint64 ExecutionId, const FOnPetInteractionFinished& OnFinished, bool& bOutIsCancellable,
		TOptional<FPetInteractionResult>& OutImmediateResult) override;
	virtual bool TryCancelPetInteraction(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExecutionId) override;
	virtual void ReleasePetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId) override;

	/** 현재 유효한 수명 토큰을 반환합니다. */
	uint64 GetLifetimeToken() const { return LifetimeToken; }

	/** 수명 토큰을 갱신하여 기존 예약·실행 참조를 무효화합니다. */
	void InvalidateLifetimeToken();

	/** 시험 시나리오용 기본 상호작용 자격·취소 가능성·자동 완료 정책을 설정합니다. */
	void SetEligible(bool bInEligible) { bEligible = bInEligible; }
	void SetCancellableAfterStart(bool bInCancellable) { bCancellableAfterStart = bInCancellable; }
	void SetAutoCompleteSynchronously(bool bInSync) { bAutoCompleteSynchronously = bInSync; }
	void SetAutoCompleteDelay(float InDelaySeconds) { AutoCompleteDelaySeconds = FMath::Max(0.f, InDelaySeconds); }
	void SetInteractionRangeCm(float InRangeCm) { InteractionRangeCm = FMath::Max(0.f, InRangeCm); }
	void SetApproachOffset(const FVector& InOffset) { ApproachOffset = InOffset; }

	/** 진행 중인 상호작용 실행을 실제로 종료하고 예약을 1회 해제한 뒤 콜백을 통지합니다. */
	bool CompleteActiveExecution(EPetInteractionResultKind Kind = EPetInteractionResultKind::Succeeded,
		EPetCommandReason Reason = EPetCommandReason::None);

	/** 마지막으로 등록된 콜백에 구 실행 ID·구 토큰 결과를 지연 주입하여 펜싱을 검증합니다. */
	bool InjectLateCallback(uint64 StaleExecutionId, uint64 StaleLifetimeToken, const FGuid& StalePetId,
		EPetInteractionResultKind Kind = EPetInteractionResultKind::Succeeded);

	/** 예약·실행 상태와 계측 카운터를 초기화합니다. */
	void ResetStateForTest();

	bool HasActiveReservation() const { return ActiveReservationId != 0; }
	bool IsExecutionInProgress() const { return bExecutionInProgress; }
	uint64 GetActiveReservationId() const { return ActiveReservationId; }
	uint64 GetActiveExecutionId() const { return ActiveExecutionId; }
	FGuid GetReservedPetId() const { return ReservedPetId; }

	int32 GetQueryCount() const { return QueryCount; }
	int32 GetReserveAttemptCount() const { return ReserveAttemptCount; }
	int32 GetReserveSuccessCount() const { return ReserveSuccessCount; }
	int32 GetReserveDeniedCount() const { return ReserveDeniedCount; }
	int32 GetStartAttemptCount() const { return StartAttemptCount; }
	int32 GetStartSuccessCount() const { return StartSuccessCount; }
	int32 GetCancelSuccessCount() const { return CancelSuccessCount; }
	int32 GetReservationReleaseCount() const { return ReservationReleaseCount; }
	int32 GetCompletedExecutionCount() const { return CompletedExecutionCount; }
	int32 GetDuplicateStartBlockedCount() const { return DuplicateStartBlockedCount; }

	UPROPERTY(EditAnywhere, Category = "PetAI|Test")
	FVector ApproachOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "PetAI|Test")
	float InteractionRangeCm = 150.f;

	UPROPERTY(EditAnywhere, Category = "PetAI|Test")
	bool bEligible = true;

	UPROPERTY(EditAnywhere, Category = "PetAI|Test")
	bool bCancellableAfterStart = true;

	UPROPERTY(EditAnywhere, Category = "PetAI|Test")
	bool bAutoCompleteSynchronously = false;

	UPROPERTY(EditAnywhere, Category = "PetAI|Test")
	float AutoCompleteDelaySeconds = 0.f;

private:
	void HandleAutoCompleteTimer();

	UPROPERTY(VisibleAnywhere, Category = "PetAI|Test")
	TObjectPtr<USceneComponent> SceneRoot = nullptr;

	uint64 LifetimeToken = 1;
	uint64 NextReservationId = 0;
	uint64 ActiveReservationId = 0;
	FGuid ReservedPetId;
	uint64 ActiveExecutionId = 0;
	bool bExecutionInProgress = false;
	FOnPetInteractionFinished ActiveCallback;
	FOnPetInteractionFinished LastRegisteredCallback;
	TSet<uint64> StartedExecutionIds;
	FTimerHandle AutoCompleteTimerHandle;

	mutable int32 QueryCount = 0;
	int32 ReserveAttemptCount = 0;
	int32 ReserveSuccessCount = 0;
	int32 ReserveDeniedCount = 0;
	int32 StartAttemptCount = 0;
	int32 StartSuccessCount = 0;
	int32 CancelSuccessCount = 0;
	int32 ReservationReleaseCount = 0;
	int32 CompletedExecutionCount = 0;
	int32 DuplicateStartBlockedCount = 0;
};
