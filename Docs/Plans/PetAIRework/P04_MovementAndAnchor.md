# P04 — Common Movement, Anchor, and Approach Contract

> **Guard reassignment follow-up:** The return scenario now records the accepted, Nav-projected Guard anchor and three-dimensional distance before testing both sides of the return-start radius. A valid inside point updates the anchor while an idle Pet waits. A valid outside point starts Returning and completes inside the arrival radius. The earlier Follow, Recall, and Guard checks still run. In the 2026-12-11 KST Normal RHI run `20261211T121557955Z-BTEFeaturePetPIE-e9496e55`, both anchors were accepted. The Pet stayed idle at 525.1 cm, returned from 1,050.0 cm to 27.5 cm, and cleanup passed.

> **Guard combat handoff (2026-12-12 KST):** An explicit Guard assignment ends its movement on entry to the new Guard combat radius. Being inside on receipt completes entry immediately. In either case, evaluate combat in the same AI evaluation when permitted. This supersedes the historical center-arrival result above for explicit assignments. Autonomous recovery still completes using its arrival threshold. The user confirmed the intended movement for the designated Guard locations in attended `PetTest` PIE. The [execution index](INDEX.md) records the independent review and native combat handoff evidence. This follow-up is complete.

## Required Context

This is the entry point for P04. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§6–8, 10–12 (movement, authority, Anchor, Nav). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md#output-contracts) | Single Brain, execution key, Pilot DA, common runner and test map. |
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Existing effective radii, baseline and Nav observations. |
| [P02_CommandDispatch.md](P02_CommandDispatch.md#output-contracts) | Fixed slot identity and Player/target ownership. |
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | Recall/Stop/tactic policy and sequence gates. |

## Output Contracts

Movement output: `/Game/AI/Pet/ST_PetCommand` is the current Pilot tree; shared movement owner, request ID/possession/execution-key reconciliation, purpose-specific predicates, Anchor/formation/return, bounded roam candidate provider and failure/retry handling. All T04a–T04f and shared ImGui checks are recorded as passed; no production migration. P05 consumes combat/roam movement and P06/P07 consume their purpose-specific checks. Verify actual signatures in current source.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** COMPLETE · Common movement, Anchor, purpose-specific arrival, roam candidate provider, and all T04a–T04f verification complete

**Objective**　Make Follow, Guard, and Free use the same position validation and path-lifetime contracts.

**Requirements**　R02–R05, R07–R10, R12–R13, F01·F03, H02 H06 H07

**Prerequisites**　P03 single execution, isolated area with NavMesh, approved return policy.

**Current Implementation**　Radar uses Owner distance limit and arithmetic clamp. Installed engine MoveTo provides immediate result and request ID; OnMoveCompleted provides individual request result.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Data/PetBaseDataAsset.h, Character/Pet/PetCompanionCharacter.h/.cpp | AI settings and Guard location (Proposed) | Apply activity/return/re-request/offset tuning values and point validation results | Tune boundary behavior through data |
| Modify | AI/Pet/PetStateTreeTasks.h/.cpp (P03 Proposed), Character/Pet/PetCompanionAIController.h/.cpp | Returning, OnMoveCompleted, movement record (Proposed) | Terminate only movement matching ownership generation and request ID | Distinguish failures and late success |
| Add | Proposed /Game/AI/Pet/ST_PetCommand | Runtime-compatible common ST | Connect Idle/Returning and common movement; extend in later phases | Separate transition Probe from production references |
| Modify | /Game/Data/Pets/DA_Pet_AI_Pilot (P03 Proposed) | Common ST/Anchor settings | Connect Pilot DA to Runtime-compatible tree | Verify actual boundary round trips |
| Add | Proposed Tests/PetAINavigationTests.cpp | Anchor/path result (Proposed) | Check pre/post projection and movement state separately | Reproduce boundary oscillation |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | Return/path ID/boundary | Add phase scenarios and required isolated placement | Determine completion conditions in actual world |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (P03 Proposed) | ApproachPurpose, MoveRequestRecord, Candidate Provider (Proposed) | Connect common movement and early-completion reconciliation, arrival callbacks for five purposes, roam candidate provider | Avoid duplicate MoveTo/Abort per later action |

**Implementation Details**

- Follow returns to moving Player slot offset; Guard returns to fixed projected point. Free has no automatic return. Only Recall uses temporary Player Anchor. Replace Guard designation only after Nav projection/path validation. Check radii, Nav connectivity across floors, valid arrival. Distinguish authority for return from outside to inside from Guard combat movement within boundary.
- Controller movement execution record/common completion follow §8 sequence. Establish subscription and issuance context before Start; temporarily retain pre-return completion. After returned ID available reconcile completion and apply once. Invalidate old ownership for Abort and stale ExitState before finalizing new request, so they cannot clean up new request.
- Connect NormalAttack, ActiveSkill, Interaction, Return, Roam arrival conditions to checks injected by executor. Tests use fake distance/LOS/interaction conditions to remove P05–P07 dependencies.
- Default radius relation: `0 ≤ completion < return start ≤ activity`. Keep projected slot offsets within completion radius; if none found, check bounded alternatives then fail. Activity radius is outer limit for location/path; return start/completion determine state entry/exit. Supply autonomous attack candidates within return-start boundary minus validation tolerance to reduce immediate re-exit after return. Guard direct attack uses its own valid region and direct-order precedence. Recheck moving Anchor and actual Pet position during retention checks.
- Distinguish partial path from successful arrival. Explicit Recall terminates Failed when bounded retries exhausted. Autonomous Returning continues enforcing boundary block even in Idle after backoff. Reevaluate on reentry to completion radius, Anchor/path condition changes, or backoff expiry. Handle valid direct orders using that action's movement/boundary authority. Reevaluate tactic change with new Anchor; Downed cleans movement/backoff.
- Roam position provider validates reachable point for Nav agent, minimum distance, query cap. Connect Roaming transitions in P05.

**Editor and Asset Tasks**　Start start/completion/activity radii from existing effective distances read in P00; explicitly save in test DA. Verify four offsets, projection, obstacles, multilevel positions outside boundary. Character owns coordinate source of truth; connect game marker in P08.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T04a | R03 R09 | Formation/radius hysteresis | Moving Player and four slots | Move from outside start radius into completion radius; check projection and Anchor movement | No oscillating transitions before completion; slot goals inside completion radius; unnecessary requests while retaining 0 | Functional |
| T04b | R03 R07 R10 R12 | Return policy/Stop | Actual Guard movement, Free policy double | Evaluate Free+Stop movement allowance; outside Guard+Stop return then Recall | Free movement authority 0; retain original Guard after Guard return and Recall. Actual roam interruption T05e | Policy Automation/Functional |
| T04c | R03 F01 H06 | Return failure/late completion | Disconnected Nav, new order, partial path | Fail explicit Recall and autonomous return separately; then Player approaches/path recovers and inject stale completion | Recall Failed once; outside-boundary autonomous combat permission 0 while waiting; reevaluate on relevant condition recovery; stale ID invalid | World Automation/Functional |
| T04d | R03 R08 R10 | Radius/offset settings | Copy test AI settings | Zero/NaN interval, inverted radii, offset outside completion radius after Nav projection | Reject invalid values or find valid alternative; retain original Anchor | Automation |
| T04e | H02 H06 R03 | Early notification reconciliation and actual immediate completion | Fake executor and actual AAIController isolated Fixture | Assert pre/post-return and synchronous Abort order with double. Compare returned codes and notification IDs for actual MoveTo AlreadyAtGoal and valid failure/replacement | Record double and engine observations separately. One termination per request; prior Abort/ExitState cancels new ID 0 times | Automation/World Automation |
| T04f | R04 R05 R08 R10 R13 H07 | Purpose-specific validation and return path | Disconnected Nav/outside Guard Pet and fake arrival predicates | Return from outside Guard to inside; evaluate same point for attack/skill/interaction; check roam candidate cap | Distinguish return allowance from internal combat restriction; prove different arrival results per purpose and bounded Nav queries | Functional/Automation |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　Arrival satisfies both radius and valid path. During return, autonomous search/new attack 0; invalid Guard causes existing Anchor loss 0. Actual return replacement by direct attack verified in P07.

**Build and Validation**　UHT/UBT, asset Compile/Save/reload, T04 and repossession regression. Record precision tolerance based on test DA/Nav agent.

**Compatibility and Risks**　Nav projection does not guarantee path. Replacing stale-callback blocking with global StopMovement that interrupts new movement causes regression.

**Rollback Boundary**　Isolate only test-tree Returning transition/movement request code and DA settings to return to P03 Idle test.

**Non-Goals**　Actual mounting, EQS, HUD markers, teleport rescue.

<a id="progress-record"></a>

**Progress Record**

P04 is **COMPLETE**. The Pilot Data Asset uses `/Game/AI/Pet/ST_PetCommand`, and all P04 contracts (`T04a`–`T04f`) plus the shared `Pet AI 시험` ImGui runner passed. P05 remains unstarted.

| Check | Latest observed result |
|---|---|
| UE 5.8.4 Development builds | `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` passed. The Game target receipt excludes `BornToEndurePetAITests`. |
| Editor asset setup and readback | `BornToEndure.PetAI.P04.SetupAssets` passed. The runtime tree compiled and saved, the Pilot reference was read back in a fresh Editor session, and `FT_PetCommands_T04_Return` was added alongside the original test actor and two Nav volumes. The Asset Registry reported no direct dependency on the project test module or transition Probe. Shipping and Cook isolation remain P09 checks. |
| Targeted Automation and Functional regression | **21/21 passed** in `BornToEndure-P04-Recovery-Regression.log`, including `BornToEndure.PetAI.P04.PIE.Return`, `BornToEndure.PetAI.P04.T04d.ReturnSettings`, and the P03 `FT_PetCommands_T03b` Functional Test. |
| Actual P04 PIE | Map `/Game/Tests/PetAI/L_PetCommands`, runtime world `/Game/Tests/PetAI/UEDPIE_0_L_PetCommands`. Four Pets reached their assigned formation points after the Player moved. Guard+Stop returned from outside its anchor, and an invalid Guard point preserved the existing anchor. Recall completed once on success and returned one `PathFailed` result on failure. Free+Stop idled. |
| Movement lifetime and recovery | The immediate `AlreadyAtGoal` notification matched the returned move ID. An injected stale Abort did not cancel the active move. While the Player was off NavMesh, the Follow Pet waited without an active path or attack target. Returning the Player to reachable NavMesh triggered a successful retry without a new order. |

The Pilot controller owns one return move at a time and matches completion against its move ID, possession generation, and execution key. After the first four-Pet run timed out, the formation spacing was widened and the move was kept active through arrival-radius entry. The corrected run passed. UE-MCP was used for asset and map readback. A reflective Functional Testing call through the bridge caused an Editor assertion, so the successful PIE run used native Unreal Automation with the common scenario runner.

##### Next work for P04 (Completed — ready for P05)

All P04 automation and PIE Functional checks passed on 2026-12-07 KST:
- **Pure & isolated Automation (5/5 passed, `Saved/Logs/P04-UnitAndIsolated-Verification.log`)**: `BornToEndure.PetAI.P04.T04d.ReturnSettings`, `T04d.RoamSettings`, `T04e.MoveLifecycleDouble`, `T04e.LateExitState`, `T04f.ArrivalPredicates`.
- **Actual PIE Functional batch in `/Game/Tests/PetAI/UEDPIE_0_L_PetCommands` (5/5 passed, `Saved/Logs/BornToEndure.log`)**: `FT_PetCommands_T04_Boundary` (`T04a`), `FT_PetCommands_T04_Terrain` (`T04c`/`T04d` with `PetAI_P04Fixture_IslandA`/`IslandB`/`NarrowLedge`), `FT_PetCommands_T04_Roam` (`T04f`), `FT_PetCommands_T03b`, and `FT_PetCommands_T04_Return`.

###### P04 deferred test TODO

- [x] **T04a — Repeated boundary transitions.** Passed in PIE (`FT_PetCommands_T04_Boundary`, `Saved/Logs/BornToEndure.log`).
- [x] **T04c — Disconnected NavMesh and partial paths.** Passed in PIE with user-placed `PetAI_P04Fixture_IslandA` and `PetAI_P04Fixture_IslandB` (`FT_PetCommands_T04_Terrain`, `Saved/Logs/BornToEndure.log`).
- [x] **T04d — Projected offset outside the arrival radius.** `ReturnSettings` and `RoamSettings` passed in Automation (`Saved/Logs/P04-UnitAndIsolated-Verification.log`); narrow-ledge fallback and Guard anchor preservation passed in PIE (`FT_PetCommands_T04_Terrain`).
- [x] **T04e — Synchronous replacement and late ExitState.** Passed in `BornToEndure.PetAI.P04.T04e.MoveLifecycleDouble` and `T04e.LateExitState` (`Saved/Logs/P04-UnitAndIsolated-Verification.log`).
- [x] **T04f — Purpose-specific arrival and roam limits.** Passed in `BornToEndure.PetAI.P04.T04f.ArrivalPredicates` (`Saved/Logs/P04-UnitAndIsolated-Verification.log`) and `FT_PetCommands_T04_Roam` in PIE (`Saved/Logs/BornToEndure.log`).
- [x] **Editor fixture & shared ImGui verification.** User placed terrain fixtures and Functional Test actors in `L_PetCommands`, rebuilt navigation, and ran all 5 scenarios to pass in the shared `Pet AI 시험` ImGui panel.
