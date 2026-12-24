# Testing, Debugging, and Validation Coverage

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, including uncommitted `PetCommandPolicyTests.cpp`, `PetCommandDispatchTests.cpp`, and the Editor module `Source/BornToEndurePetAITests/`). **No builds, Automation tests, Functional Tests, or PIE sessions were executed during this documentation pass.** The source snapshot predates some later recorded implementation and QA changes; later phase results are attributed to their owning records, not newly verified here.

## 1. Purpose and Boundaries

This reference catalogs all automated test suites, Editor functional test infrastructure, runtime ImGui diagnostic tools, and legacy benchmark/test actors, separating statically verified code contracts from checks that require Unreal Editor, Automation Runner, or PIE execution.

---

## 2. Automated Test Suites (`Source/BornToEndure/Tests/`)

All tests in `Source/BornToEndure/Tests/` compile under `WITH_DEV_AUTOMATION_TESTS` (using `EditorContext | EngineFilter` flags). Shared fixture `WeaponEquipTestFixture.h` provides `InstallEffectlessWeaponFixture(UDataTable&, FName)` so synchronous spawn/equip tests can clone a `UPetFireWeaponItemDataAsset` without weapon effects without mutating disk assets.

| Source File | Automation Test Name(s) | Execution Mode | Primary Verified Contracts |
|---|---|---|---|
| `PetLifecycleTests.cpp` | `BornToEndure.Pet.P01.Lifecycle` | Isolated `UGameInstance`/`UWorld` | Multi-species spawn (`Pet_01`/`Pet_02`), GUID isolation, mesh/BT/BB setup, idempotent `TryInitializePet`/`TryStartPetAI`, projectile pool refcounts across weapon swap, external `Destroy()`, delayed `SetFollowOwner`, rollback, required `DT_Pet.Pet_01` starter connection and single running StateTree Brain, owner teardown suppressing `OnPetRemoved` |
| `PetItemStatTests.cpp` | `BornToEndure.Pet.P02.StatContract`, `BornToEndure.Pet.P02.ItemTransaction` | Pure unit + Isolated world | `(Base+Add)*Mul` and insertion-order `Override` precedence, NaN rejection, clamping (`CriticalRate [0,1]`), `bDebugOnly` weapon exclusion, single weapon slot replacement & rollback, reentrancy guard inside `OnStatChanged`, atomic `TrySpendGoldForPurchase` & refund, AttackSpeed=0 pause/resume |
| `PetDamageTests.cpp` | `BornToEndure.Pet.P03.Element`, `P03.DamageLifecycle`, `P07.HitResult`, `P03.ProjectilePool` | Pure unit + Isolated world | `UElementCombatComponent` resistance clamping, `IsCombatReady()` gate, `AttackId` dedup, `FCombatTargetRef::IsCurrent()` pool generation guard, 0-damage immune hit (`bAcceptedHit=true`, `AppliedDamage=0`), lethal reward 1x grant & non-Pet kill exclusion, projectile snapshot immutability, stale `TimerDelegate` rejection, deferred projectile pool retirement |
| `PetHealthTests.cpp` | `BornToEndure.Pet.P04.Health`, `P04.EnemyNearestTarget` | Isolated world | Pet HP clamping, friendly fire rejection, resistance + `100/(100+Def)` defense formula, `MaxHealth` drop clamp without heal on restore, `EnterDowned()` idempotency & inventory preservation, HP=0 spawn registration, enemy nearest alive target selection skipping Downed Pets |
| `PetStatusEffectTests.cpp` | `BornToEndure.Pet.StatusEffects` | Isolated world (`World->Tick`) | `UCombatStatusEffectDataAsset` validation, DoT & expiry boundary (`bExecuteOnApply`), stacking/refresh policy, lag cap (1 tick), DoT kill reward & pool cleanup, compound `FInstancedStruct` effects, Pet slow modifier & Downed/EndPlay status clear |
| `PetSynergyTests.cpp` | `BornToEndure.Pet.P06.Synergy` | Isolated world (`friend` of `UPetItemComponent`) | Pre-load inventory preservation, `SynergyLoadRevision` fencing, invalid/duplicate asset rejection, exact tag matching, `bCountEquippedWeapon`, group tier promotion/demotion & deterministic tie-breaks, synergy `Override` precedence, remove-before-add `OnSynergyChanged` ordering, rollback, Downed retention, `EndPlay` cleanup |
| `PetActiveSkillTests.cpp` | `BornToEndure.Pet.ActiveSkill.Definition` (`#if WITH_EDITOR`) | Pure unit | `UPetActiveSkillDataAsset::ValidateDefinition` across `FPetSkillHealingAreaEffect`, `FPetSkillGuaranteedHitEffects`, `FPetSkillSelfStatEffect`, `OwnerPlayer` rejection, multi-effect rejection |
| `PetCommandPolicyTests.cpp` | 6 tests (`T01a`, `T01b`, `T01c`, `T01d`, `T01e`, `T01m`, `#if WITH_EDITOR`) | Pure worldless | Protected `Casting`/`CommittedInteraction` single-slot deferral, `SetStop`/`SetTactic`/`Reset`/`Downed`, invalid payload/`Duplicate`/`Stale`/`Expire`, Guard boundary bypass, `EnemySkill`-under-Stop restore, `Attack` suspend/resume preserving `OrderSequence`, `Removed` (`Gone`), `bPlayerOwnsMovement` gating |
| `PetCommandDispatchTests.cpp` | 5 tests (`T02a`–`T02e`, `friend struct FPetCommandDispatchTestAccess`) | Isolated world (sync + latent async) | 4-slot async reservation & out-of-order completion, first-eligible auto-selection, `Destroy()` rollback, reentrancy inside `OnPetCommandResults` & `OnPetAdded`, legacy BT `UnsupportedExecutor`, `ADefaultPlayerController` Focus generation invalidation, reentrant `DispatchSelected` winning by `OrderSequence` |
| `PetAINavigationTests.cpp` | `BornToEndure.PetAI.P04.T04d.ReturnSettings`, `T04d.RoamSettings`, `T04e.MoveLifecycleDouble`, `T04f.ArrivalPredicates` | Pure unit | Validates `FPetReturnSettings` & `FPetRoamSettings` defaults/bounds, `FPetMoveRequestTracker` callback-before/after-return, synchronous replacement abort & stale-exit fencing, purpose-specific arrival predicates (`NormalAttack`/`ActiveSkill`/`Interaction`/`Return`/`Roam`), and Guard outside-to-inside vs ordinary combat boundary rules |
| `PetAITargetTests.cpp` | `BornToEndure.PetAI.P05.T05m.TargetEligibility`, `T05d.FailedTargetBackoff`, `T05c.PoolReuseGeneration`, `T05g.PreStopProjectileLifetime`, `T05f.RoamFailureAndPriority`, plus P07 `BornToEndure.PetAI.P07.T07c.TargetLossAndStalePath`, `T07f.UnsupportedAttackTarget` | Pure unit + Isolated world | Enemy vs generic-Actor `UnsupportedTarget` eligibility separation (both `Attack` and `Interact`), generation-keyed `FPetFailedTargetBackoffTable` suppression/expiry/reset, pool reactivation Gen 1→Gen 2 firing block across all `UPetCombatComponent` restart paths, pre-Stop in-flight `ABaseProjectile` hit/pool-return with 0 new post-Stop shots, autonomous priority (`Return > Combat > FutureInteraction > Roam > Idle`), roam failure backoff / Stop / Downed revocation, and P07 target loss/pool reuse/stale move completion isolation |
| `WeaponEffectTests.cpp` | 12 tests (`BornToEndure.Pet.P07.WeaponEffectValidation`, `WeaponEffectDispatch`, `WeaponEffectRuntime`, `WeaponPreparation`, `WeaponPreparedCommit`, `WeaponAttackLease`, `FireBurningMigration`, `OperatingWeaponStatusMigration`, `WeaponExplosion`, `WeaponAreaLifecycle`, `WeaponAreaDamage`, `WeaponAreaCapacity`, `#if WITH_EDITOR`) | Pure unit + Isolated world (sync + latent async) | Editor `IsDataValid` cycle/graph checks, `BeforeDamage` scaling, `PerAttack`/`PerHitTarget` proc scopes, cascade budgets, cold disk async preloading, lease survival across weapon swap, production weapon status migrations (`Fire_01`, `Water_01`, `Ice_01`, `Lightning_01`, `Wind_01`), explosion LOS/knockback, ground area 3-per-Pet / 48-per-World caps |
| `GameplayCycleFoundationTests.cpp` | 6 tests (`BornToEndure.GameplayCycle.C01.AutoStartAndAnnouncement`, `C01.ExpCurveAndFallback`, `C02.MixedPoolAndStatFilter`, `C02.StoreStatPurchaseAndRefund`, `C03.OptionalFXAndProjectilePoolReset`, `C03.UnifiedPresentationCueContracts`) | Isolated world (`NullRHI`) | GameMode auto-start default safety, countdown & `OnGameAnnouncement` broadcast; `UPlayerExperienceComponent` CurveTable scaling & `6000.f` fallback; `UItemPoolSubsystem` Stat re-init reset, `bDebugOnly` filtering, mixed Stat+Weapon & Store draws; Store Stat sync purchase, stat gain, and 100% gold refund on failed apply; `FPresentationCue` sanitization/fallback/path collection, status `AppendOptionalCuePaths` deduplication & persistent `LoopCue` attachment/reuse/replacement/independent expiry/pool reset/`bSuppressCombatCues` isolation, pooled `ABaseProjectile`/`AWeaponAreaActor` default transform/audio restoration, and `UEffectSubsystem::Deinitialize` handle cleanup |
| `MerchantSpawnTests.cpp` | 3 tests (`BornToEndure.Merchant.PeriodicLifecycle`, `BornToEndure.Merchant.LocationStrategies`, `BornToEndure.Merchant.StoreAndFocusSafety`) | Isolated world (`NullRHI`) | Periodic Merchant `Playing`-only gating, retry on placement failure, spawn/despawn cadence, `MerchantEvent` announcements, `EndGame` teardown, `AMerchantSpawnPoint` weighted selection & repeat avoidance, map-placed vs dynamically spawned Merchant suppression, bound Store UI auto-close, and `PetCommandFocus` / `UInteractionComponent` focus cleanup |
| `EnemyDataTests.cpp` | 2 tests (`BornToEndure.Enemy.Content`, `BornToEndure.Enemy.PresentationPooling`) | Cold-load + Isolated world (`NullRHI`) | Cold-load validation of `DT_EnemyData` (14 rows including preserved `Test_1..3` & baseline rows), `DT_EnemySpawnWave` (`Wave_01`–`Wave_06`), all Game-bundle skeletal & primitive `DA_Enemy_*` assets, 6 GameMode difficulty curves, and pooled `ABaseEnemyCharacter` SkeletalMesh ↔ StaticMesh swap/reset |
| `PetCombatStatsTests.cpp` | 2 tests (`BornToEndure.Stats.MultiPetInstanceSeparation`, `BornToEndure.Stats.ResetTeardownAndUIFormat`) | Isolated world (`NullRHI`) | Multi-Pet GUID separation for two Pets sharing the same species/weapon/active skill/explosion/area/status DoT, accurate per-source breakdown & kill credit, legacy `PetDamageStats` compatibility, `BeginEnemyRewardRun`/`EndPlay` reset & teardown safety, duplicate-species `#1`/`#2` title formatting, and `UGameStatusRowWidget` breakdown string/fallback rendering |

---

## 3. Editor Pet AI StateTree Test Module (`Source/BornToEndurePetAITests/`)

Registered as an `Editor` module in `BornToEndure.uproject` (`BornToEndurePetAITests.Build.cs`). Depends on `BornToEndure`, `AIModule`, `GameplayTags`, `StateTreeModule`, `GameplayStateTreeModule`, `StateTreeEditorModule`, `PropertyBindingUtils`, `FunctionalTesting`, `UnrealEd`, `AssetTools`, `AssetRegistry`, `Kismet`, `NavigationSystem`, `EnhancedInput`, `InputCore`, `UMG`, `Slate`, and `SlateCore`.

| File | Key Types & Role |
|---|---|
| `BornToEndurePetAITestsModule.cpp` | Registers the Editor-only module. Native Automation and the saved actor drive execution. |
| `StateTreeTransitionProbeTask.{h,cpp}` | Test-only `FPetSTTask_TransitionProbe` + controller-keyed `FPetSTProbeRegistry` tracking enter/exit/tick counts, unique `TokenId`s, committed keys, and injected `Succeeded`/`Failed` run statuses |
| `PetAIWorldScenario.{h,cpp}` | `FPetAIWorldScenarioRunner` (P03–P07 plus P08 `T08a_SelectionAndSkillKeys`, `T08b_GuardMarkerLifecycle`, `T08c_InputIsolationAndHUD`, `T08d_FixtureReuseAndCleanupLatch`, `T08f_BatchAbortCleanup`, `T08g_FocusAttackIndependence`, `InjectCleanupFailureForTest`, `IsWorldCleanupFailed`, `ClearUnsafeWorldForTest`), `FPetAITestAssetBuilder` (`P03`–`P08` including 16 `IA_Pet*` assets, `IMC_PlayerInputMappingContext`, `BP_PlayerCharacter`), `APetCommandsFunctionalTest`, and Q01 lifecycle/Q05 state-contract Automation |
| `PetAIInputAndQATests.cpp` | 4 `EditorContext \| EngineFilter` suites (`BornToEndure.PetAI.P08.T08a.SelectionAndSkillDispatch`, `T08b.GuardMarkerLifecycle`, `T08c.InputIsolationAndAssets`, `T08g.FocusAttackIndependence`) verifying Enhanced Input/CDO asset wiring, slot selection & mixed UseSkill dispatch, HUD/Guard marker recreation cleanup, UI/Slate/ImGui isolation, Focus/Attack independence |
| `PetAIDirectCommandTests.cpp` | 2 `EditorContext \| EngineFilter` World Automation suites (`BornToEndure.PetAI.P07.T07b.GuardNavUnavailable`, `BornToEndure.PetAI.P07.T07h.InteractionLifecycle`) verifying Guard 1-batch `NavUnavailable` behavior/backoff and 2-Pet `IPetInteractable` reservation, cancellable vs protected `CommittedInteraction`, Downed/removal Pet-only revocation, and late-callback fencing |
| `PetTestInteractionTarget.{h,cpp}` | Editor-only `APetTestInteractionTarget : public AActor, public IPetInteractable` fixture with configurable approach point/range, lifetime token invalidation, single-owner reservation, `ExecutionId` deduplication, cancellable vs non-cancellable modes, sync/delayed completion, and late-callback injection |
| `PetAISkillExecutionTests.cpp` | 5 `EditorContext \| EngineFilter` suites (`BornToEndure.PetAI.P06.T06a.FocusEligibilityAndAutoSkill`, `T06c.AbnormalTerminationAndSyncCast`, `T06d.SkillReplacementDuringCast`, `T06e.StopSkillPolicyTable`, `T06f.SelfSkillAndAttackResume`) verifying Focus/cooldown/OwnerPlayer/Self eligibility, AutoSkill reevaluation, 0s sync vs delayed cast & reentrancy, Downed/removal cleanup, skill replacement isolation, D02/D03/D07/D08 policy & runtime resume |
| `PetStateTreeExecutionTests.cpp` | 6 `EditorContext \| EngineFilter` suites under prefix `BornToEndure.Pet.P03.` (`SetupAssets`, `T03a.BTSTCoexistence`, `T03c.PreloadFailure`, `T03d.BrainOwnershipLifecycle`, `T03e.EventAndSameLeaf`, `T03f.FourPetInstanceDataIsolation`) verifying single-brain ownership, `PossessGeneration` fencing, key-change re-entry, completion fallback to `Idle`, and 4-Pet instance-data isolation |

---

### Shared GameQA Dashboard Architecture

Historical anchor retained for earlier plans. Q05 retired the Editor dashboard, its batch controller and the parity-matched wrappers. See the [Q04 ledger](../Plans/QARework/Q04_Parity.md#output-contracts) for the retired interface and [Named native Pet Functional Tests](#named-native-pet-functional-tests-q01) for the maintained entry points.

### Adding a Pet Functional Test

1. Add assertions and cleanup to the owning scenario runner. Reuse compatible Pet/map fixtures and preserve attempt and world identity through async completion.
2. Place a named actor in the saved system test map. Verify the actor label, package, scenario ID, prerequisites, and required fixture references.
3. Reconcile the resulting native leaf with `Scripts/QA/ExpectedTests.json` and the relevant anchored groups in `Config/DefaultEngine.ini`, then verify discovery and run in eligible environments.
4. Preserve original assertion and cleanup events. Keep attended input and manual ImGui smoke checks separate from native results.

> The P04–P08 records below preserve the workflow used when those phases were verified. See the [Q04 parity ledger](../Plans/QARework/Q04_Parity.md#output-contracts) to map retired wrapper IDs to current named actor results.

### P04 navigation and return validation

- **Pure & isolated-world Automation:**
  - `BornToEndure.PetAI.P04.T04d.ReturnSettings` and `T04d.RoamSettings` validate `FPetReturnSettings` and `FPetRoamSettings` defaults, finite bounds, and slot counts.
  - `BornToEndure.PetAI.P04.T04e.MoveLifecycleDouble` verifies `FPetMoveRequestTracker` early-completion matching, post-return completion, synchronous replacement Abort isolation, and stale-key fencing.
  - `BornToEndure.PetAI.P04.T04e.LateExitState` verifies in an isolated world that `APetCompanionAIController::StopReturn` / `ClearActiveExecutionKey` with an old key or stale generation never clears a newer active key.
  - `BornToEndure.PetAI.P04.T04f.ArrivalPredicates` verifies distinct arrival decisions across `NormalAttack`, `ActiveSkill`, `Interaction`, `Return`, and `Roam` at the same projected point, plus Guard outside-to-inside return vs inside-only combat boundary rules.
- **PIE / Functional Automation (`/Game/Tests/PetAI/L_PetCommands`):**
  - `BornToEndure.PetAI.P04.SetupAssets` is an authoring action excluded from routine regression runs.
  - `BornToEndure.PetAI.P04.PIE.Return` (`T04_FollowGuardRecall`), `PIE.Boundary` (`T04a_BoundaryHysteresis`), `PIE.Roam` (`T04f_RoamProvider`), and `PIE.Terrain` (`T04cd_DisconnectedAndOffset`) run through `FPetAIWorldScenarioRunner` in `L_PetCommands` PIE and can also be run individually or sequentially via the shared `Pet QA | Compact v3###PetAI_CompactDashboard_v3` ImGui panel (`Saved/Logs/BornToEndure.log`).
  - `T04cd_DisconnectedAndOffset` (`PIE.Terrain`) expects user-placed fixture actors labeled `PetAI_P04Fixture_IslandA`, `PetAI_P04Fixture_IslandB`, and `PetAI_P04Fixture_NarrowLedge` with rebuilt navigation; if any is absent, the scenario cleanly reports `Skipped` with the exact missing actor labels.
  - The functional runner's transient Editor-world fallback has no saved map navigation and is reserved for `T03b_IdleDowned`.

### P05 normal combat and Free roaming validation

- **Pure & isolated-world Automation (`PetAITargetTests.cpp`):**
  - `BornToEndure.PetAI.P05.T05m.TargetEligibility`, `T05d.FailedTargetBackoff`, `T05c.PoolReuseGeneration`, `T05g.PreStopProjectileLifetime`, and `T05f.RoamFailureAndPriority`.
- **PIE / Functional Automation (`/Game/Tests/PetAI/L_PetCommands`):**
  - `BornToEndure.PetAI.P05.SetupAssets` is an authoring action excluded from routine regression runs; it recompiles `/Game/AI/Pet/ST_PetCommand` with P05 leaves and places `FT_PetCommands_T05a_TargetRetention`, `FT_PetCommands_T05b_GuardCombat`, and `FT_PetCommands_T05e_FreeRoam` in `L_PetCommands`.
  - `BornToEndure.PetAI.P05.PIE.TargetRetention` (`T05a_TargetRetention`), `BornToEndure.PetAI.P05.PIE.GuardCombat` (`T05b_GuardCombatAndStop`, spawning a temporary `ECC_WorldStatic` LOS obstacle dynamically and destroying it in `Cleanup()`), and `BornToEndure.PetAI.P05.PIE.FreeRoam` (`T05e_FreeRoamCombat`) run through `FPetAIWorldScenarioRunner` in `L_PetCommands` PIE and were listed in the then-active shared `Pet QA | Compact v3###PetAI_CompactDashboard_v3` ImGui panel according to the supplied adapter and metadata. Historical P05 verification: `Saved/Logs/P05_FullVerification.log`; this is not a new Compact v3 UI execution result.

### P06 active skill validation

- **Automation and isolated-world tests (`PetAISkillExecutionTests.cpp`):**
  - `BornToEndure.PetAI.P06.T06a.FocusEligibilityAndAutoSkill`
  - `BornToEndure.PetAI.P06.T06c.AbnormalTerminationAndSyncCast`
  - `BornToEndure.PetAI.P06.T06d.SkillReplacementDuringCast`
  - `BornToEndure.PetAI.P06.T06e.StopSkillPolicyTable`
  - `BornToEndure.PetAI.P06.T06f.SelfSkillAndAttackResume`

- **PIE / Functional Automation (`/Game/Tests/PetAI/L_PetCommands`):**
  - `BornToEndure.PetAI.P06.PIE.T06b_CastProtection`
  - `BornToEndure.PetAI.P06.PIE.T06e_StopSkillTactics`
  - `BornToEndure.PetAI.P06.PIE.T06g_SkillApproachInvalidation`

- `BornToEndure.PetAI.P06.SetupAssets` is an asset-authoring operation excluded from routine regression runs.

- P06 verification covers skill eligibility, automatic skill evaluation, protected casting, synchronous and delayed termination, skill replacement, Stop/tactic policy, attack resumption and approach invalidation.

- The P06 implementation documentation reports 8/8 phase tests and 25/25 designated regression tests passed on 2026-12-07 KST via `UnrealEditor-Cmd.exe` (`Saved/Logs/P06_Tests.log`, `Saved/Logs/P06_Regressions.log`, `Saved/Logs/P06_Regression_T05a.log`; asset setup: `Saved/Logs/P06_SetupAssets.log`). See [Pet AI and Tactical Commands](../Systems/PetAIAndCommands.md#6-validation-and-limitations). This historical result does not establish Compact v3 Dashboard verification.

### P07 direct commands and interaction validation

- **World Automation tests (`PetAITargetTests.cpp`, `PetAIDirectCommandTests.cpp`):**
  - `BornToEndure.PetAI.P07.T07b.GuardNavUnavailable`
  - `BornToEndure.PetAI.P07.T07c.TargetLossAndStalePath`
  - `BornToEndure.PetAI.P07.T07f.UnsupportedAttackTarget`
  - `BornToEndure.PetAI.P07.T07h.InteractionLifecycle`

- **PIE / Functional Automation (`/Game/Tests/PetAI/L_PetCommands`):**
  - `BornToEndure.PetAI.P07.PIE.T07a_DirectAttackTactics`
  - `BornToEndure.PetAI.P07.PIE.T07b_GuardDirectAttackBatch`
  - `BornToEndure.PetAI.P07.PIE.T07d_RecallReplacementAndSkill`
  - `BornToEndure.PetAI.P07.PIE.T07e_AttackDuringAutoReturn`
  - `BornToEndure.PetAI.P07.PIE.T07g_DirectInteractionPriority`
  - `BornToEndure.PetAI.P07.PIE.T07h_InteractionCancellation`
  - `BornToEndure.PetAI.P07.PIE.T07i_SkillGuardInteractCrossover`

- `BornToEndure.PetAI.P07.SetupAssets` is an asset-authoring operation excluded from routine regression runs; it recompiles `/Game/AI/Pet/ST_PetCommand` with the `Interacting` leaf immediately after `Casting` and places 7 P07 `APetCommandsFunctionalTest` actors plus `PetAI_P07Fixture_InteractionTarget` (`APetTestInteractionTarget`) in `/Game/Tests/PetAI/L_PetCommands` while preserving P03–P06 actors and fixtures.
- All 7 P07 PIE scenarios are registered in `FBornToEndurePetAITestsModule` (`GetScenarioMeta` and `ToQAState`) for the shared `Pet QA | Compact v3###PetAI_CompactDashboard_v3` ImGui panel.
- **Observed P07 verification (2026-12-07 KST, `UnrealEditor-Cmd.exe -NullRHI`):**
  - `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` builds passed (exit 0); `Binaries/Win64/BornToEndure.target` verified to exclude `BornToEndurePetAITests`.
  - `BornToEndure.PetAI.P07.SetupAssets`: 1/1 passed (`Saved/Logs/BornToEndure.log`).
  - P07 suite (`BornToEndure.PetAI.P07.T07+BornToEndure.PetAI.P07.PIE.`): **11/11 passed** (`Saved/Logs/P07_Verification_Final.log`).
  - Designated P01/P02/P05/P06 regressions (`BornToEndure.Pet.CommandPolicy+BornToEndure.Pet.CommandDispatch+BornToEndure.PetAI.P05.T05+BornToEndure.PetAI.P05.PIE.+BornToEndure.PetAI.P06.T06+BornToEndure.PetAI.P06.PIE.`, `SetupAssets` excluded): **27/27 passed** (`Saved/Logs/P07_Regressions_Final.log`).
- Independent read-only R2 review gate cleared (`PASS WITH MINOR NOTES`). Interactive Editor PIE `Alt+Q` ImGui visual/input check remains a manual user verification item (`-NullRHI` does not verify rendering or ImGui input).

### P08 Enhanced Input, HUD, ImGui, and PetTest QA validation

- **Automation tests (`PetAIInputAndQATests.cpp`):**
  - `BornToEndure.PetAI.P08.T08a.SelectionAndSkillDispatch`
  - `BornToEndure.PetAI.P08.T08b.GuardMarkerLifecycle`
  - `BornToEndure.PetAI.P08.T08c.InputIsolationAndAssets`
  - `BornToEndure.PetAI.P08.T08eh.PetTestBatchController`
  - `BornToEndure.PetAI.P08.T08g.FocusAttackIndependence`

- **PIE / Functional Automation (`/Game/Tests/PetAI/L_PetCommands`):**
  - `BornToEndure.PetAI.P08.PIE.T08a_SelectionAndSkillKeys`
  - `BornToEndure.PetAI.P08.PIE.T08b_GuardMarkerLifecycle`
  - `BornToEndure.PetAI.P08.PIE.T08c_InputIsolationAndHUD`
  - `BornToEndure.PetAI.P08.PIE.T08d_FixtureReuseAndCleanupLatch`
  - `BornToEndure.PetAI.P08.PIE.T08f_BatchAbortCleanup`
  - `BornToEndure.PetAI.P08.PIE.T08g_FocusAttackIndependence`

- `BornToEndure.PetAI.P08.SetupAssets` is an asset-authoring operation excluded from routine regression runs; it creates/saves the 16 `IA_Pet*` Digital `UInputAction` assets under `/Game/EnhacedInput/InputAction/`, appends mappings to `/Game/EnhacedInput/IMC_PlayerInputMappingContext`, wires CDO properties on `/Game/Bluepinrts/BP_PlayerCharacter`, and places the 6 P08 `APetCommandsFunctionalTest` actors in `/Game/Tests/PetAI/L_PetCommands`.
- **Observed P08 verification (2026-12-07 KST, `UnrealEditor-Cmd.exe -NullRHI`):**
  - `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` builds passed (exit 0); `Binaries/Win64/BornToEndure.target` verified to exclude `BornToEndurePetAITests`.
  - `BornToEndure.PetAI.P08.SetupAssets`: **1/1 passed** (`Saved/Logs/P08_SetupAssets.log`).
  - P08 suite (`BornToEndure.PetAI.P08.T08+BornToEndure.PetAI.P08.PIE.`): **11/11 passed** (`Saved/Logs/P08_Tests.log`).
  - Designated regressions (`BornToEndure.QA.Foundation+BornToEndure.Pet.CommandPolicy+BornToEndure.Pet.CommandDispatch+BornToEndure.Pet.P01.Lifecycle+BornToEndure.Pet.P02.ItemTransaction+BornToEndure.PetAI.P07.T07+BornToEndure.PetAI.P07.PIE.`, `SetupAssets` excluded): **27/27 passed** (`Saved/Logs/P08_Regressions.log`).
  - Interactive Editor PIE verification (`PetTest` and `L_PetCommands` keyboard shortcuts, HUD/Guard markers with ImGui OFF, shop/detail/reward selection regression, `Alt+Q` ImGui) was confirmed complete by the user on 2026-12-07 KST (`-NullRHI` does not verify live viewport rendering or keyboard/ImGui interaction); after resolving native Functional Test warning promotion (`PlayerHUDWidget.cpp` normal init logs set to `Display`; `PetAIWorldScenario.cpp` `ExpectAutomationWarningOnce` single-occurrence expectation for intentional negative-path checks in `T08b`/`T08f`/`T08g`), the rebuilt Normal-RHI Editor run (`Saved/Logs/BornToEndure.log` `Test Run 3`) passed **24/24** `L_PetCommands` native Functional Tests (18 Q00 + 6 P08 leaves) with zero warnings/errors; P08 R1 review gate remains pending.

### QA migration inventory

The Q00 baseline [expected manifest](../../Scripts/QA/ExpectedTests.json) (`Q00-P07-2026-12-07`, 84 Automation + 18 Functional) was reconciled in Q02 to revision `Q02-P08-2026-12-07`, recording **97 source-declared Automation registrations** (68 `retain` including `BornToEndure.PetAI.Q01.PIE.LifecycleGuards`, 23 `legacyScenarioAlias` PIE wrappers, and 6 `assetAuthoringExcluded` `SetupAssets` commands) and **24 canonical named Functional Test actors** in `/Game/Tests/PetAI/L_PetCommands` (18 Q00 + 6 P08). Q04 parity (`parityRevision: Q04-P08-2026-12-08`, keeping `inventoryRevision: Q02-P08-2026-12-07` until Q05 retirement) added bidirectional `legacyAlias` ↔ `canonicalNativeId` mappings, Q02/Q04 verified `rhi` eligibility, and `q05Disposition` metadata for retired wrappers and dashboard-only tests (`BornToEndure.QA.Foundation.*`, `T08eh.PetTestBatchController`). Exclude `SetupAssets` from all routine groups and profiles.

Saved-map and Blueprint readback confirmed the Q00 actor inventory, and live `Automation List` discovery in Q02 verified all configured group expansions against the manifest. Future additions require a new manifest revision. The Q05 inventory has 65 active, eligible Automation declarations, 6 excluded asset writers and 24 canonical actors. The manifest retains 27 retired IDs separately for Q04 traceability. See [Q00](../../Docs/Plans/QARework/Q00_Baseline.md), [Q02](../../Docs/Plans/QARework/Q02_Execution.md), and [Q04](../../Docs/Plans/QARework/Q04_Parity.md) for fixture requirements, parity ledger, exclusions, history and review status.

### Q04 Parity & Access-Surface Notes

- **Canonical vs Legacy Wrapper Parity (same `BornToEndureEditor Win64 Development` build):** `BTEFunctional` passes **24/24** with 0 warnings/errors in `NullRHI` (`20261207T163546713Z-Functional-0deb35af`), `NormalRHI` (`20261207T163802348Z-Functional-d5f2fb45`), and isolated UI Import (`20261207T172247636Z-Import-BTEFunctional-8d81afb7` from `20261208-UI-BTEFunctionalClean`), executing strictly under `Route=Native` with zero dashboard/ImGui callback usage. `BTELegacyWrappers` passes **23/23 `passedWithWarnings`** in `NullRHI` (`20261207T164007482Z-LegacyWrappers-ed072708`, emitting 5 startup `LogCrowdFollowing`/`LogTemp` warnings per test = 115 total) and **22/23 `passedWithWarnings`** in `NormalRHI` (`20261207T164210718Z-LegacyWrappers-25babcff`).
- **Cold NormalRHI `T04a_BoundaryHysteresis` `10.00s` constraint & `Summary.json` `timedOut=0` note:** Both canonical `FT_PetCommands_T04_Boundary` (`20261207T164625725Z-ExplicitTests-4a9ff327`) and legacy `BornToEndure.PetAI.P04.PIE.Boundary` (`20261207T164210718Z-LegacyWrappers-25babcff`, retry `20261207T164510395Z-ExplicitTests-dc290898`) report `Summary=failed` (`counts.failed=1, timedOut=0`, since `counts.timedOut` tracks process-level Execution/Drain timeouts only) and `Log=Outcome=TimedOut` when executed first in a cold NormalRHI process (`~3.20s` cold `FWeaponEffectAssetPreloader` + `~6.84s` scenario > `10.00s` `TimeLimit`), while passing in `NullRHI`, warm `NormalRHI` batches (`BTEFunctional`), and user-observed warm Editor UI (`Test Run 7`: `Success`). On 2026-12-08 KST the user raised the saved actor `TimeLimit` to `15.0` (manual change by the user). Agent cold standalone NormalRHI re-run `20261207T174111916Z-ExplicitTests-21226afc` passed (`ElapsedSeconds=11.329`, `Cleanup=Passed`). The `10.00s` figures are historical. Both migration failures affected the recorded Q04 runs. Both IDs remained required and passed after the Q06 data correction.
- **Negative paths, UI `StopTests`, & dashboard-only audit:** Verified `BTEPIEGuards` (`20261207T165323687Z-BTEPIEGuards-68f68741`), `BTEAutomationLogic` (`20261207T165417700Z-BTEAutomationLogic-bf9f8ff2`, 65/67 + 2 reproduced migration failures), `-RetryOf` first-failure preservation (`20261207T165525081Z-ExplicitTests-2d56cd44`), UI `StopTests` (`20261208-UI-Q04Parity/Execution.log`, isolated from `8d81afb7`: running-stop `Test Run 5` `Outcome=Aborted Cleanup=Passed`; intentional fast waiting-stop `Test Run 4` `FunctionalTest.cpp:299` `EnsureFailed` contained by Q01 guards with `Cleanup=Passed`), `SetupAssets` rejection, `CompareResults.ps1` compatibility checks, and `TestRunTests.ps1` (32/32). See [Q04_Parity.md](../../Docs/Plans/QARework/Q04_Parity.md#output-contracts) for the complete 24-case parity table, `GameQATestTypesTests.cpp` non-UI invariant audit requirement, and Q05 control/manual-debug separation.

### Native groups, profiles, and CLI runner

`Config/DefaultEngine.ini` (`[/Script/AutomationController.AutomationControllerSettings]`) and `Scripts/QA/ExpectedTests.json` define shared safe groups for both `Tools > Test Automation` and `Scripts/QA/RunTests.ps1`. Mixed-prefix namespaces use both-anchored allowlists (`MatchFromStart=true,MatchFromEnd=true`) so `SetupAssets` and retired QA IDs are excluded from routine selections:

| Group | Count | Environment & Default RHI | Scope |
|---|---|---|---|
| `BTEQuick` | 6 | worldless, `-NullRHI` | `BornToEndure.Pet.CommandPolicy.T01a`–`T01m` |
| `BTEFeaturePetLogic` | 5 | pure/isolated, `-NullRHI` | P04 navigation/lifecycle Automation subset |
| `BTEFeaturePetPIE` | 1 | single PIE (`L_PetCommands`), Normal RHI | `FT_PetCommands_T04_Return` |
| `BTEFeatureCombat` | 10 | isolated, `-NullRHI` | Six retained combat controls plus `BornToEndure.Combat.Receiver`, `.Periodic`, `.DerivedLimits` and `.Extension` |
| `BTEAutomationLogic` | 72 | worldless/isolated, `-NullRHI` | Retained non-PIE Automation leaves, including the four combat contract leaves and `BornToEndure.PetAI.Q05.RunnerStateContract` |
| `BTEPIEGuards` | 1 | single PIE (`L_PetCommands`), `-NullRHI` | `BornToEndure.PetAI.Q01.PIE.LifecycleGuards` |
| `BTEFunctional` | 26 | single PIE (`L_PetCommands`), Normal RHI by default | All 26 canonical `FT_PetCommands_*` actors |

**Profiles in `Scripts/QA/RunTests.ps1`:**
- `Quick`: runs `BTEQuick` (6 leaves).
- `Feature` (`-FeaturePreset Pet|Combat`): runs `BTEFeaturePetLogic` -> `BTEFeaturePetPIE` serially, or `BTEFeatureCombat`.
- `Functional`: runs `BTEFunctional` (26 canonical `L_PetCommands` actors).
- `Regression` / `Full`: runs compatible children serially (`BTEAutomationLogic` -> `BTEPIEGuards` -> `BTEFunctional`), waiting for full process teardown between children. The P02 inventory registers 95 unique eligible leaves. The P01 Regression passed its then-current 93-leaf set. The combined post-migration run is scheduled in P05.

Q06 keeps `BornToEndure.Pet.P07.FireBurningMigration` and `BornToEndure.Pet.P07.OperatingWeaponStatusMigration` in both profiles. Either failure makes the profile fail and prevents Release acceptance. Preserve original and retry evidence. Detailed attack verification is tracked for follow-up attack-specific Automation and Functional Tests. See the [Q05 disposition](../Plans/QARework/Q05_Cutover.md#progress-record).

**Runner commands and evidence layout (`Saved/QA/Runs/<RunId>/` & `Saved/QA/Baselines/<compatibility-key>/`):**

```powershell
# Profile run (discovery preflight -> isolated execution -> RunMetadata.json + Summary.json)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/RunTests.ps1 -Profile Quick
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/RunTests.ps1 -Profile Functional -RHI NormalRHI
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/RunTests.ps1 -Profile Full

# Rerun linked to an earlier failure (preserves firstFailure while keeping both attempts intact)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/RunTests.ps1 -Profile Quick -RetryOf <firstFailureRunId>

# Coordinated UI session import (supports children and Feature.presets; missing -ReportExportPath yields uiLimited=true, status=incomplete)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/RunTests.ps1 -Mode Import -Group BTEFunctional -ImportReportPath <path>\index.json -ImportLogPath <path>\Execution.log

# Sidecar finalization / orphan reconciliation (never edits raw logs/index.json or synthesizes missing index.json)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/RunTests.ps1 -Mode Finalize -RunId <RunId>

# 1-depth metadata-only discovery (no recursive index.json/log scan)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/RunTests.ps1 -Mode Discover -Profile Quick -IncludeIncomplete

# Comparison, baseline resolution, and explicitly approved immutable baseline promotion
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/CompareResults.ps1 -Action Compare -CandidateRunId <candId> -BaselineRunId <baseId>
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/CompareResults.ps1 -Action Promote -CandidateRunId <candId> -ApprovePromotion -ApprovedBy "<operator>" -ApprovalReason "<reason>"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/CompareResults.ps1 -Action ResolveBaseline -CompatibilityKey <compatibilityKey>

# Deterministic Q02/Q03 contract & negative-path self-test harness (isolated mock + fixture copies under Saved/QA/SelfTests/)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/QA/TestRunTests.ps1
```

For a coordinated Development Editor build and test, append `-Build` to a Run selection with exclusive build access and the Editor stopped. The runner invokes stock `Build.bat BornToEndureEditor Win64 Development` once before discovery. UBT owns dependency and incremental decisions. Build failure blocks all children. Never force both DLLs to relink to satisfy timestamps.

Reuse compatible existing builds by omitting `-Build`. The fallback screens each module's `.cpp` against its own DLL and shared or unknown inputs against both. A receipt can predate either DLL. Both paths check the target receipt, engine version and nonempty DLLs. Timestamps cannot establish dependency changes, deletions or preserved file dates. Use `-Build` for uncertain inputs. Reuse matching evidence only while inputs remain valid.

Attempts retain immutable UE artifacts (`Discovery.log`, `Execution.log`, native `index.json`) and atomically finalized `RunMetadata.json` and `Summary.json` v1. The CLI returns one compressed JSON line and exits nonzero for failed, blocked, timed out, aborted, incomplete and discovery-only attempts.

- **False-pass prevention & sidecar contracts:** `RunMetadata v1` captures `runnerProcess` (PID/start UTC while `Running`), `compatibilityKey`, `git.trackedChangesDigest` (content SHA-256 of modified/untracked files including binary assets), and `fingerprints` (`fixtureContractSha256`, `fixtureInputsSha256`, `defaultEngineIniSha256`, `defaultGameIniSha256`, `expectedTestsSha256`, `receiptSha256`, `moduleDllSha256`). `Summary v1` validates native top-level totals against `tests[]` (`nativeTotalMismatch`), classifies coarse `Success` entries containing required-fixture skip warnings (`RequiredActorLabels` / `Skipped` tokens) as `blocked=1` without double-counting, enforces `Cleanup=Passed` on functional checks, sets unknowable counts to `null`, and links `-RetryOf` chains to `firstFailure`.
- **Comparison & immutable baselines (`CompareResults.ps1`):** Requires compatible `inventoryRevision`, `profile`/`featurePreset`/`group`, `target`, `engine`, `contractRevision`, `fixtureContractSha256`, `world`/`map`/`netMode`/`rhi` (and `deviceClass` for `Performance`), returning `nonComparable` with exact `mismatchedKeys` on mismatch while allowing intentional source/asset/DLL changes and recording both identities. Classifies leaves as `stable`, `regression`, `fixed`, `persistentFailure`, `differentFailure` (`failureChanged`), `new`, `missing`, `notRun`, `blocked`, `skipped`, `unknown`, `cleanupDefect`, or `incompleteUnconfirmed`. Incomplete runs cannot establish `fixed`/`stable` or promote. Valid promotions are mutex-serialized into create-new `Saved/QA/Baselines/<compatibility-key>/<promotion-id>/pinned/` snapshots with SHA-256 verification and atomic `approved-current.json` pointer updates.

> **Historical pre-correction snapshot:** Running `BornToEndure.Pet.P07.FireBurningMigration` and `BornToEndure.Pet.P07.OperatingWeaponStatusMigration` inside `BTEAutomationLogic` reproduced their Q00-noted historical failures (`failed=2`, clean `Quit` exit code `-1`), while `BTEQuick` (6/6), `BTEFeaturePetLogic`+`BTEFeaturePetPIE` (6/6), and `BTEFunctional` (24/24 in both Normal RHI and `-NullRHI`) pass with zero warnings/errors. See the [Q06 correction and later runs](../Plans/QARework/Q06_Integration.md#migration-data-correction-2026-12-11-kst).

### Reviewing a native run

Discovery must exit successfully before execution, even when it lists every requested test. When finalizing a parent, compare the registered children's expected IDs with the original parent selection, counting repeated IDs across children. A mismatch prevents a pass even if every registered child passed.

Cleanup failure fails the run. Report assertions independently. A cleanup-only failure can retain passing assertions when the evidence is complete. Missing assertion evidence cannot establish a pass.

1. For a current Run check the exit code, `status`, `reason`, `runId`, `buildStatus`, `freshness` and `summaryPath`. A build marked `notRun` needs existing build evidence. Early argument errors can lack sidecars.
2. Use the envelope for ordinary assessment, including aggregates. Match expected, selected, executed and completed counts with the requested scope. Check clean and warning passes, failures, missing, extra, duplicate, unfinished and reconciliation counts, warnings/errors, assertions and required cleanup. Unknown counts are not zero. Aggregate outcomes list distinct child values. Preserve warnings and retry lineage.
3. For failures, ambiguity or required proof, follow `summaryPath` and only affected `children[].summaryPath` entries. The envelope lists up to five failure IDs. Inspect relevant native events for terminal proof and metadata for historical compatibility (build, Git, fingerprints, manifest and environment). Use `-Mode Discover` if paths are unknown. Parent report/log paths may be null.
4. Stop once structured evidence answers the question. Preserve raw Unreal logs intact. Running an approved native test includes the runner's built-in sidecar generation. Agent access to raw logs through shell, Editor or MCP requires separate, explicit user approval. If JSON is insufficient, state the unresolved question, exact log path, test or run ID, search terms or time window, and maximum excerpt size. Wait for approval and retrieve only that excerpt. Never scan or dump logs speculatively. Import and Finalize can parse entire existing logs internally; do not use them to investigate a retained log under excerpt-only or ordinary feature/test approval.

### Enemy combat Functional world

`/Game/Tests/Enemies/L_EnemyCombat` owns four native `AEnemyCombatFunctionalTest` scenarios under `Project.Functional Tests.Tests.Enemies.L_EnemyCombat.`. The `BTEEnemyFunctional` group contains the four anchored leaves. Use `Scripts/QA/RunTests.ps1 -Tests '<exact leaf>' -RHI NormalRHI`. The native terminal event carries the saved actor path, PIE package, scenario, attempt ID, assertions and cleanup. Read the [P04 progress record](../Plans/EnemyCombatRework/P04_AssetMigration.md#progress-record) for verified outcomes and remaining observations.

Native Functional Testing can reuse a PIE world for adjacent leaves on the same map. These actors terminate their test-owned PIE after completion so each scenario starts with a fresh Player life, input state and reward run. The opt-in `-BTEEnemyCancel=Loading` and `-BTEEnemyCancel=ActiveContact` flags request native Editor PIE teardown in the exact Contact leaf at the corresponding stage. The regular CLI run omits these flags.

The separate Editor-only `BornToEndure.Enemy.SetupAssets` authoring test requires `-BTEAuthorEnemyCombatMap` and an absent target package. Run `BornToEndure.Enemy.WorldReadback` in a fresh Editor process to inspect the saved fixture. The ordinary runner excludes asset-authoring tests. The test-map directory is excluded through `DirectoriesToNeverCook`.

### Enemy density scenario

`BornToEndure.Enemy.Density` is an Editor Automation leaf in `BTEEnemyDensity` with its own NormalRHI deadline. Run `Scripts/QA/RunTests.ps1 -Tests BornToEndure.Enemy.Density -RHI NormalRHI`. The CLI uses the saved enemy combat map, opens single-player PIE and checks a short control load for simultaneous active counts, churn, base gold and return to idle. It remains outside Regression and Full. CLI sound is disabled by the runner.

The Editor-only console command `BTE.Enemy.Density 0`, `1` or `2` starts one sample in fresh `L_EnemyCombat` single-player PIE. The validation requires a 1920×1080 game viewport, High quality groups, 100% screen percentage, VSync off and a world audio device. The tiers target 30/50/5, 100/200/15 and 300/500/30 active enemies, projectiles and areas respectively. Each sample has 30 seconds of warmup and a 60-second collection window. The driver requests the saved wave mix through the production director with a transient density row, fires the gameplay bullet class, uses independent area sources and issues controlled lethal hits through the resolver. It keeps player contact damage and experience at zero to avoid defeat and level-up UI interruptions during measurement. The scenario uses transient objects and leaves the map and tables unchanged.

The driver writes `Saved/Profiling/EnemyDensity-<attempt>.csv` and a matching text summary with frame intervals, active counts, sampled process memory, admissions, kills, gold and cleanup. Start a separate Insights capture before invoking the command and align analysis to the sample start and end bookmarks. Keep the camera route fixed and capture audible output separately. The controlled lethal hits exercise the reward path. Projectile admission and lifetime counts alone cannot establish physical hit throughput, and the driver does not yet supply world-wide cue suppression or exact pickup accounting. Compare actual counts and the required gameplay events for each sample before using its frame percentiles. See the [P05 measurement plan](../Plans/EnemyCombatRework/P05_IntegrationAndPerformance.md#measurement-sequence).

### Enemy wave policy Automation

`BornToEndure.Enemy.WavePolicy` is registered under `BTEAutomationLogic`. Its transient DataTable fixture checks native migration defaults, value-copy isolation, seeded weighted choices, invalid input, Swift endpoints and reward overflow. `BornToEndure.Enemy.Lifecycle` uses an isolated world and a read-only historical presentation asset to cover prepared lease ownership, HP/kill order, callback pool deferral and same-definition reuse. `BornToEndure.Enemy.Settlement` checks the same staged key through the listener and fallback, bonus expiry, atomic overflow rejection and run isolation. The lifecycle leaf also checks cancellation against a newer request. `BornToEndure.Enemy.Content` is the cold native check for saved rows, bundles and gameplay mode difficulty handles. Saved world behavior and integrated payout require the named Functional tests.

### Combat receiver and periodic Automation

`BornToEndure.Combat.Receiver` and `BornToEndure.Combat.Periodic` use test-owned isolated worlds in the Editor module. The receiver probes inspect Point/Radial/Any dispatch, HP and lethal ordering, rejection before proc use, bounded legacy replay, and pool return during callbacks. The periodic test drives the native timer across tick and expiry boundaries and checks refresh attribution, terminal damage and the reused Enemy. Review native `index.json` for each leaf's `TestId`, `AttemptId`, `Assertions`, `Cleanup` and `Outcome`. Required cleanup is verified by the leaf and must report `Passed`. See the [P01 execution record](../Plans/EnemyCombatRework/ExecutionPlans/P01_ChangePlan.md).

The Editor-only `BornToEndure.Combat.DerivedLimits` and `BornToEndure.Combat.Extension` are registered under `BTEFeatureCombat` and `BTEAutomationLogic`. They cover immediate and delayed budgets, optional cues, the explicit explosion-to-Burning chain, exact admission for the single secondary target, and independent receiver projectile interception and reuse during callbacks. The final P02 Combat group passed both leaves with assertions and cleanup passed. `DerivedLimits` also passed in Normal RHI with a rendered Niagara control. Three exact Pet Functional leaves passed in the named `L_PetCommands` PIE world. For explicit selection, `RunMetadata.environment.map` records the command-line launch map. The native scenario validates its actual PIE package. See the [P02 results and retry history](../Plans/EnemyCombatRework/ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence).

### Named native Pet Functional Tests (Q01)

Use a cold Development Editor and select exact `Project.Functional Tests.Tests.PetAI.L_PetCommands` actor leaves. Use the saved actor label as the report identity and the saved object name as the invocation identity. A qualifying run starts from an idle Editor, uses one standalone PIE instance of `/Game/Tests/PetAI/L_PetCommands`, and proves the actual actor and `ScenarioId`. Close only the test-owned PIE before reusing the Editor if the native window leaves the session open.

Use `[PetAIQ01]` records to correlate the native test ID, attempt ID, actor, map package, world, PIE instance, preparation, start and terminal. Require the exact public Unreal result and the terminal assertion and cleanup outcomes. Native error promotion can fail an otherwise completed runner (previously observed for unset combat-fixture hit-effect IDs, focus-only controller HUD initialization warnings, and `UEffectSubsystem::PreloadEffectAssets` treating `UAssetManager::LoadPrimaryAsset` returning `nullptr` for already-loaded assets as failure; now fixed across `PetAIWorldScenario.cpp`, `BaseProjectile.cpp`, `DefaultPlayerController.cpp`, and `EffectSubsystem.cpp`, achieving 18/18 native zero-warning passes in both Normal RHI and `-NullRHI`). Still retain valid input fixtures, required-prerequisite errors, and safe cleanup, and keep original logs and native reports. A canceled result or an unexecuted leaf does not qualify.

The actor requires an active native request matching the named actor in a test-launched PIE. The native actor and scenario runner handle readiness, assertion results, abort and cleanup. A missing or ambiguous actor, a missing required Terrain fixture, or failed cleanup prevents successful completion. A cleanup failure blocks new scenarios in that same PIE world. Note that issuing `StopTests` from idle on the same frame as UE's `RunTestOnMap` can tear down PIE early and trigger UE's `FunctionalTest.cpp:299` `EnsureFailed` in Editor World while `[PetAIQ01]` aborts safely with zero starts. The focused `BornToEndure.PetAI.Q01.PIE.LifecycleGuards` test covers the scenario-level prerequisite, abort and cleanup guard. See the [Q01 execution record](../Plans/QARework/Q01_NativeWorld.md#progress-record) for observed results, coordinated `Stop Tests` logs, and open manual confirmations.

## 4. Runtime Debug Tools and Legacy Benchmark Actors

### Active ImGui Debug Tools

| Class | Source Path | Functionality & Hook |
|---|---|---|
| `UDebugImGuiComponent` | `Source/BornToEndure/Component/Debug/DebugImGuiComponent.{h,cpp}` | Renders Pets (`DrawPetInfo`) and World & Memory (`UEffectSubsystem` preloads, `UObjectPoolSubsystem` `GetActorPools()`, `UWeaponAreaSubsystem` active areas) tabs via `FImGuiDelegates::OnWorldDebug`. Skips the draw binding in PIE for `/Game/Tests/PetAI/L_PetCommands` (note: lacks `#if !UE_BUILD_SHIPPING` guard; player/camera/movement helper methods exist but are not wired into `DebugDrawPlayerInfo()`) |
| `UStarterPlayProbe` | `Source/BornToEndurePetAITests/QA/StarterPlayProbe.{h,cpp}` | Editor-only manual observation in single-player PetTest PIE after lobby travel. Use ue-mcp `editor.invoke_static_function` on `StarterPlayProbe.SampleStarterPlay` in PIE. Set only `bStart` to start from waiting, only `bSkip` to request a skip, or both false to sample. Read elapsed world seconds after start, wave, skip result, Game Over, HP, level, XP, wallet, active and moving counts. Sample time can advance after defeat. Track purchases separately. For one starter, `InspectProgress(Action, Amount)` also reads pause and owned item rows. `Prepare` enables invincibility and grants XP to half a point below the next threshold. `Gold` requests a debug grant. `Shop`, `Buy` (zero-based index) and `Close` call the controller. `Vulnerable` clears invincibility. End PIE to discard session changes. Exclude assisted runs from economy measurements. The probe refuses automated worlds and does not verify physical input, kill attribution or pool reuse. |
| `AGameDebugActor` | `Source/BornToEndure/DebugCode/GameDebugActor.{h,cpp}` | Consolidated 4-tab ImGui debug hub (`#if !UE_BUILD_SHIPPING`, skipped when `GIsAutomationTesting`): Game Flow (state, wave timer, all 6 `FWaveDifficultyValues`, pre-start countdown, `StartGame`/`EndGame`/`SkipToNextWave`, test announcement trigger, cues-off toggle), Player (HP/invincibility, Curve EXP/Gold/grants, live store offer inspection, nearby enemies), Pet Management (owns `UPetDebugComponent`), and Enemy (live world enemy table, status overlay, standalone `PetTest` stationary manual target) |
| `UPetDebugComponent` | `Source/BornToEndure/DebugCode/PetDebugComponent.{h,cpp}` | Owned by `AGameDebugActor`; renders Pet roster, command controls, world overlays/ranges, selected Pet telemetry & active skill state, plus a consolidated `소환·장비 지급` sub-tab for `DT_Pet` async spawn/remove and searchable Weapon/Stat item grants, applying deferred actions in `ApplyPendingAction()` after ImGui window close |
| `APetAddAndRemoveDebugActor` | `Source/BornToEndure/DebugCode/PetAddAndRemoveDebugActor.{h,cpp}` | ImGui panel for listing, adding, and removing Pets on the local player's `UPetManagerComponent` |
| `APetItemDebugActor` | `Source/BornToEndure/Item/PetItemDebugActor.{h,cpp}` | ImGui panel for granting Stat/Weapon items (async catalog load via `FStreamableDelegate`) and inspecting synergies on owned Pets |

### Manual combat cue comparison

In a fresh single-player Development Editor PIE session, select the same starter in MainLobby and enter PetTest. Before starting, use **Alt+Q → 게임 진행 → 전투 효과 끄기** for the comparison only. Select **게임 시작** and release ImGui input with **Alt+Q**. The switch locks after start and resets with the world. Compare ordinary attacks, damage, kills, one settlement per life, bonus pickup, subsequent spawns and wave progression against the enabled run. Record visible and audible differences separately. Timing and random drops can differ. The coin mesh and gameplay actors remain visible. The switch is unavailable during automation.

### Manual Enemy target in PetTest

In Standalone Editor PIE, start from `/Game/Maps/MainLobby` and select a starter. After travel to `/Game/Maps/PetTest`, select its slot and face open navigable ground. Open ImGui input with **Alt+Q** and choose **Enemy → 테스트 적 생성** in `GameDebugActor`. Spawning projects a point about 500 cm ahead to NavMesh and checks the path from each selected, living Pet. The tab reports a failed placement or displays the target's HP and count of hits that applied positive damage.

Release ImGui input with **Alt+Q** and aim at the target. Use **T** to set Focus, the Pet slot key to select the recipient, and **G** to order direct Attack. From outside weapon range, confirm that the Pet approaches, fires, and reduces the target's HP. Use **E** to test the selected Pet's active skill. The target has **99,999 initial HP**, receives ordinary damage and status effects, and has autonomous movement and melee collision disabled. Use **Enemy → 테스트 적 제거** to remove it or end PIE. The tool creates one transient target at a time and is available in manual Standalone Editor PIE on `PetTest`.

`BornToEndure.Pet.P03.DamageLifecycle` checks the target's health, eligibility, damage deduplication, hit count, and invalidation on removal. `FT_PetCommands_T07a_DirectAttackTactics` uses the same enemy spawn code and asserts approach and basic-attack damage in `L_PetCommands`. Live key input and the Enemy tab remain attended checks.

### Basic Pet overlay in PetTest

In Normal RHI PIE, enable **기본 오버레이** under **GameDebugActor → Pet 관리 → 오버레이·조작**. The label above each enabled Pet shows its slot, tactic, Stop and Auto Skill settings, active order and target, and committed execution phase. A pending order and a resume candidate appear only while present. Stop can be enabled while a direct order runs. A matching order and lifetime/action generations are required to show an execution phase for that order.

Release ImGui input and issue different orders to two Pets. Verify that Focus changes leave each existing order's displayed target intact. Check attack approach and firing, Recall, a pending order during casting, Downed, and target removal. Verify readability with four nearby Pets and confirm that the overlays accept no input. The P08 T08g Automation test covers the summary data. The actual viewport appearance and keyboard interaction require attended PIE.

### Legacy Profiling / Benchmark Actors (`Source/BornToEndure/TestCode/`)
- **`ATestNiagaraPoolActor`** (`TestNiagaraPoolActor.{h,cpp}`): ImGui-controlled Niagara burst/continuous spawn benchmark (`FImGuiModule::AddWorldImGuiDelegate` + `FTimerManager`).
- **`ATest_BTSandBTTask_BP_CPP`** (`Test_BTSandBTTask_BP_CPP.{h,cpp}`): ImGui-controlled legacy `ABaseEnemy` spawn benchmark comparing Blueprint vs C++ BT nodes (`Content/Maps/PetAITest_BP_CPP.umap`).
- **Observed cleanup & shipping-guard notes:** Both `TestCode/` actors unbind their ImGui delegate in `EndPlay` but do not clear `FireTimerHandle` in `EndPlay`. `ATestNiagaraPoolActor` (like `UDebugImGuiComponent`) lacks an `#if !UE_BUILD_SHIPPING` guard.

---

## 5. Delegates and Events in Tests and Debug Tools

All plugin/engine delegates used exclusively by tests and debug tools are reconciled in [Delegate Index](../Reference/DelegateIndex.md):
- **`FImGuiDelegates::OnWorldDebug(World)`:** Manual runtime tools (`UDebugImGuiComponent`, `AGameDebugActor`, `APetAddAndRemoveDebugActor`, and `APetItemDebugActor`) bind in `BeginPlay` and remove their handles in `EndPlay`. The system debug component skips the binding in `L_PetCommands` PIE and logs `DebugDrawRegistration=Skipped`. `UPetDebugComponent` separately binds `APetCompanionCharacter::OnPetCommandResults` in `SyncPets` and unbinds in `EndPlay` under `#if !UE_BUILD_SHIPPING`.
- **`FImGuiModule::AddWorldImGuiDelegate` (`FImGuiDelegate`):** Bound in `BeginPlay` and removed in `EndPlay` in `ATestNiagaraPoolActor` and `ATest_BTSandBTTask_BP_CPP`.
- **`FStreamableDelegate` (`APetItemDebugActor::RefreshCatalog`):** Bound via `CreateUObject(..., &APetItemDebugActor::OnCatalogLoaded)`; cancelled via `CatalogLoadHandle->CancelHandle()` in `RefreshCatalog` and `EndPlay`.
- **`FWorldDelegates`:** `OnWorldPreActorTick` / `OnWorldPostActorTick` temporarily bound and immediately removed inside `WeaponEffectTests.cpp` (`FFireBurningMigrationTest`); `OnWorldTickStart` / `OnWorldCleanup` bound via `AddRaw` in `FBornToEndurePetAITestsModule::StartupModule` and removed in `ShutdownModule`.
- **`FAutomationTestFramework::OnTestEndEvent` (`void(FAutomationTestBase*)`):** `APetCommandsFunctionalTest::PrepareTest` binds `OnAutomationTestEnded` with `AddUObject` while its native test is active. Only the matching engine test can trigger abort. The actor removes the handle before normal result publication and during EndPlay. The engine broadcast follows its success calculation, so actor abort evidence is required for native Stop.
- **`UPathFollowingComponent::OnRequestFinished`:** Temporarily bound via `AddLambda` and immediately removed in `FPetAIWorldScenarioRunner::TickReturnScenario` (`PetAIWorldScenario.cpp`).
- **`FTSTicker::GetCoreTicker().AddTicker`:** One-shot `FTickerDelegate` lambdas (returning `false`, weak fixture capture) in `WeaponEffectTests.cpp`.

---

## 6. Static vs Runtime Validation Boundaries

- **Statically confirmed in this documentation pass:** Source structure, test suite inventory, assertions/scenarios, debug hook bindings/unbindings.
- **Not executed (requires Editor / Automation Runner / PIE):**
  - UBT / UHT compilation of `BornToEndure` and `BornToEndurePetAITests`.
  - Execution of any `BornToEndure.Pet.*` / `BornToEndure.PetAI.*` Automation test or `APetCommandsFunctionalTest` in `L_PetCommands`.
  - Live PIE verification of Gameplay HUD, Store, Level-Up, Wave spawning, BT/StateTree AI, and ImGui overlays.

## MCP-backed Automation and Functional Test execution

Environment and backend capability reference: [DevelopmentEnvironment.md](DevelopmentEnvironment.md).

### Backend selection

- Codex: existing project-scoped ue-mcp.
- Antigravity: direct Epic Unreal MCP when ue-mcp is unavailable.
- Native Unreal Automation and approved command-line execution remain supported verification routes.
- Reuse the native test selection and evidence flow. Use manual ImGui only for attended gameplay debugging in its supported environments.

### Direct Epic Unreal MCP workflow

1. Verify the active project, engine version, Editor connection and current PIE/map state.
2. Discover AutomationTestToolset using the available Toolset discovery interface.
3. Inspect the actual execution and result schemas.
4. Call DiscoverTests and wait for the reported discovery-ready state.
5. Call ListTests with the relevant name/tag filters.
6. Verify exact discovered test paths, prerequisites, fixtures, maps, execution mode and expected results.
7. Execute approved tests using RunTests or RunTestsByFilter.
8. Poll GetTestStatus until a terminal result is observed or the approved timeout is reached.
9. Collect structured GetTestResults and apply the [native evidence procedure](#reviewing-a-native-run).
10. Verify cleanup, final Editor/PIE state and test environment readiness.

Do not treat a successful MCP response as a successful test.

### Pet AI P04 example

Verified AutomationTestToolset identifier:

`AutomationTestToolset.AutomationTestToolset`

Verified discovery call:

`DiscoverTests(bForceRediscover=false)`

Example listing parameters:

- nameFilter: BornToEndure.PetAI.P04
- tagFilter: empty string
- limit: 200

Supported execution approaches observed in the inspected schema:

- RunTests: exact full test path array returned by ListTests.
- RunTestsByFilter: prefix expression `StartsWith:BornToEndure.PetAI.P04` or `^BornToEndure.PetAI.P04`.

These are execution candidates, not previously executed direct-MCP commands.

Before executing a prefix filter, inspect the exact matching tests and exclude asset-authoring operations such as `SetupAssets` from routine regression runs.

Prefer explicit test paths when a prefix includes mutation operations or incompatible execution modes. Verify execution environments and prerequisites.

Run asset/setup checks as required before scenarios that depend on them. Separate regular Automation, PIE and Functional scenarios when necessary.

### Functional Tests and manual ImGui

- Automated scenarios use native Unreal Automation and original report events. In isolated QA worlds, verify no automated or manual debug draw registration.
- Use the designated manual gameplay environment for attended input, HUD, viewport and ImGui tools. Record these observations separately from Automation results.

### Native execution fallback

Use the [native build and test procedure](#native-build-and-test-procedure) for path discovery, coordinated build targets, asset-authoring and verification evidence.

If MCP test execution is unavailable, unreliable or incompatible with the required scenario, use an approved native Unreal Automation route or the verified command-line procedure.

Do not blindly repeat a reflective Functional Testing call that has produced an Editor assertion.

Recheck current Editor state and preserve failure evidence before selecting an alternative.

### Evidence and completion

Record:

- Execution backend and method.
- Exact test IDs and filters.
- Discovered, executed and completed counts.
- Passed, failed, skipped, aborted and timed-out tests.
- Actual assertions, errors and log/report paths.
- PIE and cleanup results.
- Unverified or deferred checks.

Test discovery, available schemas, accepted execution requests and process exit codes alone do not establish test success.

Apply AGENTS.md approval, coordination and verification requirements throughout.

## Native build and test procedure

For StateTree development, run `BornToEndure.Pet.P01.Lifecycle` to check the saved `DT_Pet.Pet_01` row, its Pilot DA and StateTree, and the single running Brain after an isolated spawn. Use `BornToEndure.Pet.P03.T03a.BTSTCoexistence` and `BTEFunctional` for executor coexistence and representative gameplay behavior. Verify actual lobby selection, map travel and attended input separately in Normal RHI PIE starting from `/Game/Maps/MainLobby`. Check the selected Pet's row and running Brain type before testing commands. These Development checks do not constitute P09 or packaged release acceptance.

The P09 Lifecycle leaf loads and spawns both saved starter routes and the Pet Blueprint default DA as StateTree, with a single running Brain and failure cleanup. Common P02 dispatch and P08 input/HUD fixtures select the production StateTree configuration. T02c and P03 retain the legacy cases they explicitly exercise. Inventory and evidence distinguish those compatibility cases from the production acceptance route.

The named actors `FT_PetCommands_T08c_EnhancedInputRoute` and `FT_PetCommands_T09b_FourPetStateTreeIntegration` run in `/Game/Tests/PetAI/L_PetCommands`. The former checks the actual input route through the local controller and the recipient snapshot. The latter checks concurrent target snapshots, Recall, a same-slot replacement during casting, stale execution isolation, and Reset. `BornToEndure.PetAI.P09.SetupAssets` places those actors only and is outside routine profiles. Reconcile the native leaf IDs and terminal JSON evidence before accepting the run.

The P05/P06 phase records report native Unreal build and command-line execution; P06's [Execution Plan record](../Plans/PetAIRework/ExecutionPlans/P06_ChangePlan.md#8-execution-and-completion-record-2026-12-07-kst) records the backend and flags. These are historical implementation reports, not a new execution in this documentation revision.

1. Resolve the active project `.uproject` and installed UE 5.8 engine directory; verify actual paths, branch, worktree, targets and permissions. See [Development Environment](DevelopmentEnvironment.md). Do not reuse historical absolute paths blindly.
2. Coordinate exclusive access to the Editor/build outputs, inspect unsaved packages and PIE, and close the Editor normally when a full UBT build requires it. Never interrupt another worker's session.
3. Use `Build.bat` for the approved Editor target; build the Game target when module boundaries or the approved verification require it. Inspect UHT/UBT exit codes and relevant diagnostics. Check the Game receipt for exclusion of Editor test modules when relevant.
4. If explicitly approved and required, execute exact asset-authoring test paths (such as `BornToEndure.PetAI.P06.SetupAssets`) via the supported native Editor route. Verify compile, save, persistence and affected asset state. This is a mutation, not a routine test run.
5. Run exact discovered test IDs or verified safe filters; separate incompatible environments. Exclude `SetupAssets` from routine regressions. Apply the [native evidence procedure](#reviewing-a-native-run) to the returned run ID. Do not infer success from process exit alone.
6. Choose actual PIE/Editor interaction for input, visuals, fonts, DPI or scenarios requiring a representative world/graphics. `-NullRHI` is not visual verification. Record pending manual checks.

PowerShell command template (substitute verified paths and the exact approved test ID; no commands were executed in this revision):

```powershell
$engineRoot = '<verified UE 5.8 Engine directory>'
$projectFile = '<verified absolute .uproject path>'
$testId = '<exact discovered and approved Automation test ID>'
& "$engineRoot/Build/BatchFiles/Build.bat" BornToEndureEditor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE
& ./Scripts/QA/RunTests.ps1 -ProjectPath $projectFile -Tests $testId
```

Use `BornToEndure Win64 Development` with the same verified project argument when the Game build is required. P06 reports using `-NullRHI` for compatible command-line checks; do not add it to a run that requires rendering. Log names and paths must be taken from the actual run. Historical evidence remains in the owning phase records.
