# BornToEndure — System Architecture

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, with uncommitted Pet AI StateTree/CommandPolicy/Test changes in the worktree). Engine: **Unreal Engine 5.8** (`BornToEndure.uproject`). Blueprint graphs, `.uasset` data values, and PIE runtime behavior are **unverified (UE-MCP unavailable during the original inspection)** unless noted as source-confirmed.

## 1. Module Boundaries

Defined in `BornToEndure.uproject`:

| Module | Type | Directory | Key Engine Dependencies | Responsibility |
|---|---|---|---|---|
| `BornToEndure` | Runtime | `Source/BornToEndure/` | `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`, `Niagara`, `NavigationSystem`, `AIModule`, `StateTreeModule`, `GameplayStateTreeModule`, `GameplayTags`, `ImGui`, plus `UMG` (declared in `BornToEndure.uproject` `AdditionalDependencies`) | All runtime gameplay, AI, combat, data schemas, pooling, UI widgets, debug tools, and runtime automation tests (`Tests/`) |
| `BornToEndurePetAITests` | Editor | `Source/BornToEndurePetAITests/` | `BornToEndure`, `AIModule`, `GameplayTags`, `StateTreeModule`, `GameplayStateTreeModule`, `StateTreeEditorModule`, `PropertyBindingUtils`, `FunctionalTesting`, `UnrealEd`, `AssetTools`, `AssetRegistry`, `Kismet`, `NavigationSystem`, `ImGui` | Editor-only Pet AI StateTree execution tests, probe tasks, PIE ImGui test runner, functional test actor, and programmatic test-asset builder |

---

## 2. Core Ownership and Runtime Topology

```mermaid
flowchart TD
    GI["UBornToEndureGameInstance\n(DataTables, Starter Pet Travel Handoff)"] --> ItemPool["UItemPoolSubsystem\n(GameInstanceSubsystem: DT Cache & Draws)"]

    World["UWorld"] --> ObjPool["UObjectPoolSubsystem\n(Actor Pools & Projectile Retirement)"]
    World --> FxSub["UEffectSubsystem\n(PrimaryAsset Sound/Niagara Streaming)"]
    World --> AreaSub["UWeaponAreaSubsystem\n(48-Slot Ground Area Manager)"]

    World --> GM["ABornToEndureGameModeBase\n(Wave Timer & Difficulty Curves)"]
    GM --> Director["AEnemySpawnDirector"] --> Spawner["AEnemySpawner"] -->|"Pop & Init"| Enemy["ABaseEnemyCharacter\n(UElementCombatComponent,\nUCombatStatusEffectComponent)"]
    Enemy --- EnemyAI["ABaseEnemyAIController"]

    World --> PC["ADefaultPlayerController\n(Input Modes, Store Flow, Focus Target)"]
    PC --> HUD["UPlayerHUDWidget\n(Bars, Pet Detail, LevelUp, GameOver)"]
    PC --> StoreW["UItemStoreWidget"]
    PC --> PS["ACombatPlayerState\n(PetDamageStats)"] --> XP["UPlayerExperienceComponent\n(EXP, LevelUp, Gold)"]
    PC --> Player["APlayerCharacter\n(Health, Stat, Interaction, EnemyDetector)"]

    Player --> PetMgr["UPetManagerComponent\n(4-Slot Roster, Sync/Async Spawn, Dispatch)"]
    PetMgr --> Pet["APetCompanionCharacter\n(PetStat, PetItem, PetCombat, StatusEffect)"]
    Pet --- PetAI["APetCompanionAIController\n(Single-Brain: BT or StateTree)"]

    Pet -->|"Weapons / Projectiles /\nActive Skills"| Hit["FCombatHitResolver &\nFWeaponEffectExecutor"]
    Hit -->|"TakeDamage / Status"| Enemy
    Enemy -->|"FOnEnemyKilled"| XP
    Hit -.->|"Pool / Areas / VFX"| ObjPool
    Hit -.-> AreaSub
    Hit -.-> FxSub
```

### Canonical System Ownership Map

| System Document | Owned Subsystems / Primary Classes |
|---|---|
| [Game Flow and Session](./Systems/GameFlowAndSession.md) | `UBornToEndureGameInstance`, `ABornToEndureGameModeBase`, `ADefaultGameModeBase`, `ALobbyPlayerController`, `ADefaultPlayerController` (session/input), `ACombatPlayerState`, `AEnemySpawnDirector`, `AEnemySpawner` |
| [Player, Progression, and Merchant Store](./Systems/PlayerAndProgression.md) | `APlayerCharacter`, `UPlayerAnimInstance`, `UStatComponent`, `UPlayerHealthComponent`, `UInteractionComponent`, `IInteractable`, `AMerchant`, `UEnemyDetectorComponent`, `UPlayerExperienceComponent`, `UItemPoolSubsystem`, store purchase flow |
| [Pet Lifecycle, Stats, Items, and Synergies](./Systems/PetLifecycleAndProgression.md) | `UPetManagerComponent`, `APetCompanionCharacter`, `UPetStatComponent`, `UPetItemComponent`, synergy evaluation, Downed life state |
| [Pet AI and Tactical Commands](./Systems/PetAIAndCommands.md) | `APetCompanionAIController`, `ReducePetCommand` (`PetCommandPolicy`), `PetStateTreeTasks`, `BTService_*` / `BTTask_*`, Focus capture |
| [Combat, Weapons, and Active Skills](./Systems/CombatWeaponsAndSkills.md) | `UPetCombatComponent`, `ABaseWeapon`/`AFireWeapon`, `ABaseProjectile`/`APetSkillProjectile`, `AWeaponAreaActor`, `UWeaponAreaSubsystem`, `APetSkillHealingAreaActor`, `FCombatHitResolver`, `FWeaponEffectExecutor`, `FRootAttackRuntimeState`, `FCombatCascadeBudget`, async preloaders/leases |
| [Enemies and Status Effects](./Systems/EnemiesAndStatusEffects.md) | `ABaseEnemyCharacter`, `ABaseEnemyAIController`, `UElementCombatComponent`, `UCombatStatusEffectComponent`, `FEnemyRewardPayload` |
| [Object Pooling and Effect Streaming](./Systems/PoolingAndEffects.md) | `UObjectPoolSubsystem`, `IPoolable`, `UEffectSubsystem`, `USoundDataAsset`, `UNiagaraDataAsset` |
| [User Interface (UMG)](./Systems/UserInterface.md) | All 21 `UUserWidget` classes under `Source/BornToEndure/UI/` |

---

## 3. Core End-to-End Gameplay Loop

1. **Lobby → Gameplay:** `UBornToEndureGameInstance::Init` loads `DT_Pet`, `DT_StatItem`, and `DT_WeaponItem` into `UItemPoolSubsystem`. In `MainLobby`, `ULobbyWidget` selects a starter Pet, `ALobbyPlayerController` queues travel, and upon entering the gameplay map `APlayerCharacter::TrySpawnStarterPet` consumes the one-shot handoff and spawns the Pet asynchronously via `UPetManagerComponent::RequestSpawnAndAddPet`.
2. **Wave & Spawn:** `ABornToEndureGameModeBase` (when `StartGame()` is triggered) evaluates `CT_WaveDifficulty` curves, instructs `AEnemySpawnDirector` to load `Wave_%02d` from `DT_EnemySpawnWave`, and `AEnemySpawner` pops pooled `ABaseEnemyCharacter` instances from `UObjectPoolSubsystem`, binds `UPlayerExperienceComponent::RegisterEnemyPayload`, and marks them combat-ready.
3. **Detection & AI:** `UEnemyDetectorComponent` on the player periodically caches nearby enemies (`ECC_GameTraceChannel3`). Pets execute either Behavior Tree (`UBTService_PetRadar` / `UBTService_PetActiveSkill` / `UBTTask_PetAttack`) or StateTree (`APetCompanionAIController` + `ReducePetCommand` in `PetCommandPolicy.h` + `FPetAIExecutionKey`) under a single-brain invariant.
4. **Combat, Resolution, and Effects:** `UPetCombatComponent` snapshots immutable `FPetAttackInfo` / `FCombatAttackSpec` payloads with `FWeaponEffectAssetLease` / `FPetActiveSkillAssetLease`. Projectiles, skills, and ground areas route hits through `FCombatHitResolver::ResolveHit` → `ABaseEnemyCharacter::TakeDamage` (`UElementCombatComponent` resistance + `AttackId` deduplication + `ActivationGeneration` guard) → `FWeaponEffectExecutor::HandleResolvedHit` (status effects via `UCombatStatusEffectComponent`, bounded explosions via `FCombatCascadeBudget`, pooled ground areas via `UWeaponAreaSubsystem`).
5. **Kill → Progression → Upgrade:** On Pet-sourced lethal damage, `ABaseEnemyCharacter::HandleDeath` broadcasts `FOnEnemyKilled(FEnemyRewardPayload)` and returns the enemy to `UObjectPoolSubsystem`. `UPlayerExperienceComponent` grants EXP/Gold, forwards damage totals to `ACombatPlayerState`, and broadcasts `OnLevelUpDelegate` so `ADefaultPlayerController` opens `ULevelUpRewardWidget`. Players can also interact with `AMerchant` (`IInteractable`) to purchase asynchronously prepared weapons via `ADefaultPlayerController` + `UPlayerExperienceComponent::TrySpendGoldForPurchase`.
6. **Defeat:** When player HP reaches `0`, `UPlayerHealthComponent::OnPlayerDeath` halts wave spawning, closes any open store, displays `UGameOverWidget` + `UGameStatusWidget`, and allows return to `MainLobby`.

---

## 4. Active vs Legacy and Transitional Code Map

To avoid mistaking prototype or superseded classes for active architecture:

| Active / Canonical Class | Legacy / Stub / Transitional Counterpart | Verified Relationship |
|---|---|---|
| `UPetManagerComponent` | `UPetManager` (`Component/PetManager.{h,cpp}`) | `UPetManager` is an empty `UActorComponent` boilerplate with zero callers |
| `ABaseEnemyCharacter` | `ABaseEnemy` (`Character/Enemy/BaseEnemy.{h,cpp}`) | `ABaseEnemy` is an early `APawn` prototype still referenced only by legacy `UBTService_DetectEnemy` and `ATest_BTSandBTTask_BP_CPP` |
| `ABornToEndureGameModeBase` | `ADefaultGameModeBase` (`Core/DefaultGameModeBase.{h,cpp}`) | `ADefaultGameModeBase` is a logging-only stub; `Config/DefaultEngine.ini` still sets `GlobalDefaultGameMode` to `BP_DefaultGameModeBase` (Blueprint parent unverified without UE-MCP, presumed `ADefaultGameModeBase`) |
| `AFireWeapon` | `ARifleWeapon` (`Item/Weapon/RifleWeapon.{h,cpp}`) | `ARifleWeapon` is an incomplete stub with an empty `OnAttack` and missing `OnInitalizeWeapon` override |
| `UEffectSubsystem` (Niagara `AutoRelease`) | `ANiagaraEffect` (`Item/Niagara/NiagaraEffect.{h,cpp}`) | `ANiagaraEffect` is an empty `IPoolable` stub with commented-out `OnSystemFinished` binding |
| `UPetItemComponent` + `FStatItemDataRow` | `UPetStatItemDataAsset`, `UPetProjectileItemDataAsset` | Legacy item DataAssets superseded by DataTable-driven `FStatItemDataRow` and `UPetFireWeaponItemDataAsset` |
| `APetCompanionAIController` (StateTree path) | `BTService_*` / `BTTask_*` (BehaviorTree path) | Transitional coexistence: both executors are actively supported per `UPetBaseDataAsset::AIExecutorType`, mutually exclusive per Pet (`UBTService_DetectEnemy` is legacy) |

---

## 5. Shared Cross-Cutting References

- [Complete Delegate and Event Index](./Reference/DelegateIndex.md) — Exhaustive inventory and reconciliation of all project, engine, and plugin delegates.
- [Data and Asset Contracts](./Reference/DataAndAssetContracts.md) — DataTable schemas, DataAsset hierarchy, `PrimaryAssetType` registrations, GameplayTags, and collision channels.
- [Testing, Debugging, and Validation Coverage](./Reference/TestingAndDebugging.md) — Automation tests, `BornToEndurePetAITests` Editor module, ImGui debug tools, and verification boundaries.
