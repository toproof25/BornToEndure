# Testing, Debugging, and Validation Coverage

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, including uncommitted `PetCommandPolicyTests.cpp`, `PetCommandDispatchTests.cpp`, and the Editor module `Source/BornToEndurePetAITests/`). **No builds, Automation tests, Functional Tests, or PIE sessions were executed during this documentation pass.**

## 1. Purpose and Boundaries

This reference catalogs all automated test suites, Editor functional test infrastructure, runtime ImGui diagnostic tools, and legacy benchmark/test actors, separating statically verified code contracts from checks that require Unreal Editor, Automation Runner, or PIE execution.

---

## 2. Automated Test Suites (`Source/BornToEndure/Tests/`)

All tests in `Source/BornToEndure/Tests/` compile under `WITH_DEV_AUTOMATION_TESTS` (using `EditorContext | EngineFilter` flags). Shared fixture `WeaponEquipTestFixture.h` provides `InstallEffectlessWeaponFixture(UDataTable&, FName)` so synchronous spawn/equip tests can clone a `UPetFireWeaponItemDataAsset` without weapon effects without mutating disk assets.

| Source File | Automation Test Name(s) | Execution Mode | Primary Verified Contracts |
|---|---|---|---|
| `PetLifecycleTests.cpp` | `BornToEndure.Pet.P01.Lifecycle` | Isolated `UGameInstance`/`UWorld` | Multi-species spawn (`Pet_01`/`Pet_02`), GUID isolation, mesh/BT/BB setup, idempotent `TryInitializePet`/`TryStartPetAI`, projectile pool refcounts across weapon swap, external `Destroy()`, delayed `SetFollowOwner`, rollback, optional P03 StateTree Pilot DA regression, owner teardown suppressing `OnPetRemoved` |
| `PetItemStatTests.cpp` | `BornToEndure.Pet.P02.StatContract`, `BornToEndure.Pet.P02.ItemTransaction` | Pure unit + Isolated world | `(Base+Add)*Mul` and insertion-order `Override` precedence, NaN rejection, clamping (`CriticalRate [0,1]`), `bDebugOnly` weapon exclusion, single weapon slot replacement & rollback, reentrancy guard inside `OnStatChanged`, atomic `TrySpendGoldForPurchase` & refund, AttackSpeed=0 pause/resume |
| `PetDamageTests.cpp` | `BornToEndure.Pet.P03.Element`, `P03.DamageLifecycle`, `P07.HitResult`, `P03.ProjectilePool` | Pure unit + Isolated world | `UElementCombatComponent` resistance clamping, `IsCombatReady()` gate, `AttackId` dedup, `FCombatTargetRef::IsCurrent()` pool generation guard, 0-damage immune hit (`bAcceptedHit=true`, `AppliedDamage=0`), lethal reward 1x grant & non-Pet kill exclusion, projectile snapshot immutability, stale `TimerDelegate` rejection, deferred projectile pool retirement |
| `PetHealthTests.cpp` | `BornToEndure.Pet.P04.Health`, `P04.EnemyNearestTarget` | Isolated world | Pet HP clamping, friendly fire rejection, resistance + `100/(100+Def)` defense formula, `MaxHealth` drop clamp without heal on restore, `EnterDowned()` idempotency & inventory preservation, HP=0 spawn registration, enemy nearest alive target selection skipping Downed Pets |
| `PetStatusEffectTests.cpp` | `BornToEndure.Pet.StatusEffects` | Isolated world (`World->Tick`) | `UCombatStatusEffectDataAsset` validation, DoT & expiry boundary (`bExecuteOnApply`), stacking/refresh policy, lag cap (1 tick), DoT kill reward & pool cleanup, compound `FInstancedStruct` effects, Pet slow modifier & Downed/EndPlay status clear |
| `PetSynergyTests.cpp` | `BornToEndure.Pet.P06.Synergy` | Isolated world (`friend` of `UPetItemComponent`) | Pre-load inventory preservation, `SynergyLoadRevision` fencing, invalid/duplicate asset rejection, exact tag matching, `bCountEquippedWeapon`, group tier promotion/demotion & deterministic tie-breaks, synergy `Override` precedence, remove-before-add `OnSynergyChanged` ordering, rollback, Downed retention, `EndPlay` cleanup |
| `PetActiveSkillTests.cpp` | `BornToEndure.Pet.ActiveSkill.Definition` (`#if WITH_EDITOR`) | Pure unit | `UPetActiveSkillDataAsset::ValidateDefinition` across `FPetSkillHealingAreaEffect`, `FPetSkillGuaranteedHitEffects`, `FPetSkillSelfStatEffect`, `OwnerPlayer` rejection, multi-effect rejection |
| `PetCommandPolicyTests.cpp` | 6 tests (`T01a`, `T01b`, `T01c`, `T01d`, `T01e`, `T01m`, `#if WITH_EDITOR`) | Pure worldless | Protected `Casting`/`CommittedInteraction` single-slot deferral, `SetStop`/`SetTactic`/`Reset`/`Downed`, invalid payload/`Duplicate`/`Stale`/`Expire`, Guard boundary bypass, `EnemySkill`-under-Stop restore, `Attack` suspend/resume preserving `OrderSequence`, `Removed` (`Gone`), `bPlayerOwnsMovement` gating |
| `PetCommandDispatchTests.cpp` | 5 tests (`T02a`–`T02e`, `friend struct FPetCommandDispatchTestAccess`) | Isolated world (sync + latent async) | 4-slot async reservation & out-of-order completion, first-eligible auto-selection, `Destroy()` rollback, reentrancy inside `OnPetCommandResults` & `OnPetAdded`, legacy BT `UnsupportedExecutor`, `ADefaultPlayerController` Focus generation invalidation, reentrant `DispatchSelected` winning by `OrderSequence` |
| `PetAINavigationTests.cpp` | `BornToEndure.PetAI.P04.T04d.ReturnSettings`, `T04d.RoamSettings`, `T04e.MoveLifecycleDouble`, `T04f.ArrivalPredicates` | Pure unit | Validates `FPetReturnSettings` & `FPetRoamSettings` defaults/bounds, `FPetMoveRequestTracker` callback-before/after-return, synchronous replacement abort & stale-exit fencing, purpose-specific arrival predicates (`NormalAttack`/`ActiveSkill`/`Interaction`/`Return`/`Roam`), and Guard outside-to-inside vs ordinary combat boundary rules |
| `PetAITargetTests.cpp` | `BornToEndure.PetAI.P05.T05m.TargetEligibility`, `T05d.FailedTargetBackoff`, `T05c.PoolReuseGeneration`, `T05g.PreStopProjectileLifetime`, `T05f.RoamFailureAndPriority` | Pure unit + Isolated world | Enemy vs generic-Actor `UnsupportedTarget` eligibility separation, generation-keyed `FPetFailedTargetBackoffTable` suppression/expiry/reset, pool reactivation Gen 1→Gen 2 firing block across all `UPetCombatComponent` restart paths, pre-Stop in-flight `ABaseProjectile` hit/pool-return with 0 new post-Stop shots, autonomous priority (`Return > Combat > FutureInteraction > Roam > Idle`), and roam failure backoff / Stop / Downed revocation |
| `WeaponEffectTests.cpp` | 12 tests (`BornToEndure.Pet.P07.WeaponEffectValidation`, `WeaponEffectDispatch`, `WeaponEffectRuntime`, `WeaponPreparation`, `WeaponPreparedCommit`, `WeaponAttackLease`, `FireBurningMigration`, `OperatingWeaponStatusMigration`, `WeaponExplosion`, `WeaponAreaLifecycle`, `WeaponAreaDamage`, `WeaponAreaCapacity`, `#if WITH_EDITOR`) | Pure unit + Isolated world (sync + latent async) | Editor `IsDataValid` cycle/graph checks, `BeforeDamage` scaling, `PerAttack`/`PerHitTarget` proc scopes, cascade budgets, cold disk async preloading, lease survival across weapon swap, production weapon status migrations (`Fire_01`, `Water_01`, `Ice_01`, `Lightning_01`, `Wind_01`), explosion LOS/knockback, ground area 3-per-Pet / 48-per-World caps |

---

## 3. Editor Pet AI StateTree Test Module (`Source/BornToEndurePetAITests/`)

Registered as an `Editor` module in `BornToEndure.uproject` (`BornToEndurePetAITests.Build.cs`). Depends on `BornToEndure`, `AIModule`, `GameplayTags`, `StateTreeModule`, `GameplayStateTreeModule`, `StateTreeEditorModule`, `PropertyBindingUtils`, `FunctionalTesting`, `UnrealEd`, `AssetTools`, `AssetRegistry`, `Kismet`, `NavigationSystem`, and `ImGui`.

| File | Key Types & Role |
|---|---|
| `BornToEndurePetAITestsModule.cpp` | Editor module entry point; binds `FWorldDelegates::OnWorldTickStart` and `OnWorldCleanup`, detects PIE on `/Game/Tests/PetAI/L_PetCommands`, discovers all placed `APetCommandsFunctionalTest` actors, mounts a shared ImGui panel (`"Pet AI 시험###PetAI_SharedRunner"`) via `FImGuiDelegates::OnWorldDebug(World)`, and supports scenario selection, individual and sequential `Run All` batch execution (halting on cleanup failure), safe `Abort`, `Reset` with diagnostic retention, explicit diagnostic clearing, and color-coded status (`Not Run`, `Preparing`, `Running`, `Passed`, `Failed`, `Timed Out`, `Aborted`, `Skipped`) |
| `StateTreeTransitionProbeTask.{h,cpp}` | Test-only `FPetSTTask_TransitionProbe` + controller-keyed `FPetSTProbeRegistry` tracking enter/exit/tick counts, unique `TokenId`s, committed keys, and injected `Succeeded`/`Failed` run statuses |
| `PetAIWorldScenario.{h,cpp}` | `FPetAIWorldScenarioRunner` (`T03b_IdleDowned`, `T04_FollowGuardRecall`, `T04a_BoundaryHysteresis`, `T04cd_DisconnectedAndOffset`, `T04f_RoamProvider`, `T05a_TargetRetention`, `T05b_GuardCombatAndStop`, `T05e_FreeRoamCombat`), `FPetAITestAssetBuilder` (`P03`/`P04`/`P05`), `APetCommandsFunctionalTest` (`AFunctionalTest` BP adapter with `RequestAbort`/`ResetRunnerState`), and P04/P05 Automation tests (`BornToEndure.PetAI.P04.*`, `BornToEndure.PetAI.P05.SetupAssets`, `P05.PIE.TargetRetention`, `P05.PIE.GuardCombat`, `P05.PIE.FreeRoam`) |
| `PetStateTreeExecutionTests.cpp` | 6 `EditorContext | EngineFilter` suites under prefix `BornToEndure.Pet.P03.` (`SetupAssets`, `T03a.BTSTCoexistence`, `T03c.PreloadFailure`, `T03d.BrainOwnershipLifecycle`, `T03e.EventAndSameLeaf`, `T03f.FourPetInstanceDataIsolation`) verifying single-brain ownership, `PossessGeneration` fencing, key-change re-entry, completion fallback to `Idle`, and 4-Pet instance-data isolation |

---

### P04 navigation and return validation

- **Pure & isolated-world Automation:**
  - `BornToEndure.PetAI.P04.T04d.ReturnSettings` and `T04d.RoamSettings` validate `FPetReturnSettings` and `FPetRoamSettings` defaults, finite bounds, and slot counts.
  - `BornToEndure.PetAI.P04.T04e.MoveLifecycleDouble` verifies `FPetMoveRequestTracker` early-completion matching, post-return completion, synchronous replacement Abort isolation, and stale-key fencing.
  - `BornToEndure.PetAI.P04.T04e.LateExitState` verifies in an isolated world that `APetCompanionAIController::StopReturn` / `ClearActiveExecutionKey` with an old key or stale generation never clears a newer active key.
  - `BornToEndure.PetAI.P04.T04f.ArrivalPredicates` verifies distinct arrival decisions across `NormalAttack`, `ActiveSkill`, `Interaction`, `Return`, and `Roam` at the same projected point, plus Guard outside-to-inside return vs inside-only combat boundary rules.
- **PIE / Functional Automation (`/Game/Tests/PetAI/L_PetCommands`):**
  - `BornToEndure.PetAI.P04.SetupAssets` is an authoring action excluded from routine regression runs.
  - `BornToEndure.PetAI.P04.PIE.Return` (`T04_FollowGuardRecall`), `PIE.Boundary` (`T04a_BoundaryHysteresis`), `PIE.Roam` (`T04f_RoamProvider`), and `PIE.Terrain` (`T04cd_DisconnectedAndOffset`) run through `FPetAIWorldScenarioRunner` in `L_PetCommands` PIE and can also be run individually or sequentially via the shared `Pet AI 시험` ImGui panel (`Saved/Logs/BornToEndure.log`).
  - `T04cd_DisconnectedAndOffset` (`PIE.Terrain`) expects user-placed fixture actors labeled `PetAI_P04Fixture_IslandA`, `PetAI_P04Fixture_IslandB`, and `PetAI_P04Fixture_NarrowLedge` with rebuilt navigation; if any is absent, the scenario cleanly reports `Skipped` with the exact missing actor labels.
  - The functional runner's transient Editor-world fallback has no saved map navigation and is reserved for `T03b_IdleDowned`.

### P05 normal combat and Free roaming validation

- **Pure & isolated-world Automation (`PetAITargetTests.cpp`):**
  - `BornToEndure.PetAI.P05.T05m.TargetEligibility`, `T05d.FailedTargetBackoff`, `T05c.PoolReuseGeneration`, `T05g.PreStopProjectileLifetime`, and `T05f.RoamFailureAndPriority`.
- **PIE / Functional Automation (`/Game/Tests/PetAI/L_PetCommands`):**
  - `BornToEndure.PetAI.P05.SetupAssets` is an authoring action excluded from routine regression runs; it recompiles `/Game/AI/Pet/ST_PetCommand` with P05 leaves and places `FT_PetCommands_T05a_TargetRetention`, `FT_PetCommands_T05b_GuardCombat`, and `FT_PetCommands_T05e_FreeRoam` in `L_PetCommands`.
  - `BornToEndure.PetAI.P05.PIE.TargetRetention` (`T05a_TargetRetention`), `BornToEndure.PetAI.P05.PIE.GuardCombat` (`T05b_GuardCombatAndStop`, spawning a temporary `ECC_WorldStatic` LOS obstacle dynamically and destroying it in `Cleanup()`), and `BornToEndure.PetAI.P05.PIE.FreeRoam` (`T05e_FreeRoamCombat`) run through `FPetAIWorldScenarioRunner` in `L_PetCommands` PIE and are registered in the shared `Pet AI 시험` ImGui panel (`Saved/Logs/P05_FullVerification.log`).

## 4. Runtime Debug Tools and Legacy Benchmark Actors

### Active ImGui Debug Tools

| Class | Source Path | Functionality & Hook |
|---|---|---|
| `UDebugImGuiComponent` | `Source/BornToEndure/Component/Debug/DebugImGuiComponent.{h,cpp}` | Renders Pets (`DrawPetInfo`) and World & Memory (`UEffectSubsystem` preloads, `UObjectPoolSubsystem` `GetActorPools()`, `UWeaponAreaSubsystem` active areas) tabs via `FImGuiDelegates::OnWorldDebug` (note: lacks `#if !UE_BUILD_SHIPPING` guard; player/camera/movement helper methods exist but are not wired into `DebugDrawPlayerInfo()`) |
| `AGameDebugActor` | `Source/BornToEndure/DebugCode/GameDebugActor.{h,cpp}` | Master ImGui debug window (`StartGame`, `EndGame`, `SkipToNextWave`, player invincibility, debug EXP/Level/Gold grants, enemy status inspector, owns `UPetDebugComponent`) via `FImGuiDelegates::OnWorldDebug` |
| `UPetDebugComponent` | `Source/BornToEndure/DebugCode/PetDebugComponent.{h,cpp}` | Owned by `AGameDebugActor`; renders per-Pet management tab, world overlays/ranges, and deferred actions (invincibility, damage, heal, remove item) applied safely after ImGui window close |
| `APetAddAndRemoveDebugActor` | `Source/BornToEndure/DebugCode/PetAddAndRemoveDebugActor.{h,cpp}` | ImGui panel for listing, adding, and removing Pets on the local player's `UPetManagerComponent` |
| `APetItemDebugActor` | `Source/BornToEndure/Item/PetItemDebugActor.{h,cpp}` | ImGui panel for granting Stat/Weapon items (async catalog load via `FStreamableDelegate`) and inspecting synergies on owned Pets |

### Legacy Profiling / Benchmark Actors (`Source/BornToEndure/TestCode/`)
- **`ATestNiagaraPoolActor`** (`TestNiagaraPoolActor.{h,cpp}`): ImGui-controlled Niagara burst/continuous spawn benchmark (`FImGuiModule::AddWorldImGuiDelegate` + `FTimerManager`).
- **`ATest_BTSandBTTask_BP_CPP`** (`Test_BTSandBTTask_BP_CPP.{h,cpp}`): ImGui-controlled legacy `ABaseEnemy` spawn benchmark comparing Blueprint vs C++ BT nodes (`Content/Maps/PetAITest_BP_CPP.umap`).
- **Observed cleanup & shipping-guard notes:** Both `TestCode/` actors unbind their ImGui delegate in `EndPlay` but do not clear `FireTimerHandle` in `EndPlay`. `ATestNiagaraPoolActor` (like `UDebugImGuiComponent`) lacks an `#if !UE_BUILD_SHIPPING` guard.

---

## 5. Delegates and Events in Tests and Debug Tools

All plugin/engine delegates used exclusively by tests and debug tools are reconciled in [Delegate Index](../Reference/DelegateIndex.md):
- **`FImGuiDelegates::OnWorldDebug(World)`:** Bound in `BeginPlay` and removed via `FDelegateHandle ImGuiDelegateHandle` in `EndPlay` across `UDebugImGuiComponent`, `AGameDebugActor`, `APetAddAndRemoveDebugActor`, and `APetItemDebugActor`; also bound via `AddRaw` (`Panel->DrawHandle`) in `FBornToEndurePetAITestsModule::OnWorldTickStart` for `L_PetCommands` PIE and removed in `OnWorldCleanup` / `ShutdownModule`.
- **`FImGuiModule::AddWorldImGuiDelegate` (`FImGuiDelegate`):** Bound in `BeginPlay` and removed in `EndPlay` in `ATestNiagaraPoolActor` and `ATest_BTSandBTTask_BP_CPP`.
- **`FStreamableDelegate` (`APetItemDebugActor::RefreshCatalog`):** Bound via `CreateUObject(..., &APetItemDebugActor::OnCatalogLoaded)`; cancelled via `CatalogLoadHandle->CancelHandle()` in `RefreshCatalog` and `EndPlay`.
- **`FWorldDelegates`:** `OnWorldPreActorTick` / `OnWorldPostActorTick` temporarily bound and immediately removed inside `WeaponEffectTests.cpp` (`FFireBurningMigrationTest`); `OnWorldTickStart` / `OnWorldCleanup` bound via `AddRaw` in `FBornToEndurePetAITestsModule::StartupModule` and removed in `ShutdownModule`.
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

Environment and backend capability reference:
[DevelopmentEnvironment.md](DevelopmentEnvironment.md).

### Backend selection

- Codex: existing project-scoped ue-mcp.
- Antigravity: direct Epic Unreal MCP when ue-mcp
  is unavailable.
- Native Unreal Automation and approved command-line
  execution remain supported verification routes.
- Reuse the existing shared test runner and ImGui
  integration.

### Direct Epic Unreal MCP workflow

1. Verify the active project, engine version, Editor
   connection and current PIE/map state.
2. Discover AutomationTestToolset using the available
   Toolset discovery interface.
3. Inspect the actual execution and result schemas.
4. Call DiscoverTests and wait for the reported
   discovery-ready state.
5. Call ListTests with the relevant name/tag filters.
6. Verify exact discovered test paths, prerequisites,
   fixtures, maps, execution mode and expected results.
7. Execute approved tests using RunTests or
   RunTestsByFilter.
8. Poll GetTestStatus until a terminal result is
   observed or the approved timeout is reached.
9. Collect GetTestResults and relevant log evidence.
10. Verify cleanup, final Editor/PIE state and test
    environment readiness.

Do not treat a successful MCP response as a
successful test.

### Pet AI P04 example

Verified AutomationTestToolset identifier:

`AutomationTestToolset.AutomationTestToolset`

Verified discovery call:

`DiscoverTests(bForceRediscover=false)`

Example listing parameters:

- nameFilter: BornToEndure.PetAI.P04
- tagFilter: empty string
- limit: 200

Supported execution approaches observed in the
inspected schema:

- RunTests: exact full test path array returned by
  ListTests.
- RunTestsByFilter: prefix expression
  `StartsWith:BornToEndure.PetAI.P04` or
  `^BornToEndure.PetAI.P04`.

These are execution candidates, not previously
executed direct-MCP commands.

Before executing a complete prefix, verify whether
all matching tests can share the same execution
environment and prerequisites.

Run asset/setup checks as required before scenarios
that depend on them. Separate regular Automation,
PIE and Functional scenarios when necessary.

### Functional Tests and ImGui

- Functional Test assertions and scenario state
  belong to the existing shared test infrastructure.
- ImGui controls and displays actual runner state.
- Preserve individual and sequential batch execution,
  readiness, reset, cleanup and diagnostics.
- Direct MCP execution does not replace required
  ImGui integration or visual/manual verification.
- Direct ImGui widget interaction is not assumed.

### Native execution fallback

If MCP test execution is unavailable, unreliable or
incompatible with the required scenario, use an
approved native Unreal Automation route or the
verified command-line procedure.

Do not blindly repeat a reflective Functional Testing
call that has produced an Editor assertion.

Recheck current Editor state and preserve failure
evidence before selecting an alternative.

### Evidence and completion

Record:

- Execution backend and method.
- Exact test IDs and filters.
- Discovered, executed and completed counts.
- Passed, failed, skipped, aborted and timed-out tests.
- Actual assertions, errors and log/report paths.
- PIE and cleanup results.
- Unverified or deferred checks.

Test discovery, available schemas, accepted execution
requests and process exit codes alone do not establish
test success.

Apply AGENTS.md approval, coordination and verification
requirements throughout.