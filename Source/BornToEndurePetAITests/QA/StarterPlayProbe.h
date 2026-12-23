/**
 * @file StarterPlayProbe.h
 * @brief PetTest 단일 PIE에서 웨이브 조작과 성장 상태 관찰을 지원합니다.
 */
#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "StarterPlayProbe.generated.h"

UCLASS()
class UStarterPlayProbe : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 대기 중 시작 또는 진행 중 건너뛰기를 요청하고 현재 월드 시간 기준 상태를 반환합니다. */
	UFUNCTION(BlueprintCallable, Category="QA")
	static FString SampleStarterPlay(bool bStart, bool bSkip);

	/** 단일 PetTest PIE에서 성장 검증용 디버그 조작 후 보유 아이템과 진행도를 읽습니다. */
	UFUNCTION(BlueprintCallable, Category="QA")
	static FString InspectProgress(FName Action, int32 Amount);
};
