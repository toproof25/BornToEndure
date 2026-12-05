/**
 * @file PetActiveSkillTests.cpp
 * @brief 펫 액티브 스킬의 효과별 데이터 검증 조건을 확인합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Data/PetActiveSkillDataAsset.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetActiveSkillDefinitionTest, "BornToEndure.Pet.ActiveSkill.Definition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetActiveSkillDefinitionTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UPetActiveSkillDataAsset> Skill(NewObject<UPetActiveSkillDataAsset>());
	Skill->SkillId = TEXT("P08_TestSkill");
	Skill->CooldownSeconds = 5.f;

	const auto IsValidSkill = [&Skill]()
	{
		TArray<FString> Errors;
		return Skill->ValidateDefinition(Errors);
	};

	TestFalse(TEXT("주 효과 누락 거부"), IsValidSkill());
	Skill->Effects.Add(FInstancedStruct::Make<FPetSkillHealingAreaEffect>());
	auto& Healing = Skill->Effects[0].GetMutable<FPetSkillHealingAreaEffect>();
	Healing.RadiusCm = 250.f;
	Healing.HealPerTick = 12.f;
	Healing.DurationSeconds = 5.f;
	TestTrue(TEXT("자기 중심 지속 회복 허용"), IsValidSkill());

	Healing.TickIntervalSeconds = 6.f;
	TestFalse(TEXT("첫 회복 주기 전 만료 거부"), IsValidSkill());
	Healing.TickIntervalSeconds = 1.f;
	Skill->Target = EPetActiveSkillTarget::OwnerPlayer;
	TestFalse(TEXT("미구현 플레이어 대상 거부"), IsValidSkill());
	Skill->Target = EPetActiveSkillTarget::Self;

	Skill->Effects.Add(FInstancedStruct::Make<FPetSkillGuaranteedHitEffects>());
	TestFalse(TEXT("현재 지원하지 않는 복수 주 효과 거부"), IsValidSkill());
	Skill->Effects.RemoveAt(0);
	Skill->Effects[0].GetMutable<FPetSkillGuaranteedHitEffects>().DurationSeconds = 4.f;
	TestTrue(TEXT("지속 적중 확률 변경 허용"), IsValidSkill());

	Skill->Effects[0] = FInstancedStruct::Make<FPetSkillSelfStatEffect>();
	auto& ModifierEffect = Skill->Effects[0].GetMutable<FPetSkillSelfStatEffect>();
	ModifierEffect.DurationSeconds = 4.f;
	TestFalse(TEXT("빈 스탯 수정자 거부"), IsValidSkill());
	FStatModifier& Modifier = ModifierEffect.Modifiers.AddDefaulted_GetRef();
	Modifier.StatType = EPetStatType::MoveSpeed;
	Modifier.Value = -35.f;
	TestTrue(TEXT("유한한 음수 스탯 수정자 허용"), IsValidSkill());

	return true;
}
#endif
