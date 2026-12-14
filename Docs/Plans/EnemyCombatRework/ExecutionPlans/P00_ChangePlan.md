# Enemy and combat rework — Phase 0 master plan

**2026-12-13 KST · P01–P05 and recommended D1–D7 defaults approved**

[Phase index](../INDEX.md) · [Traceability](../IntegrationAndTraceability.md) · [Validation](../Validation.md)

This is the approved scope and decision history. [Project instructions](../../../../AGENTS.md) govern delivery. Use the linked phase records for actual changes.

## 1. Basis and limits

- Base `feat/pet-ai-system` at `b61317bae5ffef12ac5ffce1c7127fd468810f34`, single worktree, 32 ahead. The audited worktree includes 55 modified, 8 deleted and 2 untracked entries before this plan. In particular, enemy character, Pet controller/debug/QA, tests, `DefaultEngine.ini`, manifest, Pet map, two Pet DAs, Wind, Burning, indexes, references, instructions and other plans already differ from HEAD. Preserve these changes and both archive states. Reconcile current ownership and content before edits. Rebase the evidence on the actual approved inputs if they change.
- Design source located by matching its front matter to the supplied placeholder. external GDD `BornToEndure_통합_게임기획서_v0.3`, 2026-12-08, `0.3.0-concept`, especially sections 0, 17.1, 17.4–9 and 17.12. Core intent here is readable pursuit, contact pressure, meaningful stats/status, finite authored chains, visible enhancements and rewards. Pickup economy, exact counts, colors, proc rates, balance, rendering techniques and frame budgets are candidates. No Mass, GAS conversion, new boss, resonance system, weapon economy, navigation framework or multiplayer rollout.
- Code paths below are under `Source/BornToEndure/` unless qualified. [Index](../../../INDEX.md), [architecture](../../../Architecture.md), [session](../../../Systems/GameFlowAndSession.md), [player](../../../Systems/PlayerAndProgression.md), [Pet lifecycle](../../../Systems/PetLifecycleAndProgression.md), [Pet commands](../../../Systems/PetAIAndCommands.md), [combat](../../../Systems/CombatWeaponsAndSkills.md), [enemy and status](../../../Systems/EnemiesAndStatusEffects.md), [pooling](../../../Systems/PoolingAndEffects.md) supply ownership and migration context. [Data](../../../Reference/DataAndAssetContracts.md), [events](../../../Reference/DelegateIndex.md), [environment](../../../Reference/DevelopmentEnvironment.md) and [QA](../../../Reference/TestingAndDebugging.md#reviewing-a-native-run) supply integration and evidence rules. The worktree and live observations below supersede older snapshots for this proposal only.
- Installed UE 5.8.4 CL 58902052. Checked `Actor.h`, `AIController.h`, `SkeletalMeshComponent.h`, `Object.h` and `FunctionalTest.h` for virtual damage, goal movement/stop, single animation playback/rate, data validation and test start/finish. No compilation or runtime inference.

## 2. Observed system and failure surfaces

The [P00 discovery record](../P00_Discovery.md#current-system) preserves the audited C++ paths, Editor observations, real asset values and baseline uncertainties.

## 3. Proposed combat contract

See [Architecture](../Architecture.md) for ownership and runtime flow and [Combat contract](../CombatContract.md) for receiver admission, commit ordering, extension points, leases and termination.

## 4. Enemy authoring and lifecycle

See [Data and asset design](../DataAndAssetDesign.md) for definition fields, tuning and packages, [P03](../P03_EnemySystem.md) for wave and life transitions and [P04](../P04_AssetMigration.md) for Editor operations.

## 5. Change register and Editor migration

One register for the proposed changes. Paired stems denote both `.h` and `.cpp` only where marked `(pair)`. UE packages use their real spelling. No production map replacement or changes to input, plugins, build dependencies or project descriptor.

| Phase / operation | Targets | Responsibility |
|---|---|---|
| P00 add, later maintain | `Docs/Plans/EnemyCombatRework/ExecutionPlans/P00_ChangePlan.md` | Master and decisions. No global index or behavior claims in P00. |
| P01 add | `Combat/CombatReceiver.h`, `Combat/CombatDamageMath.h` | Native capability, identity and pure mitigation. |
| P01 edit | `Data/CombatDamageEvent` (pair), `Data/CombatTypes.h`, `Combat/CombatHitResolver` (pair) | Target/source identity, IDs, commit guard, result and one entry. |
| P01–03 edit | `Character/Enemy/BaseEnemyCharacter` (pair), `Character/Pet/PetCompanionCharacter` (pair), `Character/Player/PlayerCharacter` (pair), `Component/PlayerHealthComponent` (pair), `Component/ElementCombatComponent.cpp` | Receiver adapters, clamping, Pet life and enemy readiness, exact elements and callbacks. |
| P01–03 edit | `Component/CombatStatusEffectComponent` (pair), `Data/CombatStatusEffectTypes.h` | Terminal DoT, revision/lifetime, restriction flags, modifier validation. |
| P02 edit | `Data/WeaponEffectDataAsset` (pair), `Combat/WeaponEffectExecutor` (pair), `Combat/RootAttackRuntimeState` (pair), `Combat/CombatCascadeBudget` (pair) | Virtual execution and validation, finite child construction, ordering and budgets. |
| P02 edit | `Combat/WeaponEffectAssetPreloader` (pair), `Combat/PetActiveSkillAssetPreloader` (pair), `Combat/WeaponAreaActor` (pair), `Subsystem/WeaponAreaSubsystem` (pair) | Required vs optional loads, retained leases, source-neutral limits, teardown. |
| P02 edit | `Component/PetCombatComponent` (pair), `Item/Weapon/FireWeapon.cpp`, `Item/Projectile/BaseProjectile` (pair), `Combat/PetSkillProjectile.cpp` | Source capture, SetOwner and pool reset, collision delivery, cosmetic isolation. |
| P02 edit | `Core/DefaultPlayerController.cpp`, `Character/Pet/PetCompanionAIController` (pair) | Focus, support checks and death vs loss for independent hostile receivers. No StateTree asset change. |
| P03 edit | `Data/DataTableRow/EnemyDataRow` (pair), `Data/DataTableRow/SpawnEnemyDataRow` (pair), `Data/EnemyDataAsset` (pair), `Data/GameTypes.h` | Defaults, row/asset validation, final wave marker, prepared definitions and reward snapshots. |
| P03 edit | `Core/BornToEndureGameModeBase` (pair), `Actors/EnemySpawnDirector` (pair), `Item/EnemySpawner` (pair), `AI/Enemy/BaseEnemyAIController` (pair) | Wave readiness, six curves, active reservations, nav placement, staggered pursuit. Keep public legacy calls as forwarding wrappers where referenced. |
| P03 add / edit | Add `Actors/EnemyGoldPickup` (pair), edit `Component/PlayerExperienceComponent` (pair), `Subsystem/EffectSubsystem` (pair) | Bounded pickup, idempotent payment, feedback admission and balanced release. Existing PlayerState remains consumer. |
| P04 edit | `/Game/Data/DataTableRow/DT_EnemyData`, `/Game/Data/DataTableRow/DT_EnemySpawnWave` | Add rows below and migrate wave references. Preserve historical row names. |
| P04 add | `/Game/Data/Enemies/DA_Enemy_Slime`, `/Game/Data/Enemies/DA_Enemy_Cactus` | Game-bundle presentation, walk, enhanced marker, death and drop references. |
| P04 edit / compile | `/Game/Core/BP_BornToEndureGameModeBase`, `/Game/Bluepinrts/BP_TestBaseEnemyCharacter`, `/Game/Bluepinrts/BP_EnemySpawnDirector`, `/Game/Bluepinrts/BP_EnemySpawner` | Wire all curves, shared character collision and controller, tables/class and spatial defaults. Retire duplicated timing defaults. Save only changed packages. Read back placed actors in PetTest. |
| P01–05 add / extend | Add `Source/BornToEndurePetAITests/CombatContractTests.cpp`, `Tests/EnemyLifecycleTests.cpp`, `Tests/EnemyDataTests.cpp`, `Source/BornToEndurePetAITests/Tests/EnemyDensityTests.cpp`. Extend `Tests/PetDamageTests.cpp`, `Tests/PetHealthTests.cpp`, `Tests/PetStatusEffectTests.cpp`, `Tests/WeaponEffectTests.cpp`, `Tests/PetActiveSkillTests.cpp`, `Tests/PetAITargetTests.cpp` | Policy, isolated world, migration and existing fixture compatibility. Preserve original assertions except explicitly changed behavior. |
| P02–05 add | `Source/BornToEndurePetAITests/Tests/CombatExtensionFixture` (pair), `EnemyCombatFunctionalTest` (pair) in that same directory, `/Game/Tests/Enemies/L_EnemyCombat` | Editor-only receiver/effect proof and named gameplay tests, isolated navigation, reward and density setup. Reuse existing Editor module with FunctionalTesting. |
| P01–05 edit | `Config/DefaultEngine.ini`, `Scripts/QA/ExpectedTests.json`, `Config/DefaultGame.ini` | Exact native groups and inventory including new leaves, child memberships, environments and counts. Explicit packaging exclusion for `/Game/Tests/Enemies` only. No broad QA migration. |
| P01–05 edit | `Docs/INDEX.md`, `Docs/Architecture.md`, `Docs/Reference/DelegateIndex.md`, `Docs/Reference/DataAndAssetContracts.md`, `Docs/Reference/TestingAndDebugging.md`, `Docs/Reference/DevelopmentEnvironment.md` | Link plan/guide, ownership, exact event reconciliation, schemas, maps, tests, verified tool capabilities. |
| P01–05 edit / add | Under `Docs/Systems/` edit `CombatWeaponsAndSkills.md`, `EnemiesAndStatusEffects.md`, `GameFlowAndSession.md`, `PlayerAndProgression.md`, `PetLifecycleAndProgression.md`, `PetAIAndCommands.md`, `PoolingAndEffects.md`. Planned P04 addition `EnemyAuthoring` under `Docs/Guides/` (Markdown) | Synchronize the owning phase's actual contracts and exact section 5 event entries, extension example, row-to-game workflow, placeholder and measured limits. Flag historical README radar discrepancy without unrelated rewrite. |

[Representative content and proposed tuning](../DataAndAssetDesign.md#representative-content-proposed-tuning-only) · [Editor route after approval](../P04_AssetMigration.md#editor-route-after-approval) · [Test world](../P04_AssetMigration.md#test-world)

## 6. Execution and acceptance

Use the [phase map](../INDEX.md#phase-map) and [validation dispositions](../Validation.md#validation-dispositions). Require focused proof before consuming changed contracts. Preserve unchanged controls, first failures and asset preimages. On migration failure stop affected activation and compare against the protected preimage. Retain compatible fields and unrelated work.

## 7. Decision table

The user approved the recommended defaults below. Balance and performance remain subject to runtime measurement. A change to the target hardware or gate must be explicit.

| Decision | Options | Recommended Default | Impact |
|---|---|---|---|
| D1 Contact | Player only / nearest Player or Pet / hit all | Pursue Player, hit nearest eligible overlap once per enemy every 3 s. No new global grace period. | Preserves Pet interception. Multiple attackers can stack. |
| D2 Mitigation | Resistance only / shared nonlinear defense | Shared Pet curve, exact registered elements including Wind and Lightning, six difficulty multipliers. | Defense and resistance now affect direct and periodic time to kill. |
| D3 Wave pacing | Per-point legacy / global table cadence. Stop / repeat last. | One attempt/s globally, 50 alive, 60 s, weighted per attempt. Repeat 03 with capped curves. Keep explicit start. | Higher maximum crowd, fewer initial attempts than four independent timers. No automatic lobby flow change. |
| D4 Enhancement | None / single / stacked | Single Swift at 5%, speed ×1.25, cooldown ×0.8, double base gold, enlarged silhouette and cosmetic aura. | Faster threats and extra currency, no aura damage. |
| D5 Credit and drops | Pet only / player side / all kills. Instant / pickups. | Player and owned Pet including delayed kills. Base XP/gold instant, 10% +5 gold coin, Player pickup or settlement after 15 s or cap. | Preserves progression timing. Excludes environment, cleanup and debug. No chest or XP-orb economy yet. |
| D6 Content | Retune legacy rows / add named rows | Preserve Test_1–3, migrate three waves to Slime, Cactus and data-only Runner with the proposed tuning. | Lower test gold and new kill pacing can affect shop access. Check recorded gold/minute and time to first purchase. |
| D7 Density | 100 or 300 enemies as pass target | 100/200/15 required at 1080p with p95 ≤16.67 ms and p99 ≤33.3 ms, 300/500/30 stress. | Sets a measurable Development gate. Does not promise release scalability. |

The 2026-12-12 P01 approval covered the common mitigation formula, exact registered runtime elements and direct, contact and periodic application. P01 retains the existing contact tuning and Pet reward eligibility until P03 activates the remaining decisions.

On 2026-12-13 KST the user approved the architecture, P01–P05 scope and recommended D1–D7 defaults in an ongoing execution request. Approval covers phase plans, related C++ and configuration, supported Unreal asset work, native tests, builds, debugging, regressions, performance, independent review, fixes and documentation. The original schedule required P01 Normal RHI and R2, focused P02–P04 checks and comprehensive P05 acceptance. The current workflow replaces the review schedule while retaining the approved thresholds, protected resources and independent integrated verdict. Historical review authorization grants no new subagent authority.

## 8. Progress and hold point

[Phase records](../INDEX.md#phase-map) own progress. P00 found no dirty packages via `editor.list_dirty_packages` and performed no production edits, build, PIE, QA runs or saves. The 2026-12-12 document split preceded execution approval.
