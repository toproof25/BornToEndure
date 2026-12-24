# Game Flow and Session

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`). Map world overrides (`MainLobby.umap`, `PetTest.umap`), Blueprint GameMode/Controller CDOs (`BP_BornToEndureGameInstance`, `BP_BornToEndureGameModeBase`, `BP_DefaultGameModeBase`, `BP_DefaultPlayerController`, `BP_LobbyPlayerController`), `CT_WaveDifficulty`, and `DT_EnemySpawnWave` row data are **unverified (UE-MCP unavailable during the original inspection)**.

## 1. Purpose and Boundaries

This system manages cross-level session persistence, Lobby-to-Gameplay starter Pet handoff, GameMode wave progression and difficulty scaling, enemy spawner coordination, PlayerController session/input mode arbitration, and per-run combat damage statistics.

**Responsibilities:**
- Registering global DataTables into `UItemPoolSubsystem` and carrying starter Pet selection across level travel (`UBornToEndureGameInstance`).
- Lobby UI bootstrapping and gameplay level travel (`ALobbyPlayerController`).
- Gameplay wave timer loop, CurveTable difficulty evaluation, and spawner orchestration (`ABornToEndureGameModeBase`, `AEnemySpawnDirector`, `AEnemySpawner`).
- Input mode transitions, pause coordination, focus target storage, and death/travel teardown (`ADefaultPlayerController`).
- Per-run per-Pet-instance granular combat damage/kill statistics (plus legacy species totals) and `UPlayerExperienceComponent` ownership (`ACombatPlayerState`).

**Exclusions:**
- Player pawn movement, health, interaction, EXP/Gold progression, and Merchant Store transaction logic belong to [Player and Progression](./PlayerAndProgression.md).
- Enemy damage handling and pooling internals belong to [Enemies and Status Effects](./EnemiesAndStatusEffects.md) and [Object Pooling and Effect Streaming](./PoolingAndEffects.md).
- UMG widget internals belong to [User Interface](./UserInterface.md).

---

## 2. Structure and Entry Points

| Class | Role | Source Path |
|---|---|---|
| `UBornToEndureGameInstance` (`UGameInstance`) | Initializes `UItemPoolSubsystem` with Pet/Stat/Weapon DataTables; owns single-use starter Pet travel handoff and `OnTravelFailure` recovery (`Init`, `Shutdown`, `SelectStarterPet`, `ResetStarterPetSelection`, `QueueStarterPetTravel`, `TakePendingStarterPet`) | `Source/BornToEndure/Core/BornToEndureGameInstance.h`, `Source/BornToEndure/Core/BornToEndureGameInstance.cpp` |
| `ABornToEndureGameModeBase` (`AGameModeBase`) | Active gameplay wave/state & periodic merchant controller (`BeginPlay`, `StartGame`, `EndGame`, `StartWave`, `EndWave`, `SkipToNextWave`, `SetSpawnEnemies`, `UpdateWaveDifficulty`, `BroadcastAnnouncement`, `TrySpawnPeriodicMerchantNow`, `DespawnActiveMerchant`, `HandleMerchantActorEndPlay`, `SetMerchantSpawnLocationProvider`, configurable `bAutoStartGameOnBeginPlay`/`PreStartDelaySeconds`/`WaveWarmupSeconds`/`MerchantSpawnSettings`) | `Source/BornToEndure/Core/BornToEndureGameModeBase.h`, `Source/BornToEndure/Core/BornToEndureGameModeBase.cpp` |
| `AMerchantSpawnPoint` / `IMerchantSpawnLocationProvider` / `FDefaultMerchantSpawnLocationProvider` | Designer-placeable weighted candidate point (`bEnabled`, `Weight`, `PointId`) and strategy abstraction resolving `RandomReachable` (NavMesh + clearance), `FixedCandidatePoints`, or `FixedPointsWithRandomFallback` transforms for periodic Merchant spawns | `Source/BornToEndure/Actors/MerchantSpawnPoint.{h,cpp}`, `Source/BornToEndure/Core/MerchantSpawnTypes.h`, `Source/BornToEndure/Core/MerchantSpawnLocationResolver.{h,cpp}` |
| `ADefaultGameModeBase` (`AGameModeBase`) | Legacy stub (logs only in `BeginPlay`/`InitializeGame`); `Config/DefaultEngine.ini` still sets `GlobalDefaultGameMode` to `BP_DefaultGameModeBase` (Blueprint parent unverified without UE-MCP; see [Data and Asset Contracts](../Reference/DataAndAssetContracts.md#4-custom-collision-channels-and-engine-defaults)) | `Source/BornToEndure/Core/DefaultGameModeBase.h`, `Source/BornToEndure/Core/DefaultGameModeBase.cpp` |
| `ALobbyPlayerController` (`APlayerController`) | Resets starter Pet selection, mounts `ULobbyWidget`, sets UI-only input, and initiates gameplay travel (`BeginPlay`, `TravelToGameplayLevel`) | `Source/BornToEndure/Core/LobbyPlayerController.h`, `Source/BornToEndure/Core/LobbyPlayerController.cpp` |
| `ADefaultPlayerController` (`APlayerController`) | Gameplay controller coordinating HUD creation, Enhanced Input mapping context, input modes (`SetGameInputMode`, `SetUIInputMode`, `SetGameAndUIInputMode`, `RestoreGameInputMode`), `TravelToLobbyLevel`, `HandleTabToggleInput`, `HandlePlayerDeath`, `LevelUpHandler`, store flow, and Pet command focus (`SetFocusTarget`, `ClearFocusTarget`, `CaptureFocusTarget`) | `Source/BornToEndure/Core/DefaultPlayerController.h`, `Source/BornToEndure/Core/DefaultPlayerController.cpp` |
| `ACombatPlayerState` (`APlayerState`) | Owns `UPlayerExperienceComponent` and aggregates per-Pet-instance GUID granular combat statistics (`PetInstanceCombatStats`, `RecordEnemyRewardStats`, `ResetCombatStats`, `GetSortedPetInstanceCombatStats`, `GetTotalRunDamage`, `GetTotalRunKills`, `EndPlay` cleanup) alongside legacy species damage totals (`PetDamageStats`, `UpdateDamageStats`) | `Source/BornToEndure/PlayerState/CombatPlayerState.h`, `Source/BornToEndure/PlayerState/CombatPlayerState.cpp`, `Source/BornToEndure/Data/CombatStatisticsTypes.{h,cpp}` |
| `AEnemySpawnDirector` (`AActor`) | Collects level `AEnemySpawner`s, initializes shared enemy pool (`PoolSize = 32`), resolves `Wave_%02d` rows from `DT_EnemySpawnWave` + `DT_EnemyData`, and owns preload, global cadence and active life tracking | `Source/BornToEndure/Actors/EnemySpawnDirector.h`, `Source/BornToEndure/Actors/EnemySpawnDirector.cpp` |
| `AEnemySpawner` (`AActor`) | Placement and pool checkout for a selected roster entry (`PrepareSpawn`, `FindSpawnLocation`) | `Source/BornToEndure/Item/EnemySpawner.h`, `Source/BornToEndure/Item/EnemySpawner.cpp` |

---

## 3. Execution and Data Flow

### 3.1 Session Bootstrap and Lobby-to-Gameplay Handoff

```mermaid
sequenceDiagram
    participant GI as UBornToEndureGameInstance
    participant Pool as UItemPoolSubsystem
    participant LobbyPC as ALobbyPlayerController
    participant LobbyUI as ULobbyWidget / Selection
    participant Player as APlayerCharacter
    participant PetMgr as UPetManagerComponent

    GI->>Pool: Init(): InitializePetDataTable & Stat/Weapon DataTables
    LobbyPC->>GI: BeginPlay(): ResetStarterPetSelection()
    LobbyUI->>GI: SelectStarterPet(RowName)
    LobbyUI->>LobbyPC: OnStartButtonClicked -> TravelToGameplayLevel()
    LobbyPC->>GI: QueueStarterPetTravel(MapPackageName)
    LobbyPC->>LobbyPC: OpenLevelBySoftObjectPtr(GameplayLevel)
    Note over GI: OnTravelFailure clears PendingStarterPetMap\nwhile preserving SelectedStarterPetRowName
    Player->>GI: BeginPlay/PossessedBy -> TakePendingStarterPet(World, Row)
    Player->>PetMgr: RequestSpawnAndAddPet(RowName, PetBaseDataAsset)
```

- **PIE compatibility:** `TakePendingStarterPet` normalizes the world package name with `UWorld::RemovePIEPrefix(World->GetPackage()->GetName())` before comparing against `PendingStarterPetMap`, then consumes (clears) `PendingStarterPetMap` once.
- **Race-safe starter spawn:** `APlayerCharacter::TrySpawnStarterPet` runs from both `BeginPlay` and `PossessedBy`, gated on `HasAuthority() && HasActorBegunPlay() && PlayerController && PlayerController->IsLocalController()`, ensuring execution regardless of possession/BeginPlay ordering.

### 3.2 Gameplay Wave Loop and Enemy Spawning

1. GameMode creates a reward run ID at explicit start, resolves the current row and samples difficulty at clamped curve keys. Legacy content can omit unassigned handles. A sequence with an explicit final marker requires all six. Above the terminal row, the actual wave number continues to advance while the roster repeats.
2. The director copies and validates the selected rows, then requests their Game bundles under a new preparation generation. Cancellation invalidates the generation and releases the pending handle. A complete bundle publishes the prepared rows and notifies GameMode. GameMode starts the authored duration after both readiness and the 10-second warmup. Skip during warmup satisfies the warmup gate for the current wave.
3. The director owns one timer at the row's spawn interval and draws from the weighted roster per attempt. It rotates spawn points and reserves capacity against its tracked live generations. The spawner checks navigability and capsule clearance, initializes the checked-out Enemy and binds progression. The director transfers the reservation to the life before enabling collision. Each live Enemy retains the prepared streamable handle through retirement.
4. Wave advancement releases wave-level preparation while surviving lives retain their assets and capacity slots. EndGame cancels preparation and returns owned lives. Failed placement, stale work and missing rows do not replace active lives or restart an older roster.

### 3.3 Input Mode Coordination (`ADefaultPlayerController`)

| Method | Input Mode | Cursor | Move / Look Ignore | Pause (`SetPause`) | Primary Caller(s) |
|---|---|---|---|---|---|
| `SetGameInputMode()` / `RestoreGameInputMode()` | `FInputModeGameOnly` (`ConsumeCaptureMouseDown=false`) | Hidden | Reset | `false` | Startup, Pet Detail close, Store close, LevelUp claim |
| `SetUIInputMode(Widget, bInPauseGame)` | `FInputModeUIOnly` | Visible | Both ignored | **Commented out (`//SetPause`)** | `ULevelUpRewardWidget`, `UGameOverWidget` |
| `SetGameAndUIInputMode(Widget, bIgnoreMove, bIgnoreLook, bInPauseGame)` | `FInputModeGameAndUI` | Visible | Sets `true` only *(does not clear `false`)* | Applied | Pet Detail (`true, false, true`), Item Store (`true, true, false`) |

The UI-only route assigns explicit keyboard focus when the supplied Slate widget supports it. The UI-only mode and cursor are still applied for panels without a focusable widget.

### 3.4 Game Over and Return to Lobby

1. **Player death fan-out (`UPlayerHealthComponent::OnPlayerDeath`):** After the player HP and death generation commit at HP `0` (see [Player and Progression](./PlayerAndProgression.md)), `OnPlayerDeath` notifies 4 subscribers:
   - `ABornToEndureGameModeBase::EndGame` sets `EGameState::GameOver`, cancels preparation, clears `WaveTimerHandle` and returns the director’s tracked lives.
   - `ADefaultPlayerController::HandlePlayerDeath` closes any open Merchant Store via `CloseItemStore(false)` (leaving input mode untouched so Game Over UI can claim it).
   - `UGameOverWidget::OnGameOver` reveals the Game Over panel and calls `SetUIInputMode(this, true)`.
   - `UGameStatusWidget::UpdateGameStatus` reads `ACombatPlayerState::GetSortedPetInstanceCombatStats()` (with legacy `GetPetDamageStats()` fallback) to render run totals and per-Pet-instance kill, total damage, and granular source-breakdown rows. See [User Interface](./UserInterface.md).
2. **Return to Lobby:** Clicking `UGameOverWidget::ExitButton` (`OnExitButtonClicked`) calls `ADefaultPlayerController::TravelToLobbyLevel()` → `UGameplayStatics::OpenLevelBySoftObjectPtr(this, LobbyLevel, true)`. Upon entering `MainLobby`, `ALobbyPlayerController::BeginPlay()` calls `UBornToEndureGameInstance::ResetStarterPetSelection()` and mounts `ULobbyWidget` for a fresh run. See [Data and Asset Contracts](../Reference/DataAndAssetContracts.md#4-custom-collision-channels-and-engine-defaults) for default map/GameInstance config.

---

## 4. Contracts, Ownership, and Observed Caveats

- **Framework ownership:**
  - `UBornToEndureGameInstance` owns DataTable references (`PetDataTableClass`, `StatItemDataTableClass`, `WeaponItemDataTableClass`) and starter Pet travel state.
  - `ACombatPlayerState` owns `UPlayerExperienceComponent` (`UPROPERTY(VisibleAnywhere, BlueprintReadOnly)`), `TMap<FGuid, FPetInstanceCombatStats> PetInstanceCombatStats` + `PetRowOrdinalCounters` (reset by `UPlayerExperienceComponent::BeginEnemyRewardRun` on new runs and in `EndPlay`), and legacy `TMap<FName, float> PetDamageStats`.
  - `ADefaultPlayerController` owns `PlayerHUDWidgetInstance` and `ItemStoreWidgetInstance` (`UPROPERTY()`) plus non-owning `PetCommandFocus` (`TOptional<FPetCommandFocus>`) and `SelectedStorePet` (`TWeakObjectPtr`).
- **Observed implementation caveats (read-only facts):**
  - **Periodic random Merchant lifecycle:** `ABornToEndureGameModeBase` owns `MerchantSpawnSettings` (`bEnablePeriodicMerchant` defaults `false` in C++ for test isolation, enabled on `/Game/Core/BP_BornToEndureGameModeBase` with `/Game/Bluepinrts/BP_Merchant`, `FixedPointsWithRandomFallback`, `InitialSpawnDelaySeconds=20`, `SpawnIntervalSeconds=40`, `ActiveDurationSeconds=25`, `GroundZOffsetCm=35`). During `Playing`, spawns resolve via `IMerchantSpawnLocationProvider` (default `FDefaultMerchantSpawnLocationProvider`), suppress unmanaged map-placed `AMerchant` actors without destroying them, emit `OnMerchantSpawnStateChanged` and `MerchantEvent` announcements, retry on placement failure, and on despawn or `EndGame`/`EndPlay` commit state first, notify controllers (`HandleMerchantDespawned`) to close bound stores and clear focus, and reschedule only during active play.
  - **Configurable map-entry auto-start (C01):** `ABornToEndureGameModeBase` exposes `bAutoStartGameOnBeginPlay` (C++ default `false` to preserve manual/automated test entry), `PreStartDelaySeconds` (default `3.0f`), and `WaveWarmupSeconds` (default `10.0f`). When enabled on a GameMode Blueprint, `BeginPlay()` arms `PreStartTimerHandle` and calls `StartGame()` on expiry. `StartGame()` and `TryStartPreparedWave()` emit `FGameAnnouncementData` notices through `OnGameAnnouncement`.
  - **`SetUIInputMode` pause commented out:** Passing `bInPauseGame = true` from `ULevelUpRewardWidget` or `UGameOverWidget` does not pause gameplay.
  - **Re-possess double-bind risk:** `ADefaultPlayerController::SetUpDelegates()` runs in both `OnPossess` and `BeginPlay`; if `PlayerHUDWidgetInstance` already exists, calling `InitializeWidget` again risks duplicate native (`AddUObject`) and dynamic (`AddDynamic`) delegate binds on HUD sub-widgets.
  - **`EndPlay` unbind mismatch:** `ADefaultPlayerController::EndPlay` calls `OnChangeExpDelegate.RemoveAll(PlayerHUDWidgetInstance)` and `OnLevelUpDelegate.RemoveAll(PlayerHUDWidgetInstance)` (actual subscriber is `UPlayerExpBarWidget`), gates `OnLevelUpDelegate.RemoveAll(this)` on `PlayerHUDWidgetInstance != nullptr`, and does not unbind `HealthComp->OnPlayerDeath`.
  - **Gameplay Pet input isolation & Focus handlers (P08):** `ADefaultPlayerController` gates Pet commands via `CanProcessGameplayPetCommands()` (blocking during Pause, ItemStore, `UPlayerHUDWidget::IsPetDetailVisible()`, `IsLevelUpRewardOpen()`, Slate text-input focus, and ImGui keyboard capture), exposes `OnPetCommandFocusChanged`, and routes Enhanced Input and ImGui command actions through separated Focus (`HandlePetSetFocusInput`, `TryIssuePetFocusTarget`, `HandlePetClearFocusInput`), Attack (`HandlePetAttackInput`, `TryIssuePetAttackFromCurrentFocus`, `TryIssuePetCombinedFocusAttack`), Guard (`HandlePetTacticGuardInput`, `TryIssuePetGuardAtLocation`), tactic/skill/Recall/Reset handlers, and `GetPlayerHUDWidget()`. See [Pet AI and Commands](./PetAIAndCommands.md).

---

## 5. Delegates and Events

### `FOnGameAnnouncement` / `ABornToEndureGameModeBase::OnGameAnnouncement`
- **Identity and type:** Native multicast delegate, type `FOnGameAnnouncement`, member `ABornToEndureGameModeBase::OnGameAnnouncement`.
- **Declaration and owner:** `Source/BornToEndure/Core/BornToEndureGameModeBase.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `ABornToEndureGameModeBase`.
- **Exact signature:** `void(const FGameAnnouncementData&)`
- **Purpose:** Publishes reusable gameplay event announcements (`GameStart`, `WaveStart`, `MerchantEvent`, `BossWarning`, `Generic`) to HUD banners without coupling GameMode to UMG widgets.
- **Emission/invocation:** `ABornToEndureGameModeBase::BroadcastAnnouncement` (`BornToEndureGameModeBase.cpp`), invoked by `StartGame()`, `TryStartPreparedWave()`, and debug/future event callers while `!bEndingPlay && World && !World->bIsTearingDown && !Data.Title.IsEmpty()`.
- **Binding and receiver:** `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddUObject(this, &UPlayerHUDWidget::ShowAnnouncement)` and `GameplayCycleFoundationTests.cpp`.
- **Unbinding and lifetime:** `UPlayerHUDWidget::UnbindCommandDelegates()` removes `GameAnnouncementHandle` on re-init and `NativeDestruct`; `ABornToEndureGameModeBase::EndPlay` calls `OnGameAnnouncement.Clear()`.
- **Downstream effect:** Displays the HUD announcement banner with title/subtitle and auto-hide timer in [User Interface](./UserInterface.md).
- **Evidence/status:** Source-confirmed (C01).

### `FOnMerchantSpawnStateChanged` / `ABornToEndureGameModeBase::OnMerchantSpawnStateChanged`
- **Identity and type:** Native multicast delegate, type `FOnMerchantSpawnStateChanged`, member `ABornToEndureGameModeBase::OnMerchantSpawnStateChanged`.
- **Declaration and owner:** `Source/BornToEndure/Core/BornToEndureGameModeBase.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `ABornToEndureGameModeBase`.
- **Exact signature:** `void(AMerchant*, bool)` *(merchant actor, `true` on spawn / `false` on despawn)*.
- **Purpose:** Notifies observers of periodic dynamic Merchant spawn and despawn state transitions after GameMode commits `ActiveSpawnedMerchant`.
- **Emission/invocation:** `ABornToEndureGameModeBase::TrySpawnPeriodicMerchantInternal` (`true`) and `DespawnActiveMerchant` (`false`) (`BornToEndureGameModeBase.cpp`), guarded by `!bEndingPlay && World && !World->bIsTearingDown`.
- **Binding and receiver:** `MerchantSpawnTests.cpp` (available for HUD/minimap/UI observers).
- **Unbinding and lifetime:** `ABornToEndureGameModeBase::EndPlay` calls `OnMerchantSpawnStateChanged.Clear()`.
- **Downstream effect:** Exposes lifecycle transitions without polling `GetActiveSpawnedMerchant()`.
- **Evidence/status:** Source-confirmed and verified in `BornToEndure.Merchant.PeriodicLifecycle` (`NullRHI`).

This system also participates in engine and cross-system delegates (reconciled in [Delegate Index](../Reference/DelegateIndex.md)):

- **Focus notification (`ADefaultPlayerController::OnPetCommandFocusChanged`):** Canonical 9-field contract documented in [Pet AI and Commands](./PetAIAndCommands.md#5-delegates-and-events).

- **Engine `GEngine->OnTravelFailure()` (`FOnTravelFailure`):** Bound in `UBornToEndureGameInstance::Init` (`AddUObject` → `HandleStarterPetTravelFailure`); unbound in `UBornToEndureGameInstance::Shutdown` (`RemoveAll(this)`). Clears `PendingStarterPetMap` on failed map travel.
- **Engine `FStreamableDelegate`:** A no-argument completion delegate binds `AEnemySpawnDirector::OnEnemyAssetsLoaded(uint64, int32, bool)` with the captured preparation generation, wave number and walk requirement. It checks the current pending handle and publishes validated assets. `StopWeaveSpawning` invalidates the generation and cancels the pending handle.
- **Cross-system `UPlayerHealthComponent::OnPlayerDeath`:** Bound in `ABornToEndureGameModeBase::BeginPlay` (`EndGame`, removed in `EndPlay`) and `ADefaultPlayerController::SetUpDelegates` (`HandlePlayerDeath`, `RemoveAll(this)` before re-bind, **not unbound in `EndPlay`**). See [Player and Progression](./PlayerAndProgression.md#5-delegates-and-events).
- **Cross-system `UPlayerExperienceComponent::OnLevelUpDelegate`:** Bound in `ADefaultPlayerController::SetUpDelegates` (`AddDynamic` → `LevelUpHandler`), unbound via `RemoveAll(this)` in `SetUpDelegates` and `EndPlay` (when `PlayerExpComp && PlayerHUDWidgetInstance`). See [Player and Progression](./PlayerAndProgression.md#5-delegates-and-events).

---

## 6. Validation and Limitations

- **Automated tests:** `PetCommandDispatchTests.cpp` exercises `ADefaultPlayerController::SetFocusTarget` / `ClearFocusTarget` / `CaptureFocusTarget`. `GameDebugActor` provides manual ImGui controls to invoke `StartGame()` and `SkipToNextWave()`. See [Testing and Debugging](../Reference/TestingAndDebugging.md). **Not executed in this documentation pass.**
- **Unverified (UE-MCP unavailable during the original inspection):** Level-specific GameMode overrides on `MainLobby.umap` / `PetTest.umap`, Blueprint `GameplayLevel` / `LobbyLevel` soft references, `DT_EnemySpawnWave` rows, and `CT_WaveDifficulty` curve values.
