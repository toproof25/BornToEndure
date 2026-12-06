# BornToEndure — Living System Documentation Index

> **Provenance:** Source-verified against Unreal Engine **5.8** (`BornToEndure.uproject`) on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, including uncommitted Pet AI StateTree, `ReducePetCommand` (`PetCommandPolicy`), `PetStateTreeTasks`, P04 Return/Navigation, and `BornToEndurePetAITests` worktree changes).
> **Authority Rule:** Source code and assets remain authoritative for implementation facts; observed runtime results are authoritative for execution claims. Blueprint graphs, `.uasset` row/property values, and PIE runtime behavior are marked **unverified (UE-MCP unavailable)** where not backed by C++ or `.ini` config.

Use this index to locate the canonical English documentation for any BornToEndure system before scanning `Source/`. Read only the documents directly relevant to your task and follow cross-links to narrow code inspection.

---

## 1. Architecture Overview

| Document | Scope & When to Read |
|---|---|
| [System Architecture](./Architecture.md) | Start here for module boundaries (`BornToEndure` Runtime + `BornToEndurePetAITests` Editor), `GameInstance` / `World` / `PlayerController` / `PlayerState` / Subsystem ownership topology, the end-to-end gameplay loop, and the **Active vs Legacy/Transitional** class map. |

---

## 2. Canonical System Documents (`Docs/Systems/`)

| System Document | Primary Ownership & Key Classes |
|---|---|
| [Game Flow and Session](./Systems/GameFlowAndSession.md) | `UBornToEndureGameInstance`, `ABornToEndureGameModeBase`, `ADefaultGameModeBase` (legacy stub), `ALobbyPlayerController`, `ADefaultPlayerController` (session, input modes, level travel), `ACombatPlayerState`, `AEnemySpawnDirector`, `AEnemySpawner`. |
| [Player, Progression, and Merchant Store](./Systems/PlayerAndProgression.md) | `APlayerCharacter`, `UPlayerAnimInstance`, `UStatComponent`, `UPlayerHealthComponent`, `UInteractionComponent`, `IInteractable`, `AMerchant`, `UEnemyDetectorComponent`, `UPlayerExperienceComponent`, `UItemPoolSubsystem`, atomic Merchant Store async weapon purchase flow. |
| [Pet Lifecycle, Stats, Items, and Synergies](./Systems/PetLifecycleAndProgression.md) | `UPetManagerComponent` (4-slot roster, sync/async spawn, removal, item delivery), `APetCompanionCharacter` (readiness gate, HP, Downed), `UPetStatComponent`, `UPetItemComponent`, tag-based synergy conflict resolution, active-skill override arbitration, legacy `UPetManager`. |
| [Pet AI and Tactical Commands](./Systems/PetAIAndCommands.md) | `APetCompanionAIController` (single-brain BT vs StateTree lifecycle, `PossessGeneration`, `FPetAIExecutionKey`), `ReducePetCommand` (`PetCommandPolicy`), `PetStateTreeTasks`, `ADefaultPlayerController` Focus capture, `UPetManagerComponent` slot selection & batch dispatch, BT services/tasks (`BTService_PetRadar`, `BTService_PetActiveSkill`, `BTTask_*`). |
| [Combat, Weapons, and Active Skills](./Systems/CombatWeaponsAndSkills.md) | `UPetCombatComponent`, `ABaseWeapon`/`AFireWeapon`, `ABaseProjectile`/`ABulletProjectile`/`APetSkillProjectile`, `AWeaponAreaActor`, `UWeaponAreaSubsystem`, `APetSkillHealingAreaActor`, `FCombatHitResolver`, `FWeaponEffectExecutor`, `FRootAttackRuntimeState`, `FCombatCascadeBudget`, `FWeaponEffectAssetPreloader`, `FPetActiveSkillAssetPreloader`. |
| [Enemies and Status Effects](./Systems/EnemiesAndStatusEffects.md) | `ABaseEnemyCharacter` (two-stage pool activation, `ActivationGeneration`, `TakeDamage`, `FPetDamageMap`, death rewards), `ABaseEnemyAIController`, `UElementCombatComponent`, `UCombatStatusEffectComponent`, `UCombatStatusEffectDataAsset`, legacy `ABaseEnemy`. |
| [Object Pooling and Effect Streaming](./Systems/PoolingAndEffects.md) | `UObjectPoolSubsystem` (class-keyed pools, `UsePoolCount`, `RetiringPoolClasses`), `IPoolable`, `UEffectSubsystem` (`PrimaryAssetId` ref-counted streaming, Niagara/Sound playback), `ANiagaraEffect` (stub). |
| [User Interface (UMG)](./Systems/UserInterface.md) | All 21 C++ `UUserWidget` classes under `Source/BornToEndure/UI/` across Lobby, Gameplay HUD, Pet Detail/Tooltip, Level-Up Reward, Merchant Store, and Game Over/Combat Stats, including `BindWidget` contracts and lifecycle hooks. |

---

## 3. Shared References (`Docs/Reference/`)

| Reference Document | Contents |
|---|---|
| [Exhaustive Delegate and Event Index](./Reference/DelegateIndex.md) | Complete reconciled inventory of all **36 active** (+2 commented legacy) project delegates, 4 async `TFunction` callbacks, 2 sync `TFunctionRef` callbacks, and 13 engine/plugin delegate families, linking every project delegate to its canonical 9-field contract. |
| [Data and Asset Contracts](./Reference/DataAndAssetContracts.md) | `UDataTable` row structs (`DT_Pet`, `DT_StatItem`, `DT_WeaponItem`, `DT_EnemyData`, `DT_EnemySpawnWave`), `CT_WaveDifficulty`, `UPrimaryDataAsset` / `UDataAsset` hierarchy, `AssetManager` `PrimaryAssetType` registrations, `GameplayTags`, and custom collision channels (`ECC_GameTraceChannel1..4`). |
| [Testing, Debugging, and Validation Coverage](./Reference/TestingAndDebugging.md) | Runtime Automation tests (`Source/BornToEndure/Tests/`), Editor StateTree/FunctionalTest module (`Source/BornToEndurePetAITests/`), non-shipping ImGui debug actors/components, legacy `TestCode/` benchmarks, and static-vs-runtime validation boundaries. |
| [Development Environment](./Reference/DevelopmentEnvironment.md) | Unreal Engine and development tool versions, agent-specific MCP backends, server endpoints, plugin and Editor settings, verified toolset capabilities, execution limitations, and environment-specific blockers. |

---

## 4. Existing Authoring Guides and Historical Design Plans (Korean, Preserved Unchanged)

These pre-existing Korean documents remain untouched for historical design context and Editor authoring workflows. Where they disagree with current code, the source implementation and canonical English docs above take precedence:

- `Docs/Guides/EnemyStatusEffectDataAsset.md` — Editor authoring guide for `UCombatStatusEffectDataAsset` (`DA_Status_*`).
- `Docs/Guides/PetAIReworkPlanning.md` — Planning guide for the Pet AI StateTree rework.
- `Docs/Plans/PetSystemRework.md` — Phased Pet System rework specification (P00–P08).
- `Docs/Plans/EnemyStatusEffectRework.md` — Enemy status effect rework plan.
- `Docs/Plans/PetAIRework.md` — Pet AI rework plan and verification log (actively edited in current worktree).
