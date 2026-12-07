# Game Flow and Session

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`). Map world overrides (`MainLobby.umap`, `PetTest.umap`), Blueprint GameMode/Controller CDOs (`BP_BornToEndureGameInstance`, `BP_BornToEndureGameModeBase`, `BP_DefaultGameModeBase`, `BP_DefaultPlayerController`, `BP_LobbyPlayerController`), `CT_WaveDifficulty`, and `DT_EnemySpawnWave` row data are **unverified (UE-MCP unavailable during the original inspection)**.

## 1. Purpose and Boundaries

This system manages cross-level session persistence, Lobby-to-Gameplay starter Pet handoff, GameMode wave progression and difficulty scaling, enemy spawner coordination, PlayerController session/input mode arbitration, and per-run combat damage statistics.

**Responsibilities:**
- Registering global DataTables into `UItemPoolSubsystem` and carrying starter Pet selection across level travel (`UBornToEndureGameInstance`).
- Lobby UI bootstrapping and gameplay level travel (`ALobbyPlayerController`).
- Gameplay wave timer loop, CurveTable difficulty evaluation, and spawner orchestration (`ABornToEndureGameModeBase`, `AEnemySpawnDirector`, `AEnemySpawner`).
- Input mode transitions, pause coordination, focus target storage, and death/travel teardown (`ADefaultPlayerController`).
- Per-run Pet damage accumulation and `UPlayerExperienceComponent` ownership (`ACombatPlayerState`).

**Exclusions:**
- Player pawn movement, health, interaction, EXP/Gold progression, and Merchant Store transaction logic belong to [Player and Progression](./PlayerAndProgression.md).
- Enemy damage handling and pooling internals belong to [Enemies and Status Effects](./EnemiesAndStatusEffects.md) and [Object Pooling and Effect Streaming](./PoolingAndEffects.md).
- UMG widget internals belong to [User Interface](./UserInterface.md).

---

## 2. Structure and Entry Points

| Class | Role | Source Path |
|---|---|---|
| `UBornToEndureGameInstance` (`UGameInstance`) | Initializes `UItemPoolSubsystem` with Pet/Stat/Weapon DataTables; owns single-use starter Pet travel handoff and `OnTravelFailure` recovery (`Init`, `Shutdown`, `SelectStarterPet`, `ResetStarterPetSelection`, `QueueStarterPetTravel`, `TakePendingStarterPet`) | `Source/BornToEndure/Core/BornToEndureGameInstance.h`, `Source/BornToEndure/Core/BornToEndureGameInstance.cpp` |
| `ABornToEndureGameModeBase` (`AGameModeBase`) | Active gameplay wave/state controller (`BeginPlay`, `StartGame`, `EndGame`, `StartWave`, `EndWave`, `SkipToNextWave`, `SetSpawnEnemies`, `UpdateWaveDifficulty`) | `Source/BornToEndure/Core/BornToEndureGameModeBase.h`, `Source/BornToEndure/Core/BornToEndureGameModeBase.cpp` |
| `ADefaultGameModeBase` (`AGameModeBase`) | Legacy stub (logs only in `BeginPlay`/`InitializeGame`); `Config/DefaultEngine.ini` still sets `GlobalDefaultGameMode` to `BP_DefaultGameModeBase` (Blueprint parent unverified without UE-MCP; see [Data and Asset Contracts](../Reference/DataAndAssetContracts.md#4-custom-collision-channels-and-engine-defaults)) | `Source/BornToEndure/Core/DefaultGameModeBase.h`, `Source/BornToEndure/Core/DefaultGameModeBase.cpp` |
| `ALobbyPlayerController` (`APlayerController`) | Resets starter Pet selection, mounts `ULobbyWidget`, sets UI-only input, and initiates gameplay travel (`BeginPlay`, `TravelToGameplayLevel`) | `Source/BornToEndure/Core/LobbyPlayerController.h`, `Source/BornToEndure/Core/LobbyPlayerController.cpp` |
| `ADefaultPlayerController` (`APlayerController`) | Gameplay controller coordinating HUD creation, Enhanced Input mapping context, input modes (`SetGameInputMode`, `SetUIInputMode`, `SetGameAndUIInputMode`, `RestoreGameInputMode`), `TravelToLobbyLevel`, `HandleTabToggleInput`, `HandlePlayerDeath`, `LevelUpHandler`, store flow, and Pet command focus (`SetFocusTarget`, `ClearFocusTarget`, `CaptureFocusTarget`) | `Source/BornToEndure/Core/DefaultPlayerController.h`, `Source/BornToEndure/Core/DefaultPlayerController.cpp` |
| `ACombatPlayerState` (`APlayerState`) | Owns `UPlayerExperienceComponent` and aggregates per-Pet total damage (`PetDamageStats`, `UpdateDamageStats`) | `Source/BornToEndure/PlayerState/CombatPlayerState.h`, `Source/BornToEndure/PlayerState/CombatPlayerState.cpp` |
| `AEnemySpawnDirector` (`AActor`) | Collects level `AEnemySpawner`s, initializes shared enemy pool (`PoolSize = 32`), resolves `Wave_%02d` rows from `DT_EnemySpawnWave` + `DT_EnemyData`, and starts/stops spawners | `Source/BornToEndure/Actors/EnemySpawnDirector.h`, `Source/BornToEndure/Actors/EnemySpawnDirector.cpp` |
| `AEnemySpawner` (`AActor`) | Timed pooled enemy spawner on NavMesh (`StartWeaveSpawning`, `StopWeaveSpawning`, `SpawnEnemy`, `GetRandomSpawnLocation`, `GetActiveEnemyCount`) | `Source/BornToEndure/Item/EnemySpawner.h`, `Source/BornToEndure/Item/EnemySpawner.cpp` |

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

1. **Initialization (`ABornToEndureGameModeBase::BeginPlay` & `AEnemySpawnDirector::BeginPlay`):**
   - `ABornToEndureGameModeBase` locates `AEnemySpawnDirector` via `GetActorOfClass`, subscribes `EndGame` to player 0's `UPlayerHealthComponent::OnPlayerDeath`, and sets `CurrentWave = 1`, `GameState = EGameState::WatingToStart`.
   - `AEnemySpawnDirector` gathers all `AEnemySpawner`s via `GetAllActorsOfClass` and calls `UObjectPoolSubsystem::InitializePoolForClass(EnemyClass, 32)`.
2. **Game start & wave cadence:**
   - `StartGame()` sets `GameState = EGameState::Playing`, records `StartPlayTime = World->GetTimeSeconds()`, evaluates `UpdateWaveDifficulty(1)` (`HealthCurve`, `GoldCurve`, `ExpCurve` → `FWaveDifficultyValues`), calls `SetSpawnEnemies()`, and schedules `WaveTimerHandle` (10s) → `StartWave()`.
   - `SetSpawnEnemies()` asks `AEnemySpawnDirector::SetSpawnEnemies(CurrentWave, CurrentDifficulty)` to look up row `Wave_%02d` in `SpawnEnemyDataTable`, resolve each `EnemyRowName` in `EnemyDataTable`, cache `{FEnemyDataRow*, Weight}`, and trigger fire-and-forget `UAssetManager::LoadPrimaryAsset(EnemyPrimaryDataAsset, {"Game"}, OnEnemyAssetLoaded)` (note: if `Wave_%02d` is missing, `SetSpawnEnemies` returns early without clearing `CachedEnemyRowDatas`, silently reusing the previous wave's roster; if the unawaited asset load has not finished before `SpawnEnemy` runs—e.g. immediately after `SkipToNextWave()`—`TryInitializeEnemy` rejects and returns the enemy to pool).
   - `StartWave()` calls `EnemySpawnDirector->StartWeaveSpawning()` (assigns one weighted-random `FEnemyDataRow*` per spawner via `Algo::SelectRandomWeightedBy` for the wave) and schedules `WaveTimerHandle` (60s) → `EndWave()`.
   - `EndWave()` stops all spawners, increments `CurrentWave`, refreshes difficulty and enemy rows, and schedules 10s → `StartWave()`.
   - `EndGame()` (triggered by `OnPlayerDeath`) sets `GameState = EGameState::GameOver`, stops spawners (`KillAllEnemies()` is commented out, so already-spawned enemies remain alive), and clears `WaveTimerHandle`.
3. **Per-spawner spawn cycle (`AEnemySpawner::SpawnEnemy`, every `2.0f` s):**
   - Checks `GetActiveEnemyCount() < MaxActiveEnemies` (`30` default) via `UObjectPoolSubsystem::GetPoolStats` (note: `AEnemySpawner::EnemyClass` is a separate UPROPERTY from `AEnemySpawnDirector::EnemyClass`, so a mismatch breaks pool lookup).
   - Queries `UNavigationSystemV1::GetRandomReachablePointInRadius(Location, SpawnRadius)`.
   - Pops an `ABaseEnemyCharacter` from `UObjectPoolSubsystem`, runs `TryInitializeEnemy(*CachedEnemyDataRow, CurrentDifficulty)`, captures `SpawnGeneration`, sets owning spawner, teleports, calls `UPlayerExperienceComponent::RegisterEnemyPayload(Enemy)`, and calls `Enemy->MarkEnemyCombatReady()`. Any step failure returns the actor to the pool (checking generation on combat-ready failure).

### 3.3 Input Mode Coordination (`ADefaultPlayerController`)

| Method | Input Mode | Cursor | Move / Look Ignore | Pause (`SetPause`) | Primary Caller(s) |
|---|---|---|---|---|---|
| `SetGameInputMode()` / `RestoreGameInputMode()` | `FInputModeGameOnly` (`ConsumeCaptureMouseDown=false`) | Hidden | Reset | `false` | Startup, Pet Detail close, Store close, LevelUp claim |
| `SetUIInputMode(Widget, bInPauseGame)` | `FInputModeUIOnly` | Visible | Both ignored | **Commented out (`//SetPause`)** | `ULevelUpRewardWidget`, `UGameOverWidget` |
| `SetGameAndUIInputMode(Widget, bIgnoreMove, bIgnoreLook, bInPauseGame)` | `FInputModeGameAndUI` | Visible | Sets `true` only *(does not clear `false`)* | Applied | Pet Detail (`true, false, true`), Item Store (`true, true, false`) |

### 3.4 Game Over and Return to Lobby

1. **Player death fan-out (`UPlayerHealthComponent::OnPlayerDeath`):** When player HP reaches `0` (see [Player and Progression](./PlayerAndProgression.md)), `OnPlayerDeath` notifies 4 subscribers:
   - `ABornToEndureGameModeBase::EndGame` sets `EGameState::GameOver`, stops spawners (`StopWeaveSpawning()`), and clears `WaveTimerHandle` (existing alive enemies are not destroyed because `KillAllEnemies()` is commented out).
   - `ADefaultPlayerController::HandlePlayerDeath` closes any open Merchant Store via `CloseItemStore(false)` (leaving input mode untouched so Game Over UI can claim it).
   - `UGameOverWidget::OnGameOver` reveals the Game Over panel and calls `SetUIInputMode(this, true)`.
   - `UGameStatusWidget::UpdateGameStatus` reads `ACombatPlayerState::GetPetDamageStats()` to populate per-Pet damage rows. See [User Interface](./UserInterface.md).
2. **Return to Lobby:** Clicking `UGameOverWidget::ExitButton` (`OnExitButtonClicked`) calls `ADefaultPlayerController::TravelToLobbyLevel()` → `UGameplayStatics::OpenLevelBySoftObjectPtr(this, LobbyLevel, true)`. Upon entering `MainLobby`, `ALobbyPlayerController::BeginPlay()` calls `UBornToEndureGameInstance::ResetStarterPetSelection()` and mounts `ULobbyWidget` for a fresh run. See [Data and Asset Contracts](../Reference/DataAndAssetContracts.md#4-custom-collision-channels-and-engine-defaults) for default map/GameInstance config.

---

## 4. Contracts, Ownership, and Observed Caveats

- **Framework ownership:**
  - `UBornToEndureGameInstance` owns DataTable references (`PetDataTableClass`, `StatItemDataTableClass`, `WeaponItemDataTableClass`) and starter Pet travel state.
  - `ACombatPlayerState` owns `UPlayerExperienceComponent` (created via `CreateDefaultSubobject`, raw `TObjectPtr` without `UPROPERTY()`) and `TMap<FName, float> PetDamageStats`.
  - `ADefaultPlayerController` owns `PlayerHUDWidgetInstance` and `ItemStoreWidgetInstance` (`UPROPERTY()`) plus non-owning `PetCommandFocus` (`TOptional<FPetCommandFocus>`) and `SelectedStorePet` (`TWeakObjectPtr`).
- **Observed implementation caveats (read-only facts):**
  - **Waves do not auto-start in C++:** `ABornToEndureGameModeBase::StartGame()` is not called in `BeginPlay()` and is not `BlueprintCallable`; currently only `AGameDebugActor` calls it (`GameState` otherwise remains `WatingToStart`).
  - **Wave timer & null-director risks:** `EndWave()` and `SetSpawnEnemies()` dereference `EnemySpawnDirector` without null checks; wave timers pass `bLoop = true`.
  - **Ignored DataTable tuning fields:** `FSpawnEnemyDataRow`'s `WaveDuration`, `SpawnInterval`, and `MaxAliveEnemies` are not consumed; 60s wave duration and `AEnemySpawner`'s `SpawnInterval = 2.f` / `MaxActiveEnemies = 30` are used instead. `AEnemySpawner::PoolSize` and `EnemyPool` are unused leftovers.
  - **`SetUIInputMode` pause commented out:** Passing `bInPauseGame = true` from `ULevelUpRewardWidget` or `UGameOverWidget` does not pause gameplay.
  - **Re-possess double-bind risk:** `ADefaultPlayerController::SetUpDelegates()` runs in both `OnPossess` and `BeginPlay`; if `PlayerHUDWidgetInstance` already exists, calling `InitializeWidget` again risks duplicate native (`AddUObject`) and dynamic (`AddDynamic`) delegate binds on HUD sub-widgets.
  - **`EndPlay` unbind mismatch:** `ADefaultPlayerController::EndPlay` calls `OnChangeExpDelegate.RemoveAll(PlayerHUDWidgetInstance)` and `OnLevelUpDelegate.RemoveAll(PlayerHUDWidgetInstance)` (actual subscriber is `UPlayerExpBarWidget`), gates `OnLevelUpDelegate.RemoveAll(this)` on `PlayerHUDWidgetInstance != nullptr`, and does not unbind `HealthComp->OnPlayerDeath`.
  - **Gameplay Pet input isolation & Focus handlers (P08):** `ADefaultPlayerController` gates Pet commands via `CanProcessGameplayPetCommands()` (blocking during Pause, ItemStore, `UPlayerHUDWidget::IsPetDetailVisible()`, `IsLevelUpRewardOpen()`, Slate text-input focus, and ImGui keyboard capture), exposes `OnPetCommandFocusChanged`, and routes Enhanced Input and ImGui command actions through separated Focus (`HandlePetSetFocusInput`, `TryIssuePetFocusTarget`, `HandlePetClearFocusInput`), Attack (`HandlePetAttackInput`, `TryIssuePetAttackFromCurrentFocus`, `TryIssuePetCombinedFocusAttack`), Guard (`HandlePetTacticGuardInput`, `TryIssuePetGuardAtLocation`), tactic/skill/Recall/Reset handlers, and `GetPlayerHUDWidget()`. See [Pet AI and Commands](./PetAIAndCommands.md).

---

## 5. Delegates and Events

This system participates in engine and cross-system delegates (reconciled in [Delegate Index](../Reference/DelegateIndex.md)):

- **Focus notification (`ADefaultPlayerController::OnPetCommandFocusChanged`):** Canonical 9-field contract documented in [Pet AI and Commands](./PetAIAndCommands.md#5-delegates-and-events).

- **Engine `GEngine->OnTravelFailure()` (`FOnTravelFailure`):** Bound in `UBornToEndureGameInstance::Init` (`AddUObject` → `HandleStarterPetTravelFailure`); unbound in `UBornToEndureGameInstance::Shutdown` (`RemoveAll(this)`). Clears `PendingStarterPetMap` on failed map travel.
- **Engine `FStreamableDelegate`:** Bound via `CreateUObject(this, &AEnemySpawnDirector::OnEnemyAssetLoaded)` in `AEnemySpawnDirector::SetSpawnEnemies` (fire-and-forget handle; callback is currently a no-op).
- **Cross-system `UPlayerHealthComponent::OnPlayerDeath`:** Bound in `ABornToEndureGameModeBase::BeginPlay` (`EndGame`, **not unbound**) and `ADefaultPlayerController::SetUpDelegates` (`HandlePlayerDeath`, `RemoveAll(this)` before re-bind, **not unbound in `EndPlay`**). See [Player and Progression](./PlayerAndProgression.md#5-delegates-and-events).
- **Cross-system `UPlayerExperienceComponent::OnLevelUpDelegate`:** Bound in `ADefaultPlayerController::SetUpDelegates` (`AddDynamic` → `LevelUpHandler`), unbound via `RemoveAll(this)` in `SetUpDelegates` and `EndPlay` (when `PlayerExpComp && PlayerHUDWidgetInstance`). See [Player and Progression](./PlayerAndProgression.md#5-delegates-and-events).

---

## 6. Validation and Limitations

- **Automated tests:** `PetCommandDispatchTests.cpp` exercises `ADefaultPlayerController::SetFocusTarget` / `ClearFocusTarget` / `CaptureFocusTarget`. `GameDebugActor` provides manual ImGui controls to invoke `StartGame()` and `SkipToNextWave()`. See [Testing and Debugging](../Reference/TestingAndDebugging.md). **Not executed in this documentation pass.**
- **Unverified (UE-MCP unavailable during the original inspection):** Level-specific GameMode overrides on `MainLobby.umap` / `PetTest.umap`, Blueprint `GameplayLevel` / `LobbyLevel` soft references, `DT_EnemySpawnWave` rows, and `CT_WaveDifficulty` curve values.
