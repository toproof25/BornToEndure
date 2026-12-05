/**
 * @file PetDebugComponent.cpp
 * @brief PetManager의 현재 Pet을 ImGui에 표시하고 테스트 요청을 전투 API에 전달합니다.
 */
#include "DebugCode/PetDebugComponent.h"

#if !UE_BUILD_SHIPPING
#include "AIController.h"
#include "BrainComponent.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Components/CapsuleComponent.h"
#include "Data/PetSynergyDataAsset.h"
#include "DrawDebugHelpers.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Item/Weapon/BaseWeapon.h"
#include "Stat/PetStatTypes.h"
#include "imgui.h"

namespace
{
	static void DrawActiveSkillInfo(const FPetActiveSkillDebugInfo& Info)
	{
		const TCHAR* State = Info.bLoading ? TEXT("준비 중") : Info.bLoadFailed ? TEXT("로드 실패")
			: Info.SkillId.IsNone() ? TEXT("미지정") : TEXT("준비");
		ImGui::Text("스킬 %s · %s", TCHAR_TO_UTF8(*Info.SkillId.ToString()), TCHAR_TO_UTF8(State));
		ImGui::Text("사거리 %.0f cm · 반경 %.0f cm · 쿨다운 %.1f / %.1f초",
			Info.RangeCm, Info.RadiusCm, Info.CooldownRemaining, Info.CooldownSeconds);
		if (!Info.CastingSkillId.IsNone())
		{
			ImGui::Text("시전 중 %s · %.1f초", TCHAR_TO_UTF8(*Info.CastingSkillId.ToString()), Info.CastRemaining);
		}
		ImGui::Text("기본 %s · 교체 출처 %s", TCHAR_TO_UTF8(*Info.DefaultSkillId.ToString()), TCHAR_TO_UTF8(*Info.SourceId.ToString()));
		if (Info.bHealingAreaActive)
		{
			ImGui::TextUnformatted("회복 장판 활성");
		}
		for (const auto& Effect : Info.TimedEffects)
		{
			ImGui::Text("버프 %s · %.1f초", TCHAR_TO_UTF8(*Effect.Key.ToString()), Effect.Value);
		}
		if (Info.bGuaranteesHitEffects)
		{
			ImGui::TextUnformatted("적중 효과 확률 보정 활성");
		}
	}

	const ImVec4 LabelColor(0.76f, 0.79f, 0.83f, 1.f);
	const ImVec4 HealthColor(0.48f, 0.86f, 0.57f, 1.f);
	const ImVec4 DownedColor(1.f, 0.43f, 0.43f, 1.f);
	const ImVec4 DetailValueColor(0.55f, 0.85f, 1.f, 1.f);

	const UPetManagerComponent* GetLocalPetManager(const APlayerController* Controller)
	{
		const APlayerCharacter* Player = IsValid(Controller) && Controller->IsLocalController()
			? Cast<APlayerCharacter>(Controller->GetPawn()) : nullptr;
		return IsValid(Player) && !Player->IsActorBeingDestroyed() ? Player->GetPetManagerComp() : nullptr;
	}

	bool IsManagedPetValid(const APetCompanionCharacter* Pet)
	{
		return IsValid(Pet) && !Pet->IsActorBeingDestroyed() && Pet->GetPetInstanceId().IsValid();
	}

	void DrawPetSummary(const APetCompanionCharacter& Pet)
	{
		const UPetStatComponent* Stats = Pet.GetStatComponent();
		const bool bAlive = Pet.GetLifeState() == EPetLifeState::Alive;
		const ImVec4& StateColor = bAlive ? HealthColor : DownedColor;
		ImGui::TextUnformatted(TCHAR_TO_UTF8(*Pet.GetPetName().ToString()));
		ImGui::SameLine();
		ImGui::TextColored(StateColor, "%s", bAlive ? "Alive" : "Downed");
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

void UPetDebugComponent::SyncPets(APlayerController* PlayerController)
{
	const UPetManagerComponent* Manager = GetLocalPetManager(PlayerController);
	TSet<FGuid> CurrentPetIds;
	if (IsValid(Manager))
	{
		for (const APetCompanionCharacter* Pet : Manager->GetPetList())
		{
			if (IsManagedPetValid(Pet))
			{
				CurrentPetIds.Add(Pet->GetPetInstanceId());
			}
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

void UPetDebugComponent::DrawManagementTab()
{
	const UPetManagerComponent* Manager = GetLocalPetManager(GetWorld()->GetFirstPlayerController());
	if (!IsValid(Manager) || PetDisplayOptions.IsEmpty())
	{
		ImGui::TextDisabled("표시할 Pet 없음");
		return;
	}

	// 전체 표시 설정 및 개별 Pet 선택
	const bool bShowAll = ImGui::Button("오버레이 전체 켜기");
	ImGui::SameLine();
	const bool bHideAll = ImGui::Button("오버레이 전체 끄기");
	if (bShowAll || bHideAll)
	{
		for (auto& Entry : PetDisplayOptions)
		{
			Entry.Value.bShowOverlay = bShowAll;
		}
	}

	ImGui::Spacing();
	if (!ImGui::BeginTable("PetManagement", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
	{
		return;
	}
	ImGui::TableSetupColumn("Pet 목록 / 오버레이", ImGuiTableColumnFlags_WidthStretch, 0.38f);
	ImGui::TableSetupColumn("선택 상세", ImGuiTableColumnFlags_WidthStretch, 0.62f);
	ImGui::TableHeadersRow();
	ImGui::TableNextRow();
	ImGui::TableSetColumnIndex(0);

	const APetCompanionCharacter* SelectedPet = nullptr;
	for (const APetCompanionCharacter* Pet : Manager->GetPetList())
	{
		if (!IsManagedPetValid(Pet))
		{
			continue;
		}

		const FGuid PetId = Pet->GetPetInstanceId();
		FPetDisplayOptions& Options = PetDisplayOptions.FindChecked(PetId);
		const FString Label = Pet->GetPetName().ToString() + TEXT("###") + PetId.ToString();
		ImGui::PushID(TCHAR_TO_UTF8(*PetId.ToString()));
		ImGui::Checkbox("##Overlay", &Options.bShowOverlay);
		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("오버레이 표시");
		}
		ImGui::SameLine();
		const FColor Color = Options.DebugColor;
		ImGui::ColorButton("##PetColor", ImVec4(Color.R / 255.f, Color.G / 255.f, Color.B / 255.f, 1.f),
			ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(ImGui::GetFontSize(), ImGui::GetFontSize()));
		ImGui::SameLine();
		if (ImGui::Selectable(TCHAR_TO_UTF8(*Label), SelectedPetId == PetId))
		{
			SelectedPetId = PetId;
		}
		ImGui::PopID();
		if (SelectedPetId == PetId)
		{
			SelectedPet = Pet;
		}
	}
	ImGui::TableSetColumnIndex(1);
	if (!SelectedPet)
	{
		ImGui::TextDisabled("목록에서 Pet을 선택하세요");
		ImGui::EndTable();
		return;
	}

	DrawPetSummary(*SelectedPet);
	ImGui::Spacing();
	ImGui::SeparatorText("표시 설정");
	const FGuid PetId = SelectedPet->GetPetInstanceId();
	FPetDisplayOptions& Options = PetDisplayOptions.FindChecked(PetId);
	ImGui::Checkbox("상세 오버레이", &Options.bShowDetails);
	ImGui::Checkbox("타깃 선", &Options.bShowTargetLine);
	ImGui::Checkbox("공격 범위 표시", &Options.bShowAttackRange);

	// 선택 Pet의 테스트 요청 예약
	ImGui::Spacing();
	ImGui::SeparatorText("테스트 조작");
	ImGui::BeginDisabled(!SelectedPet->HasAuthority() || !SelectedPet->IsPetReady() || !SelectedPet->IsPetAlive());
	bool bInvincible = !SelectedPet->CanBeDamaged();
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

	DrawPetDetails(*SelectedPet);
	ImGui::EndTable();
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
		if (!Options || !Options->bShowOverlay)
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
			DrawPetSummary(*Pet);
			if (Options->bShowDetails)
			{
				DrawPetDetails(*Pet);
			}
		}
		ImGui::End();
	}
}

void UPetDebugComponent::DrawActiveSkillsTab()
{
	const UWorld* World = GetWorld();
	const UPetManagerComponent* Manager = World ? GetLocalPetManager(World->GetFirstPlayerController()) : nullptr;
	if (!Manager)
	{
		return;
	}
	for (const APetCompanionCharacter* Pet : Manager->GetPetList())
	{
		const UPetCombatComponent* Combat = IsManagedPetValid(Pet) ? Pet->GetCombatComponent() : nullptr;
		if (Combat)
		{
			ImGui::SeparatorText(TCHAR_TO_UTF8(*Pet->GetName()));
			DrawActiveSkillInfo(Combat->GetActiveSkillDebugInfo());
		}
	}
}

void UPetDebugComponent::DrawPetDetails(const APetCompanionCharacter& Pet) const
{
	const AAIController* AI = Cast<AAIController>(Pet.GetController());
	const UBrainComponent* Brain = AI ? AI->GetBrainComponent() : nullptr;
	const UPetCombatComponent* Combat = Pet.GetCombatComponent();
	const AActor* Target = Combat ? Combat->GetCurrentTarget() : nullptr;
	const ABaseWeapon* Weapon = Combat ? Combat->DefaultWeaponClassTest.Get() : nullptr;
	const auto DrawDetail = [](const char* Label, const FString& Value)
	{
		ImGui::TextColored(LabelColor, "%s", Label);
		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Text, DetailValueColor);
		ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Value));
		ImGui::PopStyleColor();
	};

	// 전투 상태와 최종 스탯 구획
	ImGui::Spacing();
	ImGui::SeparatorText("전투 상태");
	DrawDetail("AI", FString::Printf(TEXT("%s (%s)"), *GetNameSafe(AI),
		Brain && Brain->IsRunning() ? TEXT("실행 중") : TEXT("정지")));
	DrawDetail("소유자", GetNameSafe(Pet.GetOwner()));
	DrawDetail("타깃", GetNameSafe(Target));
	DrawDetail("공격 범위", FString::Printf(TEXT("%.1f cm"), Pet.GetAttackRange()));
	DrawPetStats(Pet.GetFinalStats());
	if (Combat)
	{
		ImGui::SeparatorText("액티브 스킬");
		DrawActiveSkillInfo(Combat->GetActiveSkillDebugInfo());
	}

	ImGui::Spacing();
	ImGui::SeparatorText("무기 및 시너지");
	DrawDetail("장착 무기", GetNameSafe(Weapon ? Weapon->GetClass() : nullptr));
	DrawDetail("공격 속성", Weapon ? Weapon->GetAttackElement().ToString() : FString(TEXT("-")));

	if (const UPetItemComponent* Items = Pet.GetItemComponent())
	{
		ImGui::Spacing();
		ImGui::TextColored(LabelColor, "보유 무기");
		ImGui::PushStyleColor(ImGuiCol_Text, DetailValueColor);
		for (const FPetItemInstance& Item : Items->GetOwnedItems())
		{
			if (Item.ItemDataHandle.ItemType == EItemType::Weapon)
			{
				ImGui::BulletText("%s", TCHAR_TO_UTF8(*Item.ItemDataHandle.ItemRowName.ToString()));
			}
		}
		ImGui::PopStyleColor();

		ImGui::Spacing();
		ImGui::TextColored(LabelColor, "활성 시너지 (%d)", Items->GetActiveSynergies().Num());
		ImGui::PushStyleColor(ImGuiCol_Text, DetailValueColor);
		for (const UPetSynergyDataAsset* Synergy : Items->GetActiveSynergies())
		{
			if (IsValid(Synergy))
			{
				ImGui::BulletText("%s", TCHAR_TO_UTF8(*Synergy->SynergyName.ToString()));
			}
		}
		ImGui::PopStyleColor();
	}
}

void UPetDebugComponent::DrawPetDebugShapes()
{
	const UWorld* World = GetWorld();
	const UPetManagerComponent* Manager = GetLocalPetManager(World->GetFirstPlayerController());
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

		if (Options->bShowTargetLine)
		{
			const UPetCombatComponent* Combat = Pet->GetCombatComponent();
			const AActor* Target = Combat ? Combat->GetCurrentTarget() : nullptr;
			if (IsValid(Target) && !Target->IsActorBeingDestroyed() && Target->GetWorld() == World)
			{
				DrawDebugLine(World, Pet->GetActorLocation(), Target->GetActorLocation(), Options->DebugColor);
			}
		}
		if (Options->bShowAttackRange)
		{
			const float Range = Pet->GetAttackRange();
			if (FMath::IsFinite(Range) && Range > 0.f)
			{
				DrawDebugCircle(World, Pet->GetActorLocation(), Range, 48, Options->DebugColor,
					false, -1.f, 0, 1.f, FVector::ForwardVector, FVector::RightVector, false);
			}
		}
	}
}

void UPetDebugComponent::ApplyPendingAction()
{
	const FPendingPetAction Request = PendingPetAction;
	PendingPetAction = {};
	if (Request.Action == FPendingPetAction::EAction::None)
	{
		return;
	}

	// 현재 소유 목록과 조작 가능 상태 재검증
	const UPetManagerComponent* Manager = GetLocalPetManager(GetWorld()->GetFirstPlayerController());
	if (!IsValid(Manager))
	{
		return;
	}
	for (APetCompanionCharacter* Pet : Manager->GetPetList())
	{
		if (!IsManagedPetValid(Pet) || Pet->GetPetInstanceId() != Request.PetId
			|| !Pet->HasAuthority() || !Pet->IsPetReady() || !Pet->IsPetAlive())
		{
			continue;
		}

		// 전투·HP API로 테스트 요청 전달
		switch (Request.Action)
		{
		case FPendingPetAction::EAction::SetInvincibility:
			Pet->SetCanBeDamaged(!Request.bInvincible);
			break;
		case FPendingPetAction::EAction::Damage:
			Pet->TakeDamage(Request.Amount, FDamageEvent(), nullptr, nullptr);
			break;
		case FPendingPetAction::EAction::Heal:
			Pet->Heal(Request.Amount);
			break;
		default:
			break;
		}
		return;
	}
}
#endif
