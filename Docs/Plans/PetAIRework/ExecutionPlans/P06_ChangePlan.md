# P06 Execution Plan — Manual Skill Approach, Cast Protection, and Automatic Skills

- **Phase:** P06 (`Docs/Plans/PetAIRework/P06_ActiveSkill.md`)
- **Branch Snapshot:** `feat/pet-ai-system` (completed 2026-12-07 KST; preserved unrelated working tree change `D GEMINI.md`)
- **Approval & Execution Status:** **APPROVED & COMPLETED (2026-12-07 KST)** — Implementation, asset setup, builds, P06 tests (8/8), designated regressions (25/25), and English living documentation synchronization are complete. Only the post-completion user manual Editor PIE visual check remains pending.

---

## 1. Objective and Scope

Implement and verify **P06 (Manual Skill Approach, Cast Protection, and Automatic Skills)** for the StateTree Pilot Pet (`/Game/Data/Pets/DA_Pet_AI_Pilot` using `/Game/AI/Pet/ST_PetCommand`) while preserving full backward compatibility with legacy Behavior Tree Pets (`BT_Pet`), `UPetActiveSkillDataAsset` schemas, `FPetActiveSkillAssetPreloader` leases, and `FPetActiveSkillDefinitionTest`.

- **Requirements:** `R03`–`R07`, `R10`–`R12`, `D02`, `D03`, `D07`, `D08`, `H03`, `H05`–`H07`.
- **In Scope:**
  - `UPetCombatComponent` cast termination reason/generation notification (`OnActiveSkillCastEnded`), effective-skill change notification (`OnEffectiveActiveSkillChanged`), synchronous 0-second vs. delayed cast reconciliation, shared cleanup before broadcast, and authority-based normal attack resume.
  - `PetCommandPolicy` minor compatibility-preserving extension (`EPetCommandReason::InvalidTarget`, `FPetCommandEligibility::bTargetSpecified = true`) to distinguish unset Focus (`InvalidTarget`) from captured target loss/reactivation (`TargetLost`).
  - `APetCompanionCharacter` skill eligibility/cooldown validation on `ReceivePetCommand`, protected `Casting` stage entry (`EnterActiveSkillCasting`), real-world `Pending`/`Resume` revalidation on skill completion (`FinishActiveSkillCommand`), and Downed/removal cleanup.
  - `APetCompanionAIController` & `PetStateTreeTasks` skill-specific approach (`EPetAIApproachPurpose::ActiveSkill` using 3D `CastRangeCm` + `ECC_WorldStatic` LOS, independent of normal attack XY `AttackRange`), pre-cast revalidation, `EPetAIAction::Casting` + `FPetSTTask_Casting`, D02/D03/D07/D08 runtime handling, `AutoSkill` evaluation, and callback unbinding on `StopForDowned`/`OnUnPossess`/`EndPlay`.
  - `/Game/AI/Pet/ST_PetCommand` updated via official UE5.8 Editor API (`BornToEndure.PetAI.P06.SetupAssets`) to add the `Casting` leaf as the highest-priority child under `Autonomous`.
  - `/Game/Tests/PetAI/L_PetCommands` updated with P06 Functional Test actors + shared `Pet AI 시험` ImGui registration (`BornToEndurePetAITestsModule.cpp`).
  - P06 Automation, World Automation, PIE Functional tests (`T06a`–`T06g`), required regressions, and same-task English living documentation synchronization.
- **Non-Goals:** Adding new skill/effect types, forcibly destroying already-fired projectiles, revival, production Pet DA migration (P09), P07 direct `AttackTarget`/`InteractTarget` runtime execution (substitute P07 direct attack with an approved policy-state Test Double).

---

## 2. Required Context and Dependencies

Follow repository-root [AGENTS.md](../../../../AGENTS.md) and the mandatory routed instruction files:
- `Docs/AgentInstructions/Documentation.md`
- `Docs/AgentInstructions/Reporting.md`
- `Docs/AgentInstructions/Testing.md`
- `Docs/AgentInstructions/TestDevelopment.md`
- `Docs/AgentInstructions/CppStandards.md`
- `Docs/AgentInstructions/EditorAutomation.md`

Authoritative design, policy, and prior-phase contracts:
- Active phase plan: [P06_ActiveSkill.md](../P06_ActiveSkill.md)
- Index & phase map: [INDEX.md](../INDEX.md)
- Architecture: [Architecture.md](../Architecture.md) (§§6–9, §§11–12)
- Functional & extension policy: [PetAIReworkPlanning.md](../../../Guides/PetAIReworkPlanning.md) (§5 R03–R07, R10–R12, D02, D03, D07, D08)
- Verification & traceability: [Validation.md](../Validation.md), [IntegrationAndTraceability.md](../IntegrationAndTraceability.md)
- Prior phase Output Contracts (read as verified baselines; do not redo completed work):
  - [P00_Baseline.md](../P00_Baseline.md#output-contracts): baseline asset inventory and two known weapon/status-effect failures.
  - [P01_CommandPolicy.md](../P01_CommandPolicy.md#output-contracts): `ReducePetCommand`, D02/D03/D07/D08 policy reduction, sequence barriers, protected `Casting` stage.
  - [P02_CommandDispatch.md](../P02_CommandDispatch.md#output-contracts): fixed slots 1–4, target snapshots, `DispatchSelected`, `ReceivePetCommand`, `OnPetCommandResults`.
  - [P03_StateTreeExecutor.md](../P03_StateTreeExecutor.md#output-contracts): single `UStateTreeAIComponent` Brain, `PossessGeneration`, `FPetAIExecutionKey`, `BornToEndurePetAITests`, `L_PetCommands`.
  - [P04_MovementAndAnchor.md](../P04_MovementAndAnchor.md#output-contracts): `/Game/AI/Pet/ST_PetCommand`, `FPetMoveRequestTracker`, `EPetAIApproachPurpose::ActiveSkill`, `EvaluatePetApproachArrival`, `EvaluatePetGuardBoundary`.
  - [P05_CombatAndRoaming.md](../P05_CombatAndRoaming.md#output-contracts): `GrantNormalAttackAuthority`/`RevokeNormalAttackAuthority`/`HasNormalAttackAuthority`, `CurrentTargetRef`, `ECC_WorldStatic` LOS (`HasLineOfSightToEnemy`), unified `ActiveMove`, `ST_PetCommand` leaves (`Returning`, `Approaching`, `Attacking`, `Roaming`, `Idle`).
- Canonical system & reference docs:
  - [CombatWeaponsAndSkills.md](../../../Systems/CombatWeaponsAndSkills.md)
  - [PetAIAndCommands.md](../../../Systems/PetAIAndCommands.md)
  - [DelegateIndex.md](../../../Reference/DelegateIndex.md)
  - [TestingAndDebugging.md](../../../Reference/TestingAndDebugging.md)
  - [DevelopmentEnvironment.md](../../../Reference/DevelopmentEnvironment.md)

---

## 3. Verified Current State and Design Decisions

### Baseline Facts (Verified 2026-12-07 KST)
- `UPetCombatComponent::TryUseActiveSkill` captures `FActiveSkillCast` (`Skill`, `AssetLease`, `Target`, `AttackSpec`), sets `ActiveSkillReadyAt`, increments `ActiveSkillCastGeneration`, calls `StopAttack()`, and either sets `ActiveSkillCastTimer` (`CastSeconds > 0`) or calls `CompleteActiveSkillCast(Generation)` synchronously before returning `true`.
- `UPetCombatComponent::CompleteActiveSkillCast` currently does not distinguish effect success vs. failure externally (note: `FPetSkillHealingAreaEffect` sets `bSucceeded = false` only to skip generic Niagara/Sound because the area actor owns its VFX — separate `bEffectSucceeded` from `bSpawnGenericVfx`).
- `PetCommandPolicy.cpp` already implements D02 (`EnemySkill` + `bIssuedUnderStop` + `Success` + no newer direct/reset/tactic/stop → `Follow` + clear `bStop`), D03 (`SupportSkill` preserves settings), D07 (failure/cancel preserves settings), D08 (`Attack` interrupted by skill moves to `State.Resume` and resumes via `ContinueAfterEnd`), and protected `EPetCommandStage::Casting` deferring the newest valid order into `State.Pending`.
- `APetCompanionCharacter::ReceivePetCommand` currently checks only `bLoading`/`bLoadFailed`/`SkillId` for skills, omitting cooldown, active timed-effect, `OwnerPlayer` rejection, Self eligibility, and unset-Focus `InvalidTarget` differentiation.
- `APetCompanionAIController` has no `Casting` state handling, no skill approach path, no Combat cast-end/skill-change delegate subscriptions, and no `AutoSkill` evaluation.

### End-to-End Execution Flow and Material Technical Decisions
1. **Command Receipt & Eligibility (`APetCompanionCharacter`, `PetCommandPolicy`):**
   - `EnemySkill`: unset Focus (`!Actor.IsValid() && !Actor.IsStale() && ActivationGeneration == 0`) → `EPetCommandReason::InvalidTarget`; captured target destroyed/reactivated → `TargetLost`; non-enemy actor → `UnsupportedTarget`; missing/loading/failed/mismatched skill, remaining cooldown, active timed effect, or `EPetActiveSkillTarget::OwnerPlayer` → `SkillUnavailable`.
   - `SupportSkill`: validate effective skill identity, load state, cooldown, timed effect, and existing Combat Self eligibility (injured ally within radius for HealingArea, or existing enemy candidate condition for Self AreaDamage/Buff). Never issue enemy approach for Self skills.
   - Do not consume cooldown on acceptance or during approach; cooldown starts only inside `UPetCombatComponent::TryUseActiveSkill*` on validated cast start.
2. **Skill Approach (`Approaching` / `EPetAIApproachPurpose::ActiveSkill`):**
   - `FindActiveSkillPosition` evaluates 3D `Skill.CastRangeCm` and `HasLineOfSightToEnemy` (`ECC_WorldStatic`), completely independent of normal attack XY `AttackRange`.
   - When `!bBypassBoundary` (e.g., combat-enabled `Guard`), respect `GetTacticCombatBoundary`; if no valid internal cast position exists, fail the skill order (`PathFailed`) while preserving Guard tactic/anchor (D07).
   - When `bBypassBoundary` is true (`Guard + Stop` manual `EnemySkill`, D02), temporarily bypass Guard boundary for skill approach and one cast only.
   - Retain Stop during approach; block new normal attacks and automatic skills.
   - Pre-cast approach is cancellable by Recall, tactic/Stop/Reset changes, target generation loss (`TargetLost`), range/LOS/path invalidation (`PathFailed`), or effective skill removal/replacement (`SkillUnavailable`). Never execute a different replacement skill arbitrarily; cooldown remains untouched.
3. **Cast Protection & Exactly-Once Termination (`Casting` / `UPetCombatComponent`):**
   - `FPetSTTask_Casting` revokes movement and normal attack authority before casting.
   - Immediately before cast start, revalidate ownership, life, readiness, effective skill identity/asset/load completion, cooldown, and (for Enemy skills) target generation, 3D `CastRangeCm`, and LOS.
   - For manual skill orders (`OrderSequence != 0`), call `Pet->EnterActiveSkillCasting(...)` (policy `EnterStage(Casting)`) **before** `Combat->TryUseActiveSkillWithGeneration(...)` so ordinary orders arriving synchronously or during cast are deferred into `Pending`.
   - `UPetCombatComponent` performs shared cleanup (`ActiveSkillCast.Reset()`, `ClearTimer(ActiveSkillCastTimer)`) **before** broadcasting `OnActiveSkillCastEnded`, then calls `StartAttack()` only if `!bShuttingDown && bHasNormalAttackAuthority && !ActiveSkillCast.IsSet()` (preserving legacy BT Pets while preventing arbitrary normal-attack restarts on ST Pets).
   - Reconcile 0-second synchronous completion and delayed completion via `CastGeneration` + single-application guard in `APetCompanionAIController` so each cast finalizes **exactly once** with zero duplicate notifications or post-termination shots.
   - On cast end, `APetCompanionAIController` invokes `Pet->FinishActiveSkillCommand(...)` with freshly populated `Context.Pending` and `Context.Resume` eligibility so `ReducePetCommand` applies D02/D03/D07/D08 and launches any deferred `Pending` order (e.g., `Recall`) or valid resumed `Attack`. For autonomous normal attack interrupted by a manual skill, restore `SuspendedAutonomousCombatTarget` if still valid and permitted.
4. **Automatic Skills (`AutoSkill`):**
   - Evaluate only when `Alive`, `Ready`, `!State.bStop`, `!State.Active.IsSet()`, `State.bAutoSkill`, `!bOutsideReturnBoundary`, and `!Combat->IsCastingActiveSkill()`.
   - Reevaluate on cooldown expiry, effective skill change (`OnEffectiveActiveSkillChanged`), and bounded autonomous ticks.
   - Enemy auto-skill uses `RetainedCombatTarget` within 3D `CastRangeCm` + LOS; Self auto-skill uses existing Combat Self conditions without issuing enemy approach.
   - Autonomous casts run through `EPetAIAction::Casting` (`OrderSequence = 0`), revoking normal attack authority during cast and reevaluating autonomous combat on completion.
5. **Downed / Removal Safety:**
   - `EnterDowned`, `EndPlay`, `OnUnPossess`, and `StopForDowned` immediately unbind `OnActiveSkillCastEnded` and `OnEffectiveActiveSkillChanged`, invalidate active cast/approach records, and clear timers so no stale callback or restart can occur after Downed or removal.

---

## 4. Approval-Relevant Contracts

### `UPetCombatComponent` (`Source/BornToEndure/Component/PetCombatComponent.h`)
```cpp
UENUM(BlueprintType)
enum class EPetActiveSkillCastEndReason : uint8
{
    Completed = 0,
    EffectFailed,
    TargetLost,
    Cancelled,
    InvalidState
};

struct BORNTOENDURE_API FPetActiveSkillCastResult
{
    uint32 CastGeneration = 0;
    FName SkillId = NAME_None;
    EPetActiveSkillCastEndReason EndReason = EPetActiveSkillCastEndReason::InvalidState;
    bool bWasSynchronous = false;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnActiveSkillCastEnded, const FPetActiveSkillCastResult&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEffectiveActiveSkillChanged, const UPetActiveSkillDataAsset*, uint32);
```
- Public delegates: `FOnActiveSkillCastEnded OnActiveSkillCastEnded;`, `FOnEffectiveActiveSkillChanged OnEffectiveActiveSkillChanged;`.
- Public methods:
  - Keep `bool TryUseActiveSkill(const FCombatTargetRef& Target);` unchanged for BT & existing tests.
  - Add `bool TryUseActiveSkillWithGeneration(const FCombatTargetRef& Target, uint32& OutCastGeneration, TOptional<FPetActiveSkillCastResult>& OutImmediateResult);`
  - Add read-only accessors: `GetEffectiveActiveSkill()`, `GetEffectiveActiveSkillLoadGeneration()`, `IsActiveSkillLoading()`, `IsActiveSkillLoadFailed()`, `IsCastingActiveSkill()`, `GetActiveSkillCastGeneration()`, `IsActiveSkillTargetEligibleIgnoringRange(const UPetActiveSkillDataAsset& Skill, const FCombatTargetRef& Target) const`.

### `PetCommandPolicy` (`Source/BornToEndure/AI/Pet/PetCommandPolicy.h`)
- Append `InvalidTarget` to `EPetCommandReason` (preserve existing enum values).
- Add `bool bTargetSpecified = true;` to `FPetCommandEligibility` (default `true` preserves all P01/P02 tests).

### `APetCompanionCharacter` (`Source/BornToEndure/Character/Pet/PetCompanionCharacter.h`)
- `bool EnterActiveSkillCasting(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration);`
- `void FinishActiveSkillCommand(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration, EPetCommandSignal Signal, EPetCommandReason Reason);`

### `PetStateTreeTasks` & `APetCompanionAIController`
- Add `Casting` to `EPetAIAction`.
- Add `FPetSTTask_Casting : public FPetSTTask_Idle` (`DisplayName = "Pet Casting"`, `bShouldCallTick = true`).
- `APetCompanionAIController`:
  - `EPetAttackPointFailureReason FindActiveSkillPosition(const UPetActiveSkillDataAsset& Skill, const FCombatTargetRef& TargetRef, bool bBypassBoundary, FVector& OutLocation, bool& bOutAlreadyInCastPosition) const;`
  - `bool StartActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation);`
  - `EStateTreeRunStatus UpdateActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation);`
  - `void StopActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation);`
  - Controller owns delegate handles to `UPetCombatComponent::OnActiveSkillCastEnded` and `OnEffectiveActiveSkillChanged`, unbinding them in `StopForDowned()`, `OnUnPossess()`, and `EndPlay()`.

---

## 5. Exact Change Targets

| Action | Path (Repo-Relative or Unreal Path) | Method / Route | Concrete Purpose |
|---|---|---|---|
| Modify | `Source/BornToEndure/Component/PetCombatComponent.h/.cpp` | Existing C++ edit | Cast end reason/generation struct & delegate, effective-skill change delegate, `TryUseActiveSkillWithGeneration`, shared cleanup before broadcast, authority-gated resume, read-only queries |
| Modify | `Source/BornToEndure/AI/Pet/PetCommandPolicy.h/.cpp` | Existing C++ edit | Add `EPetCommandReason::InvalidTarget` and `FPetCommandEligibility::bTargetSpecified` (default `true`) |
| Modify | `Source/BornToEndure/Character/Pet/PetCompanionCharacter.h/.cpp` | Existing C++ edit | Skill/cooldown/Focus validation in `ReceivePetCommand`, `EnterActiveSkillCasting`, `FinishActiveSkillCommand`, Downed/EndPlay verification |
| Modify | `Source/BornToEndure/AI/Pet/PetStateTreeTasks.h/.cpp` | Existing C++ edit | Add `EPetAIAction::Casting` and `FPetSTTask_Casting` |
| Modify | `Source/BornToEndure/Character/Pet/PetCompanionAIController.h/.cpp` | Existing C++ edit | `FindActiveSkillPosition`, `ActiveSkill` approach handling, `Start/Update/StopActiveSkillCast`, `AutoSkill` evaluation, D08 autonomous resume, delegate lifecycle cleanup |
| Add | `Source/BornToEndurePetAITests/PetAISkillExecutionTests.cpp` | New test C++ file | `T06a`, `T06c`, `T06d`, `T06e` (policy table), `T06f` Automation & World Automation tests using in-memory skill copies and policy doubles |
| Modify | `Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp` | Existing test C++ edit | Add PIE Functional scenarios (`T06b`, `T06e`, `T06g`) and `FPetAITestAssetBuilder::CreateAndSaveP06TestAssets` (`BornToEndure.PetAI.P06.SetupAssets`) |
| Modify | `Source/BornToEndurePetAITests/BornToEndurePetAITestsModule.cpp` | Existing test UI C++ edit | Register P06 scenario metadata & stage labels in shared `Pet AI 시험` ImGui panel |
| Modify | `/Game/AI/Pet/ST_PetCommand` | Official UE5.8 Editor API (`BornToEndure.PetAI.P06.SetupAssets`) | Add `Casting` leaf (highest priority under `Autonomous`), compile, and save |
| Modify | `/Game/Tests/PetAI/L_PetCommands` | Official UE5.8 Editor API (`BornToEndure.PetAI.P06.SetupAssets`) | Place `FT_PetCommands_T06b_CastProtection`, `FT_PetCommands_T06e_StopSkillTactics`, `FT_PetCommands_T06g_SkillApproachInvalidation` (preserve existing P03/P04/P05 actors & terrain fixtures) |
| Modify | `Docs/Systems/CombatWeaponsAndSkills.md` | Living doc sync (English) | Document cast result struct, termination/skill-change delegates, shared cleanup, authority-gated resume |
| Modify | `Docs/Systems/PetAIAndCommands.md` | Living doc sync (English) | Document P06 skill approach, `Casting` leaf/protection, `AutoSkill`, `InvalidTarget`, D02/D03/D07/D08 runtime flow |
| Modify | `Docs/Reference/DelegateIndex.md` | Living doc sync (English) | Add `UPetCombatComponent::OnActiveSkillCastEnded` and `OnEffectiveActiveSkillChanged` to exhaustive inventory |
| Modify | `Docs/Reference/TestingAndDebugging.md` | Living doc sync (English) | Document `PetAISkillExecutionTests.cpp`, `P06.SetupAssets`, P06 Functional Tests, and ImGui registration |
| Modify | `Docs/Plans/PetAIRework/P06_ActiveSkill.md`, `Docs/Plans/PetAIRework/INDEX.md` | Plan record sync (English) | Update P06 Status, Output Contracts, Progress Record, and INDEX snapshot after verified completion |

**Editor/MCP Note:** Asset authoring uses the verified UE5.8 `UnrealEditor-Cmd.exe` official API route (`BornToEndure.PetAI.P06.SetupAssets`), consistent with P04/P05. Direct Epic Unreal MCP (`unreal-mcp`) is inspection-only for StateTree and must not be used for StateTree mutations. Ensure Unreal Editor is closed before full UBT rebuilds.

---

## 6. Verification Plan and Acceptance Criteria

### P06 Test Matrix (`T06a`–`T06g`)
- **T06a (Automation/World):** Valid/unset (`InvalidTarget`)/reactivated (`TargetLost`) Focus, cooldown, `OwnerPlayer` rejection, Self conditions, autonomous `AutoSkill` reevaluation on cooldown expiry & effective skill change; duplicate same execution = 0.
- **T06b (PIE Functional — `L_PetCommands`):** Delayed cast in Guard: `Stop` → Guard change → `Recall` deferred during cast, then `Recall` executes after one normal completion; separate run: pre-cast approach → `Recall` cancels approach with cast = 0 and cooldown = 0; preserve newest settings.
- **T06c (World Automation):** Zero-second synchronous cast, target loss during cast, Downed during cast, removal during cast, effect failure (each isolated); reentrant call during termination and stale timer firing → residual cast/lock/timer = 0, duplicate notification = 0, post-termination shots = 0.
- **T06d (World Automation):** Cast override A while delayed override B loads; replace weapon/skill then A completes and delayed B arrives → A performs captured effect only; subsequent request validates current effective B.
- **T06e (Policy Automation + PIE Functional — `L_PetCommands`):** Follow/Free/Guard + Stop with skill `CastRangeCm` distinct from normal attack XY `AttackRange`; parameterized policy table + representative PIE external Guard approach (D02), combat-enabled Guard boundary failure, and newer settings → all three Stop tactics restore Follow & combat on normal completion unless superseded by newer intent; Guard bypass applies to D02 only; approach cooldown/new shots = 0; failures/newer settings preserved.
- **T06f (World Automation):** Self healing/buff (D03 retains settings) + P05 normal attack & direct Attack sequence policy double → attack interrupted by skill (success & failure), target loss, new order → resume valid attack only (D08); distinguish direct order sequence/single terminal result from actual firing resume evidence.
- **T06g (PIE Functional — `L_PetCommands`):** Manual enemy skill approach with delayed override B load → remove/replace A during approach, and individually invalidate range/LOS and target generation → other skill activations = 0, intent failure reason recorded, cooldown/settings preserved.

### Acceptance Criteria
- Cooldown consumption during approach = 0; new normal attacks during approach/cast = 0.
- Cast result finalized exactly once per cast generation/effect (synchronous 0-second and delayed).
- D02 applied only without newer user intent; D03 and D07 preserve tactic/Stop.
- D08 resumes only a still-valid prior attack target consistent with latest intent, tactic, permission, and life.

### Verification Checklist
- **Agent-Executed Checks:**
  - [x] `git diff --check` clean (exit 0); `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` UHT/UBT builds succeeded (exit 0; `Binaries/Win64/BornToEndure.target` excludes `BornToEndurePetAITests`).
  - [x] `UnrealEditor-Cmd.exe` executed `BornToEndure.PetAI.P06.SetupAssets` (`Result={Success}`, `Saved/Logs/P06_SetupAssets.log`; `/Game/AI/Pet/ST_PetCommand` compiled/saved with highest-priority `Casting` leaf; `/Game/Tests/PetAI/L_PetCommands` updated with 3 P06 FunctionalTest actors while preserving P03/P04/P05 actors & fixtures).
  - [x] All P06 tests passed (8/8 `Success`, `Saved/Logs/P06_Tests.log`): `T06a.FocusEligibilityAndAutoSkill`, `PIE.T06b_CastProtection`, `T06c.AbnormalTerminationAndSyncCast`, `T06d.SkillReplacementDuringCast`, `T06e.StopSkillPolicyTable`, `PIE.T06e_StopSkillTactics`, `T06f.SelfSkillAndAttackResume`, `PIE.T06g_SkillApproachInvalidation`.
  - [x] All designated regressions passed (25/25 `Success`, `Saved/Logs/P06_Regressions.log` & `Saved/Logs/P06_Regression_T05a.log`): `BornToEndure.Pet.ActiveSkill.Definition`, `BornToEndure.Pet.P04.Health`, `BornToEndure.Pet.CommandPolicy` (`T01a`–`T01m`), `BornToEndure.Pet.CommandDispatch` (`T02a`–`T02e`), `BornToEndure.PetAI.P04.*` (9 suites), `BornToEndure.PetAI.P05.PIE.*` (3 suites; `T05a_TargetRetention` isolated with `SetAutoSkill(false)` so default P06 `AutoSkill` does not preempt normal-attack target retention verification).
- **User / Manual Editor Checks (Post-Completion Handoff):**
  - [ ] Open `/Game/Tests/PetAI/L_PetCommands` in Unreal Editor PIE, open `Alt+Q` shared `Pet AI 시험` ImGui panel, and visually verify P06 scenarios (`T06b`, `T06e`, `T06g`) plus projectile/healing-area world effects.

---

## 7. Risks and Rollback Boundary

- **Key Risks:**
  - *Synchronous 0-second cast ordering:* `CompleteActiveSkillCast` runs inside `TryUseActiveSkillWithGeneration` before returning. Controller must register expected cast handling before invoking and deduplicate by `CastGeneration` so callback + return never double-finalize.
  - *Split attack-lock state:* Do not maintain a second independent attack-lock boolean; derive cast state from `UPetCombatComponent::IsCastingActiveSkill()` and normal attack authority from the single P05 authority token.
- **Rollback Boundary:** Remove the new cast-end/skill-change delegate subscriptions, `FPetSTTask_Casting` (and `Casting` leaf in `ST_PetCommand`), and Controller skill approach/cast integration together to restore P05 behavior; existing skill Data Assets remain untouched.

---

## 8. Execution and Completion Record (2026-12-07 KST)

- **Execution Backend:** Native UE 5.8 (`D:\EpicGames\UE_5.8\Engine`) `Build.bat` and `UnrealEditor-Cmd.exe` (`-unattended -nop4 -nosplash -NullRHI`).
- **Implementation Notes Beyond Initial Draft:**
  - `UPetCombatComponent::IsActiveSkillTargetEligible` (`FPetSkillHealingAreaEffect`) resolves `UPetManagerComponent` via `FollowTarget->FindComponentByClass<UPetManagerComponent>()` (matching `APetCompanionCharacter` and `APetCompanionAIController`) so both `APlayerCharacter` and isolated-world test `APawn` owners work consistently.
  - `FPetAIWorldScenarioRunner::TickTargetRetentionScenario` (`T05a_TargetRetention`) disables `AutoSkill` (`SetAutoSkill(false)`) at step 0 so P05 normal-attack target retention is not preempted by P06's default-enabled `AutoSkill`.
- **Synchronized Living Docs & Records:** `Docs/Systems/CombatWeaponsAndSkills.md`, `Docs/Systems/PetAIAndCommands.md`, `Docs/Reference/DelegateIndex.md` (36 → 38 active delegates), `Docs/Reference/TestingAndDebugging.md`, `Docs/Plans/PetAIRework/P06_ActiveSkill.md` (`COMPLETE`), and `Docs/Plans/PetAIRework/INDEX.md` (`P00–P06 COMPLETE`, next phase **P07**).
