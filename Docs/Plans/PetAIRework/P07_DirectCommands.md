# P07 — Direct Attack, Guard Checks, and Direct Search Integration

## Required Context

This is the entry point for P07. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§6–11, 12 (commands, Guard, movement, direct interaction). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P02_CommandDispatch.md](P02_CommandDispatch.md#output-contracts) | Target snapshots, per-recipient results and stable slots. |
| [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md#output-contracts) | Common movement, Anchor, bounded path and purpose predicates. |
| [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md#output-contracts) | Normal attack authority, autonomous position provider and failure cache. |
| [P06_ActiveSkill.md](P06_ActiveSkill.md#output-contracts) | Skill approach, cast protection, completion and attack resumption. |
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | Direct order sequence, termination, cancellation and latest intent. |
| [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md#output-contracts) | StateTree key replacement, common runner and isolated world. |

## Output Contracts

PLANNED output, not delivered: actual AttackTarget and Recall replacement, one-batch Guard failure and retention, test InteractTarget eligibility/reservation/termination including non-cancellable work. P08 consumes actual commands/results; P09 integrates and verifies. Completion requires T07 and designated regressions.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** PLANNED

**Review gate (planned):** R2. Independent review of direct command authority, lifetime/reservation and P05/P06 compatibility before P08. See [INDEX.md](INDEX.md#risk-based-review-gates) for evidence requirements.

**Objective**　Connect tactic-specific AttackTarget behavior and test InteractTarget to common authority, movement, and result lifetimes.

**Requirements**　R03–R05, R07–R13, D01–D02 D05–D08, F02–F05, H03–H07, M07

**Prerequisites**　Test DA with verified P02 target snapshots, P04 common movement, P05 normal attack, and P06 skill approach/termination.

**Current Implementation**　Combat SetFocus performs aim rotation. Radar candidate clamping cannot determine actual firing/reachability within Guard.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
|---|---|---|---|---|
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp, AI/Pet/PetCommandPolicy.h/.cpp (P01 Proposed) | AttackTarget, InteractTarget, Recall | Connect one direct execution authority and termination contract | Preserve snapshot/sequence and reevaluate tactic |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp, /Game/AI/Pet/ST_PetCommand (P04 Proposed) | Approaching, Attacking, Interacting, Guard checks | Connect bounded candidate batch with existing Combat and test interaction Task | Share attack approach/skill approach/interaction movement |
| Add | Runtime Pet interaction contract (Proposed, location selected in P07) | Eligibility/start/end/reservation boundary | Connect test Actor as one consumer implementing contract | Prevent Runtime dependency on concrete test class |
| Keep | Component/InteractionComponent.cpp, Interface/Interactable.h | PerformInteractionTrace, Interact | Inspect/preserve player aiming and interaction contract | Prevent shop/player input regressions |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, Tests/PetAITargetTests.cpp, /Game/Tests/PetAI/L_PetCommands (Proposed) | Test target/Guard terrain/cross-authority cases | Inject eligibility/reservation/result/failure with test-only Actor or Test Double | Verify results without production chest/device |

**Implementation Details**

- Connect P02 snapshots to AttackTarget valid target/life generation. Unprotected automatic return may be replaced by valid AttackTarget; Recall replaced according to direct-order sequence. Setting/clearing Focus does not affect execution.
- Guard normal attack uses one bounded check batch per order per §9. Check actual range, LOS, boundary, complete path for current position and projected candidates. On `ProvenOutside`, `SearchExhausted`, or `NavUnavailable`, terminate while retaining existing Guard and marker. If candidate/target becomes invalid during execution, terminate after minimal validity check; do not open another search batch for same order. New order permits a new batch.
- Follow grants boundary exception during direct attack. Retain valid target even if closer enemy appears. Confirmed kill → Completed; target Destroy/generation mismatch → TargetLost; invalid path → Unreachable. Do not infer kill solely from reward-conditional OnEnemyKilled. Reevaluate latest tactic after result finalization.
- InteractTarget uses test Actor weak reference, eligibility, lifetime token, reservation, approach point. Revalidate arrival and reservation; start once per execution ID. Test target injects completion/failure/loss/cancellability/late notifications. From approach through termination block automatic combat triggered by enemy detection and all automatic skills; process damage and Downed normally.
- Apply §9 protected interval. If cancellable, invalidate old movement/execution then clean reservation with target confirmation. If non-cancellable, defer order; Downed/removal immediately revoke only Pet-side authority. Separately test target releases reservation on actual termination and late results do not affect new Pet.

**Editor and Asset Tasks**　Place internal firing points/geometric non-overlap/candidate exhaustion/disconnected or unconfigured Nav in isolated level. Configure Interacting Approach→Start→Result transitions; place test target with approach point/reservation. Compare existing use in PetTest; production Actor authoring remains subsequent content scope.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T07a | R04 R09 R11 | Follow and Free direct attack | Autonomous target A, B outside Follow boundary | AttackTarget B→closer C appears→kill B | Actual firing/damage to B. Reevaluate Follow boundary/Free roaming after termination | Functional |
| T07b | R10 R11 H04 | Guard batch failure/reacquisition | Internal point/non-overlap/candidate exhaustion/unconfigured Nav | After each Attack, same-generation autonomous redetection, Nav/range change, new explicit Attack | Attack valid locations only. After failure retain Guard/marker and same-candidate backoff. New explicit request gets one new batch | Functional |
| T07c | R04 R06 R11 H02 H06 | Target loss/stale path | Pending attack during cast; pool reuse during movement | Destroy/reactivate/disconnect; new order after stale completion | Old-target damage 0, distinguish reasons; new order request continues | World Automation |
| T07d | R03 R05 R07 R11–R12 D01 D02 D08 | Recall replacement and skill execution | Stop active, explicit Recall and enemies A/B | Change Focus→AttackTarget A→UseSkill B→completion. Separate run completes Attack A only | Focus change retains Recall; Attack replaces Recall. Manual skill completion evaluates D02/D08. Separate direct normal attack completion retains Stop | Functional |
| T07e | R03 R09 R11 H06 | Attack during automatic Returning | Follow Pet returning outside boundary | AttackTarget B→prior move completion notification→B attack termination | Prior movement canceled/request invalidated. After termination evaluate Follow boundary and return if needed | Functional |
| T07f | R11 F02 | Unsupported attack target | Normal Enemy and damageable generic Actor | Autonomous detection and AttackTarget issued to generic Actor | Autonomous candidates Enemy only. Explicit attack UnsupportedTarget. Attacks/interactions on generic Actor 0 | World Automation |
| T07g | R13 D05 D06 H05 M07 | Direct search priority/boundary exception | Test target outside Follow/Guard, mixed enemies and Stop | InteractTarget→revoke existing attack→damage during approach→interaction succeeds | Actual interaction start/completion once; automatic skills/new autonomous shots 0; damage applied; prior tactic/Stop retained | Functional |
| T07h | R06 R13 D07 H03 H06 M07 | Cancellable/non-cancellable interaction | Test Actor instrumenting execution/reservation/cancellation and two Pets | Compare approach replacement, cancellable, new command during non-cancellable, Downed/removal, target loss and late completion | Approach replaced; new action deferred while protected; authority invalidated immediately; reservation released once at execution end or confirmed safe cancellation; stale result effects 0 | World Automation/Functional |
| T07i | R05 R10 R13 D02 D07 D08 | Skill/Guard/direct search crossover | Guard+Stop, external enemy and test target, actual direct attack supported | Issue new Interact during skill; separate runs check approach failure and prior Attack resume after skill | Cast protected and latest search prioritized. Preserve Guard on failure. Resume only valid previous Attack | Functional |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　Guard checks one batch per order; preserve Guard/Anchor/marker on failure. Focus-only change causes 0 movement/attack transitions. Old movement generations affect new requests 0 times. Autonomous firing/skills during direct search 0; verify actual target execution, damage/Downed, reservation release.

**Build and Validation**　Common build and T07a–T07i, T05/T06 regression. Record candidate batch count, target generation, prior Abort, result IDs per scenario.

**Compatibility and Risks**　Candidate count limit may be incorrectly converted to geometric impossibility. Keep verification budget exhaustion as unknown.

**Rollback Boundary**　Remove AttackTarget/Guard check/InteractTarget integration and test Fixtures; restore P05 normal combat and P06 manual skill paths.

**Non-Goals**　Actual device damage implementation, EQS activation.

<a id="progress-record"></a>

**Progress Record**　Implementation NOT RUN · no files/assets changed · tests NOT RUN · next-phase condition: connect P08 input after verifying direct attack, Guard, interaction results.
