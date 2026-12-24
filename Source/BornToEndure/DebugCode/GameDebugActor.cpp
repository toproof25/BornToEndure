// Fill out your copyright notice in the Description page of Project Settings.

/**
 * @file GameDebugActor.cpp
 * @brief 게임 종합 디버그를 렌더링하고 플레이어와 게임 진행 요청을 게임 API에 전달합니다.
 */

#include "DebugCode/GameDebugActor.h"

#if !UE_BUILD_SHIPPING
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Component/EnemyDetectorComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Core/DefaultPlayerController.h"
#include "DebugCode/PetDebugComponent.h"
#include "Subsystem/EffectSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "ImGuiModule.h"
#include "Misc/Crc.h"
#include "PlayerState/CombatPlayerState.h"
#include "TimerManager.h"
#include "imgui.h"
#if WITH_EDITOR
#include "NavigationData.h"
#include "NavigationSystem.h"
#endif
#endif

AGameDebugActor::AGameDebugActor()
{
	PrimaryActorTick.bCanEverTick = false;
#if !UE_BUILD_SHIPPING
	PetDebugComponent = CreateDefaultSubobject<UPetDebugComponent>(TEXT("PetDebugComponent"));
#endif
}

void AGameDebugActor::BeginPlay()
{
	Super::BeginPlay();

#if !UE_BUILD_SHIPPING
	WindowTitle = FString::Printf(TEXT("게임 종합 디버그 | %s###GameDebug_%s"), *GetName(), *GetPathName());
	LastActionMessage = TEXT("대기");
	if (!GIsAutomationTesting && FImGuiModule::IsAvailable() && IsValid(GetWorld()))
	{
		ImGuiDelegateHandle = FImGuiDelegates::OnWorldDebug(GetWorld()).AddUObject(this, &AGameDebugActor::DrawDebugWindow);
	}
	else if (!GIsAutomationTesting)
	{
		UE_LOG(LogTemp, Warning, TEXT("[AGameDebugActor] ImGui 모듈 또는 월드가 유효하지 않아 디버그 창을 등록할 수 없습니다."));
	}
#endif
}

void AGameDebugActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
#if !UE_BUILD_SHIPPING
	if (FImGuiModule::IsAvailable() && IsValid(GetWorld()) && ImGuiDelegateHandle.IsValid())
	{
		FImGuiDelegates::OnWorldDebug(GetWorld()).Remove(ImGuiDelegateHandle);
	}
	ImGuiDelegateHandle.Reset();
	WindowTitle.Reset();
	LastActionMessage.Reset();
#if WITH_EDITOR
	// 디버그 액터만 제거된 경우에도 해당 표적 회수
	ABaseEnemyCharacter* Target = ManualEnemyTarget.Get();
	ManualEnemyTarget.Reset();
	if (IsValid(Target) && IsValid(GetWorld()) && !GetWorld()->bIsTearingDown)
	{
		Target->Destroy();
	}
#endif
#endif
	Super::EndPlay(EndPlayReason);
}

#if !UE_BUILD_SHIPPING
namespace
{
constexpr int32 DebugExperienceSmallAmount = 100;
constexpr int32 DebugExperienceAmount = 1000;
constexpr int32 DebugGoldAmount = 100;

#if WITH_EDITOR
bool CanUseManualEnemyTarget(const UWorld* World)
{
	return IsValid(World) && !World->bIsTearingDown && World->WorldType == EWorldType::PIE
		&& World->GetNetMode() == NM_Standalone && !GIsAutomationTesting
		&& UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) == TEXT("/Game/Maps/PetTest");
}

bool CanSelectedPetReachGround(UNavigationSystemV1& Navigation, const APetCompanionCharacter& Pet, const FVector& Ground)
{
	const FVector Start = Pet.GetNavAgentLocation();
	const ANavigationData* NavData = Navigation.GetNavDataForProps(Pet.GetNavAgentPropertiesRef(), Start);
	FNavLocation Projected;
	if (!NavData || !Navigation.ProjectPointToNavigation(Ground, Projected, FVector(100., 100., 150.), NavData))
	{
		return false;
	}
	FPathFindingQuery Query(&Pet, *NavData, Start, Projected.Location, NavData->GetDefaultQueryFilter());
	Query.SetAllowPartialPaths(false);
	const FPathFindingResult Path = Navigation.FindPathSync(Query);
	return Path.IsSuccessful() && !Path.IsPartial();
}
#endif

ImU32 GetEnemyStatusColor(FGameplayTag StatusTag)
{
	static const TMap<FName, ImU32> Colors = {
		{TEXT("Combat.Status.Burning"), IM_COL32(255, 166, 71, 255)},
		{TEXT("Combat.Status.Wet"), IM_COL32(112, 155, 255, 255)},
		{TEXT("Combat.Status.Frostbite"), IM_COL32(125, 226, 255, 255)},
		{TEXT("Combat.Status.Poisoned"), IM_COL32(173, 231, 97, 255)},
		{TEXT("Combat.Status.Bleeding"), IM_COL32(255, 107, 118, 255)},
		{TEXT("Combat.Status.Plague"), IM_COL32(207, 147, 255, 255)}
	};
	if (const ImU32* Color = Colors.Find(StatusTag.GetTagName()))
	{
		return *Color;
	}

	const uint32 Hash = FCrc::StrCrc32(*StatusTag.ToString());
	float Red, Green, Blue;
	ImGui::ColorConvertHSVtoRGB(static_cast<float>(Hash % 360) / 360.0f, 0.45f, 1.0f, Red, Green, Blue);
	return ImGui::ColorConvertFloat4ToU32(ImVec4(Red, Green, Blue, 1.0f));
}
}

void AGameDebugActor::DrawDebugWindow()
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || IsActorBeingDestroyed() || ImGui::GetCurrentContext() == nullptr)
	{
		return;
	}

	EGameDebugAction RequestedAction = EGameDebugAction::None;
	APlayerController* PlayerController = World->GetFirstPlayerController();
	PetDebugComponent->SyncPets(PlayerController);
	ImGui::SetNextWindowSize(ImVec2(780.f, 540.f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin(TCHAR_TO_UTF8(*WindowTitle)))
	{
		if (ImGui::BeginTabBar("GameDebugTabs", ImGuiTabBarFlags_FittingPolicyScroll))
		{
			if (ImGui::BeginTabItem("게임 진행"))
			{
				RequestedAction = DrawGameFlowTab(World->GetAuthGameMode<ABornToEndureGameModeBase>());
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("플레이어"))
			{
				RequestedAction = DrawPlayerTab();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Pet 관리"))
			{
				PetDebugComponent->DrawManagementTab();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Enemy"))
			{
				DrawActiveWorldEnemies();
				ImGui::Separator();
				ImGui::Checkbox("Enemy 상태이상 표시", &bShowEnemyStatusOverlays);
#if WITH_EDITOR
				RequestedAction = DrawEnemyTab();
#endif
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
	}
	ImGui::End();
	if (bShowEnemyStatusOverlays)
	{
		DrawEnemyStatusOverlays(PlayerController);
	}
	PetDebugComponent->DrawPetOverlays(PlayerController);
	PetDebugComponent->DrawPetDebugShapes();
	PetDebugComponent->ApplyPendingAction();

	// Finish all ImGui stacks before invoking a game operation.
	if (RequestedAction != EGameDebugAction::None)
	{
		ExecuteGameAction(RequestedAction);
	}
}

#if WITH_EDITOR
AGameDebugActor::EGameDebugAction AGameDebugActor::DrawEnemyTab()
{
	if (!CanUseManualEnemyTarget(GetWorld()))
	{
		return EGameDebugAction::None;
	}

	if (!ManualEnemyMessage.IsEmpty())
	{
		ImGui::TextUnformatted(TCHAR_TO_UTF8(*ManualEnemyMessage));
	}
	if (const ABaseEnemyCharacter* Target = ManualEnemyTarget.Get())
	{
		ImGui::Text("HP %.0f | 유효 피격 %u회", Target->GetManualDebugTargetHealth(), Target->GetManualDebugTargetHitCount());
		return ImGui::Button("테스트 적 제거") ? EGameDebugAction::RemoveManualEnemy : EGameDebugAction::None;
	}
	return ImGui::Button("테스트 적 생성") ? EGameDebugAction::SpawnManualEnemy : EGameDebugAction::None;
}

void AGameDebugActor::ExecuteManualEnemyAction(EGameDebugAction Action)
{
	UWorld* World = GetWorld();
	if (!CanUseManualEnemyTarget(World) || !HasAuthority())
	{
		return;
	}
	if (ABaseEnemyCharacter* ExistingTarget = ManualEnemyTarget.Get())
	{
		if (Action == EGameDebugAction::RemoveManualEnemy)
		{
			if (ExistingTarget->Destroy())
			{
				ManualEnemyTarget.Reset();
				ManualEnemyMessage = TEXT("테스트 적 제거 완료");
			}
			else
			{
				ManualEnemyMessage = TEXT("테스트 적 제거 실패");
			}
		}
		return;
	}
	if (Action != EGameDebugAction::SpawnManualEnemy)
	{
		return;
	}

	// 로컬 플레이어 전방 지면 및 선택된 펫의 경로 확인
	const APlayerController* Controller = World->GetFirstPlayerController();
	const APlayerCharacter* Player = IsValid(Controller) && Controller->IsLocalController()
		? Cast<APlayerCharacter>(Controller->GetPawn()) : nullptr;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!IsValid(Player) || !Navigation)
	{
		ManualEnemyMessage = TEXT("플레이어 또는 NavMesh 준비 필요");
		return;
	}
	const FVector Forward = Controller->GetControlRotation().Vector().GetSafeNormal2D();
	FNavLocation Ground;
	if (Forward.IsNearlyZero() || !Navigation->ProjectPointToNavigation(
		Player->GetNavAgentLocation() + Forward * 500., Ground, FVector(120., 120., 250.)))
	{
		ManualEnemyMessage = TEXT("전방에 생성 가능한 NavMesh 지면 없음");
		return;
	}

	if (const UPetManagerComponent* Manager = Player->GetPetManagerComp(); IsValid(Manager))
	{
		const APetCompanionCharacter* SelectedPet = Manager->GetPetInSlot(Manager->GetSelectedSlot());
		for (const APetCompanionCharacter* Pet : Manager->GetPetList())
		{
			if (IsValid(Pet) && Pet->IsPetReady() && Pet->IsPetAlive()
				&& (Manager->IsAllSlotsSelected() || SelectedPet == Pet)
				&& !CanSelectedPetReachGround(*Navigation, *Pet, Ground.Location))
			{
				ManualEnemyMessage = TEXT("선택한 펫에서 생성 지점까지 연결된 NavMesh 없음");
				return;
			}
		}
	}

	ManualEnemyTarget = ABaseEnemyCharacter::SpawnManualDebugTarget(*World, Ground.Location);
	ManualEnemyMessage = ManualEnemyTarget.IsValid()
		? TEXT("테스트 적 생성 완료") : TEXT("테스트 적 생성 실패 · 충돌 및 Enemy Blueprint 확인");
}
#endif

void AGameDebugActor::DrawEnemyStatusOverlays(APlayerController* PlayerController) const
{
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 기본 ImGui 캔버스에서 게임 뷰포트 영역으로 클리핑
	int32 ViewWidth = 0;
	int32 ViewHeight = 0;
	PlayerController->GetViewportSize(ViewWidth, ViewHeight);
	if (ViewWidth <= 0 || ViewHeight <= 0)
	{
		return;
	}

	const ImVec2 Origin = ImGui::GetMainViewport()->Pos;
	const ImVec2 ViewEnd(Origin.x + ViewWidth, Origin.y + ViewHeight);
	constexpr double HeadOffsetCm = 20.0;
	constexpr float Padding = 3.0f;
	const float LineHeight = ImGui::GetTextLineHeightWithSpacing();
	ImDrawList* DrawList = ImGui::GetForegroundDrawList();
	DrawList->PushClipRect(Origin, ViewEnd, true);

	// 화면에 들어온 활성 Enemy의 상태만 조회
	TArray<UCombatStatusEffectComponent::FActiveStatusDebugInfo> Statuses;
	for (TActorIterator<ABaseEnemyCharacter> It(GetWorld()); It; ++It)
	{
		const ABaseEnemyCharacter* Enemy = *It;
		if (Enemy->IsActorBeingDestroyed() || Enemy->IsHidden() || !Enemy->IsCombatReady())
		{
			continue;
		}

		const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
		const FVector Head = Capsule->GetComponentLocation()
			+ FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight() + HeadOffsetCm);
		FVector2D Screen;
		if (!PlayerController->ProjectWorldLocationToScreen(Head, Screen, false) || Screen.ContainsNaN()
			|| Screen.X < 0.0 || Screen.Y < 0.0 || Screen.X >= ViewWidth || Screen.Y >= ViewHeight)
		{
			continue;
		}

		const UCombatStatusEffectComponent* StatusComponent = Enemy->FindComponentByClass<UCombatStatusEffectComponent>();
		if (!IsValid(StatusComponent))
		{
			continue;
		}
		StatusComponent->GetActiveStatusDebugInfo(Statuses);
		Statuses.Sort([](const auto& Left, const auto& Right)
		{
			return Left.StatusTag.GetTagName().LexicalLess(Right.StatusTag.GetTagName());
		});

		// 태그별 텍스트를 머리 위에 중앙 정렬
		const float CenterX = Origin.x + static_cast<float>(Screen.X);
		float TextY = Origin.y + static_cast<float>(Screen.Y) - Padding - LineHeight * Statuses.Num();
		for (const UCombatStatusEffectComponent::FActiveStatusDebugInfo& Status : Statuses)
		{
			const FString Tag = Status.StatusTag.ToString();
			const FString Name = Tag.StartsWith(TEXT("Combat.Status."), ESearchCase::CaseSensitive)
				? Tag.RightChop(UE_ARRAY_COUNT(TEXT("Combat.Status.")) - 1) : Tag;
			FString Label = FString::Printf(TEXT("%s ×%d · %.1fs"), *Name, Status.Stacks, Status.RemainingSeconds);
			if (Status.NextDamageInSeconds.IsSet())
			{
				Label += FString::Printf(TEXT(" · 다음 피해 %.1fs"), Status.NextDamageInSeconds.GetValue());
			}

			const FTCHARToUTF8 Text(*Label);
			const ImVec2 TextSize = ImGui::CalcTextSize(Text.Get());
			const ImVec2 TextPos(CenterX - TextSize.x * 0.5f, TextY);
			DrawList->AddRectFilled(ImVec2(TextPos.x - Padding, TextPos.y),
				ImVec2(TextPos.x + TextSize.x + Padding, TextPos.y + LineHeight), IM_COL32(16, 18, 23, 205));
			DrawList->AddText(TextPos, GetEnemyStatusColor(Status.StatusTag), Text.Get());
			TextY += LineHeight;
		}
	}
	DrawList->PopClipRect();
}

AGameDebugActor::EGameDebugAction AGameDebugActor::DrawGameFlowTab(ABornToEndureGameModeBase* GameMode)
{
	const bool bCanCall = IsValid(GameMode) && !GameMode->IsActorBeingDestroyed() && GameMode->HasActorBegunPlay();
	DrawGameStatus(bCanCall ? GameMode : nullptr);
#if WITH_EDITOR && UE_BUILD_DEVELOPMENT
	// 이전 개체의 연출이 비교에 섞이지 않도록 시작 전에만 변경
	if (bCanCall && GetWorld()->WorldType == EWorldType::PIE && !GIsAutomationTesting)
	{
		if (UEffectSubsystem* Effects = GetWorld()->GetSubsystem<UEffectSubsystem>())
		{
			ImGui::BeginDisabled(GameMode->GetGameState() != EGameState::WatingToStart);
			ImGui::Checkbox("전투 효과 끄기", &Effects->bSuppressCombatCues);
			ImGui::EndDisabled();
		}
	}
#endif
	ImGui::Separator();
	EGameDebugAction Action = EGameDebugAction::None;
	ImGui::BeginDisabled(!bCanCall);
	if (ImGui::Button("게임 시작", ImVec2(125.0f, 0.0f)))
	{
		Action = EGameDebugAction::StartGame;
	}
	ImGui::SameLine();
	if (ImGui::Button("게임 종료", ImVec2(125.0f, 0.0f)))
	{
		Action = EGameDebugAction::EndGame;
	}
	ImGui::EndDisabled();
	const bool bCanSkip = bCanCall && GameMode->CanSkipToNextWave();
	ImGui::BeginDisabled(!bCanSkip);
	if (ImGui::Button("다음 웨이브로 건너뛰기", ImVec2(260.0f, 0.0f)))
	{
		Action = EGameDebugAction::SkipToNextWave;
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
	{
		ImGui::SetTooltip("진행 중인 웨이브를 넘기거나 현재 준비 대기 시간을 생략합니다.");
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!bCanCall);
	if (ImGui::Button("안내 배너 테스트"))
	{
		Action = EGameDebugAction::BroadcastTestAnnouncement;
	}
	ImGui::EndDisabled();

	const bool bCanSpawnMerchant = bCanCall && GameMode->GetGameState() == EGameState::Playing
		&& GameMode->IsPeriodicMerchantEnabled() && !GameMode->HasActiveSpawnedMerchant();
	const bool bCanDespawnMerchant = bCanCall && GameMode->HasActiveSpawnedMerchant();
	ImGui::BeginDisabled(!bCanSpawnMerchant);
	if (ImGui::Button("상인 즉시 소환", ImVec2(125.0f, 0.0f)))
	{
		Action = EGameDebugAction::SpawnMerchantNow;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!bCanDespawnMerchant);
	if (ImGui::Button("상인 퇴장", ImVec2(125.0f, 0.0f)))
	{
		Action = EGameDebugAction::DespawnMerchantNow;
	}
	ImGui::EndDisabled();
	ImGui::TextDisabled("최근 호출: %s", TCHAR_TO_UTF8(*LastActionMessage));
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("호출 기록입니다. 실제 처리 결과는 출력 로그를 확인하세요.");
	}
	return Action;
}

AGameDebugActor::EGameDebugAction AGameDebugActor::DrawPlayerTab()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const APlayerCharacter* Player = IsValid(Controller) && Controller->IsLocalController()
		? Cast<APlayerCharacter>(Controller->GetPawn()) : nullptr;
	if (!IsValid(Player) || Player->IsActorBeingDestroyed())
	{
		ImGui::TextDisabled("로컬 플레이어 대기 중");
		return EGameDebugAction::None;
	}

	// 현재 Pawn과 PlayerState의 조회 상태
	const UPlayerHealthComponent* Health = Player->GetPlayerHealthComp();
	const ACombatPlayerState* State = Player->GetPlayerState<ACombatPlayerState>();
	const UPlayerExperienceComponent* Experience = IsValid(State) ? State->GetPlayerExperienceComponent() : nullptr;
	const bool bHasHealth = IsValid(Health) && Health->HasBegunPlay();
	const bool bHasExperience = IsValid(Experience) && Experience->HasBegunPlay();
	const auto DrawProgress = [](const TCHAR* Label, float Current, float Maximum, const ImVec4& Color)
	{
		const float Fraction = Maximum > 0.f ? FMath::Clamp(Current / Maximum, 0.f, 1.f) : 0.f;
		const FString Text = FString::Printf(TEXT("%s %.0f / %.0f"), Label, Current, Maximum);
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Color);
		ImGui::ProgressBar(Fraction, ImVec2(-1.f, 22.f), TCHAR_TO_UTF8(*Text));
		ImGui::PopStyleColor();
	};

	ImGui::TextUnformatted(TCHAR_TO_UTF8(*Player->GetName()));
	if (bHasExperience)
	{
		ImGui::Text("레벨 %d    골드 %d", Experience->GetCurrentLevel(), Experience->GetCurrentGold());
	}
	else
	{
		ImGui::TextDisabled("레벨·골드 확인 불가");
	}

	if (bHasHealth)
	{
		DrawProgress(TEXT("체력"), Health->GetCurrentHealth(), Health->GetMaxHealth(), ImVec4(0.76f, 0.23f, 0.25f, 1.f));
	}
	else
	{
		ImGui::TextDisabled("체력 확인 불가");
	}
	if (bHasExperience)
	{
		DrawProgress(TEXT("EXP"), Experience->GetCurrentEXP(), Experience->GetMaxExpForLevelUpFloat(), ImVec4(0.23f, 0.53f, 0.32f, 1.f));
		if (Experience->HasLevelExpCurve())
		{
			ImGui::TextDisabled("EXP 커브: %s", TCHAR_TO_UTF8(*Experience->GetLevelExpCurveRowName().ToString()));
		}
		else
		{
			ImGui::TextDisabled("EXP 커브: 미지정 (기본값 %.0f)", Experience->GetMaxExpForLevelUpFloat());
		}
	}
	else
	{
		ImGui::TextDisabled("EXP 확인 불가");
	}

	// 무적과 성장 요청 예약
	ImGui::SeparatorText("테스트 조작");
	EGameDebugAction Action = EGameDebugAction::None;
	if (bHasHealth)
	{
		ImGui::Text("무적 %s", Health->GetIsInvincible() ? "켜짐" : "꺼짐");
	}
	else
	{
		ImGui::TextDisabled("무적 확인 불가");
	}
	const bool bCanEditHealth = bHasHealth && Player->HasAuthority();
	ImGui::BeginDisabled(!bCanEditHealth || Health->GetIsInvincible());
	if (ImGui::Button("무적 켜기"))
	{
		Action = EGameDebugAction::EnableInvincibility;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!bCanEditHealth || !Health->GetIsInvincible());
	if (ImGui::Button("무적 끄기"))
	{
		Action = EGameDebugAction::DisableInvincibility;
	}
	ImGui::EndDisabled();

	const bool bCanEditExperience = bHasExperience && State->HasAuthority() && Player->HasAuthority();
	ImGui::BeginDisabled(!bCanEditExperience);
	if (ImGui::Button("레벨업 +1"))
	{
		Action = EGameDebugAction::LevelUp;
	}
	ImGui::SameLine();
	if (ImGui::Button("EXP +100"))
	{
		Action = EGameDebugAction::AddExperienceSmall;
	}
	ImGui::SameLine();
	if (ImGui::Button("EXP +1,000"))
	{
		Action = EGameDebugAction::AddExperience;
	}
	ImGui::SameLine();
	if (ImGui::Button("골드 +100"))
	{
		Action = EGameDebugAction::AddGold;
	}
	ImGui::EndDisabled();
	if (!Player->HasAuthority())
	{
		ImGui::TextDisabled("조작에 서버 권한 필요");
	}
	if (!LastActionMessage.IsEmpty())
	{
		ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*LastActionMessage));
	}

	DrawStoreStatus();
	DrawNearbyEnemies(*Player);
	DrawOwnedPets(*Player);
	return Action;
}

void AGameDebugActor::DrawStoreStatus() const
{
	if (!ImGui::CollapsingHeader("상점 상태"))
	{
		return;
	}
	const ADefaultPlayerController* PC = Cast<ADefaultPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!IsValid(PC))
	{
		ImGui::TextDisabled("PlayerController 없음");
		return;
	}
	ImGui::Text("열림: %s", PC->IsItemStoreOpen() ? "예" : "아니오");
	if (const APetCompanionCharacter* StorePet = PC->GetSelectedStorePet(); IsValid(StorePet))
	{
		ImGui::SameLine();
		ImGui::Text("| 대상 Pet: %s", TCHAR_TO_UTF8(*StorePet->GetPetRowName().ToString()));
	}
	const TArray<FItemDataHandle>& Offers = PC->GetStoreOffers();
	const TArray<bool>& Sold = PC->GetStoreSoldFlags();
	if (Offers.IsEmpty())
	{
		ImGui::TextDisabled("진열 상품 없음");
		return;
	}
	for (int32 Index = 0; Index < Offers.Num(); ++Index)
	{
		const char* TypeLabel = Offers[Index].ItemType == EItemType::Stat ? "스탯" : "무기";
		const bool bIsSold = Sold.IsValidIndex(Index) && Sold[Index];
		ImGui::BulletText("[%d] [%s] %s%s", Index, TypeLabel,
			TCHAR_TO_UTF8(*Offers[Index].ItemRowName.ToString()), bIsSold ? " (품절)" : "");
	}
}

void AGameDebugActor::DrawActiveWorldEnemies() const
{
	TMap<FString, int32> Counts;
	int32 ActiveTotal = 0;
	for (TActorIterator<ABaseEnemyCharacter> It(GetWorld()); It; ++It)
	{
		const ABaseEnemyCharacter* Enemy = *It;
		if (IsValid(Enemy) && !Enemy->IsActorBeingDestroyed() && !Enemy->IsHidden() && Enemy->IsCombatReady())
		{
			++Counts.FindOrAdd(Enemy->GetClass()->GetName());
			++ActiveTotal;
		}
	}

	ImGui::Text("월드 활성 적: %d", ActiveTotal);
	Counts.KeySort(TLess<FString>());
	if (ActiveTotal > 0 && ImGui::BeginTable("ActiveWorldEnemies", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
	{
		ImGui::TableSetupColumn("적 클래스");
		ImGui::TableSetupColumn("활성 수량");
		ImGui::TableHeadersRow();
		for (const auto& [ClassName, Count] : Counts)
		{
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*ClassName));
			ImGui::TableSetColumnIndex(1);
			ImGui::Text("%d", Count);
		}
		ImGui::EndTable();
	}
}

void AGameDebugActor::DrawNearbyEnemies(const APlayerCharacter& Player) const
{
	if (!ImGui::CollapsingHeader("주변 적 감지", ImGuiTreeNodeFlags_DefaultOpen))
	{
		return;
	}

	const UEnemyDetectorComponent* Detector = Player.FindComponentByClass<UEnemyDetectorComponent>();
	if (!IsValid(Detector))
	{
		ImGui::TextDisabled("적 감지 데이터 확인 불가");
		return;
	}

	// 감지 캐시에서 현재 유효한 적만 집계
	TMap<FString, int32> Counts;
	int32 Total = 0;
	for (const TWeakObjectPtr<ABaseEnemyCharacter>& Entry : Detector->GetCachedEnemies())
	{
		const ABaseEnemyCharacter* Enemy = Entry.Get();
		if (IsValid(Enemy) && !Enemy->IsActorBeingDestroyed())
		{
			++Counts.FindOrAdd(Enemy->GetClass()->GetName());
			++Total;
		}
	}

	ImGui::Text("감지된 적 %d", Total);
	Counts.KeySort(TLess<FString>());
	if (Total > 0 && ImGui::BeginTable("DetectedEnemies", 2, ImGuiTableFlags_RowBg))
	{
		ImGui::TableSetupColumn("적 클래스");
		ImGui::TableSetupColumn("수량");
		ImGui::TableHeadersRow();
		for (const auto& [ClassName, Count] : Counts)
		{
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::TextUnformatted(TCHAR_TO_UTF8(*ClassName));
			ImGui::TableSetColumnIndex(1);
			ImGui::Text("%d", Count);
		}
		ImGui::EndTable();
	}
}

void AGameDebugActor::DrawOwnedPets(const APlayerCharacter& Player) const
{
	if (!ImGui::CollapsingHeader("소유 Pet", ImGuiTreeNodeFlags_DefaultOpen))
	{
		return;
	}

	const UPetManagerComponent* Manager = Player.GetPetManagerComp();
	if (!IsValid(Manager))
	{
		ImGui::TextDisabled("소유 Pet 확인 불가");
		return;
	}

	// 현재 소유 Pet 요약
	int32 Total = 0;
	for (const APetCompanionCharacter* Pet : Manager->GetPetList())
	{
		if (IsValid(Pet) && !Pet->IsActorBeingDestroyed())
		{
			++Total;
		}
	}
	ImGui::Text("보유 %d", Total);
	for (const APetCompanionCharacter* Pet : Manager->GetPetList())
	{
		if (IsValid(Pet) && !Pet->IsActorBeingDestroyed())
		{
			const FText Name = Pet->GetPetName();
			const FString DisplayName = Name.IsEmpty() ? Pet->GetName() : Name.ToString();
			ImGui::BulletText("%s · %s", TCHAR_TO_UTF8(*DisplayName), Pet->IsPetAlive() ? "생존" : "다운");
		}
	}
}

void AGameDebugActor::DrawGameStatus(ABornToEndureGameModeBase* GameMode)
{
	if (!GameMode)
	{
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "게임 모드 없음");
		ImGui::TextDisabled("BornToEndureGameModeBase가 있는 서버 월드가 필요합니다.");
		return;
	}

	const EGameState State = GameMode->GetGameState();
	const char* StateLabel = "알 수 없음";
	ImVec4 StateColor(0.6f, 0.6f, 0.6f, 1.0f);
	switch (State)
	{
	case EGameState::WatingToStart: StateLabel = "시작 대기"; break;
	case EGameState::Playing: StateLabel = "진행 중"; StateColor = ImVec4(0.3f, 0.9f, 0.4f, 1.0f); break;
	case EGameState::Paused: StateLabel = "일시정지"; StateColor = ImVec4(1.0f, 0.75f, 0.2f, 1.0f); break;
	case EGameState::GameOver: StateLabel = "게임 오버"; StateColor = ImVec4(1.0f, 0.4f, 0.4f, 1.0f); break;
	default: break;
	}
	ImGui::TextColored(StateColor, "● %s", StateLabel);
	ImGui::SameLine(190.0f);
	ImGui::Text("WAVE %02d", GameMode->GetCurrentWave());
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("%s", TCHAR_TO_UTF8(*GameMode->GetPathName()));
	}
	const FWaveDifficultyValues& Difficulty = GameMode->GetCurrentWaveDifficulty();
	ImGui::TextDisabled("배율  체력 x%.2f  공격 x%.2f  방어 x%.2f",
		Difficulty.HealthMultiplier, Difficulty.AttackMultiplier, Difficulty.DefenseMultiplier);
	ImGui::TextDisabled("      속도 x%.2f  경험치 x%.2f  골드 x%.2f",
		Difficulty.SpeedMultiplier, Difficulty.ExpMultiplier, Difficulty.GoldMultiplier);
	if (GameMode->IsPreStartCountdownActive())
	{
		ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "자동 시작 대기: %.1f초", GameMode->GetPreStartCountdownRemaining());
	}

	const double WorldTime = GetWorld()->GetTimeSeconds();
	if (State != EGameState::WatingToStart && GameMode->GetStartPlayTime() <= WorldTime)
	{
		const double Elapsed = WorldTime - GameMode->GetStartPlayTime();
		const int32 Minutes = FMath::FloorToInt(Elapsed / 60.0);
		const int32 Seconds = FMath::FloorToInt(FMath::Fmod(Elapsed, 60.0));
		ImGui::Text("경과  %02d:%02d", Minutes, Seconds);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("시작 시각 기준. 게임 종료 후에도 증가할 수 있습니다.");
	}
	else
	{
		ImGui::TextDisabled("경과  --:--");
	}

	ImGui::Spacing();
	const FTimerHandle& WaveTimer = GameMode->GetWaveTimerHandle();
	const FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	const bool bExists = TimerManager.TimerExists(WaveTimer);
	const bool bActive = bExists && TimerManager.IsTimerActive(WaveTimer);
	const bool bPaused = bExists && TimerManager.IsTimerPaused(WaveTimer);
	const ImVec4 TimerColor = bActive ? ImVec4(0.3f, 0.9f, 0.4f, 1.0f)
		: bPaused ? ImVec4(1.0f, 0.75f, 0.2f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
	ImGui::TextColored(TimerColor, "● 웨이브 타이머: %s", bActive ? "진행" : bPaused ? "일시정지" : bExists ? "대기" : "꺼짐");
	if (bExists)
	{
		const float Rate = TimerManager.GetTimerRate(WaveTimer);
		const float Remaining = TimerManager.GetTimerRemaining(WaveTimer);
		const float Progress = Rate > 0.0f ? FMath::Clamp(1.0f - Remaining / Rate, 0.0f, 1.0f) : 0.0f;
		const FString Overlay = FString::Printf(TEXT("%.1f / %.1f초"), Remaining, Rate);
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, TimerColor);
		ImGui::ProgressBar(Progress, ImVec2(-1.0f, 22.0f), TCHAR_TO_UTF8(*Overlay));
		ImGui::PopStyleColor();
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("남은 시간 / 타이머 주기. 다음 호출 함수는 조회할 수 없습니다.");
	}
	else
	{
		ImGui::ProgressBar(0.0f, ImVec2(-1.0f, 22.0f), "--");
	}

	// 주기적 상인 상태 표시
	ImGui::Spacing();
	if (!GameMode->IsPeriodicMerchantEnabled())
	{
		ImGui::TextDisabled("● 주기적 상인: 비활성");
	}
	else if (GameMode->HasActiveSpawnedMerchant())
	{
		ImGui::TextColored(ImVec4(0.35f, 0.9f, 1.0f, 1.0f), "● 떠돌이 상인: 출현 중 (남은 %.1f초, 세대 %u)",
			GameMode->GetMerchantActiveRemaining(), GameMode->GetMerchantSpawnGeneration());
	}
	else if (GameMode->GetMerchantNextSpawnRemaining() > 0.f)
	{
		ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "● 떠돌이 상인: 다음 등장까지 %.1f초",
			GameMode->GetMerchantNextSpawnRemaining());
	}
	else
	{
		ImGui::TextDisabled("● 떠돌이 상인: 대기 중");
	}
}

void AGameDebugActor::ExecuteGameAction(EGameDebugAction Action)
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || IsActorBeingDestroyed())
	{
		return;
	}
#if WITH_EDITOR
	if (Action == EGameDebugAction::SpawnManualEnemy || Action == EGameDebugAction::RemoveManualEnemy)
	{
		ExecuteManualEnemyAction(Action);
		return;
	}
#endif
	const bool bChangeInvincibility = Action == EGameDebugAction::EnableInvincibility
		|| Action == EGameDebugAction::DisableInvincibility;
	if (bChangeInvincibility || Action == EGameDebugAction::LevelUp
		|| Action == EGameDebugAction::AddExperienceSmall || Action == EGameDebugAction::AddExperience
		|| Action == EGameDebugAction::AddGold)
	{
		// 요청 시점의 로컬 대상과 권한 재검증
		const APlayerController* Controller = World->GetFirstPlayerController();
		APlayerCharacter* Player = IsValid(Controller) && Controller->IsLocalController()
			? Cast<APlayerCharacter>(Controller->GetPawn()) : nullptr;
		if (!IsValid(Player) || Player->IsActorBeingDestroyed() || !Player->HasAuthority())
		{
			LastActionMessage = TEXT("조작 가능한 로컬 플레이어 없음");
			return;
		}
		if (bChangeInvincibility)
		{
			UPlayerHealthComponent* Health = Player->GetPlayerHealthComp();
			if (IsValid(Health) && Health->HasBegunPlay())
			{
				const bool bEnable = Action == EGameDebugAction::EnableInvincibility;
				Health->SetInvincible(bEnable);
				LastActionMessage = bEnable ? TEXT("무적 켜짐") : TEXT("무적 꺼짐");
			}
			else
			{
				LastActionMessage = TEXT("체력 컴포넌트 준비 대기 중");
			}
			return;
		}

		ACombatPlayerState* State = Player->GetPlayerState<ACombatPlayerState>();
		UPlayerExperienceComponent* Experience = IsValid(State) && State->HasAuthority()
			? State->GetPlayerExperienceComponent() : nullptr;
		if (!IsValid(Experience) || !Experience->HasBegunPlay())
		{
			LastActionMessage = TEXT("성장 데이터 준비 대기 중");
			return;
		}

		// 실제 지급 API의 결과 반영
		switch (Action)
		{
		case EGameDebugAction::LevelUp:
			LastActionMessage = Experience->TryGrantDebugLevel() ? TEXT("레벨업 반영") : TEXT("레벨업 요청 거부");
			break;
		case EGameDebugAction::AddExperienceSmall:
			LastActionMessage = Experience->TryAddDebugExperience(DebugExperienceSmallAmount)
				? TEXT("EXP +100 반영") : TEXT("EXP 지급 요청 거부");
			break;
		case EGameDebugAction::AddExperience:
			LastActionMessage = Experience->TryAddDebugExperience(DebugExperienceAmount)
				? TEXT("EXP +1,000 반영") : TEXT("EXP 지급 요청 거부");
			break;
		case EGameDebugAction::AddGold:
			LastActionMessage = Experience->TryAddDebugGold(DebugGoldAmount)
				? TEXT("골드 +100 반영") : TEXT("골드 지급 요청 거부");
			break;
		default:
			break;
		}
		return;
	}
	ABornToEndureGameModeBase* GameMode = World->GetAuthGameMode<ABornToEndureGameModeBase>();
	if (!IsValid(GameMode) || GameMode->IsActorBeingDestroyed() || !GameMode->HasActorBegunPlay())
	{
		LastActionMessage = TEXT("실패 · 게임 모드 없음");
		return;
	}

	// Record the request before calling out; APIs return void and do not report success.
	switch (Action)
	{
	case EGameDebugAction::StartGame:
		LastActionMessage = TEXT("StartGame()");
		GameMode->StartGame();
		break;
	case EGameDebugAction::EndGame:
		LastActionMessage = TEXT("EndGame()");
		GameMode->EndGame();
		break;
	case EGameDebugAction::SpawnMerchantNow:
		LastActionMessage = GameMode->TrySpawnPeriodicMerchantNow() ? TEXT("상인 즉시 소환 완료") : TEXT("상인 소환 불가");
		break;
	case EGameDebugAction::DespawnMerchantNow:
		LastActionMessage = GameMode->DespawnActiveMerchant(EMerchantDespawnReason::ManualDebug)
			? TEXT("상인 퇴장 완료") : TEXT("퇴장할 활성 상인 없음");
		break;
	case EGameDebugAction::BroadcastTestAnnouncement:
	{
		FGameAnnouncementData Notice;
		Notice.Title = FText::FromString(TEXT("테스트 이벤트 안내"));
		Notice.Subtitle = FText::FromString(TEXT("상점·보스·웨이브 공용 배너 확인"));
		Notice.DurationSeconds = 2.5f;
		Notice.Kind = EGameAnnouncementKind::Generic;
		GameMode->BroadcastAnnouncement(Notice);
		LastActionMessage = TEXT("안내 배너 방송 완료");
		break;
	}
	case EGameDebugAction::SkipToNextWave:
		if (GameMode->CanSkipToNextWave())
		{
			const int32 PreviousWave = GameMode->GetCurrentWave();
			const bool bSkipped = GameMode->SkipToNextWave();
			const int32 NewWave = IsValid(GameMode) ? GameMode->GetCurrentWave() : PreviousWave;
			const TCHAR* Result = !bSkipped ? TEXT("실패")
				: NewWave > PreviousWave ? TEXT("반영") : TEXT("준비 대기 생략");
			LastActionMessage = FString::Printf(TEXT("스킵 %d → %d (%s)"),
				PreviousWave, NewWave, Result);
		}
		else
		{
			LastActionMessage = TEXT("건너뛰기 불가");
		}
		break;
	default:
		break;
	}
}
#endif
