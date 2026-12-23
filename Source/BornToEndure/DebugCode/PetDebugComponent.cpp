/**
 * @file PetDebugComponent.cpp
 * @brief Pet 관리와 월드 오버레이를 렌더링하고 테스트 요청을 전투·아이템 API에 전달합니다.
 */
#include "DebugCode/PetDebugComponent.h"

#if !UE_BUILD_SHIPPING
#include "AIController.h"
#include "BrainComponent.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "Containers/StringConv.h"
#include "Core/DefaultPlayerController.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetSynergyDataAsset.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "DrawDebugHelpers.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Item/Weapon/BaseWeapon.h"
#include "NavigationSystem.h"
#include "PlayerState/CombatPlayerState.h"
#include "Stat/PetStatTypes.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "imgui.h"

namespace
{
	void DrawActiveSkillInfo(const FPetActiveSkillDebugInfo& Info, bool bCompact)
	{
		const FString SkillName = Info.DisplayName.IsEmpty() ? Info.SkillId.ToString() : Info.DisplayName.ToString();
		const char* State = "사용 대기";
		ImVec4 Color(0.69f, 0.74f, 0.82f, 1.f);
		if (Info.bLoading)
		{
			State = "로드 중";
		}
		else if (Info.bLoadFailed)
		{
			State = "로드 실패";
			Color = ImVec4(1.f, 0.49f, 0.49f, 1.f);
		}
		else if (!Info.CastingSkillId.IsNone())
		{
			State = "시전 중";
			Color = ImVec4(1.f, 0.85f, 0.43f, 1.f);
		}
		else if (Info.SkillId.IsNone())
		{
			State = "미지정";
		}
		else if (Info.CooldownRemaining > 0.f)
		{
			State = "쿨다운";
		}
		else if (Info.bCanUseAgainstCurrentTarget)
		{
			State = "사용 가능";
			Color = ImVec4(0.43f, 0.89f, 0.55f, 1.f);
		}

		// 스킬 이름과 쿨다운 상태
		ImGui::TextColored(Color, "%s · %s", Info.SkillId.IsNone() ? "액티브 스킬" : TCHAR_TO_UTF8(*SkillName), State);
		if (bCompact)
		{
			if (Info.CooldownRemaining > 0.f)
			{
				ImGui::SameLine();
				ImGui::TextColored(Color, "%.1f초", Info.CooldownRemaining);
			}
			return;
		}

		// 시전 조건과 활성 효과
		ImGui::Text("쿨다운 %.1f / %.1f초", Info.CooldownRemaining, Info.CooldownSeconds);
		ImGui::Text("시전 거리 %.0f cm · 효과 반경 %.0f cm", Info.RangeCm, Info.RadiusCm);
		if (!Info.CastingSkillId.IsNone())
		{
			ImGui::TextColored(Color, "시전 %s · %.1f초", TCHAR_TO_UTF8(*Info.CastingSkillId.ToString()), Info.CastRemaining);
		}
		ImGui::Text("기본 %s · 교체 출처 %s", TCHAR_TO_UTF8(*Info.DefaultSkillId.ToString()), TCHAR_TO_UTF8(*Info.SourceId.ToString()));
		if (Info.bHealingAreaActive)
		{
			ImGui::TextUnformatted("회복 장판 활성");
		}
		for (const auto& [Effect, Remaining] : Info.TimedEffects)
		{
			ImGui::Text("버프 %s · %.1f초", TCHAR_TO_UTF8(*Effect.ToString()), Remaining);
		}
		if (Info.bGuaranteesHitEffects)
		{
			ImGui::TextUnformatted("적중 효과 확률 보정 활성");
		}
	}

	const char* GetCommandKindLabel(EPetCommandKind Kind)
	{
		switch (Kind)
		{
		case EPetCommandKind::Attack: return "Attack";
		case EPetCommandKind::EnemySkill: return "EnemySkill";
		case EPetCommandKind::SupportSkill: return "SupportSkill";
		case EPetCommandKind::Interact: return "Interact";
		case EPetCommandKind::Recall: return "Recall";
		case EPetCommandKind::SetTactic: return "SetTactic";
		case EPetCommandKind::SetStop: return "SetStop";
		case EPetCommandKind::SetAutoSkill: return "SetAutoSkill";
		case EPetCommandKind::Reset: return "Reset";
		default: return "Unknown";
		}
	}

	const char* GetTacticLabel(EPetTactic Tactic)
	{
		switch (Tactic)
		{
		case EPetTactic::Follow: return "Follow";
		case EPetTactic::Guard: return "Guard";
		case EPetTactic::Free: return "Free";
		default: return "Unknown";
		}
	}

	const TCHAR* GetOverlayOrderLabel(EPetCommandKind Kind)
	{
		switch (Kind)
		{
		case EPetCommandKind::Attack: return TEXT("공격");
		case EPetCommandKind::EnemySkill: return TEXT("공격 스킬");
		case EPetCommandKind::SupportSkill: return TEXT("지원 스킬");
		case EPetCommandKind::Interact: return TEXT("상호작용");
		case EPetCommandKind::Recall: return TEXT("귀환");
		case EPetCommandKind::SetTactic: return TEXT("전술 변경");
		case EPetCommandKind::SetStop: return TEXT("정지 변경");
		case EPetCommandKind::SetAutoSkill: return TEXT("자동 스킬 변경");
		case EPetCommandKind::Reset: return TEXT("초기화");
		default: return TEXT("알 수 없는 지시");
		}
	}

	const TCHAR* GetOverlayActionLabel(EPetAIAction Action)
	{
		switch (Action)
		{
		case EPetAIAction::Idle: return TEXT("대기 중");
		case EPetAIAction::Returning: return TEXT("복귀 이동 중");
		case EPetAIAction::Approaching: return TEXT("접근 중");
		case EPetAIAction::Attacking: return TEXT("공격 중");
		case EPetAIAction::Roaming: return TEXT("순찰 중");
		case EPetAIAction::Casting: return TEXT("시전 중");
		case EPetAIAction::Interacting: return TEXT("상호작용 중");
		default: return TEXT("실행 확인 불가");
		}
	}

	FString GetOverlayOrderTarget(const FPetCommand& Command, bool& bTargetLost)
	{
		bTargetLost = false;
		const AActor* Target = nullptr;
		switch (Command.Kind)
		{
		case EPetCommandKind::Attack:
		case EPetCommandKind::EnemySkill:
			Target = Command.Enemy.IsCurrent() ? Command.Enemy.Actor.Get() : nullptr;
			break;
		case EPetCommandKind::Interact:
			Target = Command.InteractionTarget.Get();
			break;
		default:
			return {};
		}
		if (!IsValid(Target) || Target->IsActorBeingDestroyed())
		{
			bTargetLost = true;
			return TEXT("대상 상실");
		}

		constexpr int32 MaxNameLength = 18;
		const FString Name = Target->GetActorNameOrLabel();
		if (Name.Len() <= MaxNameLength)
		{
			return Name;
		}
		constexpr int32 SuffixLength = 6;
		int32 PrefixLength = MaxNameLength - SuffixLength - 1;
		int32 SuffixStart = Name.Len() - SuffixLength;
		PrefixLength -= StringConv::IsHighSurrogate(Name[PrefixLength - 1]) ? 1 : 0;
		SuffixStart += StringConv::IsLowSurrogate(Name[SuffixStart]) ? 1 : 0;
		return Name.Left(PrefixLength) + TEXT("…") + Name.Mid(SuffixStart);
	}

	const char* GetStageLabel(EPetCommandStage Stage)
	{
		switch (Stage)
		{
		case EPetCommandStage::Approach: return "Approach";
		case EPetCommandStage::Attack: return "Attack";
		case EPetCommandStage::Casting: return "Casting";
		case EPetCommandStage::Interaction: return "Interaction";
		case EPetCommandStage::CommittedInteraction: return "CommittedInteraction";
		case EPetCommandStage::Returning: return "Returning";
		default: return "Unknown";
		}
	}

	const char* GetOutcomeLabel(EPetCommandOutcome Outcome)
	{
		switch (Outcome)
		{
		case EPetCommandOutcome::Accepted: return "Accepted";
		case EPetCommandOutcome::Deferred: return "Deferred";
		case EPetCommandOutcome::Rejected: return "Rejected";
		case EPetCommandOutcome::Completed: return "Completed";
		case EPetCommandOutcome::Failed: return "Failed";
		case EPetCommandOutcome::Cancelled: return "Cancelled";
		case EPetCommandOutcome::Superseded: return "Superseded";
		case EPetCommandOutcome::Expired: return "Expired";
		default: return "Unknown";
		}
	}

	const char* GetReasonLabel(EPetCommandReason Reason)
	{
		switch (Reason)
		{
		case EPetCommandReason::None: return "None";
		case EPetCommandReason::WrongRecipient: return "WrongRecipient";
		case EPetCommandReason::NotReady: return "NotReady";
		case EPetCommandReason::Downed: return "Downed";
		case EPetCommandReason::Gone: return "Gone";
		case EPetCommandReason::Duplicate: return "Duplicate";
		case EPetCommandReason::Stale: return "Stale";
		case EPetCommandReason::InvalidPayload: return "InvalidPayload";
		case EPetCommandReason::TargetLost: return "TargetLost";
		case EPetCommandReason::UnsupportedTarget: return "UnsupportedTarget";
		case EPetCommandReason::SkillUnavailable: return "SkillUnavailable";
		case EPetCommandReason::MovementOwnedByPlayer: return "MovementOwnedByPlayer";
		case EPetCommandReason::Deadline: return "Deadline";
		case EPetCommandReason::PathFailed: return "PathFailed";
		case EPetCommandReason::EffectFailed: return "EffectFailed";
		case EPetCommandReason::Replaced: return "Replaced";
		case EPetCommandReason::SettingsChanged: return "SettingsChanged";
		case EPetCommandReason::UnsupportedExecutor: return "UnsupportedExecutor";
		case EPetCommandReason::InvalidTarget: return "InvalidTarget";
		default: return "Unknown";
		}
	}

	const char* GetAIActionLabel(EPetAIAction Action)
	{
		switch (Action)
		{
		case EPetAIAction::Idle: return "Idle";
		case EPetAIAction::ProbeA: return "ProbeA";
		case EPetAIAction::ProbeB: return "ProbeB";
		case EPetAIAction::Returning: return "Returning";
		case EPetAIAction::Approaching: return "Approaching";
		case EPetAIAction::Attacking: return "Attacking";
		case EPetAIAction::Roaming: return "Roaming";
		case EPetAIAction::Casting: return "Casting";
		case EPetAIAction::Interacting: return "Interacting";
		default: return "Unknown";
		}
	}

	const char* GetApproachPurposeLabel(EPetAIApproachPurpose Purpose)
	{
		switch (Purpose)
		{
		case EPetAIApproachPurpose::None: return "None";
		case EPetAIApproachPurpose::NormalAttack: return "NormalAttack";
		case EPetAIApproachPurpose::ActiveSkill: return "ActiveSkill";
		case EPetAIApproachPurpose::Interaction: return "Interaction";
		case EPetAIApproachPurpose::Return: return "Return";
		case EPetAIApproachPurpose::Roam: return "Roam";
		default: return "Unknown";
		}
	}

	const char* GetAttackFailureLabel(EPetAttackPointFailureReason Reason)
	{
		switch (Reason)
		{
		case EPetAttackPointFailureReason::None: return "None";
		case EPetAttackPointFailureReason::ProvenOutside: return "ProvenOutside";
		case EPetAttackPointFailureReason::SearchExhausted: return "SearchExhausted";
		case EPetAttackPointFailureReason::NavUnavailable: return "NavUnavailable";
		case EPetAttackPointFailureReason::Unreachable: return "Unreachable";
		case EPetAttackPointFailureReason::TargetLost: return "TargetLost";
		case EPetAttackPointFailureReason::NoLineOfSight: return "NoLineOfSight";
		default: return "Unknown";
		}
	}

	FString FormatExecutionKey(const FPetAIExecutionKey& Key)
	{
		return FString::Printf(TEXT("%s/%s (Ord=%llu Rev=%llu Life=%llu Act=%llu)"),
			UTF8_TO_TCHAR(GetAIActionLabel(Key.Action)),
			UTF8_TO_TCHAR(GetApproachPurposeLabel(Key.ApproachPurpose)),
			Key.OrderSequence,
			Key.DestinationRevision,
			Key.LifeGeneration,
			Key.ActionGeneration);
	}

	void DrawActiveSynergies(const UPetItemComponent& Items, bool bCompact)
	{
		// 활성 정의에 필요한 집계만 계산
		const auto& Synergies = Items.GetActiveSynergies();
		TOptional<TMap<FGameplayTag, int32>> StatCounts;
		TOptional<TMap<FGameplayTag, int32>> EquippedCounts;
		for (const UPetSynergyDataAsset* Synergy : Synergies)
		{
			if (!IsValid(Synergy))
			{
				continue;
			}
			auto& Counts = Synergy->bCountEquippedWeapon ? EquippedCounts : StatCounts;
			if (!Counts.IsSet())
			{
				Counts.Emplace(Items.GetSynergyTagCounts(Synergy->bCountEquippedWeapon));
			}

			// 표시 순서를 유지하며 실제 수량과 활성 조건 표기
			TArray<FGameplayTag> Tags;
			Synergy->RequiredTagCounts.GetKeys(Tags);
			Tags.Sort([](const FGameplayTag& A, const FGameplayTag& B)
			{
				return A.GetTagName().LexicalLess(B.GetTagName());
			});
			TArray<FString> Conditions;
			for (const FGameplayTag& Tag : Tags)
			{
				const FString TagName = Tag.ToString();
				const FString ShortName = TagName.RightChop(TagName.Find(TEXT("."), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1);
				const int32 Count = Counts.GetValue().FindRef(Tag);
				Conditions.Add(bCompact ? FString::Printf(TEXT("%s*%d"), *ShortName, Count)
					: FString::Printf(TEXT("%s %d / 필요 %d"), *TagName, Count, Synergy->RequiredTagCounts.FindRef(Tag)));
			}
			const FString Name = Synergy->SynergyName.IsEmpty() ? Synergy->GetName() : Synergy->SynergyName.ToString();
			ImGui::TextColored(ImVec4(0.76f, 0.67f, 0.97f, 1.f), "%s (%s)", TCHAR_TO_UTF8(*Name),
				TCHAR_TO_UTF8(*FString::Join(Conditions, TEXT(", "))));
		}
	}

	const ImVec4 LabelColor(0.76f, 0.79f, 0.83f, 1.f);
	const ImVec4 HealthColor(0.48f, 0.86f, 0.57f, 1.f);
	const ImVec4 DownedColor(1.f, 0.43f, 0.43f, 1.f);
	const ImVec4 DetailValueColor(0.55f, 0.85f, 1.f, 1.f);

	UPetManagerComponent* GetLocalPetManager(const APlayerController* Controller)
	{
		const APlayerCharacter* Player = IsValid(Controller) && Controller->IsLocalController()
			? Cast<APlayerCharacter>(Controller->GetPawn()) : nullptr;
		return IsValid(Player) && !Player->IsActorBeingDestroyed() ? Player->GetPetManagerComp() : nullptr;
	}

	bool IsManagedPetValid(const APetCompanionCharacter* Pet)
	{
		return IsValid(Pet) && !Pet->IsActorBeingDestroyed() && Pet->GetPetInstanceId().IsValid();
	}

	void DrawPetSummary(const APetCompanionCharacter& Pet, int32 SlotNumber = 0)
	{
		const UPetStatComponent* Stats = Pet.GetStatComponent();
		const bool bAlive = Pet.GetLifeState() == EPetLifeState::Alive;
		const ImVec4& StateColor = bAlive ? HealthColor : DownedColor;
		const FText Name = Pet.GetPetName();
		const FString DisplayName = Name.IsEmpty() ? Pet.GetName() : Name.ToString();
		if (SlotNumber > 0)
		{
			ImGui::Text("%d번 · %s", SlotNumber, TCHAR_TO_UTF8(*DisplayName));
		}
		else
		{
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*DisplayName));
		}
		ImGui::SameLine();
		ImGui::TextColored(StateColor, "%s", bAlive ? "생존" : "다운");
		if (IsValid(Stats))
		{
			const float Current = Stats->GetCurrentHealth();
			const float Max = Stats->GetFinalStat(EPetStatType::MaxHealth);
			const float Fraction = Max > 0.f ? FMath::Clamp(Current / Max, 0.f, 1.f) : 0.f;
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(StateColor.x * 0.45f,
				StateColor.y * 0.45f, StateColor.z * 0.45f, 1.f));
			ImGui::ProgressBar(Fraction, ImVec2(176.f, 0.f), "");
			ImGui::PopStyleColor();
			ImGui::TextColored(StateColor, "HP %.1f / %.1f", Current, Max);
		}
	}

	const char* GetPetStatLabel(EPetStatType StatType)
	{
		switch (StatType)
		{
		case EPetStatType::AttackPower: return "공격력";
		case EPetStatType::MaxHealth: return "최대 체력";
		case EPetStatType::CurrentHealth: return "현재 체력";
		case EPetStatType::Defense: return "방어력";
		case EPetStatType::CriticalRate: return "치명타 확률";
		case EPetStatType::CriticalDamage: return "치명타 데미지";
		case EPetStatType::AttackSpeed: return "공격 속도";
		case EPetStatType::MoveSpeed: return "이동 속도";
		case EPetStatType::DetectionRange: return "적 탐지 범위";
		case EPetStatType::AttackRange: return "공격 범위";
		case EPetStatType::Luck: return "행운";
		case EPetStatType::FireDamageBonus: return "화염 데미지 보너스";
		case EPetStatType::IceDamageBonus: return "냉기 데미지 보너스";
		case EPetStatType::WindDamageBonus: return "바람 데미지 보너스";
		case EPetStatType::PoisonDamageBonus: return "독 데미지 보너스";
		case EPetStatType::BleedDamageBonus: return "출혈 데미지 보너스";
		case EPetStatType::WaterDamageBonus: return "물 데미지 보너스";
		default: return "미등록 스탯";
		}
	}

	ImVec4 GetPetStatColor(EPetStatType StatType)
	{
		switch (StatType)
		{
		case EPetStatType::AttackPower: return ImVec4(1.f, 0.67f, 0.38f, 1.f);
		case EPetStatType::MaxHealth:
		case EPetStatType::CurrentHealth: return HealthColor;
		case EPetStatType::Defense: return DetailValueColor;
		case EPetStatType::CriticalRate:
		case EPetStatType::CriticalDamage: return ImVec4(1.f, 0.88f, 0.42f, 1.f);
		case EPetStatType::AttackSpeed:
		case EPetStatType::MoveSpeed:
		case EPetStatType::DetectionRange:
		case EPetStatType::AttackRange: return ImVec4(0.52f, 0.91f, 0.80f, 1.f);
		case EPetStatType::Luck: return ImVec4(0.83f, 0.66f, 1.f, 1.f);
		case EPetStatType::FireDamageBonus: return ImVec4(1.f, 0.58f, 0.38f, 1.f);
		case EPetStatType::IceDamageBonus: return ImVec4(0.68f, 0.93f, 1.f, 1.f);
		case EPetStatType::WindDamageBonus: return ImVec4(0.66f, 1.f, 0.83f, 1.f);
		case EPetStatType::PoisonDamageBonus: return ImVec4(0.78f, 0.95f, 0.41f, 1.f);
		case EPetStatType::BleedDamageBonus: return DownedColor;
		case EPetStatType::WaterDamageBonus: return ImVec4(0.53f, 0.72f, 1.f, 1.f);
		default: return LabelColor;
		}
	}

	void DrawPetStats(const TMap<EPetStatType, float>& Stats)
	{
		ImGui::Spacing();
		ImGui::SeparatorText("최종 스탯");
		ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8.f, 3.f));
		if (ImGui::BeginTable("PetStats", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
		{
			ImGui::TableSetupColumn("스탯");
			ImGui::TableSetupColumn("값");
			const UEnum* StatTypes = StaticEnum<EPetStatType>();
			for (int32 Index = 0; Index < StatTypes->NumEnums() - 1; ++Index)
			{
				const EPetStatType Type = static_cast<EPetStatType>(StatTypes->GetValueByIndex(Index));
				if (const float* Value = Stats.Find(Type))
				{
					const ImVec4 Color = GetPetStatColor(Type);
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextColored(Color, "%s", GetPetStatLabel(Type));
					ImGui::TableSetColumnIndex(1);
					ImGui::TextColored(Color, "%.2f", *Value);
				}
			}
			ImGui::EndTable();
		}
		ImGui::PopStyleVar();
	}
}

void UPetDebugComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindAllTelemetry();
	Super::EndPlay(EndPlayReason);
}

void UPetDebugComponent::UnbindAllTelemetry()
{
	for (const auto& Entry : PetCommandTelemetry)
	{
		if (APetCompanionCharacter* Pet = Entry.Value.Pet.Get())
		{
			Pet->OnPetCommandResults.Remove(Entry.Value.ResultHandle);
		}
	}
	PetCommandTelemetry.Reset();
}

void UPetDebugComponent::HandlePetCommandResults(const TArray<FPetCommandResult>& Results, FGuid PetId)
{
	FPetCommandTelemetry* Telemetry = PetCommandTelemetry.Find(PetId);
	if (!Telemetry)
	{
		return;
	}

	for (const FPetCommandResult& Result : Results)
	{
		const bool bTerminal = Result.Outcome == EPetCommandOutcome::Completed
			|| Result.Outcome == EPetCommandOutcome::Failed
			|| Result.Outcome == EPetCommandOutcome::Cancelled
			|| Result.Outcome == EPetCommandOutcome::Superseded
			|| Result.Outcome == EPetCommandOutcome::Expired
			|| Result.Outcome == EPetCommandOutcome::Rejected;
		if (!bTerminal)
		{
			continue;
		}
		Telemetry->RecentTerminalResults.Insert(Result, 0);
		if (Telemetry->RecentTerminalResults.Num() > 6)
		{
			Telemetry->RecentTerminalResults.SetNum(6);
		}
	}
}

void UPetDebugComponent::SyncPets(APlayerController* PlayerController)
{
	UPetManagerComponent* Manager = GetLocalPetManager(PlayerController);
	TSet<FGuid> CurrentPetIds;
	if (IsValid(Manager))
	{
		for (APetCompanionCharacter* Pet : Manager->GetPetList())
		{
			if (IsManagedPetValid(Pet))
			{
				const FGuid PetId = Pet->GetPetInstanceId();
				CurrentPetIds.Add(PetId);

				FPetCommandTelemetry& Telemetry = PetCommandTelemetry.FindOrAdd(PetId);
				if (Telemetry.Pet.Get() != Pet || !Telemetry.ResultHandle.IsValid())
				{
					if (APetCompanionCharacter* OldPet = Telemetry.Pet.Get())
					{
						OldPet->OnPetCommandResults.Remove(Telemetry.ResultHandle);
					}
					Telemetry.Pet = Pet;
					Telemetry.ResultHandle = Pet->OnPetCommandResults.AddUObject(
						this, &UPetDebugComponent::HandlePetCommandResults, PetId);
				}
			}
		}
	}

	for (auto It = PetCommandTelemetry.CreateIterator(); It; ++It)
	{
		if (!CurrentPetIds.Contains(It.Key()))
		{
			if (APetCompanionCharacter* Pet = It.Value().Pet.Get())
			{
				Pet->OnPetCommandResults.Remove(It.Value().ResultHandle);
			}
			It.RemoveCurrent();
		}
	}

	// 목록에서 사라진 Pet의 설정과 선택 정리
	for (auto It = PetDisplayOptions.CreateIterator(); It; ++It)
	{
		if (!CurrentPetIds.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	if (!CurrentPetIds.Contains(SelectedPetId))
	{
		SelectedPetId.Invalidate();
	}
	if (PetDisplayOptions.Num() == CurrentPetIds.Num())
	{
		return;
	}

	// 기존 Pet의 색을 보존하고 신규 Pet에 미사용 색 배정
	const FColor Palette[] = {
		FColor(88, 200, 255), FColor(255, 171, 72), FColor(120, 232, 131), FColor(232, 118, 221),
		FColor(255, 228, 96), FColor(164, 139, 255), FColor(255, 110, 122), FColor(81, 225, 196)
	};
	TSet<FColor> UsedColors;
	for (const auto& Entry : PetDisplayOptions)
	{
		UsedColors.Add(Entry.Value.DebugColor);
	}
	uint32 ExtraColorIndex = 0;
	for (const FGuid& PetId : CurrentPetIds)
	{
		if (PetDisplayOptions.Contains(PetId))
		{
			continue;
		}

		FColor Color = FColor::White;
		for (const FColor& Candidate : Palette)
		{
			if (!UsedColors.Contains(Candidate))
			{
				Color = Candidate;
				break;
			}
		}
		if (Color == FColor::White)
		{
			do
			{
				const uint32 RGB = ExtraColorIndex++ * 0x9E3779B9u;
				Color = FColor(128 + ((RGB >> 14) & 127), 128 + ((RGB >> 7) & 127), 128 + (RGB & 127));
			}
			while (UsedColors.Contains(Color));
		}
		UsedColors.Add(Color);
		PetDisplayOptions.Add(PetId).DebugColor = Color;
	}
}

void UPetDebugComponent::SetAllOverlayOptions(FPetDisplayOptions& Options, bool bEnabled)
{
	Options.bShowOverlay = bEnabled;
	//Options.bShowDetails = bEnabled; /// 상세창은 사용자가 직접 켜고 끄도록 함
	Options.bShowTargetLine = bEnabled;
	Options.bShowAttackRange = bEnabled;
	Options.bShowSkillRange = bEnabled;
}

void UPetDebugComponent::DrawManagementTab()
{
	const UWorld* World = GetWorld();
	const ADefaultPlayerController* PC = World ? Cast<ADefaultPlayerController>(World->GetFirstPlayerController()) : nullptr;
	const UPetManagerComponent* Manager = World ? GetLocalPetManager(World->GetFirstPlayerController()) : nullptr;
	if (!IsValid(Manager))
	{
		ImGui::TextDisabled("PetManager 대기 중");
		return;
	}

	if (!PetDisplayOptions.IsEmpty())
	{
		DrawCommandControlHeader(PC, *Manager);
		DrawPetBulkControls(*Manager);
	}

	if (ImGui::BeginTabBar("PetManagementTabs", ImGuiTabBarFlags_FittingPolicyScroll))
	{
		if (ImGui::BeginTabItem("Pet 목록"))
		{
			if (PetDisplayOptions.IsEmpty())
			{
				ImGui::TextDisabled("보유 Pet 없음 · [소환·장비 지급] 탭에서 소환하세요.");
			}
			else
			{
				DrawPetList(*Manager);
			}
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Pet 액티브 스킬"))
		{
			if (PetDisplayOptions.IsEmpty())
			{
				ImGui::TextDisabled("보유 Pet 없음");
			}
			else
			{
				DrawActiveSkillsTab(*Manager);
			}
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("소환·장비 지급"))
		{
			DrawSpawnAndGrantTab(*Manager);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

void UPetDebugComponent::DrawSpawnAndGrantTab(const UPetManagerComponent& Manager)
{
	const UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UItemPoolSubsystem* Pool = GI ? GI->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	if (!IsValid(Pool))
	{
		ImGui::TextDisabled("ItemPoolSubsystem 확인 불가");
		return;
	}

	if (!LastPetActionMessage.IsEmpty())
	{
		ImGui::TextDisabled("최근 결과: %s", TCHAR_TO_UTF8(*LastPetActionMessage));
	}

	// 1. Pet 소환 / 제거 (접이식)
	const ImGuiTreeNodeFlags SpawnFlags = PetDisplayOptions.IsEmpty() ? ImGuiTreeNodeFlags_DefaultOpen : 0;
	if (ImGui::CollapsingHeader("Pet 소환 / 제거 (DT_Pet)", SpawnFlags))
	{
		const TArray<FName> PetRows = Pool->GetPetRowNames();
		ImGui::Text("보유 슬롯 %d / 4", Manager.GetPetList().Num());
		if (PetRows.IsEmpty())
		{
			ImGui::TextDisabled("DT_Pet 행 없음");
		}
		else
		{
			for (int32 Index = 0; Index < PetRows.Num(); ++Index)
			{
				if (Index > 0 && (Index % 4) != 0)
				{
					ImGui::SameLine();
				}
				const FName RowName = PetRows[Index];
				const FString ButtonLabel = FString::Printf(TEXT("+ %s"), *RowName.ToString());
				if (ImGui::SmallButton(TCHAR_TO_UTF8(*ButtonLabel)))
				{
					PendingPetAction = {};
					PendingPetAction.Action = FPendingPetAction::EAction::SpawnPet;
					PendingPetAction.RowName = RowName;
				}
			}
		}

		// 현재 선택 Pet 제거 버튼
		const APetCompanionCharacter* SelectedPet = nullptr;
		for (const APetCompanionCharacter* Candidate : Manager.GetPetList())
		{
			if (IsManagedPetValid(Candidate) && Candidate->GetPetInstanceId() == SelectedPetId)
			{
				SelectedPet = Candidate;
				break;
			}
		}
		if (!SelectedPet && !Manager.GetPetList().IsEmpty())
		{
			SelectedPet = Manager.GetPetList()[0];
		}
		ImGui::BeginDisabled(!IsValid(SelectedPet));
		if (ImGui::SmallButton("선택 Pet 제거"))
		{
			PendingPetAction = {};
			PendingPetAction.Action = FPendingPetAction::EAction::RemovePet;
			PendingPetAction.PetId = SelectedPet->GetPetInstanceId();
		}
		ImGui::EndDisabled();
	}

	// 2. 무기 / 스탯 아이템 즉시 지급 (접이식)
	if (ImGui::CollapsingHeader("무기 / 스탯 아이템 지급", ImGuiTreeNodeFlags_DefaultOpen))
	{
		// 지급 대상 Pet 표시 (SelectedPetId 우선, 없으면 첫 보유 Pet)
		const APetCompanionCharacter* TargetPet = nullptr;
		for (const APetCompanionCharacter* Candidate : Manager.GetPetList())
		{
			if (IsManagedPetValid(Candidate) && Candidate->GetPetInstanceId() == SelectedPetId)
			{
				TargetPet = Candidate;
				break;
			}
		}
		if (!TargetPet && !Manager.GetPetList().IsEmpty())
		{
			TargetPet = Manager.GetPetList()[0];
		}

		if (!IsValid(TargetPet))
		{
			ImGui::TextDisabled("지급 대상 Pet 없음");
			return;
		}
		ImGui::Text("대상 Pet: %s", TCHAR_TO_UTF8(*TargetPet->GetPetRowName().ToString()));

		ImGui::SetNextItemWidth(200.f);
		ImGui::InputTextWithHint("##ItemSearch", "행 ID 검색...", ItemSearchText, UE_ARRAY_COUNT(ItemSearchText));
		ImGui::SameLine();
		ImGui::RadioButton("전체", &ItemFilterType, 0);
		ImGui::SameLine();
		ImGui::RadioButton("무기", &ItemFilterType, 1);
		ImGui::SameLine();
		ImGui::RadioButton("스탯", &ItemFilterType, 2);

		const FString FilterText = FString(UTF8_TO_TCHAR(ItemSearchText)).TrimStartAndEnd();
		if (ImGui::BeginChild("DebugItemGrantList", ImVec2(0.f, 210.f), true))
		{
			if (ImGui::BeginTable("DebugItemGrantTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableSetupColumn("구분", ImGuiTableColumnFlags_WidthFixed, 46.f);
				ImGui::TableSetupColumn("행 ID");
				ImGui::TableSetupColumn("가격", ImGuiTableColumnFlags_WidthFixed, 44.f);
				ImGui::TableSetupColumn("동작", ImGuiTableColumnFlags_WidthFixed, 52.f);
				ImGui::TableHeadersRow();

				const auto DrawRow = [&](EItemType Type, FName RowName, int32 Cost, bool bDebugOnly)
				{
					const FString RowStr = RowName.ToString();
					if (!FilterText.IsEmpty() && !RowStr.Contains(FilterText, ESearchCase::IgnoreCase))
					{
						return;
					}
					ImGui::TableNextRow();
					ImGui::PushID(TCHAR_TO_UTF8(*FString::Printf(TEXT("%d_%s"), static_cast<int32>(Type), *RowStr)));
					ImGui::TableSetColumnIndex(0);
					ImGui::TextUnformatted(Type == EItemType::Weapon ? "무기" : "스탯");
					ImGui::TableSetColumnIndex(1);
					ImGui::Text("%s%s", TCHAR_TO_UTF8(*RowStr), bDebugOnly ? " [Dbg]" : "");
					ImGui::TableSetColumnIndex(2);
					ImGui::Text("%d", Cost);
					ImGui::TableSetColumnIndex(3);
					if (ImGui::SmallButton("지급"))
					{
						PendingPetAction = {};
						PendingPetAction.Action = Type == EItemType::Weapon
							? FPendingPetAction::EAction::GiveWeaponItem : FPendingPetAction::EAction::GiveStatItem;
						PendingPetAction.PetId = TargetPet->GetPetInstanceId();
						PendingPetAction.RowName = RowName;
					}
					ImGui::PopID();
				};

				if ((ItemFilterType == 0 || ItemFilterType == 1) && IsValid(Pool->WeaponDataTable))
				{
					TArray<FName> WeaponNames = Pool->WeaponDataTable->GetRowNames();
					WeaponNames.Sort(FNameLexicalLess());
					for (const FName RowName : WeaponNames)
					{
						if (const FWeaponItemDataRow* Row = Pool->GetWeaponItemDataRowByID(RowName))
						{
							DrawRow(EItemType::Weapon, RowName, Row->ItemCost, Row->bDebugOnly);
						}
					}
				}
				if ((ItemFilterType == 0 || ItemFilterType == 2) && IsValid(Pool->StatDataTable))
				{
					TArray<FName> StatNames = Pool->StatDataTable->GetRowNames();
					StatNames.Sort(FNameLexicalLess());
					for (const FName RowName : StatNames)
					{
						if (const FStatItemDataRow* Row = Pool->GetStatItemDataRowByID(RowName))
						{
							DrawRow(EItemType::Stat, RowName, Row->ItemCost, Row->bDebugOnly);
						}
					}
				}

				ImGui::EndTable();
			}
		}
		ImGui::EndChild();
	}
}

void UPetDebugComponent::DrawCommandControlHeader(const ADefaultPlayerController* PC, const UPetManagerComponent& Manager)
{
	ImGui::SeparatorText("Focus·명령 제어");

	// Player Focus 및 보유 골드 표시
	FString FocusText = TEXT("없음");
	if (IsValid(PC))
	{
		if (const TOptional<FPetCommandFocus> Focus = PC->CaptureFocusTarget(); Focus.IsSet())
		{
			if (const AActor* Target = Focus->Actor.Get(); IsValid(Target))
			{
				FocusText = Focus->Enemy.IsCurrent()
					? FString::Printf(TEXT("%s (Gen %u)"), *Target->GetName(), Focus->Enemy.ActivationGeneration)
					: Target->GetName();
			}
		}
	}
	int32 Gold = 0;
	if (const ACombatPlayerState* PS = IsValid(PC) ? PC->GetPlayerState<ACombatPlayerState>() : nullptr)
	{
		if (const UPlayerExperienceComponent* ExpComp = PS->GetPlayerExperienceComponent())
		{
			Gold = ExpComp->GetCurrentGold();
		}
	}
	ImGui::Text("Focus: %s  |  골드: %d", TCHAR_TO_UTF8(*FocusText), Gold);

	// 슬롯 1~4 및 전체 선택 버튼
	for (int32 SlotNumber = 1; SlotNumber <= 4; ++SlotNumber)
	{
		if (SlotNumber > 1)
		{
			ImGui::SameLine();
		}
		const bool bOccupied = Manager.GetPetInSlot(SlotNumber) != nullptr;
		const bool bSelected = !Manager.IsAllSlotsSelected() && Manager.GetSelectedSlot() == SlotNumber;
		const FString Label = FString::Printf(TEXT("%s%d"), bSelected ? TEXT("*") : TEXT(""), SlotNumber);
		ImGui::BeginDisabled(!bOccupied);
		if (ImGui::SmallButton(TCHAR_TO_UTF8(*Label)))
		{
			PendingPetAction = {};
			PendingPetAction.Action = FPendingPetAction::EAction::SelectSlot;
			PendingPetAction.SlotNumber = SlotNumber;
		}
		ImGui::EndDisabled();
	}
	ImGui::SameLine();
	if (ImGui::SmallButton(Manager.IsAllSlotsSelected() ? "*전체" : "전체"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::SelectAllSlots;
	}

	// 지연 명령 버튼 (창 닫힌 뒤 ApplyPendingAction에서 실행)
	if (ImGui::SmallButton("Follow"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandFollow;
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("Free"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandFree;
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("Guard(현위치)"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandGuard;
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("Stop 토글"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandStopToggle;
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("AutoSkill 토글"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandAutoSkillToggle;
	}

	if (ImGui::SmallButton("Attack(Focus)"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandAttackFocus;
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("UseSkill"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandUseSkill;
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("Recall"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandRecall;
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("Reset"))
	{
		PendingPetAction = {};
		PendingPetAction.Action = FPendingPetAction::EAction::CommandReset;
	}
}

void UPetDebugComponent::DrawPetBulkControls(const UPetManagerComponent& Manager)
{
	// 모든 Pet의 표시 설정
	ImGui::SeparatorText("전체 Pet 표시");
	const bool bEnableAll = ImGui::Button("오버레이 전체 켜기");
	ImGui::SameLine();
	const bool bDisableAll = ImGui::Button("오버레이 전체 끄기");
	const bool bEnableAttackRange = ImGui::Button("공격 범위 전체 켜기");
	ImGui::SameLine();
	const bool bDisableAttackRange = ImGui::Button("공격 범위 전체 끄기");
	if (bEnableAll || bDisableAll || bEnableAttackRange || bDisableAttackRange)
	{
		for (auto& Entry : PetDisplayOptions)
		{
			if (bEnableAll || bDisableAll)
			{
				SetAllOverlayOptions(Entry.Value, bEnableAll);
			}
			if (bEnableAttackRange || bDisableAttackRange)
			{
				Entry.Value.bShowAttackRange = bEnableAttackRange;
			}
		}
	}

	// 권한이 있는 생존 Pet의 일괄 테스트 조작
	ImGui::SeparatorText("전체 Pet 테스트 조작");
	const bool bCanChange = Manager.GetPetList().ContainsByPredicate([](const APetCompanionCharacter* Pet)
	{
		return IsManagedPetValid(Pet) && Pet->HasAuthority() && Pet->IsPetReady() && Pet->IsPetAlive();
	});
	ImGui::BeginDisabled(!bCanChange);
	if (ImGui::Button("무적 전체 켜기"))
	{
		PendingPetAction = { {}, FPendingPetAction::EAction::SetInvincibility, 0.f, true, true };
	}
	ImGui::SameLine();
	if (ImGui::Button("무적 전체 끄기"))
	{
		PendingPetAction = { {}, FPendingPetAction::EAction::SetInvincibility, 0.f, false, true };
	}

	ImGui::SetNextItemWidth(105.f);
	ImGui::InputInt("HP 양", &BulkHealthAmount, 0);
	ImGui::SameLine();
	ImGui::BeginDisabled(BulkHealthAmount <= 0);
	if (ImGui::Button("전체 회복"))
	{
		PendingPetAction = { {}, FPendingPetAction::EAction::Heal, static_cast<float>(BulkHealthAmount), false, true };
	}
	ImGui::SameLine();
	if (ImGui::Button("전체 피해"))
	{
		PendingPetAction = { {}, FPendingPetAction::EAction::Damage, static_cast<float>(BulkHealthAmount), false, true };
	}
	ImGui::EndDisabled();
	ImGui::EndDisabled();

	if (!LastPetActionMessage.IsEmpty())
	{
		ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*LastPetActionMessage));
	}
}

void UPetDebugComponent::DrawPetList(const UPetManagerComponent& Manager)
{
	const float AvailableWidth = ImGui::GetContentRegionAvail().x;
	const bool bSideBySide = AvailableWidth >= 690.f;
	const ImVec2 Size(bSideBySide ? AvailableWidth * 0.42f : 0.f, bSideBySide ? 0.f : 142.f);

	// 현재 Pet 목록과 개별 오버레이 조작
	if (ImGui::BeginChild("PetList", Size, ImGuiChildFlags_Borders))
	{
		if (ImGui::BeginTable("PetRows", 2, ImGuiTableFlags_RowBg))
		{
			ImGui::TableSetupColumn("Pet");
			ImGui::TableSetupColumn("모든 오버레이", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 8.f);
			ImGui::TableHeadersRow();
			for (const APetCompanionCharacter* Pet : Manager.GetPetList())
			{
				if (!IsManagedPetValid(Pet))
				{
					continue;
				}
				const FGuid PetId = Pet->GetPetInstanceId();
				FPetDisplayOptions* Options = PetDisplayOptions.Find(PetId);
				if (!Options)
				{
					continue;
				}

				ImGui::PushID(TCHAR_TO_UTF8(*PetId.ToString()));
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				const FText Name = Pet->GetPetName();
				const FString DisplayName = Name.IsEmpty() ? Pet->GetName() : Name.ToString();
				const FString Label = FString::Printf(TEXT("%s%s###Pet"), *DisplayName, Pet->IsPetAlive() ? TEXT("") : TEXT(" · 다운"));
				if (ImGui::Selectable(TCHAR_TO_UTF8(*Label), SelectedPetId == PetId))
				{
					SelectedPetId = PetId;
				}
				ImGui::TableSetColumnIndex(1);
				const bool bAllEnabled = Options->bShowOverlay && Options->bShowDetails && Options->bShowTargetLine
					&& Options->bShowAttackRange && Options->bShowSkillRange;
				const bool bAnyEnabled = Options->bShowOverlay || Options->bShowDetails || Options->bShowTargetLine
					|| Options->bShowAttackRange || Options->bShowSkillRange;
				const char* Toggle = bAllEnabled ? "모두 끄기" : bAnyEnabled ? "혼합 · 모두 켜기" : "모두 켜기";
				if (ImGui::SmallButton(Toggle))
				{
					SetAllOverlayOptions(*Options, !bAllEnabled);
				}
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
	}
	ImGui::EndChild();

	// 목록과 독립적으로 스크롤하는 선택 상세
	if (bSideBySide)
	{
		ImGui::SameLine();
	}
	if (ImGui::BeginChild("SelectedPet", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders))
	{
		const auto* Entry = Manager.GetPetList().FindByPredicate([this](const APetCompanionCharacter* Pet)
		{
			return IsManagedPetValid(Pet) && Pet->GetPetInstanceId() == SelectedPetId;
		});
		if (Entry)
		{
			DrawSelectedPet(**Entry);
		}
		else
		{
			ImGui::TextDisabled("목록에서 Pet을 선택하세요");
		}
	}
	ImGui::EndChild();
}

void UPetDebugComponent::DrawSelectedPet(const APetCompanionCharacter& Pet)
{
	DrawPetSummary(Pet);
	if (!ImGui::BeginTabBar("SelectedPetTabs", ImGuiTabBarFlags_FittingPolicyScroll))
	{
		return;
	}

	if (ImGui::BeginTabItem("오버레이·조작"))
	{
		const FGuid PetId = Pet.GetPetInstanceId();
		if (FPetDisplayOptions* Options = PetDisplayOptions.Find(PetId))
		{
			ImGui::Checkbox("기본 오버레이", &Options->bShowOverlay);
			ImGui::Checkbox("상세 오버레이", &Options->bShowDetails);
			ImGui::Checkbox("타깃 선", &Options->bShowTargetLine);
			ImGui::Checkbox("공격 범위", &Options->bShowAttackRange);
			ImGui::Checkbox("스킬 범위", &Options->bShowSkillRange);
		}

		// 선택 Pet의 테스트 요청 예약
		ImGui::SeparatorText("개별 테스트 조작");
		ImGui::BeginDisabled(!Pet.HasAuthority() || !Pet.IsPetReady() || !Pet.IsPetAlive());
		bool bInvincible = !Pet.CanBeDamaged();
		if (ImGui::Checkbox("무적", &bInvincible))
		{
			PendingPetAction = { PetId, FPendingPetAction::EAction::SetInvincibility, 0.f, bInvincible };
		}
		for (const int32 Amount : { 10, 50 })
		{
			const FString DamageLabel = FString::Printf(TEXT("피해 %d"), Amount);
			const FString HealLabel = FString::Printf(TEXT("회복 %d"), Amount);
			ImGui::BeginDisabled(bInvincible);
			if (ImGui::Button(TCHAR_TO_UTF8(*DamageLabel)))
			{
				PendingPetAction = { PetId, FPendingPetAction::EAction::Damage, static_cast<float>(Amount) };
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::Button(TCHAR_TO_UTF8(*HealLabel)))
			{
				PendingPetAction = { PetId, FPendingPetAction::EAction::Heal, static_cast<float>(Amount) };
			}
		}
		ImGui::EndDisabled();
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("명령·AI 상태"))
	{
		DrawSelectedPetCommandTelemetry(Pet);
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("스탯·전투"))
	{
		DrawPetDetails(Pet, false);
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("액티브 스킬"))
	{
		if (const UPetCombatComponent* Combat = Pet.GetCombatComponent(); IsValid(Combat))
		{
			DrawActiveSkillInfo(Combat->GetActiveSkillDebugInfo(), false);
		}
		else
		{
			ImGui::TextDisabled("스킬 데이터 확인 불가");
		}
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("아이템"))
	{
		DrawPetInventory(Pet, true);
		ImGui::EndTabItem();
	}
	ImGui::EndTabBar();
}

void UPetDebugComponent::DrawSelectedPetCommandTelemetry(const APetCompanionCharacter& Pet) const
{
	const FPetCommandState& State = Pet.GetCommandState();
	const APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet.GetController());
	const UPetCombatComponent* Combat = Pet.GetCombatComponent();

	ImGui::Text("LifeState: %s  |  LifeGen: %llu  |  PossessGen: %llu",
		Pet.GetLifeState() == EPetLifeState::Alive ? "Alive" : "Downed",
		State.LifeGeneration,
		AI ? AI->GetPossessGeneration() : 0ull);
	ImGui::Text("Tactic: %s  |  Stop: %s  |  AutoSkill: %s",
		GetTacticLabel(State.Tactic),
		State.bStop ? "true" : "false",
		State.bAutoSkill ? "true" : "false");
	if (State.GuardLocation.IsSet())
	{
		const FVector& Loc = State.GuardLocation.GetValue();
		ImGui::Text("GuardLocation: (%.1f, %.1f, %.1f)", Loc.X, Loc.Y, Loc.Z);
	}
	else
	{
		ImGui::TextDisabled("GuardLocation: 미지정");
	}

	ImGui::SeparatorText("주문 슬롯 (Active / Pending / Resume)");
	if (State.Active.IsSet())
	{
		const FPetCommandExecution& Active = State.Active.GetValue();
		ImGui::Text("Active: %s | Seq=%llu | ActGen=%llu | Stage=%s",
			GetCommandKindLabel(Active.Command.Kind),
			Active.Command.OrderSequence,
			Active.ActionGeneration,
			GetStageLabel(Active.Stage));
	}
	else
	{
		ImGui::TextDisabled("Active: 없음");
	}
	if (State.Pending.IsSet())
	{
		const FPetCommand& Pending = State.Pending.GetValue();
		ImGui::Text("Pending: %s | Seq=%llu", GetCommandKindLabel(Pending.Kind), Pending.OrderSequence);
	}
	else
	{
		ImGui::TextDisabled("Pending: 없음");
	}
	if (State.Resume.IsSet())
	{
		const FPetCommand& Resume = State.Resume.GetValue();
		ImGui::Text("Resume: %s | Seq=%llu", GetCommandKindLabel(Resume.Kind), Resume.OrderSequence);
	}
	else
	{
		ImGui::TextDisabled("Resume: 없음");
	}

	ImGui::SeparatorText("AI 실행 키 및 이동/전투 상태");
	if (IsValid(AI))
	{
		ImGui::TextWrapped("DesiredKey: %s", TCHAR_TO_UTF8(*FormatExecutionKey(AI->GetDesiredExecutionKey())));
		ImGui::TextWrapped("ActiveKey:  %s", TCHAR_TO_UTF8(*FormatExecutionKey(AI->GetActiveExecutionKey())));
		ImGui::Text("ActiveMove FAIRequestID: %u", AI->GetActiveMoveId().GetID());

		const FCombatTargetRef& Retained = AI->GetRetainedCombatTarget();
		if (Retained.Actor.IsValid())
		{
			ImGui::Text("RetainedTarget: %s (Gen %u)",
				TCHAR_TO_UTF8(*Retained.Actor->GetName()), Retained.ActivationGeneration);
		}
		else
		{
			ImGui::TextDisabled("RetainedTarget: 없음");
		}

		const FVector& RoamLoc = AI->GetRoamGoal();
		ImGui::Text("Roam Attempts: %d  |  Goal: (%.0f, %.0f, %.0f)",
			AI->GetLastRoamAttemptsUsed(), RoamLoc.X, RoamLoc.Y, RoamLoc.Z);
		ImGui::Text("Guard Batch: %d (Total %d)  |  LastAttackFail: %s",
			AI->GetLastDirectAttackBatchCount(),
			AI->GetTotalDirectAttackBatchCount(),
			GetAttackFailureLabel(AI->GetLastDirectAttackFailureReason()));
		ImGui::Text("ActiveInteraction ExecId: %llu", AI->GetActiveInteractionExecutionId());
	}
	else
	{
		ImGui::TextDisabled("APetCompanionAIController 없음");
	}

	if (IsValid(Combat))
	{
		const FPetActiveSkillDebugInfo SkillInfo = Combat->GetActiveSkillDebugInfo();
		const char* SkillPhase = SkillInfo.bLoading ? "Loading"
			: SkillInfo.bLoadFailed ? "LoadFailed"
			: !SkillInfo.CastingSkillId.IsNone() ? "Casting"
			: SkillInfo.CooldownRemaining > 0.f ? "Cooldown"
			: !SkillInfo.SkillId.IsNone() ? "Ready" : "None";
		ImGui::Text("Skill Phase: %s (%s, CD %.1f/%.1fs, Cast %.1fs)",
			SkillPhase,
			TCHAR_TO_UTF8(*SkillInfo.SkillId.ToString()),
			SkillInfo.CooldownRemaining,
			SkillInfo.CooldownSeconds,
			SkillInfo.CastRemaining);
	}

	ImGui::SeparatorText("최근 종결 결과 (FPetCommandResult)");
	if (const FPetCommandTelemetry* Telemetry = PetCommandTelemetry.Find(Pet.GetPetInstanceId()))
	{
		if (Telemetry->RecentTerminalResults.IsEmpty())
		{
			ImGui::TextDisabled("기록된 종결 결과 없음");
		}
		else
		{
			for (const FPetCommandResult& Res : Telemetry->RecentTerminalResults)
			{
				ImGui::BulletText("#%llu  %s  (%s)",
					Res.OrderSequence,
					GetOutcomeLabel(Res.Outcome),
					GetReasonLabel(Res.Reason));
			}
		}
	}
}

UPetDebugComponent::FCommandOverlayLines UPetDebugComponent::BuildCommandOverlayLines(
	const FPetCommandState& State, const FPetAIExecutionKey* ActiveKey, bool bReady, bool bAlive)
{
	FCommandOverlayLines Lines;
	Lines.Tactic = FString::Printf(TEXT("전술  %s · 정지 %s · 자동 스킬 %s"),
		UTF8_TO_TCHAR(GetTacticLabel(State.Tactic)),
		State.bStop ? TEXT("켜짐") : TEXT("꺼짐"),
		State.bAutoSkill ? TEXT("켜짐") : TEXT("꺼짐"));
	if (!bAlive || !bReady)
	{
		Lines.Order = bAlive ? TEXT("지시  준비 중") : TEXT("지시  다운");
		return Lines;
	}

	// 활성 주문과 실제 AI 실행의 순번·세대가 일치할 때만 행동 표시
	const bool bCurrentLife = ActiveKey && ActiveKey->IsValid() && ActiveKey->LifeGeneration == State.LifeGeneration;
	if (const FPetCommandExecution* Active = State.Active.GetPtrOrNull())
	{
		const bool bExecutingOrder = bCurrentLife && ActiveKey->OrderSequence == Active->Command.OrderSequence
			&& ActiveKey->ActionGeneration == Active->ActionGeneration && ActiveKey->Action != EPetAIAction::Idle;
		const TCHAR* Phase = bExecutingOrder ? GetOverlayActionLabel(ActiveKey->Action)
			: ActiveKey ? TEXT("전환 중") : TEXT("실행 확인 불가");
		Lines.Order = FString::Printf(TEXT("지시  %s"), GetOverlayOrderLabel(Active->Command.Kind));
		bool bTargetLost = false;
		const FString Target = GetOverlayOrderTarget(Active->Command, bTargetLost);
		if (!Target.IsEmpty())
		{
			Lines.Order += TEXT(" · ") + Target;
		}
		if (!bTargetLost)
		{
			Lines.Order += FString::Printf(TEXT(" · %s"), Phase);
		}
	}
	else if (!ActiveKey)
	{
		Lines.Order = TEXT("지시 없음 · 실행 확인 불가");
	}
	else if (!bCurrentLife || ActiveKey->OrderSequence != 0)
	{
		Lines.Order = TEXT("지시 없음 · 전환 중");
	}
	else if (ActiveKey->Action == EPetAIAction::Idle && State.bStop)
	{
		Lines.Order = TEXT("지시 없음 · 정지 대기");
	}
	else
	{
		Lines.Order = FString::Printf(TEXT("지시 없음 · 자율 %s"), GetOverlayActionLabel(ActiveKey->Action));
	}

	if (const FPetCommand* Pending = State.Pending.GetPtrOrNull())
	{
		Lines.Queue = FString::Printf(TEXT("대기  %s"), GetOverlayOrderLabel(Pending->Kind));
	}
	if (const FPetCommand* Resume = State.Resume.GetPtrOrNull())
	{
		if (!Lines.Queue.IsEmpty())
		{
			Lines.Queue += TEXT(" · ");
		}
		Lines.Queue += FString::Printf(TEXT("재개 후보  %s"), GetOverlayOrderLabel(Resume->Kind));
	}
	return Lines;
}

void UPetDebugComponent::DrawPetOverlays(APlayerController* PlayerController)
{
	const UPetManagerComponent* Manager = GetLocalPetManager(PlayerController);
	if (!IsValid(Manager) || !IsValid(PlayerController))
	{
		return;
	}

	int32 ViewportWidth = 0;
	int32 ViewportHeight = 0;
	PlayerController->GetViewportSize(ViewportWidth, ViewportHeight);
	if (ViewportWidth <= 0 || ViewportHeight <= 0)
	{
		return;
	}

	for (const APetCompanionCharacter* Pet : Manager->GetPetList())
	{
		const FPetDisplayOptions* Options = IsManagedPetValid(Pet)
			? PetDisplayOptions.Find(Pet->GetPetInstanceId()) : nullptr;
		if (!Options || (!Options->bShowOverlay && !Options->bShowDetails))
		{
			continue;
		}

		// 캡슐 상단 투영 및 뷰포트 밖 표시 제외
		const FVector Head = Pet->GetActorLocation()
			+ FVector::UpVector * (Pet->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 15.f);
		FVector2D Screen;
		if (!PlayerController->ProjectWorldLocationToScreen(Head, Screen)
			|| Screen.X < 0 || Screen.Y < 0 || Screen.X >= ViewportWidth || Screen.Y >= ViewportHeight)
		{
			continue;
		}

		const ImVec2 Origin = ImGui::GetMainViewport()->Pos;
		ImGui::SetNextWindowPos(ImVec2(Origin.x + Screen.X, Origin.y + Screen.Y),
			ImGuiCond_Always, ImVec2(0.5f, 1.f));
		ImGui::SetNextWindowBgAlpha(0.8f);
		const FString WindowId = TEXT("###PetOverlay_") + Pet->GetPetInstanceId().ToString();
		constexpr ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
			| ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
		if (ImGui::Begin(TCHAR_TO_UTF8(*WindowId), nullptr, Flags))
		{
			if (Options->bShowOverlay)
			{
				DrawPetSummary(*Pet, Manager->FindPetSlot(Pet->GetPetInstanceId()));
				const APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
				const UStateTreeAIComponent* StateTree = IsValid(AI) ? AI->GetStateTreeAIComponent() : nullptr;
				const FPetAIExecutionKey* ActiveKey = IsValid(StateTree) && AI->GetBrainComponent() == StateTree && StateTree->IsRunning()
					? &AI->GetActiveExecutionKey() : nullptr;
				const FCommandOverlayLines Lines = BuildCommandOverlayLines(
					Pet->GetCommandState(), ActiveKey, Pet->IsPetReady(), Pet->IsPetAlive());
				ImGui::TextUnformatted(TCHAR_TO_UTF8(*Lines.Tactic));
				ImGui::TextUnformatted(TCHAR_TO_UTF8(*Lines.Order));
				if (!Lines.Queue.IsEmpty())
				{
					ImGui::TextUnformatted(TCHAR_TO_UTF8(*Lines.Queue));
				}
				if (const UPetCombatComponent* Combat = Pet->GetCombatComponent(); IsValid(Combat))
				{
					DrawActiveSkillInfo(Combat->GetActiveSkillDebugInfo(), true);
				}
				if (const UPetItemComponent* Items = Pet->GetItemComponent(); IsValid(Items))
				{
					DrawActiveSynergies(*Items, true);
				}
			}
			if (Options->bShowDetails)
			{
				if (!Options->bShowOverlay)
				{
					DrawPetSummary(*Pet);
				}
				DrawPetDetails(*Pet, true);
				ImGui::SeparatorText("아이템");
				DrawPetInventory(*Pet, false);
			}
		}
		ImGui::End();
	}
}

void UPetDebugComponent::DrawActiveSkillsTab(const UPetManagerComponent& Manager)
{
	for (const APetCompanionCharacter* Pet : Manager.GetPetList())
	{
		if (!IsManagedPetValid(Pet))
		{
			continue;
		}

		const FText Name = Pet->GetPetName();
		const FString DisplayName = Name.IsEmpty() ? Pet->GetName() : Name.ToString();
		ImGui::SeparatorText(TCHAR_TO_UTF8(*DisplayName));
		if (const UPetCombatComponent* Combat = Pet->GetCombatComponent(); IsValid(Combat))
		{
			DrawActiveSkillInfo(Combat->GetActiveSkillDebugInfo(), false);
		}
		else
		{
			ImGui::TextDisabled("스킬 데이터 확인 불가");
		}
	}
}

void UPetDebugComponent::DrawPetDetails(const APetCompanionCharacter& Pet, bool bWorldOverlay) const
{
	const AAIController* AI = Cast<AAIController>(Pet.GetController());
	const UBrainComponent* Brain = IsValid(AI) ? AI->GetBrainComponent() : nullptr;
	const UPetCombatComponent* Combat = Pet.GetCombatComponent();
	const AActor* Target = IsValid(Combat) ? Combat->GetCurrentTarget() : nullptr;
	const ABaseWeapon* Weapon = IsValid(Combat) ? Combat->DefaultWeaponClassTest.Get() : nullptr;
	const bool bHasWeapon = IsValid(Weapon) && !Weapon->IsActorBeingDestroyed();
	const auto DrawDetail = [](const char* Label, const FString& Value)
	{
		ImGui::TextColored(LabelColor, "%s", Label);
		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Text, DetailValueColor);
		ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Value));
		ImGui::PopStyleColor();
	};

	// 전투 상태와 최종 스탯
	ImGui::SeparatorText("전투 상태");
	DrawDetail("AI", FString::Printf(TEXT("%s (%s)"), *GetNameSafe(AI),
		IsValid(Brain) && Brain->IsRunning() ? TEXT("실행 중") : TEXT("정지")));
	DrawDetail("소유자", GetNameSafe(Pet.GetOwner()));
	DrawDetail("타깃", IsValid(Target) && !Target->IsActorBeingDestroyed() ? Target->GetName() : FString(TEXT("없음")));
	DrawDetail("공격 범위", FString::Printf(TEXT("%.1f cm"), Pet.GetAttackRange()));
	const UPetStatComponent* Stats = Pet.GetStatComponent();
	if (IsValid(Stats))
	{
		DrawPetStats(Stats->GetFinalStats());
		ImGui::SeparatorText("적용 스탯 Modifier");
		for (const FStatModifier& Modifier : Stats->GetStatModifiers())
		{
			const FString Operation = StaticEnum<EStatModifierType>()->GetDisplayNameTextByValue(static_cast<int64>(Modifier.ModType)).ToString();
			ImGui::Text("%s · %s %+.3f", GetPetStatLabel(Modifier.StatType), TCHAR_TO_UTF8(*Operation), Modifier.Value);
		}
		if (Stats->GetStatModifiers().IsEmpty())
		{
			ImGui::TextDisabled("적용 중인 Modifier 없음");
		}
	}

	if (bWorldOverlay && IsValid(Combat))
	{
		ImGui::SeparatorText("액티브 스킬");
		DrawActiveSkillInfo(Combat->GetActiveSkillDebugInfo(), false);
	}

	// 전투 컴포넌트가 현재 참조하는 무기와 활성 시너지
	ImGui::SeparatorText("무기 및 시너지");
	DrawDetail("장착 무기", bHasWeapon ? Weapon->GetName() : FString(TEXT("없음")));
	if (bHasWeapon)
	{
		DrawDetail("무기 클래스", GetNameSafe(Weapon->GetClass()));
		DrawDetail("공격 속성", Weapon->GetAttackElement().ToString());
		DrawDetail("부착 부모", GetNameSafe(Weapon->GetAttachParentActor()));
		DrawDetail("무기 소유자", GetNameSafe(Weapon->GetOwner()));
	}
	if (const UPetItemComponent* Items = Pet.GetItemComponent(); IsValid(Items))
	{
		if (Items->GetActiveSynergies().IsEmpty())
		{
			ImGui::TextDisabled("활성 시너지 없음");
		}
		else
		{
			DrawActiveSynergies(*Items, false);
		}
	}
}

void UPetDebugComponent::DrawPetInventory(const APetCompanionCharacter& Pet, bool bAllowRemoval)
{
	const UPetItemComponent* Items = Pet.GetItemComponent();
	if (!IsValid(Items))
	{
		ImGui::TextDisabled("아이템 데이터 확인 불가");
		return;
	}

	const auto& OwnedItems = Items->GetOwnedItems();
	ImGui::Text("보유 %d개", OwnedItems.Num());
	if (OwnedItems.IsEmpty())
	{
		return;
	}

	// 지급 행에서 표시 이름과 설명 조회
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UItemPoolSubsystem* Pool = IsValid(GameInstance) ? GameInstance->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	const auto& Modifiers = Items->GetStatModifiers();
	for (const FPetItemInstance& Item : OwnedItems)
	{
		const FItemDataHandle& Handle = Item.ItemDataHandle;
		const FItemDataRow* Row = IsValid(Pool) ? Pool->GetItemDataRowByID(Handle.ItemType, Handle.ItemRowName) : nullptr;
		const FString Name = Row && !Row->ItemText.Name.IsEmpty() ? Row->ItemText.Name.ToString()
			: Handle.ItemRowName.IsNone() ? FString(TEXT("이름 미확인")) : Handle.ItemRowName.ToString();
		const FString ItemId = Item.InstanceId.ToString();
		ImGui::PushID(TCHAR_TO_UTF8(*ItemId));
		ImGui::Separator();
		ImGui::TextUnformatted(TCHAR_TO_UTF8(*Name));
		if (bAllowRemoval)
		{
			ImGui::SameLine();
			ImGui::BeginDisabled(!Pet.HasAuthority() || !Item.InstanceId.IsValid() || !IsValid(Pet.GetStatComponent()));
			if (ImGui::SmallButton("제거"))
			{
				PendingPetAction = { Pet.GetPetInstanceId(), FPendingPetAction::EAction::RemoveItem,
					0.f, false, false, Item.InstanceId };
			}
			ImGui::EndDisabled();
		}

		// 실제 인스턴스의 효과와 태그
		if (Row && !Row->ItemText.Description.IsEmpty())
		{
			ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Row->ItemText.Description.ToString()));
		}
		if (!Item.SynergyTags.IsEmpty())
		{
			ImGui::TextWrapped("태그 %s", TCHAR_TO_UTF8(*Item.SynergyTags.ToStringSimple()));
		}
		for (const FStatModifier& Modifier : Modifiers)
		{
			if (Modifier.SourceId == Item.InstanceId)
			{
				const FString Operation = StaticEnum<EStatModifierType>()->GetDisplayNameTextByValue(static_cast<int64>(Modifier.ModType)).ToString();
				const bool bPercent = Modifier.ModType == EStatModifierType::Multiplicative;
				ImGui::BulletText(bPercent ? "%s · %s %+.1f%%" : "%s · %s %+.3f", GetPetStatLabel(Modifier.StatType),
					TCHAR_TO_UTF8(*Operation), bPercent ? Modifier.Value * 100.f : Modifier.Value);
			}
		}
		if (const UPetWeaponItemDataAsset* WeaponData = Cast<UPetWeaponItemDataAsset>(Item.LoadedData.Get()); IsValid(WeaponData))
		{
			for (const FWeaponEffectBinding& Binding : WeaponData->OnHitEffects)
			{
				ImGui::BulletText("%s · 기본 발동률 %.1f%%", TCHAR_TO_UTF8(*Binding.EffectId.ToString()), Binding.Chance * 100.f);
			}
		}
		if (bAllowRemoval)
		{
			ImGui::TextDisabled("ID %s", TCHAR_TO_UTF8(*ItemId.Left(8)));
			if (ImGui::IsItemHovered())
			{
				ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*ItemId));
			}
		}
		ImGui::PopID();
	}
}

void UPetDebugComponent::DrawPetDebugShapes()
{
	const UWorld* World = GetWorld();
	const UPetManagerComponent* Manager = World ? GetLocalPetManager(World->GetFirstPlayerController()) : nullptr;
	if (!IsValid(Manager))
	{
		return;
	}

	for (const APetCompanionCharacter* Pet : Manager->GetPetList())
	{
		const FPetDisplayOptions* Options = IsManagedPetValid(Pet)
			? PetDisplayOptions.Find(Pet->GetPetInstanceId()) : nullptr;
		if (!Options)
		{
			continue;
		}

		const FVector Center = Pet->GetActorLocation();
		const UPetCombatComponent* Combat = Pet->GetCombatComponent();
		if (Options->bShowTargetLine)
		{
			const AActor* Target = IsValid(Combat) ? Combat->GetCurrentTarget() : nullptr;
			if (IsValid(Target) && !Target->IsActorBeingDestroyed() && Target->GetWorld() == World)
			{
				DrawDebugLine(World, Center, Target->GetActorLocation(), Options->DebugColor);
			}
		}

		// 기본 공격 반경은 Pet 고유 색의 실선
		if (Options->bShowAttackRange)
		{
			const float Range = Pet->GetAttackRange();
			if (FMath::IsFinite(Range) && Range > 0.f)
			{
				DrawDebugCircle(World, Center, Range, 48, Options->DebugColor,
					false, -1.f, 0, 1.f, FVector::ForwardVector, FVector::RightVector, false);
			}
		}

		// 스킬 시전 거리와 효과 반경의 미리보기
		if (Options->bShowSkillRange && IsValid(Combat))
		{
			const FPetActiveSkillDebugInfo Info = Combat->GetActiveSkillDebugInfo();
			const auto DrawDashedRing = [World, &Center](float Radius, const FColor& Color)
			{
				if (!FMath::IsFinite(Radius) || Radius <= 0.f)
				{
					return;
				}
				constexpr int32 SegmentCount = 40;
				constexpr float AngleStep = 2.f * UE_PI / SegmentCount;
				for (int32 Segment = 0; Segment < SegmentCount; Segment += 2)
				{
					const float Angle = Segment * AngleStep;
					const float EndAngle = Angle + AngleStep;
					const FVector Start = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius;
					const FVector End = Center + FVector(FMath::Cos(EndAngle), FMath::Sin(EndAngle), 0.f) * Radius;
					DrawDebugLine(World, Start, End, Color, false, -1.f, 0, 1.5f);
				}
			};
			DrawDashedRing(Info.RangeCm, FColor(255, 222, 109));
			DrawDashedRing(Info.RadiusCm, FColor(208, 135, 255));
		}
	}
}

void UPetDebugComponent::ApplyPendingAction()
{
	const FPendingPetAction Request = PendingPetAction;
	PendingPetAction = {};
	using EAction = FPendingPetAction::EAction;
	if (Request.Action == EAction::None)
	{
		return;
	}

	// 현재 소유 목록에서 요청 대상 ID 확보
	const UWorld* World = GetWorld();
	ADefaultPlayerController* PC = World ? Cast<ADefaultPlayerController>(World->GetFirstPlayerController()) : nullptr;
	UPetManagerComponent* InitialManager = World ? GetLocalPetManager(World->GetFirstPlayerController()) : nullptr;
	if (!IsValid(InitialManager))
	{
		LastPetActionMessage = TEXT("조작 가능한 PetManager 없음");
		return;
	}

	// 슬롯 선택 및 Pet AI 명령 요청은 UPetManagerComponent / Focus 계약으로 전달
	if (Request.Action == EAction::SelectSlot)
	{
		const bool bOk = InitialManager->SelectPetSlot(Request.SlotNumber);
		LastPetActionMessage = bOk
			? FString::Printf(TEXT("슬롯 %d 선택"), Request.SlotNumber)
			: FString::Printf(TEXT("슬롯 %d 선택 해제(비어 있음)"), Request.SlotNumber);
		return;
	}
	if (Request.Action == EAction::SelectAllSlots)
	{
		InitialManager->SelectAllPetSlots();
		LastPetActionMessage = InitialManager->IsAllSlotsSelected()
			? TEXT("전체 슬롯 선택") : TEXT("전체 슬롯 선택 불가(보유 Pet 없음)");
		return;
	}
	if (Request.Action == EAction::SpawnPet)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		UItemPoolSubsystem* Pool = GI ? GI->GetSubsystem<UItemPoolSubsystem>() : nullptr;
		const FPetDataRow* Row = Pool ? Pool->GetPetDataRowByID(Request.RowName) : nullptr;
		if (!Row || Row->PetBaseDataAsset.IsNull())
		{
			LastPetActionMessage = FString::Printf(TEXT("Pet 소환 실패 · 행 무효 (%s)"), *Request.RowName.ToString());
			return;
		}
		const TWeakObjectPtr<UPetDebugComponent> WeakThis(this);
		const FName SpawnRowName = Request.RowName;
		const FGuid ReqId = InitialManager->RequestSpawnAndAddPet(SpawnRowName, Row->PetBaseDataAsset,
			[WeakThis, SpawnRowName](FGuid, APetCompanionCharacter* Spawned)
			{
				if (UPetDebugComponent* Comp = WeakThis.Get())
				{
					Comp->LastPetActionMessage = IsValid(Spawned)
						? FString::Printf(TEXT("Pet 소환 완료 (%s)"), *SpawnRowName.ToString())
						: FString::Printf(TEXT("Pet 소환 실패 (%s)"), *SpawnRowName.ToString());
				}
			});
		LastPetActionMessage = ReqId.IsValid()
			? FString::Printf(TEXT("Pet 소환 요청 중 (%s)"), *SpawnRowName.ToString())
			: FString::Printf(TEXT("Pet 소환 거부 · 슬롯 가득 참 (%s)"), *SpawnRowName.ToString());
		return;
	}
	if (Request.Action == EAction::RemovePet || Request.Action == EAction::GiveStatItem || Request.Action == EAction::GiveWeaponItem)
	{
		const auto* Entry = InitialManager->GetPetList().FindByPredicate([&Request](const APetCompanionCharacter* Pet)
		{
			return IsManagedPetValid(Pet) && Pet->GetPetInstanceId() == Request.PetId;
		});
		APetCompanionCharacter* TargetPet = Entry ? Entry->Get() : nullptr;
		if (!IsValid(TargetPet))
		{
			LastPetActionMessage = TEXT("대상 Pet을 찾을 수 없음");
			return;
		}

		if (Request.Action == EAction::RemovePet)
		{
			const FString Name = TargetPet->GetPetRowName().ToString();
			InitialManager->RemovePet(TargetPet);
			LastPetActionMessage = FString::Printf(TEXT("Pet 제거 요청 (%s)"), *Name);
			return;
		}
		if (Request.Action == EAction::GiveStatItem)
		{
			const bool bOk = InitialManager->TryGiveItemToPet(TargetPet, {EItemType::Stat, Request.RowName});
			LastPetActionMessage = FString::Printf(TEXT("스탯 지급 %s (%s)"),
				bOk ? TEXT("완료") : TEXT("실패"), *Request.RowName.ToString());
			return;
		}
		if (UPetItemComponent* ItemComp = TargetPet->GetItemComponent(); IsValid(ItemComp))
		{
			const TWeakObjectPtr<UPetDebugComponent> WeakThis(this);
			const TWeakObjectPtr<UPetManagerComponent> WeakManager(InitialManager);
			const TWeakObjectPtr<APetCompanionCharacter> WeakPet(TargetPet);
			const FName WeaponRow = Request.RowName;
			const FGuid ReqId = ItemComp->RequestWeaponPreparation(WeaponRow,
				[WeakThis, WeakManager, WeakPet, WeaponRow](FGuid Id, bool bPrepared)
				{
					UPetManagerComponent* Mgr = WeakManager.Get();
					APetCompanionCharacter* Pet = WeakPet.Get();
					const bool bGranted = bPrepared && IsValid(Mgr) && IsValid(Pet)
						&& Mgr->TryGivePreparedWeaponToPet(Pet, WeaponRow, Id);
					if (UPetDebugComponent* Comp = WeakThis.Get())
					{
						Comp->LastPetActionMessage = FString::Printf(TEXT("무기 지급 %s (%s)"),
							bGranted ? TEXT("완료") : TEXT("실패"), *WeaponRow.ToString());
					}
				});
			LastPetActionMessage = ReqId.IsValid()
				? FString::Printf(TEXT("무기 준비 중 (%s)"), *WeaponRow.ToString())
				: FString::Printf(TEXT("무기 준비 요청 거부 (%s)"), *WeaponRow.ToString());
		}
		return;
	}
	if (Request.Action >= EAction::CommandFollow && Request.Action <= EAction::CommandUseSkill)
	{
		FPetCommand Command;
		bool bShouldDispatch = true;
		switch (Request.Action)
		{
		case EAction::CommandFollow:
			Command.Kind = EPetCommandKind::SetTactic;
			Command.Tactic = EPetTactic::Follow;
			break;
		case EAction::CommandFree:
			Command.Kind = EPetCommandKind::SetTactic;
			Command.Tactic = EPetTactic::Free;
			break;
		case EAction::CommandGuard:
		{
			Command.Kind = EPetCommandKind::SetTactic;
			Command.Tactic = EPetTactic::Guard;
			const APawn* OwnerPawn = PC ? PC->GetPawn() : nullptr;
			const UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
			FNavLocation Projected;
			if (!IsValid(OwnerPawn) || !NavSys
				|| !NavSys->ProjectPointToNavigation(OwnerPawn->GetActorLocation(), Projected, FVector(200.f, 200.f, 300.f)))
			{
				bShouldDispatch = false;
				LastPetActionMessage = TEXT("Guard Nav 투영 실패");
			}
			else
			{
				Command.GuardLocation = Projected.Location;
			}
			break;
		}
		case EAction::CommandStopToggle:
		{
			bool bAnySelected = false;
			bool bAllStopped = true;
			for (int32 SlotIdx = 1; SlotIdx <= 4; ++SlotIdx)
			{
				if (!InitialManager->IsAllSlotsSelected() && InitialManager->GetSelectedSlot() != SlotIdx)
				{
					continue;
				}
				if (const APetCompanionCharacter* Pet = InitialManager->GetPetInSlot(SlotIdx); IsValid(Pet))
				{
					bAnySelected = true;
					bAllStopped &= Pet->GetCommandState().bStop;
				}
			}
			Command.Kind = EPetCommandKind::SetStop;
			Command.bEnabled = bAnySelected ? !bAllStopped : true;
			break;
		}
		case EAction::CommandAutoSkillToggle:
		{
			bool bAnySelected = false;
			bool bAllAutoSkill = true;
			for (int32 SlotIdx = 1; SlotIdx <= 4; ++SlotIdx)
			{
				if (!InitialManager->IsAllSlotsSelected() && InitialManager->GetSelectedSlot() != SlotIdx)
				{
					continue;
				}
				if (const APetCompanionCharacter* Pet = InitialManager->GetPetInSlot(SlotIdx); IsValid(Pet))
				{
					bAnySelected = true;
					bAllAutoSkill &= Pet->GetCommandState().bAutoSkill;
				}
			}
			Command.Kind = EPetCommandKind::SetAutoSkill;
			Command.bEnabled = bAnySelected ? !bAllAutoSkill : true;
			break;
		}
		case EAction::CommandRecall:
			Command.Kind = EPetCommandKind::Recall;
			break;
		case EAction::CommandReset:
			Command.Kind = EPetCommandKind::Reset;
			break;
		case EAction::CommandAttackFocus:
			Command.Kind = EPetCommandKind::Attack;
			if (IsValid(PC))
			{
				if (const TOptional<FPetCommandFocus> Focus = PC->CaptureFocusTarget(); Focus.IsSet())
				{
					Command.Enemy = Focus->Enemy.IsCurrent() ? Focus->Enemy : FCombatTargetRef::Capture(Focus->Actor.Get());
					if (!Command.Enemy.Actor.IsValid())
					{
						Command.Enemy.Actor = Focus->Actor;
					}
				}
			}
			break;
		case EAction::CommandUseSkill:
		{
			const UPetActiveSkillDataAsset* Skill = nullptr;
			for (int32 SlotIdx = 1; SlotIdx <= 4; ++SlotIdx)
			{
				if (!InitialManager->IsAllSlotsSelected() && InitialManager->GetSelectedSlot() != SlotIdx)
				{
					continue;
				}
				const APetCompanionCharacter* Pet = InitialManager->GetPetInSlot(SlotIdx);
				const UPetCombatComponent* Combat = IsValid(Pet) ? Pet->GetCombatComponent() : nullptr;
				if (const UPetActiveSkillDataAsset* Candidate = IsValid(Combat) ? Combat->GetEffectiveActiveSkill() : nullptr)
				{
					Skill = Candidate;
					if (Pet->IsPetReady() && Pet->IsPetAlive() && Combat->GetActiveSkillCooldownRemaining() <= 0.f)
					{
						break;
					}
				}
			}
			Command.Kind = (Skill && Skill->Target == EPetActiveSkillTarget::Self)
				? EPetCommandKind::SupportSkill : EPetCommandKind::EnemySkill;
			Command.SkillId = Skill ? Skill->SkillId : NAME_None;
			if (IsValid(PC))
			{
				if (const TOptional<FPetCommandFocus> Focus = PC->CaptureFocusTarget(); Focus.IsSet())
				{
					Command.Enemy = Focus->Enemy.IsCurrent() ? Focus->Enemy : FCombatTargetRef::Capture(Focus->Actor.Get());
					if (!Command.Enemy.Actor.IsValid())
					{
						Command.Enemy.Actor = Focus->Actor;
					}
				}
			}
			break;
		}
		default:
			bShouldDispatch = false;
			break;
		}

		if (bShouldDispatch)
		{
			const TArray<FPetCommandDispatchResult> Dispatched = InitialManager->DispatchSelected(Command);
			LastPetActionMessage = FString::Printf(TEXT("명령 %s 발령 · 수신 슬롯 %d개 (Seq %llu)"),
				UTF8_TO_TCHAR(GetCommandKindLabel(Command.Kind)),
				Dispatched.Num(),
				InitialManager->GetLastOrderSequence());
		}
		return;
	}
	TArray<FGuid> TargetIds;
	for (const APetCompanionCharacter* Pet : InitialManager->GetPetList())
	{
		if (IsManagedPetValid(Pet) && (Request.bApplyToAll || Pet->GetPetInstanceId() == Request.PetId))
		{
			TargetIds.Add(Pet->GetPetInstanceId());
		}
	}

	// 각 API 호출 뒤 목록이 바뀔 수 있어 다음 대상은 현재 목록에서 다시 확인
	int32 Applied = 0;
	for (const FGuid& PetId : TargetIds)
	{
		World = GetWorld();
		UPetManagerComponent* CurrentManager = World ? GetLocalPetManager(World->GetFirstPlayerController()) : nullptr;
		if (!IsValid(CurrentManager) || CurrentManager != InitialManager)
		{
			break;
		}
		const auto* Entry = CurrentManager->GetPetList().FindByPredicate([&PetId](const APetCompanionCharacter* Pet)
		{
			return IsManagedPetValid(Pet) && Pet->GetPetInstanceId() == PetId;
		});
		APetCompanionCharacter* Pet = Entry ? Entry->Get() : nullptr;
		if (!IsValid(Pet) || !Pet->HasAuthority())
		{
			continue;
		}
		if (Request.Action != EAction::RemoveItem && (!Pet->IsPetReady() || !Pet->IsPetAlive()))
		{
			continue;
		}

		switch (Request.Action)
		{
		case EAction::SetInvincibility:
			Pet->SetCanBeDamaged(!Request.bInvincible);
			++Applied;
			break;
		case EAction::Damage:
			Applied += Pet->TakeDamage(Request.Amount, FDamageEvent(), nullptr, nullptr) > 0.f ? 1 : 0;
			break;
		case EAction::Heal:
			Applied += Pet->Heal(Request.Amount) > 0.f ? 1 : 0;
			break;
		case EAction::RemoveItem:
			if (Request.ItemInstanceId.IsValid() && IsValid(Pet->GetItemComponent()) && IsValid(Pet->GetStatComponent()))
			{
				Applied += CurrentManager->TryRemoveItemFromPet(Pet, Request.ItemInstanceId) ? 1 : 0;
			}
			break;
		default:
			break;
		}
	}

	// 조작 결과를 공통 상태 줄에 표시
	if (Request.Action == EAction::RemoveItem)
	{
		LastPetActionMessage = Applied > 0 ? TEXT("아이템 제거 완료") : TEXT("아이템 제거 요청 거부");
	}
	else
	{
		const TCHAR* Label = Request.Action == EAction::Damage ? TEXT("피해")
			: Request.Action == EAction::Heal ? TEXT("회복") : Request.bInvincible ? TEXT("무적 켜기") : TEXT("무적 끄기");
		const int32 Candidates = Request.bApplyToAll ? TargetIds.Num() : 1;
		LastPetActionMessage = FString::Printf(TEXT("%s · 적용 %d / 건너뜀 %d"), Label, Applied, Candidates - Applied);
	}
}
#endif
