# BornToEndure — Living System Documentation Index

**Latest topic · 2026-12-24** — [Gameplay Cycle Foundation & Unified Presentation Cue Struct](./Plans/GameplayCycleFoundation/INDEX.md#7-progress-record-sole-record) (`Focused-Tested` on `refactor/unified-presentation-cue`; Phase 1 C++ `FPresentationCue` unification + persistent status-effect `LoopCue`/`TickCue` C++ runtime + `7` custom infinite-looping `/Game/FX/Status/NS_Status_*_Loop` Niagara systems wired across all `10` `DA_Status_*` + `26` existing & `27` new test DAs + `DT_WeaponItem` `13` / `DT_StatItem` `22` synced 1:1 with Google Sheets, **next: attended manual PIE audiovisual/readability/feel tests**). Historical planning baseline: [Pet combat, content authoring and progression](./Plans/GameplayProgressionContext.md).

> **Provenance:** Source-verified against Unreal Engine **5.8** (`BornToEndure.uproject`) on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, including uncommitted Pet AI StateTree, `ReducePetCommand` (`PetCommandPolicy`), `PetStateTreeTasks`, P04 Return/Navigation, and `BornToEndurePetAITests` worktree changes).
> **Authority Rule:** Source code and assets remain authoritative for implementation facts; observed runtime results are authoritative for execution claims. Blueprint graphs, `.uasset` row/property values and PIE behavior remain unverified wherever current inspection or execution evidence is unavailable. See [Development Environment](./Reference/DevelopmentEnvironment.md) for backend capabilities and limitations.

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
| [Pet AI and Tactical Commands](./Systems/PetAIAndCommands.md) | `APetCompanionAIController` (single-brain production StateTree lifecycle, legacy BT compatibility, `PossessGeneration`, `FPetAIExecutionKey`), `ReducePetCommand` (`PetCommandPolicy`), `PetStateTreeTasks`, `ADefaultPlayerController` Focus capture, `UPetManagerComponent` slot selection & batch dispatch, BT services/tasks (`BTService_PetRadar`, `BTService_PetActiveSkill`, `BTTask_*`). |
| [Combat, Weapons, and Active Skills](./Systems/CombatWeaponsAndSkills.md) | `UPetCombatComponent`, `ABaseWeapon`/`AFireWeapon`, `ABaseProjectile`/`ABulletProjectile`/`APetSkillProjectile`, `AWeaponAreaActor`, `UWeaponAreaSubsystem`, `APetSkillHealingAreaActor`, `FCombatHitResolver`, `FWeaponEffectExecutor`, `FRootAttackRuntimeState`, `FCombatCascadeBudget`, `FWeaponEffectAssetPreloader`, `FPetActiveSkillAssetPreloader`. |
| [Enemies and Status Effects](./Systems/EnemiesAndStatusEffects.md) | `ABaseEnemyCharacter` (two-stage pool activation, `ActivationGeneration`, `TakeDamage`, `FPetDamageMap`, death rewards), `ABaseEnemyAIController`, `UElementCombatComponent`, `UCombatStatusEffectComponent`, `UCombatStatusEffectDataAsset`, legacy `ABaseEnemy`. |
| [Object Pooling and Effect Streaming](./Systems/PoolingAndEffects.md) | `UObjectPoolSubsystem` (class-keyed pools, `UsePoolCount`, `RetiringPoolClasses`), `IPoolable`, `UEffectSubsystem` (`PrimaryAssetId` ref-counted streaming, Niagara/Sound playback), `ANiagaraEffect` (stub). |
| [User Interface (UMG)](./Systems/UserInterface.md) | All 21 C++ `UUserWidget` classes under `Source/BornToEndure/UI/` across Lobby, Gameplay HUD, Pet Detail/Tooltip, Level-Up Reward, Merchant Store, and Game Over/Combat Stats, including `BindWidget` contracts and lifecycle hooks. |

---

## 3. Shared References (`Docs/Reference/`)

| Reference Document | Contents |
|---|---|
| [Exhaustive Delegate and Event Index](./Reference/DelegateIndex.md) | Reconciled project delegates, async/sync callbacks and engine/plugin delegate families, linking each project delegate to its canonical 9-field contract. See the reconciliation summary for current counts. |
| [Data and Asset Contracts](./Reference/DataAndAssetContracts.md) | `UDataTable` row structs (`DT_Pet`, `DT_StatItem`, `DT_WeaponItem`, `DT_EnemyData`, `DT_EnemySpawnWave`), `CT_WaveDifficulty`, `UPrimaryDataAsset` / `UDataAsset` hierarchy, `AssetManager` `PrimaryAssetType` registrations, `GameplayTags`, and custom collision channels (`ECC_GameTraceChannel1..4`). |
| [Testing, Debugging, and Validation Coverage](./Reference/TestingAndDebugging.md) | Canonical [native QA execution and structured evidence review](./Reference/TestingAndDebugging.md#reviewing-a-native-run), runtime Automation tests, Editor Functional Test modules, system-specific scenario runners, native groups and CLI evidence, named test actors, test maps, lifecycle/state contracts, manual ImGui debug tools, legacy benchmarks, logging, and static/runtime/PIE validation boundaries. |
| [Development Environment](./Reference/DevelopmentEnvironment.md) | Unreal Engine and development tool versions, agent-specific MCP backends, server endpoints, plugin and Editor settings, verified toolset capabilities, execution limitations, and environment-specific blockers. |

---

## 4. Authoring Guides and Historical Design Plans

These documents retain historical design context and Editor authoring workflows. Source and assets establish current implementation facts. Approved Pet AI decisions in `Docs/Guides/PetAIReworkPlanning.md` govern that feature. Follow AGENTS.md for current delivery policy.

- `Docs/Guides/EnemyStatusEffectDataAsset.md` — Editor authoring guide for `UCombatStatusEffectDataAsset` (`DA_Status_*`).
- [Enemy Authoring](./Guides/EnemyAuthoring.md) — Presentation assets, enemy definitions, wave registration and validation.
- `Docs/Guides/PetAIReworkPlanning.md` — Planning guide for the Pet AI StateTree rework.
- `Docs/Plans/PetSystemRework.md` — Phased Pet System rework specification (P00–P08).
- `Docs/Plans/EnemyStatusEffectRework.md` — Enemy status effect rework plan.
- [GameQAFramework.md](./Plans/GameQAFramework.md) — Historical pre-Compact-v3 QA design. See [Testing and Debugging](./Reference/TestingAndDebugging.md#named-native-pet-functional-tests-q01) for the native workflow.

---

## 5. Active Implementation Plans

- [Gameplay Cycle Foundation](./Plans/GameplayCycleFoundation/INDEX.md) — Test-oriented DA/DT content-authoring foundation and one-cycle loop plan (C01–C05: auto-start/announcements, EXP CurveTable, mixed Stat/Weapon pool & store, optional DA FX hooks, unified `GameDebugActor`, and `UE DataTables` sheet sync).
- [Enemy and Combat Rework](./Plans/EnemyCombatRework/INDEX.md) — Approved scope, phase records, combat contracts and validation schedule.
- [Pet AI Rework](./Plans/PetAIRework/INDEX.md) — Active phased implementation plan, phase dependencies, output contracts and implementation progress. Read the active phase and relevant dependencies and output contracts.
- [Native QA Migration](./Plans/QARework/INDEX.md) — Q00–Q05 cutover and Q06 integration evidence. Corrected Shipping package inclusion passed. Attended gameplay smoke passed. Packaged Pet_01 runtime validation and final R3/Release acceptance are deferred during development.
