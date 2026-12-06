# P00 — Establish Baseline and Test Environment

## Required Context

This is the entry point for P00. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§2–4, 10–12 (baseline, compatibility, evidence). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| None | P00 is the baseline phase. |

## Output Contracts

Baseline output: saved asset/CDO/BT/BB/input inventory; build and Automation baseline (22/24, two reproducible failures); user PIE observations; deferred Functional discovery. Exact evidence and limitations are in Progress Record. P01 uses initial conditions; P03 takes over Functional discovery; P05/P06/P09 compare baseline failures.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** COMPLETE · User PIE observations incorporated; P00 closed

**Objective**　Record current BT-based Pet asset settings and execution results as a reproducible baseline. P01 uses initial command-policy conditions and existing failure judgments; P03 uses confirmed test world and Functional execution environment results.

**Prerequisites**　Record branch, HEAD, existing changes. Immediately before UBT, check project Editor PIE and unsaved packages; confirm normal shutdown. Start each PIE scenario from a new session in `PetTest`; compare map and unsaved state after exit.

| Order | Procedure | Evidence |
|---|---|---|
| Saved asset audit | Trace two `DT_Pet` rows → DA → BT/BB → nodes and keys. Compare both Pet BPs, Player Manager, and Controller BP. Inspect placed overrides, skills, and IMC. | Distinguish saved references, CDO, placed values, and effective PIE values. Record performance comparison BP/BT consumers |
| T00a · UBT/Automation | With Editor closed, run this plan's `BornToEndureEditor Win64 Development` build. Use `BornToEndure.Pet` filter in `UnrealEditor-Cmd.exe`; rerun each failure by exact name. | Build/process exit codes, discovery/completion counts, per-test results, failed assertions and logs. `P01.Lifecycle`, `P04.Health`, `ActiveSkill.Definition` are mandatory checks |
| T00b · PIE | In `PetTest`, verify actual Player/Pet/Enemy/Nav and input; observe scenarios below in BT Debugger/Blackboard. | Actual BP/DA/equipment, controllable Pet count, active enemy count, distances/terrain, input mode, actions and runtime results. Use matched-condition measurements for P09 performance comparison |
| T00c · Functional | Check live plugin state and `AFunctionalTest` parent candidates. Check derived BPs, placed instances and `Project.Functional Tests` discovery. If discovered, run one existing test. | Record class selection, discovery, execution separately. If zero runnable candidates, transfer to P03 isolated map. Recheck plugin/Editor module need at actual blocker |

| T00b scenario | Actions and records |
|---|---|
| Start and Owner supply | Compare player-spawned and placed Pets. Record actual DA, Controller, `OwnerActor`, and Brain startup state. Check delayed supply separately with existing `Lifecycle` test |
| Target replacement and boundary round trip | Introduce closer enemy B while engaging A; traverse owner boundary, wall, disconnected Nav area. Record BB target/approach point, actual firing, movement, return |
| Return during cast | Trigger return condition while casting a valid skill with positive `CastSeconds`. Record completion, cancellation, effect application, basic attack resumption |
| Downed/removal | Observe paths reproducible using existing test-map controls. Link separate `Health` and `Lifecycle` assertion evidence for interruption and pool recovery |

**Decision and subsequent phases**　The existing BT baseline was finalized using user PIE confirmation and a decision to close P00. P00 ended without individual PIE observations for return during cast and Downed/removal. Compare two existing weapon/status-effect failures against baseline in P05–P06 and P09 regression. Continue Functional discovery/execution in P03 isolated map.

**Scope**　Audit/test existing behavior and record it in this document. Fix existing defects, create test assets, change plugins/settings, or adjust balance only in their respective responsible phases.

<a id="progress-record"></a>

**Progress Record**　P00 complete. UBT passed · Automation 22/24 passed and 2 failures reproduced separately · T00b user PIE confirmed · T00c transferred to P03.

| Item | Execution result and remaining checks |
|---|---|
| Baseline | 2026-12-06 KST · `feat/pet-ai-system@b5341cafd032d0d06fedb0d22a070300246d0dfd` · UE 5.8.4 CL 58902052. This document and the planning guide already contained changes before branch creation |
| Saved assets | `Pet_01 → DA_Pet_Test_01` · `Pet_02 → DA_Pet_Test_02`. Both DAs and Controller BP reference `BT_Pet`; `BT_Pet` and comparison `BT_TestPet_Blueprint` reference `BB_Pet`. Both Pet BP Controller CDOs are `BP_PetCompanionAIController`. `BP_PlayerCharacter` `PetManagerComp.DefaultPetClass` is `BP_PetCompanionCharacter2` |
| BT/BB/input | Root Selector connects `BTService_PetRadar` and `BTService_PetActiveSkill`. Saved Radar interval 0.1s, deviation 0s, Owner limit 1,000cm. Graph return and attack approach use engine `BTTask_MoveTo`; attack Sequence contains Pet Attack, final branch Wait. BB keys: Object `SelfActor`, `OwnerActor`, `TargetEnemy`; Bool `bIsTooFar`, `bInAttackRangeKey`; Vector `MoveTargetLocation`. Player IMC had 10 mappings without digits 1–4; UI IMC had 0. Runtime input focus unverified |
| DA default skills | Both DAs start with `Weapon_Fire_01`. PowerShot: Enemy target, 1,000cm, 0.4s cast, 5s cooldown. HealingField: Self target, CastRange 0cm, 0.4s cast, 12s cooldown. Effective skill after equipment not verified in PIE |
| T00a · UBT | Exit code 0; target up to date, 0 actions. Warning for direct `StateTree` dependency in `.uproject` when `BornToEndure` uses `StateTreeModule`. Command-line Editor startup separately logged Enemy/Item/Weapon DataTable row member initialization errors |
| T00a · Automation | 24 discovered/run, 22 passed, 2 failed. `P01.Lifecycle`, `P04.Health`, `ActiveSkill.Definition` passed. Failures: `P07.FireBurningMigration` and `P07.OperatingWeaponStatusMigration`. Each filter independently reproduced 1 discovered/failed. Process exit code 0 in each run; judge by individual log results |
| Failure impact | `FireBurningMigration`: `WeaponEffectTests.cpp:781` burn damage accumulation assertion first expected 9, actual 100. `OperatingWeaponStatusMigration`: `WeaponEffectTests.cpp:1213` firing snapshot hit-effect count assertion failed. Neither appeared in the three mandatory P01 tests. Compare with baseline in P05–P06 combat/skill verification and P09 production regression |
| T00b · Initial PIE record | Direct `PetTest` startup: Player 1, Pet/Controller 0, NavMeshBoundsVolume 1. Start `(0, -600, 100.15)`cm projected to `(0, -600, 10.00)`cm. Normal entry through `MainLobby` PIE `PetButton → StartButton` registered one `BP_PetCompanionCharacter2` and one Controller in `PetTest`. Effective DA `DA_Pet_Test_01`, BB `BB_Pet`, `OwnerActor` actual Player, Brain `IsRunning` `true`. `TargetEnemy` `None`, `bIsTooFar` `false`. 32 Enemy instances at `Z=-10000cm` in both paths. PIE ended and Editor returned to original `PetTest` |
| T00b · Spawn (user PIE) | Pet spawned in `PetTest` using Pet data selected in `MainLobby`; AI ran |
| T00b · Owner and BT (user PIE) | Runtime Blackboard `OwnerActor` was Player and BT running |
| T00b · Input (user PIE) | Both player movement and UI selection worked |
| T00b · Pursuit/attack (user PIE) | When enemy spawned, Pet followed and attacked with equipped weapon |
| T00b · Target change (user PIE) | Blackboard `TargetEnemy` switched to nearby enemy and Pet attacked it |
| T00b · Healing field (user PIE) | Healing field skill activated when allied or self damage met activation conditions |
| T00b · Return during combat (user PIE) | Pet immediately followed player when distance increased during combat |
| T00b · Wall/distance (user PIE) | Even with a wall between player and Pet, Pet did not move separately while both remained within circular range |
| T00c · Functional transfer | Installed header confirmed `AFunctionalTest` Blueprint inheritance declaration. `FunctionalTestingEditor` disabled, `/Game` derived BP 0, `PetTest` placed instance 0, command-line `Project.Functional Tests` filter matched 0. Verify actual class-picker candidates and normal discovery/execution in P03 isolated map. Module need not finalized in P00 |

**Logs**　`Saved/Logs/P00-Pet-Automation-20261206-120152.log` · `P00-Fire-20261206-120308.log` · `P00-Status-20261206-120344.log` · `P00-Functional-20261206-120419.log`. UBT log is `%LOCALAPPDATA%/UnrealBuildTool/Log.txt` and may be overwritten by subsequent calls.

