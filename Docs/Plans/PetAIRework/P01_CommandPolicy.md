# P01 — Command Acceptance, Deferral, and Replacement Contract

## Required Context

This is the entry point for P01. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§4, 6–7, 11–12 (policy, ownership and extension boundaries). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Baseline, original failure judgments, initial policy conditions. |

## Output Contracts

Policy output: `FPetCommand`, `FPetCommandState`, `FPetCommandDecision`, `ReducePetCommand`; value-only acceptance/deferral/replacement, sequence barriers, exactly-once terminal results and resume eligibility. Recorded T01a–T01e/T01m passed; full regression/PIE not run. P02 connects actual receipt; later phases apply policy without inventing new semantics.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** COMPLETE · Command policy implemented and Automation verified

**Objective**　Determine command conflicts and terminal reasons without a world.

**Requirements**　R03, R05–R13, D01–D08, F01·F02, H03–H05, H07

**Prerequisites**　P00 baseline record and guide D01–D08. World, StateTree, actual movement/skill/interaction are not prerequisites.

**Current Implementation**　Life, HP, and casting already implemented. Current combat UI selection and BB lack independent tactic/direct-order contracts.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Add | AI/Pet/PetCommandPolicy.h | FPetCommand, FPetCommandState, FPetCommandDecision | Declare value types for command, state, event, decision | Express lifetimes of executing, pending, resumable orders |
| Add | AI/Pet/PetCommandPolicy.cpp | ReducePetCommand | Accept current state, event, validated environment; return next state, per-order result, execution/revocation authority | Determine acceptance/replacement/completion order without world |
| Add | Tests/PetCommandPolicyTests.cpp | BornToEndure.Pet.CommandPolicy | Check state and per-order results in T01a–T01e and T01m | Verify command conflicts, generation isolation, movement authority |

**Implementation Details**

- Inputs: Pet state, ownership validation result, expiration from injected world/test clock rather than UTC, cast/movement feasibility, sequence. Policy calculates only recipient results and subsequent state/effects. Character integration and actual dispatch in P02.
- Limit direct orders to one Active, one Pending during protection, one D08 Resume. Newest valid direct order replaces Pending. Retransmission prevents duplicate effects via GUID/sequence.
- Track sequence barriers for Reset/Stop/tactic/new order and last valid settings per field. On completion check D01–D08; older completion policy must not overwrite newer settings. Failure/cancellation records only terminal reasons and emits no tactic effects.
- Generate fake completion/failure/interruption/generation change/reentrant events to test all conflict-table cases in guide. Mounted rejects Attack/Skill requiring movement and Recall; evaluate supported stationary actions only.
- Individual user results distinguish acceptance/deferral from termination. Expired request terminates once; stale completion cannot influence next intent or prior attack resumption.

**Editor and Asset Tasks**　Use guide D01–D08 as basis for fake execution inputs and expected values. No asset work.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T01a | R05 R07 R11 R12 H03 | Consecutive orders during cast | Alive/Casting, Follow | Guard→Stop→Attack A→Recall→two UseSkill orders→cast completion | Guard/Stop retain newest settings; only final valid UseSkill is execution candidate; replaced direct orders each Superseded | Automation |
| T01b | R06 R07 R12 H03 | Reset and input order | AutoSkill off, Guard, active attack, Stop | Evaluate Reset/Attack and Stop/Attack in both orders; issue again after Downed | Only post-Reset orders survive; AutoSkill preserved. Only attack after Stop explicitly permitted. Downed rejects all | Automation |
| T01c | R01 R11–R13 H03 | Invalid payload and expiry | One valid pending order, fake clock | NaN location, lost target, duplicate sequence, expired input | Invalid request preserves existing valid intent; distinguish expired/duplicate results | Automation |
| T01m | F01 R06 | Future Mounted authority contract | Player movement authority, no actual mounting | Evaluate Attack/UseSkill in/out of range, Recall, Downed | Movement-required requests/Recall return MovementOwnedByPlayer. AI MoveTo effects 0. Stationary execution allowed subject to eligibility. Downed rejects all | Automation |
| T01d | R05 R07 R13 D01–D08 H03 H05 | Completion policy and resume lifetime | Fake results and clock | Parameterize D01–D08. Attack #100→Skill #101 success/failure, newer order, Reset, target loss, Downed | #100 terminal results 0 at interruption; same sequence/new generation on resume; terminated orders resume 0; one final result per order | Automation |
| T01e | R03 R05 R06 R11–R13 H03 | Direct orders and reentrancy | Fake Active/Pending and new sequence during result notification | Attack↔Interact, Recall↔Attack, approach→Recall, Casting→Recall, stale input, Downed/removal | Apply only newest valid intent. Replacement execution 0 before protected cast ends. Invalid new input preserves existing intent | Automation |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　Verify final tactic/Stop/resume/authority results for guide conflict table and D01–D08 by value assertions. Only newest valid order becomes execution candidate; duplicate results and post-Downed action effects 0.

**Build and Validation**　Common UBT + new policy tests. Report exception combinations per parameter.

**Compatibility and Risks**　Do not connect to existing gameplay entry points. Policy change affects meaning of later user controls.

**Rollback Boundary**　Only new policy/test files can be removed.

**Non-Goals**　Key bindings, search, StateTree assets.

<a id="progress-record"></a>

**Progress Record**　2026-12-06 KST · UE 5.8.4 `BornToEndureEditor Win64 Development` build passed. Policy/test source compilation and Editor module linking confirmed. UBT log `%LOCALAPPDATA%/UnrealBuildTool/Log.txt` may be overwritten by subsequent builds.

`BornToEndure.Pet.CommandPolicy` Automation: 6 discovered, 6 executed, 6 passed (T01a, T01b, T01c, T01d, T01e, T01m). Individual results in `Saved/Logs/P01-PetCommandPolicy-Verification.log`. Full Pet regression and PIE NOT RUN in P01. Fixed slots and recipient integration completed in P02.

