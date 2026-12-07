# P05 Execution Plan — Pet-Centered Normal Combat and Free Roaming

> **Current recorded status:** P05 implementation COMPLETE (2026-12-07 KST), as reported in the [phase Progress Record](../P05_CombatAndRoaming.md#progress-record) and [execution index](../INDEX.md). Historical draft authorization below is preserved; separate implementation-approval evidence is not included in this archive. Do not rerun this completed phase by default.

## 1. Objective and Scope

Implement and verify **P05 (Pet-Centered Normal Combat and Free Roaming)** for the StateTree Pilot Pet (`/Game/Data/Pets/DA_Pet_AI_Pilot` using `/Game/AI/Pet/ST_PetCommand`) while preserving full backward compatibility with legacy Behavior Tree Pets and standalone Combat tests.

- **Requirements:** `R02`, `R04`, `R07`–`R10`, `F02`–`F05`, `D04`, `H05`, `H07`, `M07`.
- **In Scope:**
  - Generation-fixed normal attack target retention and single firing authority in `UPetCombatComponent`.
  - Pet-centered enemy detection (slot-staggered), target retention across nearer enemies, Guard/Follow/Free normal attack position supply with LOS/Nav validation, and generation-keyed failed-target retry backoff.
  - Unified single movement owner (`FPetMoveRequestTracker`) shared across `Returning`, `Approaching`, and `Roaming`.
  - Free roaming execution, combat preemption/resumption, bounded attempt caps/backoff, and authority revocation on Stop/Recall/direct intent/Downed.
  - StateTree runtime leaves (`Approaching`, `Attacking`, `Roaming`) compiled into `/Game/AI/Pet/ST_PetCommand`, Pilot DA settings, and `L_PetCommands` Functional Test actors + shared ImGui registration.
  - P05 Automation, World Automation, PIE Functional tests (`T05a`–`T05g`, `T05m`), required regressions, and same-task English living documentation synchronization.
- **Non-Goals:** New damage calculations, status-effect redesign, global Enemy registry, production Pet DA migration (P09), P06 active-skill execution/approach, P07 direct AttackTarget/InteractTarget runtime execution (use policy input Test Doubles where required in P05).

---

## 2. Required Context and References

Follow repository-root [AGENTS.md](../../../../AGENTS.md) and the mandatory routed instruction files applicable to this phase:
- `Docs/AgentInstructions/Documentation.md`
- `Docs/AgentInstructions/Reporting.md`
- `Docs/AgentInstructions/Testing.md`
- `Docs/AgentInstructions/TestDevelopment.md`
- `Docs/AgentInstructions/CppStandards.md`
- `Docs/AgentInstructions/EditorAutomation.md`

Authoritative design, policy, and prior-phase contracts:
- Phase plan: [P05_CombatAndRoaming.md](../P05_CombatAndRoaming.md)
- Index & phase status: [INDEX.md](../INDEX.md)
- Architecture: [Architecture.md](../Architecture.md) (§§6–10, §§11–12)
- Functional & extension policy: [PetAIReworkPlanning.md](../../../Guides/PetAIReworkPlanning.md) (§5 R01–R13, D01–D08; §6 F01–F05)
- Verification & traceability: [Validation.md](../Validation.md), [IntegrationAndTraceability.md](../IntegrationAndTraceability.md)
- Prior phase Output Contracts (read as evidence; do not redo completed work):
  - [P00_Baseline.md](../P00_Baseline.md#output-contracts): baseline asset inventory and two known weapon/status-effect failures.
  - [P01_CommandPolicy.md](../P01_CommandPolicy.md#output-contracts): `ReducePetCommand`, Stop/tactic authority, direct-intent policy inputs.
  - [P02_CommandDispatch.md](../P02_CommandDispatch.md#output-contracts): fixed slots 1–4, GUID snapshots, ownership via Manager + `FollowPawn`.
  - [P03_StateTreeExecutor.md](../P03_StateTreeExecutor.md#output-contracts): single `UStateTreeAIComponent` Brain, `PossessGeneration` fencing, `FPetAIExecutionKey`, `BornToEndurePetAITests` Editor module, `L_PetCommands`.
  - [P04_MovementAndAnchor.md](../P04_MovementAndAnchor.md#output-contracts): `/Game/AI/Pet/ST_PetCommand`, `FPetMoveRequestTracker`, `EvaluatePetApproachArrival`, `EvaluatePetGuardBoundary`, `FindBoundedRoamPoint`, Anchor/formation/return contracts.
- Canonical system & reference docs:
  - [PetAIAndCommands.md](../../../Systems/PetAIAndCommands.md)
  - [CombatWeaponsAndSkills.md](../../../Systems/CombatWeaponsAndSkills.md)
  - [TestingAndDebugging.md](../../../Reference/TestingAndDebugging.md)
  - [DevelopmentEnvironment.md](../../../Reference/DevelopmentEnvironment.md)

---

## 3. Current State and Implementation Gaps

### Observed Current State (Verified 2026-12-07 KST)
- **P00–P04 Complete:** `DA_Pet_AI_Pilot` references `/Game/AI/Pet/ST_PetCommand` (root states verified live via `unreal-mcp` `StateTreeTools.get_root_states`). Production DAs (`DA_Pet_Test_01`, `DA_Pet_Test_02`) remain on `BT_Pet`.
- **Collision Channels (`Config/DefaultEngine.ini`):** `ECC_GameTraceChannel3` is configured as the `Enemy` object channel (used by `UEnemyDetectorComponent` and `WeaponEffectExecutor`). `ECC_WorldStatic` is used for static obstacle LOS checks.
- **P04 Movement & Roam Building Blocks:** `PetStateTreeTasks.{h,cpp}` and `PetCompanionAIController.{h,cpp}` already provide `FPetMoveRequestTracker`, `EvaluatePetApproachArrival` (all 5 purposes), `EvaluatePetGuardBoundary`, `ResolveReachablePoint`, and `FindBoundedRoamPoint`. `FPetRoamSettings` already exists on `UPetBaseDataAsset` with `RoamSearchRadius = 600.f`, `MinRoamDistance = 150.f`, `MaxRoamAttempts = 8`.
- **Shared Test Infrastructure:** `L_PetCommands` contains `FT_PetCommands_T03b`, `FT_PetCommands_T04_Return`, `FT_PetCommands_T04_Boundary`, `FT_PetCommands_T04_Terrain`, `FT_PetCommands_T04_Roam`, and user-placed fixtures `PetAI_P04Fixture_IslandA`, `PetAI_P04Fixture_IslandB`, `PetAI_P04Fixture_NarrowLedge`. `BornToEndurePetAITestsModule.cpp` hosts the shared `Pet AI 시험` ImGui runner.

### Implementation Gaps Addressed by P05
1. **`UPetCombatComponent` (`Source/BornToEndure/Component/PetCombatComponent.{h,cpp}`):**
   - Stores only `TWeakObjectPtr<AActor> CurrentTarget`; `BuildAttackInfo()` re-captures `FCombatTargetRef::Capture(CurrentTarget.Get())` at fire time, allowing stale/reused pool Actors to be fired upon under a new generation.
   - `CommitPreparedWeapon()`, `CompleteActiveSkillCast()`, `CancelActiveSkill()`, and `OnStatChanged()` call `StartAttack()` without verifying external firing authority, bypassing Stop/StateTree control.
   - `IsValidAttackTarget(AActor*)` couples enemy eligibility with current XY attack range.
2. **`UPetBaseDataAsset` (`Source/BornToEndure/Data/PetBaseDataAsset.h`):**
   - `FPetRoamSettings` lacks `RoamRetryInterval` (and explicit acceptance radius if configured on DA).
   - No combat AI tuning struct for Pet-centered detection radius/interval, failed-target retry backoff, max attack-point candidates, or Guard boundary tolerance.
3. **`PetStateTreeTasks` & `APetCompanionAIController`:**
   - `EPetAIAction` only has `Idle`, `ProbeA`, `ProbeB`, `Returning` (missing `Approaching`, `Attacking`, `Roaming`).
   - No Pet-centered enemy overlap detection, target retention, Guard/Follow/Free attack-point candidate provider, LOS validation, generation-keyed failed-target backoff, or Free roaming execution/preemption/backoff loop.
   - `ReturnMove` is currently dedicated to `Returning` rather than serving as the unified single movement tracker across `Returning`, `Approaching`, and `Roaming`.

---

## 4. Preconditions and Existing Worktree Changes

- **Branch:** `feat/pet-ai-system`
- **Baseline HEAD:** `7245d046cf155a13320a556ae1a05767fb86aa13`
- **Pre-existing Uncommitted Worktree Changes (MUST BE PRESERVED UNTOUCHED):**
  - Modified: `BornToEndure.uproject`, `Config/DefaultGame.ini`, `Docs/AgentInstructions/Documentation.md`, `Docs/AgentInstructions/EditorAutomation.md`, `Docs/AgentInstructions/Reporting.md`, `Docs/AgentInstructions/Testing.md`, `Docs/INDEX.md`, `Docs/Reference/TestingAndDebugging.md`
  - Deleted: `Docs/BornToEndureLivingSystemDocumentation.md`, `Docs/Plans/PetAIRework.md`
  - Untracked: `Docs/Plans/PetAIRework/`, `Docs/Reference/DevelopmentEnvironment.md`, `GEMINI.md`
- **Build Precondition:** Adding reflected `UENUM`/`USTRUCT`/`UPROPERTY` declarations requires a full UHT/UBT build with Unreal Editor closed (do not rely on Live Coding).
- **Next-Session Handoff Discipline:**
  - Verify current branch, `git status --short`, Editor/PIE state, and target file headers/signatures to confirm no drift against this plan.
  - Do **not** re-plan or redo broad codebase discovery unless a material contract, design, or scope conflict is found; if one occurs, stop the affected change and request renewed approval per `AGENTS.md`.

---

## 5. Required Contracts and Invariants

Implementation details (private helper layout, internal method names) are delegated to the implementing agent as long as the following contracts and invariants are preserved.

### 5.1 DataAsset Settings (`Source/BornToEndure/Data/PetBaseDataAsset.h`)
- **`FPetRoamSettings`** (extend existing struct without breaking `T04d.RoamSettings`):
  - Retain `RoamSearchRadius = 600.f`, `MinRoamDistance = 150.f`, `MaxRoamAttempts = 8`.
  - Add `RoamRetryInterval = 2.0f` (seconds, finite `> 0.f`) and `RoamAcceptanceRadius = 60.f` (cm, finite `> 0.f`).
  - Update `IsValid()` accordingly.
- **`FPetCombatAISettings`** (new `USTRUCT` on `UPetBaseDataAsset`, property `CombatSettings`):
  - `DetectionRadius = 1000.f` (cm, finite `> 0.f`)
  - `DetectionInterval = 0.25f` (seconds, finite `> 0.f`)
  - `FailedTargetRetrySeconds = 1.5f` (seconds, finite `> 0.f`)
  - `MaxAttackPointCandidates = 8` (`>= 1`)
  - `GuardBoundaryTolerance = 40.f` (cm, finite `>= 0.f`)
  - `IsValid()` validates finite bounds and positive constraints.

### 5.2 Single Firing Authority & Generation-Fixed Target (`Source/BornToEndure/Component/PetCombatComponent.{h,cpp}`)
- **Target Eligibility Enum (`EPetTargetEligibility`):** `Eligible`, `UnsupportedTarget`, `InvalidOrDestroyed`, `StaleGeneration`, `NotCombatReady`, `WrongWorld`, `CannotBeDamaged`.
  - Static helper `EvaluateCombatTargetEligibility(const FCombatTargetRef& TargetRef, const UWorld* World)` (or shared in `PetStateTreeTasks` / `PetCombatComponent`): returns `Eligible` **only** for an `ABaseEnemyCharacter` in the same world with `IsCurrent()`, `IsCombatReady()`, and `CanBeDamaged()`. Any generic damageable non-Enemy `AActor` (e.g., future map device) returns `UnsupportedTarget` (`F02`, `M07`, `T05m`).
- **Generation-Fixed Storage:**
  - Store `FCombatTargetRef CurrentTargetRef` alongside compatibility `CurrentTarget`.
  - `BuildAttackInfo()` MUST assign `DamageContext.Target = CurrentTargetRef` directly — **never** re-capture `FCombatTargetRef::Capture(CurrentTarget.Get())`.
  - `GetCurrentTarget()` returns `CurrentTargetRef.IsCurrent() ? CurrentTargetRef.Actor.Get() : nullptr` so callers never observe a stale/reactivated generation as current.
- **Single Firing Authority Gate:**
  - `bool IsValidAttackTargetRef(const FCombatTargetRef& TargetRef) const;` (eligibility + finite positive XY `AttackRange`).
  - `bool GrantNormalAttackAuthority(const FCombatTargetRef& TargetRef, uint64 AuthorityToken);` (used by StateTree `Attacking` leaf; validates `IsValidAttackTargetRef`, sets `CurrentTargetRef`, authority flag/token, gameplay focus, and starts attack timer).
  - `void RevokeNormalAttackAuthority(uint64 ExpectedToken = 0);` (when `ExpectedToken == 0` or matches active token: clears authority flag/token, clears `CurrentTargetRef`/`CurrentTarget`, stops `AttackTimerHandle`, clears AI gameplay focus if owned).
  - `bool HasNormalAttackAuthority() const;`
  - **Every** firing/restart path — `StartAttack()`, `ExecuteAttack()`, `OnAttack()`, `CommitPreparedWeapon()`, `CompleteActiveSkillCast()`, `CancelActiveSkill()`, `OnStatChanged()` — MUST verify `HasNormalAttackAuthority()` and `IsValidAttackTargetRef(CurrentTargetRef)` before starting/refreshing the timer or spawning weapons.
- **Backward Compatibility:**
  - Preserve `SetAttackTarget(AActor*)`, `ClearAttackTarget()`, `IsValidAttackTarget(AActor*)`, `GetCurrentTarget()` signatures.
  - When `!Pet->UsesStateTreeExecutor()` (legacy BT Pets and standalone Combat tests), `SetAttackTarget(AActor*)` captures `FCombatTargetRef::Capture(NewTarget)` at call time and grants authority until `ClearAttackTarget()`.
  - When `Pet->UsesStateTreeExecutor()`, `SetAttackTarget(AActor*)` must not bypass revoked/missing StateTree firing authority.
- **Pre-Stop Projectile Lifetime (`T05g`, `H05`):**
  - Revoking authority / `StopAttack()` clears `AttackTimerHandle` and blocks all new shots (0 new shots after Stop), without altering already-in-flight `ABaseProjectile` instances, their `FPetAttackInfo` snapshots, hit resolution, or pool return.

### 5.3 Detection, Target Retention, Attack-Point Supply & Backoff (`PetStateTreeTasks.{h,cpp}`, `PetCompanionAIController.{h,cpp}`)
- **StateTree Action Enum:** Extend `EPetAIAction` to `Idle`, `ProbeA`, `ProbeB`, `Returning`, `Approaching`, `Attacking`, `Roaming` (retain `ProbeA`/`ProbeB` for P03 compatibility).
- **Attack-Point Failure Reasons (`EPetAttackPointFailureReason`, `F05`):** `None`, `ProvenOutside`, `SearchExhausted`, `NavUnavailable`, `Unreachable`, `TargetLost`, `NoLineOfSight`.
- **Generation-Keyed Failed-Target Backoff (`FPetFailedTargetBackoff`):**
  - Keyed by `(TWeakObjectPtr<AActor>, uint32 ActivationGeneration)`.
  - Records `EPetAttackPointFailureReason Reason`, `double RetryAfterSeconds`, `FVector RecordedAnchor`, `float RecordedAttackRange`, `FVector RecordedTargetLocation`.
  - `ProvenOutside`: suppressed while Anchor, AttackRange, and TargetLocation have not materially changed.
  - `SearchExhausted` / `Unreachable`: suppressed until `Now >= RetryAfterSeconds` or relevant Anchor/Range/Target condition changes.
  - `NavUnavailable`: reevaluated when Nav becomes available or after bounded backoff.
  - Generation change / `TargetLost`: discard stale entry immediately so a reactivated generation is evaluated fresh.
- **Pet-Centered Detection & Target Retention (`R04`, `T05a`):**
  - Query `OverlapMultiByObjectType` using `ECC_GameTraceChannel3` centered on Pet location with `FMath::Max(CombatSettings.DetectionRadius, AttackRange)` at `CombatSettings.DetectionInterval`, staggered per fixed slot `(Slot - 1) * (DetectionInterval / 4.f)`.
  - Suppress autonomous detection while `bStop` is true or a non-autonomous direct order is active.
  - Deduplicate by `AActor*`; filter via `EvaluateCombatTargetEligibility`; break ties deterministically by `DistSquaredXY`, then `GetPathName()`.
  - Retain current autonomous `FCombatTargetRef` while `IsCurrent()`, within detection/pursuit bounds and tactic boundary, and a valid firing/approach point exists — do **not** switch simply because a nearer enemy appears.
  - On invalidation: revoke firing authority first, then evaluate remaining candidates once.
- **Normal Attack Position Supply & LOS (`§8`, `§9`, `T05b`):**
  - Never call `SetAttackTarget` / `GrantNormalAttackAuthority` on an out-of-range or LOS-blocked target.
  - LOS check: line trace on `ECC_WorldStatic` between Pet body/eye height and Enemy body height (ignoring Pet and Enemy).
  - If current Pet location passes `EvaluatePetApproachArrival(NormalAttack, ...)` (XY `<= AttackRange`, LOS clear, Guard boundary valid): transition directly to `Attacking`.
  - Otherwise sample bounded radial candidates (up to `MaxAttackPointCandidates`) around Enemy at safe attack range (`~AttackRange * 0.85f`), validate with `ResolveReachablePoint` (complete Nav path) and LOS from candidate to Enemy:
    - **Guard:** Cheap radial overlap check first (`Dist2D(Target, GuardAnchor) > EffectiveGuardRadius + AttackRange` → `ProvenOutside`). Restrict autonomous attack points to `ReturnStartRadius - GuardBoundaryTolerance` from Guard anchor to prevent Return↔Attack oscillation. Preserve Guard anchor on all failures.
    - **Follow:** Restrict autonomous attack points to `ReturnStartRadius - GuardBoundaryTolerance` from Follow anchor.
    - **Free:** No Player/Guard anchor boundary; any reachable Nav point in range with LOS.
- **Autonomous Priority & Free Roaming (`R02`, `R08`, `D04`, `F04`, `M07`, `T05e`, `T05f`):**
  - Priority order (pure evaluator shared with tests): `Return (Follow/Guard)` > `Combat` > `FutureInteraction (test double only)` > `Roam (Free only)` > `Idle`.
  - In `Free` with `!bStop`, no active direct order, and no combat/future-interaction candidate: call `FindBoundedRoamPoint` (capped at `MaxRoamAttempts`), enter `Roaming`, and retain request while reachable.
  - Enemy detected during roam → cancel roam move (`ActiveMove`), transition to `Approaching`/`Attacking`; after combat ends, reevaluate roam eligibility.
  - `Stop`, `Recall`, tactic change, approved direct intent (including policy double), or `Downed` → execution key changes, immediately revoking roam movement and suppressing retries (`D04`).
  - On `MaxRoamAttempts` exhaustion → enter `Idle` and back off for `RoamRetryInterval`; reevaluate only on backoff expiry, relevant Nav/candidate change, or new enemy detection.
- **Unified Single Movement Owner & Ownership Invariants:**
  - Generalize `APetCompanionAIController::ReturnMove` into a single `FPetMoveRequestTracker ActiveMove` shared by `Returning`, `Approaching`, and `Roaming`, preserving P04's `PossessGeneration`, `FPetAIExecutionKey`, early-completion reconciliation, and synchronous-Abort isolation.
  - `Attacking::ExitState`, `Stop`, `Downed`, `OnUnPossess`, `EndPlay` must immediately revoke firing authority for their matching token/generation before clearing Pawn context.
  - StateTree Leaf tasks (`FPetSTTask_Approaching`, `FPetSTTask_Attacking`, `FPetSTTask_Roaming`) store only `{CommittedKey, CommittedPossessGeneration, AuthorityToken}` in per-instance data (`bShouldStateChangeOnReselect = true`); never store mutable runtime state in shared task definitions.

---

## 6. Implementation Plan and Change Targets

| Action | File or Asset Path | Method / Route | Concrete Purpose |
|---|---|---|---|
| Modify | `Source/BornToEndure/Data/PetBaseDataAsset.h` | C++ edit | Add `RoamRetryInterval`, `RoamAcceptanceRadius` to `FPetRoamSettings`; add `FPetCombatAISettings` + `CombatSettings` property on `UPetBaseDataAsset`. |
| Modify | `Source/BornToEndure/Component/PetCombatComponent.h`, `.cpp` | C++ edit | Store generation-fixed `FCombatTargetRef CurrentTargetRef`; separate eligibility vs range; add single firing authority gate (`GrantNormalAttackAuthority`/`RevokeNormalAttackAuthority`/`HasNormalAttackAuthority`); enforce recheck in `StartAttack`, `ExecuteAttack`, `OnAttack`, `CommitPreparedWeapon`, `CompleteActiveSkillCast`, `CancelActiveSkill`, `OnStatChanged`; preserve legacy BT & standalone test entry points. |
| Modify | `Source/BornToEndure/AI/Pet/PetStateTreeTasks.h`, `.cpp` | C++ edit | Extend `EPetAIAction`; add `EPetTargetEligibility`, `EPetAttackPointFailureReason`, `FPetFailedTargetBackoff`, autonomous priority evaluator, `FPetSTTask_Approaching`, `FPetSTTask_Attacking`, `FPetSTTask_Roaming`; route `FPetSTTask_ReturnAwareIdle::Tick` to `EvaluateAutonomousBehavior()`. |
| Modify | `Source/BornToEndure/Character/Pet/PetCompanionAIController.h`, `.cpp` | C++ edit | Generalize `ReturnMove` → `ActiveMove`; implement slot-staggered Pet-centered `ECC_GameTraceChannel3` detection, target retention, Guard/Follow/Free attack-point supply + `ECC_WorldStatic` LOS + backoff, Free roaming lifecycle, and `Approaching`/`Attacking`/`Roaming` task handlers. |
| Keep | `Source/BornToEndure/Data/CombatDamageEvent.{h,cpp}`, `Source/BornToEndure/Component/EnemyDetectorComponent.{h,cpp}` | No edit | Preserve `FCombatTargetRef` damage contract and existing BT enemy-cache consumer path. |
| Add | `Source/BornToEndure/Tests/PetAITargetTests.cpp` | New C++ test file | Implement `T05m`, `T05d`, `T05c`, `T05g`, `T05f` Automation / World Automation tests under `WITH_DEV_AUTOMATION_TESTS`. |
| Modify | `Source/BornToEndurePetAITests/PetAIWorldScenario.h`, `.cpp` | C++ Editor test edit | Extend `BuildCompiledPetStateTree(bRuntimeTree=true)` with `Approaching`, `Attacking`, `Roaming` leaves; add `CreateAndSaveP05TestAssets` (`BornToEndure.PetAI.P05.SetupAssets`); add PIE Functional scenarios `T05a_TargetRetention`, `T05b_GuardCombatAndStop`, `T05e_FreeRoamCombat` and their PIE Automation wrappers. |
| Modify | `Source/BornToEndurePetAITests/BornToEndurePetAITestsModule.cpp` | C++ Editor ImGui edit | Register P05 scenario metadata (`T05a_TargetRetention`, `T05b_GuardCombatAndStop`, `T05e_FreeRoamCombat`) and stages in the shared `Pet AI 시험` ImGui panel. |
| Update | `/Game/AI/Pet/ST_PetCommand`, `/Game/Data/Pets/DA_Pet_AI_Pilot`, `/Game/Tests/PetAI/L_PetCommands` | UE 5.8 Editor API (`P05.SetupAssets`) + `unreal-mcp` readback | Recompile/save `ST_PetCommand` with combat & roam leaves, verify `DA_Pet_AI_Pilot` settings, and add 3 P05 `APetCommandsFunctionalTest` actors to `L_PetCommands` while preserving all P03/P04 actors and fixtures. |
| Modify | Living docs listed in §10 | English doc edit | Synchronize living documentation and P05/INDEX progress records within the same approved task. |

---

## 7. Editor and Asset Operations

- **Verified Backend:** Direct Epic Unreal MCP (`unreal-mcp`, `http://127.0.0.1:8000/mcp`), live-verified (`EditorAppToolset.IsPIERunning = false`).
- **Verified Capability Constraint:** `state_tree_toolset.toolsets.state_tree.StateTreeTools` exposes **inspection-only** operations (`get_root_states`, `get_children`, `get_tasks`, `get_transitions`, etc.) and no StateTree mutation operations.
- **Approved Supported Mutation Route:**
  1. Ensure Unreal Editor is closed before full UBT/UHT build.
  2. Run `BornToEndure.PetAI.P05.SetupAssets` via `UnrealEditor-Cmd.exe` (or Editor Automation) to execute `FPetAITestAssetBuilder::CreateAndSaveP05TestAssets`:
     - Rebuilds and compiles `/Game/AI/Pet/ST_PetCommand` via `UStateTreeEditorData` + `FStateTreeCompiler` + `UPackage::SavePackage` with `Returning`, `Approaching`, `Attacking`, `Roaming`, `Idle` under `Root -> Alive -> Autonomous`.
     - Verifies `/Game/Data/Pets/DA_Pet_AI_Pilot` references `ST_PetCommand` and has valid `ReturnSettings`, `RoamSettings`, `CombatSettings`.
     - Adds `FT_PetCommands_T05a_TargetRetention`, `FT_PetCommands_T05b_GuardCombat`, `FT_PetCommands_T05e_FreeRoam` to `/Game/Tests/PetAI/L_PetCommands` only if absent, preserving all existing P03/P04 actors and user-placed terrain fixtures (`PetAI_P04Fixture_IslandA`, `IslandB`, `NarrowLedge`).
  3. **Dynamic LOS Obstacle in `T05b`:** Spawn a temporary blocking `AStaticMeshActor` dynamically inside `T05b_GuardCombatAndStop` and destroy it in `Cleanup()` so no manual map fixture placement is required for P05.
  4. **Post-Mutation Readback:** Reload saved assets in a fresh process / Editor session and verify `ST_PetCommand` states/tasks/transitions via `unreal-mcp` `StateTreeTools` (and verify zero direct/transitive references from `ST_PetCommand` or `DA_Pet_AI_Pilot` to `BornToEndurePetAITests` or `ST_PetTransitionProbe`).

---

## 8. Test and Validation Plan

### 8.1 Build & Static Checks
- `BornToEndureEditor Win64 Development` UHT/UBT build (exit code 0, Editor closed).
- `BornToEndure Win64 Development` Game target UHT/UBT build (exit code 0; confirm target receipt excludes `BornToEndurePetAITests`).
- `git diff --check` clean; verify pre-existing uncommitted files remain untouched.

### 8.2 P05 Unit & Isolated-World Automation (`Source/BornToEndure/Tests/PetAITargetTests.cpp`)
| Test ID | Automation Name | Layer | Core Assertions |
|---|---|---|---|
| `T05m` | `BornToEndure.PetAI.P05.T05m.TargetEligibility` | Unit / World Automation | Ready `ABaseEnemyCharacter` → `Eligible`; generic damageable `AActor` → `UnsupportedTarget` for both autonomous and explicit attack eligibility. |
| `T05d` | `BornToEndure.PetAI.P05.T05d.FailedTargetBackoff` | Pure Policy Automation | Simulated path results + injected clock: same-generation failure (`ProvenOutside`, `SearchExhausted`, `Unreachable`, `NavUnavailable`) → backoff suppresses repeated requests (0) → alternate enemy selected → condition/generation change or backoff expiry reevaluates. |
| `T05c` | `BornToEndure.PetAI.P05.T05c.PoolReuseGeneration` | World Automation | Acquire Enemy A (Gen 1) → deactivate & reactivate same Actor (Gen 2) → trigger old timer / `OnAttack` / `StartAttack` / weapon swap (`CommitPreparedWeapon`) / `OnStatChanged` → 0 shots for Gen 1; only new explicit Gen 2 acquisition fires. |
| `T05g` | `BornToEndure.PetAI.P05.T05g.PreStopProjectileLifetime` | World Automation | Pet fires projectile at Enemy → immediate Stop / authority revocation → 0 new shots after Stop; already-in-flight projectile completes hit/damage/pool-return per existing lifetime rules. |
| `T05f` | `BornToEndure.PetAI.P05.T05f.RoamFailureAndPriority` | World Automation | Disconnected Nav exhausts `MaxRoamAttempts` → Idle → resumes on backoff expiry/condition change; Stop / direct-intent double / Downed revokes roam with 0 stale retries; priority `Combat > FutureInteraction double > Roam > Idle`. |

### 8.3 P05 PIE Functional Tests (`/Game/Tests/PetAI/L_PetCommands` & Shared ImGui)
| Test ID | ScenarioId / Automation Name | Core Assertions |
|---|---|---|
| `T05a` | `T05a_TargetRetention` / `BornToEndure.PetAI.P05.PIE.TargetRetention` | Follow and Free/Guard far from Player: original Enemy A valid + spawn closer Enemy B → retains A; remove/deactivate A → reselects B; distant Pet detects around itself. |
| `T05b` | `T05b_GuardCombatAndStop` / `BornToEndure.PetAI.P05.PIE.GuardCombat` | Guard inside/outside boundary, dynamic LOS obstacle & disconnected Nav, varying weapon ranges: fires only from valid path/LOS/attack point; Return↔Attack loops = 0; new autonomous shots after Stop = 0. |
| `T05e` | `T05e_FreeRoamCombat` / `BornToEndure.PetAI.P05.PIE.FreeRoam` | Wave OFF: Free starts roam to reachable point → activate valid Enemy → roam cancelled & engages → remove Enemy → resumes roam → Stop enters Idle → Recall takes precedence; separate check verifies direct-intent double precedence. |

### 8.4 Required Regressions
- `BornToEndure.Pet.P02.ItemTransaction`
- `BornToEndure.Pet.P03.ProjectilePool`
- `BornToEndure.Pet.P07.WeaponAttackLease`
- Prior Pet AI regressions: `BornToEndure.Pet.CommandPolicy`, `BornToEndure.Pet.CommandDispatch`, `BornToEndure.Pet.P03.*` (excluding `SetupAssets`), `BornToEndure.PetAI.P04.*` (excluding `SetupAssets`).

### 8.5 Manual / Editor Visual Checks (User Verification)
- Close Unreal Editor before UBT build.
- In Editor PIE on `/Game/Tests/PetAI/L_PetCommands`, open `Pet AI 시험` ImGui panel (`Alt+Q`), run `FT_PetCommands_T05a_TargetRetention`, `FT_PetCommands_T05b_GuardCombat`, `FT_PetCommands_T05e_FreeRoam` individually and via `Run All`, and visually confirm weapon firing, projectile/FX delivery, and Free roaming movement.

---

## 9. Risks, Compatibility and Known Baseline Failures

- **UHT Reflection Rebuild:** New `UENUM`/`USTRUCT`/`UPROPERTY` declarations require full UBT build with Editor closed.
- **Legacy BT & Standalone Combat Test Compatibility:** Gating `CommitPreparedWeapon`, `CompleteActiveSkillCast`, `CancelActiveSkill`, and `OnStatChanged` on firing authority must preserve explicit `SetAttackTarget(AActor*)` authority for `!UsesStateTreeExecutor()` Pets so `PetDamageTests`, `PetHealthTests`, `PetItemStatTests`, `WeaponEffectTests`, and existing BT Pets do not regress.
- **Known P00 Baseline Failures:** `BornToEndure.Pet.P07.FireBurningMigration` and `BornToEndure.Pet.P07.OperatingWeaponStatusMigration` are pre-existing P00 baseline failures outside P05 Non-Goals; do not treat them as P05 regressions unless their failure signature changes due to P05 edits.
- **Rollback Boundary:** Disable only StateTree Pet combat/roam leaves (`Approaching`, `Attacking`, `Roaming`) in `ST_PetCommand` and reverify existing BT/equipment paths; evaluate `PetCombatComponent` generation-protection changes via separate Combat regression tests.

---

## 10. Documentation Updates

Synchronize in **English** within the same approved implementation task:
- `Docs/Systems/PetAIAndCommands.md`: add `Approaching`/`Attacking`/`Roaming` leaves, Pet-centered detection & target retention, Guard attack-point supply & backoff, unified `ActiveMove` tracker, and Free roaming lifecycle.
- `Docs/Systems/CombatWeaponsAndSkills.md`: document generation-fixed `FCombatTargetRef` retention and single firing authority gate across all `UPetCombatComponent` restart/firing paths.
- `Docs/Reference/DataAndAssetContracts.md`: update `UPetBaseDataAsset` schema with `FPetRoamSettings::RoamRetryInterval`/`RoamAcceptanceRadius` and `FPetCombatAISettings` (if `UPetBaseDataAsset` is cataloged there).
- `Docs/Reference/TestingAndDebugging.md`: add `PetAITargetTests.cpp` and P05 PIE/Functional scenarios (`T05a`, `T05b`, `T05e`) to the test inventory.
- `Docs/Plans/PetAIRework/P05_CombatAndRoaming.md` and `Docs/Plans/PetAIRework/INDEX.md`: record verified P05 Progress Record, logs, and status update after verification.
- **No update required:** `Docs/Reference/DelegateIndex.md` (no new delegates declared or modified in P05).

---

## 11. Completion Criteria

1. New normal attacks execute **only** with a valid `FCombatTargetRef` generation and active firing authority; 0 stale-generation shots and 0 new autonomous shots after Stop, while pre-Stop in-flight projectiles follow existing hit/damage/pool lifetimes.
2. Pet-centered detection retains valid targets across nearer enemies and detects around distant Pets independent of Player proximity.
3. Guard autonomous combat supplies valid path/LOS/boundary attack points with 0 Return↔Attack oscillation and records distinct failure reasons/backoff without losing Guard anchor.
4. Free roams to reachable NavMesh points within `MaxRoamAttempts`, cancels roaming on enemy detection/Stop/Recall/direct intent/Downed, resumes roaming after combat ends, and backs off in Idle on failure.
5. UHT/UBT Editor & Game builds pass; `ST_PetCommand` and `L_PetCommands` compile/save/reload cleanly with `unreal-mcp` readback; all P05 tests (`T05a`–`T05g`, `T05m`) and required regressions pass with clean Cleanup.
6. All affected English living docs and P05 Progress Record are synchronized.

---

## 12. Approval and Execution Status

- **Execution Plan Document Creation (`Docs/Plans/PetAIRework/ExecutionPlans/P05_ChangePlan.md`):** APPROVED and COMPLETED (2026-12-07 KST).
- **Historical status at plan creation:** P05 implementation was recorded as NOT APPROVED · NOT STARTED. Plan creation did not authorize implementation or asset mutation.
- **Current recorded implementation:** COMPLETE (2026-12-07 KST), per [P05 Progress Record](../P05_CombatAndRoaming.md#progress-record). Editor and Game builds exit 0; asset setup succeeded; 8/8 phase tests and 28/28 designated regressions passed (36/36; `Saved/Logs/P05_FullVerification.log`). Interactive ImGui and live StateTree readback were pending in that record. These are reported historical results, not newly executed checks.
- **Approval evidence:** The archive does not independently establish when implementation approval was given. Preserve the historical authorization record; do not infer or fabricate approval. Any new changes require the applicable AGENTS.md approval.
