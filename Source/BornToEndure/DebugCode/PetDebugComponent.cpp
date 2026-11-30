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
#include "imgui.h"

namespace
{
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
		ImGui::Text("%s | %s", TCHAR_TO_UTF8(*Pet.GetPetName().ToString()),
			Pet.GetLifeState() == EPetLifeState::Alive ? "Alive" : "Downed");
		if (IsValid(Stats))
		{
			ImGui::Text("HP %.1f / %.1f", Stats->GetCurrentHealth(), Stats->GetFinalStat(EPetStatType::MaxHealth));
		}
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
				PetDisplayOptions.FindOrAdd(Pet->GetPetInstanceId());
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
	const bool bShowAll = ImGui::Button("전체 켜기");
	ImGui::SameLine();
	const bool bHideAll = ImGui::Button("전체 끄기");
	if (bShowAll || bHideAll)
	{
		for (auto& Entry : PetDisplayOptions)
		{
			Entry.Value.bShowOverlay = bShowAll;
		}
	}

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
		ImGui::Checkbox("오버레이", &Options.bShowOverlay);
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
	if (!SelectedPet)
	{
		return;
	}

	ImGui::Separator();
	const FGuid PetId = SelectedPet->GetPetInstanceId();
	FPetDisplayOptions& Options = PetDisplayOptions.FindChecked(PetId);
	ImGui::Checkbox("상세 오버레이", &Options.bShowDetails);
	ImGui::Checkbox("타깃 선", &Options.bShowTargetLine);
	ImGui::SameLine();
	ImGui::Checkbox("공격 범위 표시", &Options.bShowAttackRange);

	// 선택 Pet의 테스트 요청 예약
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

	DrawPetSummary(*SelectedPet);
	DrawPetDetails(*SelectedPet);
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

void UPetDebugComponent::DrawPetDetails(const APetCompanionCharacter& Pet) const
{
	const AAIController* AI = Cast<AAIController>(Pet.GetController());
	const UBrainComponent* Brain = AI ? AI->GetBrainComponent() : nullptr;
	const UPetCombatComponent* Combat = Pet.GetCombatComponent();
	const AActor* Target = Combat ? Combat->GetCurrentTarget() : nullptr;
	const ABaseWeapon* Weapon = Combat ? Combat->DefaultWeaponClassTest.Get() : nullptr;
	ImGui::Text("AI: %s (%s)", TCHAR_TO_UTF8(*GetNameSafe(AI)), Brain && Brain->IsRunning() ? "실행 중" : "정지");
	ImGui::Text("Owner: %s", TCHAR_TO_UTF8(*GetNameSafe(Pet.GetOwner())));
	ImGui::Text("타깃: %s", TCHAR_TO_UTF8(*GetNameSafe(Target)));
	ImGui::Text("공격 범위: %.1f cm", Pet.GetAttackRange());
	ImGui::Text("장착 무기: %s", TCHAR_TO_UTF8(*GetNameSafe(Weapon ? Weapon->GetClass() : nullptr)));
	ImGui::Text("공격 속성: %s", Weapon ? TCHAR_TO_UTF8(*Weapon->GetAttackElement().ToString()) : "-");

	if (const UPetItemComponent* Items = Pet.GetItemComponent())
	{
		ImGui::TextUnformatted("보유 무기");
		for (const FPetItemInstance& Item : Items->GetOwnedItems())
		{
			if (Item.ItemDataHandle.ItemType == EItemType::Weapon)
			{
				ImGui::BulletText("%s", TCHAR_TO_UTF8(*Item.ItemDataHandle.ItemRowName.ToString()));
			}
		}

		ImGui::Text("활성 시너지 (%d)", Items->GetActiveSynergies().Num());
		for (const UPetSynergyDataAsset* Synergy : Items->GetActiveSynergies())
		{
			if (IsValid(Synergy))
			{
				ImGui::BulletText("%s", TCHAR_TO_UTF8(*Synergy->SynergyName.ToString()));
			}
		}
	}

	ImGui::TextUnformatted("최종 스탯");
	for (const auto& Stat : Pet.GetFinalStats())
	{
		const FString StatName = UEnum::GetValueAsString(Stat.Key);
		ImGui::BulletText("%s: %.2f", TCHAR_TO_UTF8(*StatName), Stat.Value);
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
				DrawDebugLine(World, Pet->GetActorLocation(), Target->GetActorLocation(), FColor::Yellow);
			}
		}
		if (Options->bShowAttackRange)
		{
			const float Range = Pet->GetAttackRange();
			if (FMath::IsFinite(Range) && Range > 0.f)
			{
				DrawDebugCircle(World, Pet->GetActorLocation(), Range, 48, FColor::Cyan,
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
