/**
 * @file PetActiveSkillDataAsset.h
 * @brief 펫 고유 액티브 스킬의 시전 조건과 효과를 보관합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Data/PetActiveSkillEffectTypes.h"
#include "Engine/DataAsset.h"
#include "StructUtils/InstancedStruct.h"
#include "PetActiveSkillDataAsset.generated.h"

UENUM(BlueprintType)
enum class EPetActiveSkillTarget : uint8
{
	Self,
	Enemy,
	OwnerPlayer
};

UCLASS(BlueprintType)
class BORNTOENDURE_API UPetActiveSkillDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill")
	FName SkillId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast")
	EPetActiveSkillTarget Target = EPetActiveSkillTarget::Self;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast")
	float CastRangeCm = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast")
	float CastSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast")
	float CooldownSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Effect",
		meta = (BaseStruct = "/Script/BornToEndure.PetActiveSkillEffect", ExcludeBaseStruct))
	TArray<FInstancedStruct> Effects;

	/** 스킬에서 실행 가능한 단일 효과와 시전 조건을 검증합니다. */
	bool ValidateDefinition(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
