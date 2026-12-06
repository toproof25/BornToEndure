# P02 — Fixed Slots and Group Dispatch

## Required Context

This is the entry point for P02. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§3, 6–7, 11–12 (ownership, snapshots, reentrancy). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | Policy reduction, sequence barriers, results; preserve P01 acceptance. |
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Baseline and original compatibility observations; read only relevant records. |

## Output Contracts

Dispatch output: stable slots, GUID snapshots and sequence issuance; `DispatchSelected`, `ReceivePetCommand`, `OnPetCommandResults`, Focus snapshot methods. Ownership uses Manager membership and FollowPawn, not Actor Owner. 13 tests passed as recorded; PIE/full regression/Shipping/Cook not run. P03 connects the supported executor; P07/P08 connect actual commands/input.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** COMPLETE · Fixed slots, target snapshots, command dispatch implemented and Automation verified

**Objective**　Assign stable slots to at most four Pets and process commands only for valid recipients.

**Requirements**　R01, R06, R11–R13, H03, H07

**Prerequisites**　P01. Four-Pet maximum and initial selection behavior finalized.

**Current Implementation**　Combat command slots 1–4 are independent of PetList array index. Automatically select first eligible Pet; if selected Pet is removed, retain empty selection until new selection. Current game Pets use existing BT and return UnsupportedExecutor for new commands.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Component/PetManagerComponent.h/.cpp | ReservePetSlot, ReleasePetSlot, SpawnAndAddPet, RequestSpawnAndAddPet, CompletePendingPetSpawn, SpawnPreparedPet, RemovePet, HandlePetDestroyed, EndPlay | Connect reservation/registration/release to existing spawn/removal paths | Prevent asynchronous duplication and slot shifting |
| Modify | Component/PetManagerComponent.h/.cpp | SelectPetSlot, SelectAllPetSlots, DispatchSelected, FPetCommandDispatchResult | Dispatch by slot/GUID and return per-recipient results | Partial success and synchronous reentrancy |
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp | TryInitializePet, CommandState, SupportsPetCommands, ReceivePetCommand, OnPetCommandResults, EnterDowned, EndPlay | Finalize per-Pet policy state and terminate unfinished orders on Downed/removal | Prevent reentry into old state |
| Modify | AI/Pet/PetCommandPolicy.h | EPetCommandReason::UnsupportedExecutor | Add unsupported reason for existing BT recipients | Distinguish Gone/Downed/NotReady |
| Modify | Core/DefaultPlayerController.h/.cpp | FPetCommandFocus, SetFocusTarget, ClearFocusTarget, CaptureFocusTarget | Provide weak Actor reference and enemy activation generation as issuance value | Separate Player Focus from per-Pet intent |
| Add | Tests/PetCommandDispatchTests.cpp | T02a–T02e, FPetCommandDispatchTestAccess | Verify slots, dispatch, Focus, and existing queries through actual Manager/Character paths | Reproduce reverse completion and synchronous reentrancy independent of load speed |

**Implementation Details**

- Synchronous/asynchronous spawn reserves lowest empty slot first. On ready, finalize GUID before OnPetAdded broadcast. Release only matching reservation on failure/end; restore original list position, slot, selection on Destroy failure.
- DispatchSelected captures occupied slots and GUIDs at issuance and issues sequence once. Recheck slot/GUID/world and FollowPawn immediately before each call. ReceivePetCommand checks player Manager membership, life/readiness, executor support. UE Possess sets Actor Owner to AIController, so use Manager membership and FollowPawn for ownership judgment.
- Finalize policy state and recipient results before broadcasting OnPetCommandResults. If newer Reset or Attack is issued during notification, remaining older dispatch calls must not overwrite newer sequence. Do not deliver orders issued for an old GUID to a replacement Pet.
- DefaultPlayerController stores weak Actor reference and enemy FCombatTargetRef generation. Changing/clearing Focus preserves snapshots of already-issued orders. Combined input uses success result from this Focus setting. Connect actual input in P08; verify Pet interaction eligibility/execution in P07.
- Reverse completion and partial success verified via Manager/Character test access only under WITH_DEV_AUTOMATION_TESTS. BT unsupported return verified with actual BT Pet.

**Editor and Asset Tasks**　Preserve existing selection widget and level-up/shop selection contracts. Connect new IMC in P08.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T02a | R01 | Slot stability/contention | Four concurrent async requests, one additional sync request | Reverse completion, #2 fails→request empty slot again→remove/register again | Fifth Full; 1/3/4 unchanged; stale orders to different GUID 0 | World Automation |
| T02b | R01 R06 H03 | Partial success/reentrancy | Four recipients, one Downed, another removed during notification | Issue identical input individually/group; simulate failed removal | Results by slot/GUID; others processed normally; same slot restored on failed destruction | Automation |
| T02c | R01 M02 | Compatible queries | Existing BT Pet and detail/shop recipient | Query list/first Pet, issue order, remove | Existing queries and Added/Removed counts retained; separate unsupported result | World Automation |
| T02d | R11 H03 H07 | Focus independence/failure | Enemies A/B; two Pets with policy receipt records only | Designate A alone, issue A attack, designate B then issue B skill, combined input failure, pool-reactivate A | Designation alone: 0 execution requests. Independent per-Pet Payload. Failed combined input uses old B 0 times. A previous life invalid | World Automation |
| T02e | R01 R12 H03 | Synchronous reentrancy during dispatch | Four Pets; first result Delegate issues newer group Reset/Attack | Resume remaining slots of prior dispatch and verify receipt log | Preserve newest state of same GUID; old request does not restart | Automation/World Automation |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　Occupied+reserved ≤4, duplicate GUID 0, one matching result per recipient. Existing ownership/inventory regressions pass.

**Build and Validation**　UHT/UBT, new dispatch tests, rerun P01.Lifecycle/P02.ItemTransaction.

**Compatibility and Risks**　Existing debug mass spawn also subject to four-Pet cap. Check in P00 whether additional experimental spawning is needed.

**Rollback Boundary**　Remove only slot reservations and command receipt. Preserve existing PetList, row IDs, owning Actor.

**Non-Goals**　Combat AI replacement, multiplayer RPC addition.

<a id="progress-record"></a>

**Progress Record**　2026-12-06 KST · UE 5.8.4 CL 58902052: BornToEndureEditor Win64 Development UHT/UBT and module linkage confirmed. Final build and Automation process exit codes 0. Log confirmed 13 discovered/run/passed.

| Verification | Result |
| --- | --- |
| T02a | Delivered results to four asynchronous reservation completion functions in 4→3→2→1 order. Fifth request rejected. Actual async retry after #2 preparation failure filled #2; 1/3/4 GUIDs and numbers unchanged |
| T02b–T02c | Confirmed partial success, Destroy failure restoration, Downed/removal termination, removal/re-registration during notification, existing BT UnsupportedExecutor return. Verified existing first Pet query and Added/Removed notifications |
| T02d–T02e | A attack and B skill snapshots separated. Failed combined input did not issue; A previous activation generation invalid. When newer Reset/Attack issued during dispatch, earlier dispatch did not overwrite latest state |
| Policy/lifecycle/item regression | Pet.CommandPolicy 6, P01.Lifecycle 1, P02.ItemTransaction 1 all passed |

Initial run failed T02b–T02e because ownership judgment assumed Pet Actor Owner was player. After switching to Manager membership and FollowPawn, same verification scope passed all 13. Existing StateTree direct-dependency warning and Enemy/Item/Weapon DataTable row initialization errors still printed. PIE, full Pet regression, Shipping/Cook NOT RUN.

**Logs**　`C:/Users/Public/Documents/ESTsoft/CreatorTemp/` contains `BornToEndure-P02-UBT.log` and `BornToEndure-P02-Automation-Retry.log`. Initial failure recorded in `BornToEndure-P02-Automation.log` at same location.

**Next work — P03 change plan**　Specify files/assets to verify test DA single StateTree Brain, same-Leaf intent replacement, Functional discovery/execution. Check existing BT Pet and performance-test references, then obtain change approval under AGENTS.md.

