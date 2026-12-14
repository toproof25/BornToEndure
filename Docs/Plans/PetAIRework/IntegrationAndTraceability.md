# Integration and Traceability

> Original Part III. Section references (§1–§12) refer to [Architecture.md](Architecture.md). P00–P09 refer to the exact files in [INDEX.md](INDEX.md). Test names and recorded states remain as in the source; execute only the applicable approved scope.

## Part III. Integration and Traceability

### Requirements → Phases → Tests

Files below are responsibility locations. New files follow Part II Proposed markers. Existing R01–R12 IDs retained; R13 added for direct search. Link actual results/logs/request IDs after execution as evidence.

| Requirement | Decision ID | Responsible Phase | Related Files | Required Tests | Acceptance Evidence |
|---|---|---|---|---|---|
| R01 Fixed slots | — | P02, P08 | PetManagerComponent, PlayerHUDWidget | T02a, T02b, T02c, T02e, T08a | Slot/recipient GUID, partial results, UI match |
| R02 Idle | D04 | P03–P05 | PetStateTreeTasks, PetCompanionAIController | T03b, T03e, T05f | No displacement/new requests without qualifying conditions |
| R03 Returning | — | P04, P07 | PetCompanionAIController, ST_PetCommand | T04a, T04c, T04e, T07e | Return arrival/generation cancellation, new intent transition |
| R04 Normal combat | D01, D08 | P05–P07 | PetCombatComponent, PetCompanionAIController | T05a, T05b, T05c, T05d, T05g, T07a | Per-generation target, actual firing/damage and new authority |
| R05 Active skill | D02, D03, D07, D08 | P01, P06–P08 | PetCombatComponent, PetCommandPolicy, ST_PetCommand | T01d, T06a, T06b, T06c, T06d, T06e, T06f, T06g, T07i | Authority/approach/effect/cooldown and subsequent tactic |
| R06 Downed | — | P01–P03, P06–P07 | PetCompanionCharacter, PetCompanionAIController | T01b, T02b, T03b, T06c, T07h, T09b | Revoke prior movement/cast/reservation and reject |
| R07 Stop | D01–D05, D07 | P01, P04–P07 | PetCommandPolicy, PetCombatComponent | T01b, T04b, T05b, T05e, T05g, T06e, T06f, T07d, T07g | Block autonomous authority; scope of explicit authority |
| R08 Free | D04 | P04–P05, P07 | PetBaseDataAsset, PetCompanionAIController | T04f, T05a, T05e, T05f, T07a | Reachable roaming/combat transitions/resumption |
| R09 Follow | D06 | P04, P07 | PetCompanionAIController, ST_PetCommand | T04a, T07a, T07e, T07g | Formation/boundary hysteresis and exception release |
| R10 Guard | D02, D06, D07 | P04, P06–P08 | PetCompanionCharacter, PetCompanionAIController, PetAITargetTests, PlayerHUDWidget | T04b, T04f, T06e, T07b, T07g, T07i, T08b | Explicit assignment ends on entry to the latest Guard combat radius and immediately evaluates permitted combat. Direct attack retains one batch, reason-specific failure and Guard anchor preservation. |
| R11 Focus and direct attack | D01, D08 | P01–P02, P05, P07–P08 | DefaultPlayerController, PetManagerComponent, PetCombatComponent | T02d, T07a, T07b, T07c, T07d, T07e, T07f, T08g | Independent Focus, actual firing target/snapshot/authority |
| R12 Reset and Recall | — | P01–P02, P04, P06–P08 | PetCommandPolicy, PetCompanionAIController | T01b, T01e, T02e, T04b, T06b, T07d, T08b | Reset sequence, settings preservation, Recall replacement/arrival |
| R13 Direct search | D05–D07 | P01, P04, P07–P08 | PetCommandPolicy, PetStateTreeTasks, PetAIWorldScenario | T01d, T01e, T04f, T07g, T07h, T07i | Test target execution/damage/reservation, ignore enemies, tactic after failure |
| F01 Mounted | — | P01, P03–P04 | PetCommandPolicy, PetCompanionAIController | T01m, T03d, T04c | Movement order rejection and repossession-generation validation |
| F02 Devices | — | P05, P07 | PetAITargetTests, PetAIWorldScenario | T05m, T07f | Autonomous enemy restriction and UnsupportedTarget |
| F03 EQS | — | P04–P05, P09 | PetAINavigationTests, PetCompanionAIController | T04e, T04f, T09c | Provider boundary, stale-result blocking, cost records |
| F04 Future interaction | D05–D07 | P05, P07 | PetAIWorldScenario, PetStateTreeTasks | T05f, T07g, T07h | Simulated priority and eligibility/reservation/lifetime |
| F05 Search evaluation/failure response | — | P04–P07 | PetCompanionAIController, PetCommandPolicy | T04f, T05f, T07b | Observe candidate evidence and failure reasons |

### Application of D01–D08

| ID | Responsible phases | Actual verification | Plan coverage |
|---|---|---|---|
| D01 | P01, P07 | T01d, T07d | Retain Stop after direct normal attack completion |
| D02 | P01, P06–P07 | T01d, T06e, T07i | Guard skill boundary exception; normal completion Follow and Stop release |
| D03 | P01, P06 | T01d, T06f | Retain Stop/tactic after heal/buff completion |
| D04 | P01, P05 | T01d, T05e | Free+Stop revokes roaming and enters Idle |
| D05 | P01, P07 | T01d, T07g | Existing tactic/Stop after direct search completion |
| D06 | P01, P04, P07 | T01d, T04f, T07g | Temporary boundary release for direct-search movement |
| D07 | P01, P06–P07 | T01d, T06e, T06g, T07h | Retain prior tactic/Stop on failure |
| D08 | P01, P06–P07 | T01d, T06f, T07i | Resume after revalidating previous attack and newest intent |

### Application of H01–H08 and M01–M07

| ID | Previous issue | Revised section | Responsible phases | Verification tests | Coverage status |
|---|---|---|---|---|---|
| H01 | StateTree execution contract | §8 events/transitions | P03 | T03e | Incorporated in plan |
| H02 | Intent change within same Leaf | §8 execution key/reselection | P03–P04 | T03e, T03f, T04e | Incorporated in plan |
| H03 | Input causality/reentrancy | §7 sequence/termination | P01–P02, P06–P07 | T01d, T01e, T02e, T06b, T07h | Incorporated in plan |
| H04 | Guard impossibility judgment | §9 bounded batch/preservation | P07 | T07b | Incorporated in plan |
| H05 | Separate Stop and skill authorities | §7, §9 | P01, P05–P07 | T05g, T06e, T06f, T07g | Incorporated in plan |
| H06 | Immediate movement completion | §8 early notification/Abort | P04, P07 | T04e, T07c | Incorporated in plan |
| H07 | Verification depending on later functionality | Part II prerequisites/doubles | P00–P09 | T01d, T02d, T03e, T04f, T06f | Incorporated in plan |
| H08 | Environment isolation/contamination | P08 Fixture and Cleanup | P03, P08–P09 | T03f, T08d, T08e, T08h, T09d | Incorporated in plan |
| M01 | Task termination processing | §8 Running/Completed | P03 | T03e | Incorporated in plan |
| M02 | Brain lifetime | §8 ownership/auto-start/repossession | P03 | T03a, T03d, T03f | Incorporated in plan |
| M03 | Instance Data | §8 key isolation/Context lifetime | P03 | T03f | Incorporated in plan |
| M04 | Run All scope | P08 environment filter/abort | P08 | T08e, T08f, T08h | Incorporated in plan |
| M05 | Test level role | §2, P00/P03/P08 | P00, P03, P08 | T00c, T03b, T08d | Incorporated in plan |
| M06 | Shipping isolation | P08 Fixture, P09 Cook | P00, P08–P09 | T00c, T09d | Incorporated in plan |
| M07 | Autonomous interaction extension | §9, §11 | P05, P07 | T05f, T07g, T07h | Incorporated in plan |

### Final Design Review A01–A15

Statuses are judgments for this document revision. Record execution evidence separately in responsible phases.

| ID | Judgment | Rationale and verification |
|---|---|---|
| A01 | Resolved | §7 separates temporary interruption from final termination. P01 T01d and P06 T06f check original sequence/new execution generation/one terminal result |
| A02 | Resolved | §8 identifies detection owner and triggers. P03 T03e verifies events/same key; P04 T04a, P05 T05a/T05b/T05f, P06 T06a verify actual changes |
| A03 | Resolved | Separate P04 common position checks, P05 autonomous attack points, P06 skill approach, P07 direct-order checks/termination. Verify reuse T05b/T07b |
| A04 | Resolved | §9 shares Guard failure reasons with autonomous backoff. Verify immediate reacquisition and explicit reissue in P05 T05d, P07 T07b |
| A05 | Deferred to phase validation | Current targets and core exports confirmed. Editor module DEFAULT. P03 linkage/Development target separation, P07/P08 contract/registration lifetime, P09 T09d Shipping/Cook validation |
| A06 | Resolved | Default design separates P03 Probe and P04 Runtime tree references. P09 T09d verifies 0 production DA/ST transitive references and Cook |
| A07 | Resolved | §9 distinguishes cancellable/non-cancellable and target responsibility for reservation termination. P07 T07h |
| A08 | Resolved | Guide R05 tactic-common completion policy; P06 non-Stop Guard/Focus/skill-definition revalidation. T06a/T06e/T06f/T06g |
| A09 | Resolved | P04 retains boundary restriction after autonomous failure, backoff/reevaluation; distinguishes explicit Recall failure. T04c |
| A10 | Resolved | P04 radius/projected offset and return entry/exit, combat retention conditions. Verify T04a/T04d/T05b |
| A11 | Resolved | §10 bounded roaming, detect new opportunity after backoff, clean up when authority revoked. P05 T05e/T05f |
| A12 | Resolved | Replace common verification's world-prohibition wording with isolation per execution method. P08 T08d/T08h |
| A13 | Resolved | Start individual/Run All from PetTest and guide to isolated environment when needed. P08 T08e/T08h |
| A14 | Resolved in design | §10 records the current StateTree workload identity and measurement procedure. The P00 and original P09 comparison designs are historical. T09c/I05 measurements remain an execution requirement. |
| A15 | Resolved | Distinguish doubles versus actual execution coverage for existing P04–P07 IDs; exclude P06 tasks from P05. T04b/T04e/T05b/T05d/T06a/T06e/T07b/T07h |

**Self-review.** Approved specifications remain in guide R/D/F; this plan links causes, lifetimes, phases, and evidence. Retain H/M traceability table. No additional design decisions for P00 reading/baseline preparation; apply AGENTS.md to actual phase execution. Verify runtime transitions, movement callbacks/Nav, test module linkage, and performance in their respective phases.

### Feature Support by Phase

P01 provides pure policy; P02 extends to ownership and target dispatch. Integration in table below assumes P08 production entry points and P09 per-DA rollout validation.

| Feature | Policy/doubles | First basic execution | Integration/production application |
|---|---|---|---|
| Idle/single Brain | P01 life, P03 test state | P03 | P08 observation, P09 DA migration |
| Follow/Guard/Recall | P01 policy | P04 | P07 direct-order replacement, P08–P09 |
| Free/Roaming | P01/P04 autonomous candidates | P05 | P07 direct-order/combat crossover, P08–P09 |
| Stop | P01 authority | P04 return, P05 normal attack/roaming | P06 skill, P07 direct requests, P08–P09 |
| Focus designation | P01 separation, P02 snapshot | P02 C++ | P08 input, P09 |
| AttackTarget | P01/P02 policy/dispatch, reuse P05 normal attack | P07 | P08–P09 |
| Automatic/direct skills | P01 intent, P04 purpose movement | P06 | P07 actual Attack/Interact crossover, P08–P09 |
| Guard attack-point checks | P01 judgment effects, P04 common validation | P05 autonomous position provider, P07 direct-order check limits/failure policy | P08–P09 |
| Direct search/future interaction | P01 policy/P05 future candidate doubles | P07 test target | P08 test UI, P09 contract regression |
| Input/HUD | P02 C++ dispatch | P08 | P09 |
| ImGui individual/batch | P03 shared judgment | P08 | P09 test/production isolation |

### Final Integration Procedure

For I06, collect evidence from native Automation and the CLI runner used after QA Q05. Preserve the distinction between an environment skip, timeout, abort, assertion failure, and cleanup failure. Use the existing named cleanup and abort actors in `L_PetCommands` and require a verified teardown before starting work in a replacement world.

The P09 DA rollout and non-PIE regressions are recorded in the [P09 progress record](P09_Migration.md#progress-record). Isolated dispatch and lifecycle coverage contributes to I01 and I04. It cannot establish four-Pet gameplay, lobby behavior, or the I06 native PIE cleanup sequence. Use the criteria below to reconcile named native Regression actors, attended gameplay, and release evidence. Review their actual assertion coverage by integration ID.

| Test | Initial conditions and actions | Pass criteria |
|---|---|---|
| I01 Four Pets and snapshots | Different GUIDs/tactics/enemies A/B. Pet 1 Attack A→Focus B→Pet 2 Attack/UseSkill B→group Recall. Remove one and register empty slot again | Independent concurrent A/B intents; existing target changes 0. Recipient results match actual effects; old execution on Downed/new GUID 0 |
| I02 Guard checks and movement generation | Attack with valid internal point, non-overlap, candidate exhaustion, unavailable Nav. Change target generation or path while moving | One batch per order; record reason per failure. Preserve Guard/marker and return as needed on failure. Old-request damage 0 |
| I03 Recall/Reset/UI | Four dispersed Pets; Guard, Stop, AutoSkill off. Change Focus during Recall then arrive. Input before/after Reset; recreate UI | Focus-only change continues Recall. Original tactic/marker after arrival; Follow/combat enabled and AutoSkill preserved after Reset. HUD/ImGui match |
| I04 Gameplay lifetime/regression | Spawn→shop/reward equipment→skill/synergy/status effects→death/Downed/removal during cast, pool reuse, level shutdown. Include immediate callbacks | Existing HP/equipment/reward/pool/lease contracts match. Stale-generation damage/subscriptions/reservations and new firing 0 |
| I05 StateTree recovery and performance | Restore the verified older StateTree configuration in an isolated fresh process. Measure comparable 1-Pet and 4-Pet StateTree workloads | Both starter routes and the default route load the recorded tree, run one Brain, receive commands, and clean up. Record Game Thread percentiles, navigation and StateTree counters, workload identity, and limits |
| I06 Batch orchestration | Verify normal/failure/Timeout/SKIPPED, Abort and Cleanup failure individually | Specified order and result aggregate match; proceed only after successful cleanup. New runs after Abort/Cleanup failure 0 |
| I07 Free roaming/direct search | Free roam→enemy detected→combat ends→roam. Interact with test target outside Follow/Guard; inject nearby enemies and damage | Verify destination/combat/roam transitions. Search priority, automatic combat/skills 0, damage applied, result/reservation release and tactic preserved |
| I08 Stop skill/resume | Stop enemy skill outside Guard, heal, approach failure, newest tactic change, skill B during attack A in separate runs | Skill-only authority during approach; normal enemy skill completion Follow/Stop release; healing/failure preserve settings. Resume only A consistent with latest intent |
| I09 Shipping/Cook | Build, cook, stage, and start the same release candidate. Use the real lobby separately for Pet_01 and Pet_02 | Correlate exact starter row, DA, tree, and running Brain to the packaged executable. Reconcile production/test references, test-only package and module exclusions, and retained debug actors on the PetTest travel route |

### Legacy Removal Inventory and Final Acceptance Bar

| Target | Prerequisite actions | Remove or retain criteria |
|---|---|---|
| BT_Pet, BB_Pet, Controller StartedTree/BehaviorTreeAsset/SetAndRunBehaviorTree and DA.BehaviorTree | Migrate spawn preload, synchronous Init, BP CDO, derived DA, and existing tests individually | Retain if used by remaining BT fixtures/performance maps/supported old data. Renaming/physical deletion requires separate approval even after migration |
| BTService_PetRadar, BTService_PetActiveSkill, BTTask_PetAttack | Transfer single detection/cast/attack authority to new ST | Class removal allowed only when final legacy asset references gone |
| BTTask_MoveToAttackPosition, BTService_DetectEnemy | Identify actual referencers in Editor. DetectEnemy source uses ABaseEnemy; new path uses ABaseEnemyCharacter | Name similarity is not evidence of use. Remove only with zero-reference evidence and successful test asset loading |
| Player EnemyDetectorComponent, Pet DetectionSphere, existing detail/reward selection | Check other game/BP consumers | Retain if independent consumers exist even if new path does not use them. Equipment/Stat/enemy AI/data rows out of migration scope |

Final acceptance requires R01–R13 and D01–D08 tests, I01–I09 evidence, BP/ST compile/save/reload, actual key input and visual confirmation, Shipping build/Cook isolation. Verify H/M improvements using execution evidence in tables above. F01–F05 verified only to extension boundaries. Protect data/tests with remaining BT/BB/BP references. Actual legacy deletion only after reference audit and separate approval. P00 baseline build/Automation/PIE results are in P00 Progress Record. P01 command policy, P02 fixed slots/dispatch, P03 test DA single StateTree executor/transitions/isolated Functional and actual PIE results are in respective Progress Records. P04 is complete (all T04a–T04f Automation and PIE Functional checks passed). P05–P07 are complete. P08 implementation and verification are complete, with the R1 review open. Use `Pet_01` for ongoing StateTree development and validation. P09 rollout to all Pets follows StateTree development completion. P09 and final I01–I09 acceptance remain unexecuted. See the [execution index](INDEX.md).

The Pilot uses `/Game/AI/Pet/ST_PetCommand` and all P04 acceptance criteria are verified. Ready to plan P05 (Pet-centric normal combat and Free roaming). Production Pets still use their existing Behavior Trees.
