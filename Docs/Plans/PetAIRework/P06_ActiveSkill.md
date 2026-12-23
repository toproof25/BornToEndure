# P06 — Manual Skill Approach, Cast Protection, and Automatic Skills

## Required Context

This is the entry point for P06. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§6–9, 11–12 (commands, cast and target lifetime). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md#output-contracts) | Common ActiveSkill movement purpose, arrival and stale callback contract. |
| [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md#output-contracts) | Actual normal attack firing gate, generation-fixed target and resume/revocation path. |
| [P02_CommandDispatch.md](P02_CommandDispatch.md#output-contracts) | Target snapshot and dispatch contracts. |
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | D02/D03/D07/D08 and sequence/termination rules. |
| [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md#output-contracts) | Execution key, single Brain, common world runner and fixture. |
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Baseline weapon/status-effect failures for regression. |

## Output Contracts

DELIVERED (2026-12-07 KST):
- `UPetCombatComponent` (`PetCombatComponent.h/.cpp`): `EPetActiveSkillCastEndReason`, `FPetActiveSkillCastResult`, `OnActiveSkillCastEnded`, `OnEffectiveActiveSkillChanged`, `TryUseActiveSkillWithGeneration`, shared cleanup before broadcast, authority-gated normal-attack resume (`!bShuttingDown && bHasNormalAttackAuthority && !ActiveSkillCast.IsSet()`), `IsActiveSkillTargetEligibleIgnoringRange`, `HasActiveTimedEffectForSkill`.
- `PetCommandPolicy` (`PetCommandPolicy.h/.cpp`): `EPetCommandReason::InvalidTarget` and `FPetCommandEligibility::bTargetSpecified` (default `true`).
- `APetCompanionCharacter` (`PetCompanionCharacter.h/.cpp`): `BuildCommandEligibility` (Focus unset/stale, cooldown, timed effect, `OwnerPlayer`, Self conditions), `EnterActiveSkillCasting`, `FinishActiveSkillCommand` (populating `Context.Pending`/`Context.Resume`).
- `PetStateTreeTasks` & `APetCompanionAIController`: `EPetAIAction::Casting`, `FPetSTTask_Casting`, `FindActiveSkillPosition` (3D `CastRangeCm` + `ECC_WorldStatic` LOS), `ActiveSkill` approach/revalidation, `Start/Update/StopActiveSkillCast`, 0s sync vs delayed single-application reconciliation, D02/D03/D07/D08 runtime handling, `AutoSkill` reevaluation, and delegate unbinding on `StopForDowned`/`OnUnPossess`/`EndPlay`/`StopActiveBrain`.
- Assets & Tests: `/Game/AI/Pet/ST_PetCommand` recompiled with highest-priority `Casting` leaf under `Autonomous`; `/Game/Tests/PetAI/L_PetCommands` updated with `FT_PetCommands_T06b_CastProtection`, `FT_PetCommands_T06e_StopSkillTactics`, `FT_PetCommands_T06g_SkillApproachInvalidation` (registered in `Pet AI 시험` ImGui panel); `PetAISkillExecutionTests.cpp` (`T06a`, `T06c`, `T06d`, `T06e` policy, `T06f`). P07 consumes this contract in actual direct attack/interaction crossover; P08 displays actual skill state.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** COMPLETE

**Objective**　Distinguish skill-specific approach from actual cast; verify per-generation termination and subsequent intent.

**Requirements**　R03–R07, R10–R12, D02 D03 D07 D08, H03 H05–H07

**Prerequisites**　P04 common purpose-based movement, P05 actual normal attacks, P02 snapshots. Substitute P07 direct attack with approved policy-state Test Double.

**Current Implementation**　TryUseActiveSkill retains cast snapshot and generation. CompleteActiveSkillCast and CancelActiveSkill contain StartAttack resumption paths. Combat owns effective skill and lease-load generation.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Component/PetCombatComponent.h/.cpp | TryUseActiveSkill, CompleteActiveSkillCast, CancelActiveSkill, ShutdownCombat | Termination-reason/cast-generation notification (Proposed); authority-based resume after shared cleanup | Align synchronous completion/cancellation/failure branches |
| Modify | Character/Pet/PetCompanionCharacter.cpp, Character/Pet/PetCompanionAIController.h/.cpp | EnterDowned, settings application, cast completion receipt (Proposed) | Reevaluate pending intent after life gate; unbind callbacks | Block restart after Downed/removal |
| Modify | AI/Pet/PetStateTreeTasks.h/.cpp, /Game/AI/Pet/ST_PetCommand (P04 Proposed) | Casting | Reserve order before entry; revoke movement/normal attack ownership during cast | Ordinary orders do not interrupt in-progress cast |
| Keep | Data/PetActiveSkillDataAsset.h, Combat/PetActiveSkillAssetPreloader.cpp | Skill definition/lease | Retain existing Self/Enemy, item override, cooldown | Data compatibility |
| Keep | Tests/PetActiveSkillTests.cpp | FPetActiveSkillDefinitionTest | Retain existing definition validation | Skill definition compatibility |
| Add | Proposed Source/BornToEndurePetAITests/PetAISkillExecutionTests.cpp | Cast approach/termination scenarios (Proposed) | Use actual world and execution doubles in test module | Retain dependency only from test module to Runtime |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | Immediate/delayed cast and interruption | Add phase scenarios and required isolated placement | Determine termination conditions in actual world |
| Modify | AI/Pet/PetCommandPolicy.h/.cpp, Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (Proposed) | UseSkill approach/revalidation/subsequent policy | Connect ActiveSkill movement purpose, limited authority, Follow/resume/preservation on completion | Align D02–D03 and D07–D08 |

**Implementation Details**

- Evaluate automatic skills only when Alive, AutoSkill, autonomous combat allowance, and existing conditions hold. Direct skills snapshot effective definition identity, eligibility, resources. Enemy type captures current target generation and grants only skill approach authority until actual skill cast range/LOS reached. Self effects follow existing injured ally/enemy candidate conditions and do not issue unnecessary enemy approach.
- Default for manual Enemy skill: unset Focus InvalidTarget; captured target loss/reactivation TargetLost. In/out-of-range uses actual skill CastRangeCm and LOS independently of normal attack XY AttackRange. Combat-enabled Guard respects boundary; if no internal skill position, fail while preserving tactic. Guard+Stop D02 exception applies only to skill approach and one cast. Retain Stop during movement; block new normal attacks/automatic skills. Immediately before actual cast revalidate ownership, life, target, range, LOS, cooldown, skill definition, load completion. If approach version/effect asset replaced, judge alignment with request intent; do not arbitrarily execute a different skill.
- Do not consume cooldown during movement. Start according to existing Combat contract on validated cast start. Prepare listener and generation receipt before TryUseActiveSkill; reconcile zero-second completion with return once. Actual cast retains captured effect context and lease. Current data model OwnerPlayer enum is rejected by Combat eligibility branch. Retain existing conditions for healing/explicitly supported effects; for unsupported effects verify value policy only.
- Associate normal completion, failure, cancellation, target generation loss, removal with original order. Compare D02–D03/D07 subsequent effects and D08 resume eligibility with newest intent per §7. ST Pet Complete/Cancel/equipment-change paths do not arbitrarily restart old firing timer. Retain independent current BT execution path.

**Editor and Asset Tasks**　Reuse existing DA_Skill_TestPowerShot, DA_Skill_TestHealingField, etc. Use test-only in-memory copies to configure zero/delayed cast, cooldown, failure. ST Casting reads Combat facts and is not interrupted by ordinary tactic transitions.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T06a | R05 R07 H05 | Focus eligibility/automatic reevaluation | Valid/unset/reactivated Focus, cooldown and Self conditions | Manual request per parameter; autonomous evaluation on cooldown/effective skill change | Cast only valid Enemy snapshot; record reasons for unset/lost. Self follows existing conditions. Duplicate same execution 0 | Automation/Functional |
| T06b | R03 R05 R12 H03 H05 | Cast protection/newest order | Delayed cast, existing Guard | Stop→Guard change→Recall; separate run pre-cast approach→Recall | Recall after one normal completion during cast; during approach cancel with cast/cooldown 0. Preserve newest settings | Functional |
| T06c | R05 R06 H03 | Abnormal termination/synchronous completion | Zero-second, target loss, Downed, removal, effect failure separately | Invoke reentrancy during termination and old timer | Residual cast/lock/timer 0, duplicate notification/post-termination shots 0 | World Automation |
| T06d | R05 | Cast during skill replacement | Cast override A, delayed B load | Replace weapon/skill then A completes, delayed load arrives | A performs captured effect only; subsequent request validates current effective B | World Automation |
| T06e | R05 R07 R10 D02 D07 H05 | Stop enemy skill in all tactics | Follow/Free/Guard + Stop; actual skill range differs from normal attack | Parameterize policy table; check representative external Guard approach and default boundaries of combat-enabled Guard/failure/newer settings | All three Stop tactics normal completion Follow/combat enabled. Guard exception D02 only. Approach cooldown/new shots 0; preserve failures/newer settings | Policy Automation/Functional |
| T06f | R05 R07 D03 D08 H03 H07 | Self completion/prior attack resume | Existing healing and P05 normal attack; direct Attack sequence policy double | Heal/support buff, attack→skill success/failure, inject target loss or new order | Supported Self retains settings. Resume valid attack only. Distinguish direct order sequence/termination from evidence of actual firing resume | World Automation |
| T06g | R05 D07 H05 | Effective skill replacement during approach | Manual enemy-targeted skill approach, delayed override B load | Remove/replace A during approach; invalidate range/LOS and target generation individually | Other skill activations 0; record intent reason; retain cooldown/settings | Functional |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　Cooldown consumption/new normal attacks during approach 0. Finalize cast result once by effect/generation. Apply D02 only without newer user intent; D03/D07 preserve settings. Resume only D08-valid target.

**Build and Validation**　UHT/UBT, ST Compile, ActiveSkill.Definition/P04.Health/T06; verify effects/projectile execution in world.

**Compatibility and Risks**　Maintaining attack lock separately in two components risks missing release. Derive from Combat snapshot.

**Rollback Boundary**　Remove new completion subscriptions, Casting leaf and command integration together; preserve existing skill data.

**Non-Goals**　Add skill types, forcibly destroy already-fired projectiles, revival.

<a id="progress-record"></a>

**Progress Record**

- **Status:** COMPLETE (2026-12-07 KST).
- **Builds:** `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` succeeded (exit 0; `Binaries/Win64/BornToEndure.target` excludes `BornToEndurePetAITests`)
- **Asset setup:** `BornToEndure.PetAI.P06.SetupAssets` passed (`Saved/Logs/P06_SetupAssets.log`), updating `/Game/AI/Pet/ST_PetCommand` and `/Game/Tests/PetAI/L_PetCommands`
- **P06 Tests** (`Saved/Logs/P06_Tests.log`): 8/8 passed (`T06a`, `T06b`, `T06c`, `T06d`, `T06e` policy & PIE, `T06f`, `T06g`)
- **Regressions** (`Saved/Logs/P06_Regressions.log`, `Saved/Logs/P06_Regression_T05a.log`): 25/25 passed (`ActiveSkill.Definition`, `P04.Health`, `CommandPolicy` T01a–T01m, `CommandDispatch` T02a–T02e, `PetAI.P04.*`, `PetAI.P05.PIE.*`)
- **Pending user manual check:** visual PIE inspection in `L_PetCommands` via `Alt+Q` `Pet AI 시험` ImGui panel
- **Next at the time of this record:** Ready to proceed to P07. See [INDEX.md](INDEX.md) for current phase status.
