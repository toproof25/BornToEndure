# P05 — Pet-Centered Normal Combat and Free Roaming

## Required Context

This is the entry point for P05. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§6–10, 11–12 (normal combat, movement, Guard, roam, lifetime). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md#output-contracts) | Common movement lifetime, purpose arrival, candidate provider, Anchor and failure reason contracts. |
| [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md#output-contracts) | Runtime-compatible executor integration boundary and common world runner/test map. |
| [P02_CommandDispatch.md](P02_CommandDispatch.md#output-contracts) | Stable slot identity, snapshot and recipient contracts. |
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | Stop/authority and direct-intent policy inputs used by test doubles. |
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Baseline weapon/status-effect failures and existing BT/asset evidence. |

## Output Contracts

DELIVERED (verified 2026-12-07 KST): generation-fixed normal attack target (`FCombatTargetRef CurrentTargetRef`) and single firing authority (`GrantNormalAttackAuthority`/`RevokeNormalAttackAuthority`/`HasNormalAttackAuthority`) in `UPetCombatComponent`; Pet-centered slot-staggered `ECC_GameTraceChannel3` detection, target retention across nearer enemies, Guard/Follow/Free normal attack position supply with `ECC_WorldStatic` object-type LOS and generation-keyed `FPetFailedTargetBackoffTable`; unified `ActiveMove` tracker across `Returning`/`Approaching`/`Roaming`; Free roaming execution, combat preemption/resumption, bounded attempt caps/backoff, and authority revocation; compiled `/Game/AI/Pet/ST_PetCommand` runtime leaves (`Returning`, `Approaching`, `Attacking`, `Roaming`, `Idle`); and `L_PetCommands` P05 Functional Test actors + ImGui registration. P06 reuses the normal attack/resume path; P07 reuses candidate validation and firing.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** COMPLETE (verified 2026-12-07 KST)

**Objective**　Verify shared attack execution, Pet-centered target retention, and Free combat/roaming transitions.

**Requirements**　R02, R04, R07–R10, F02–F05, D04, H05 H07, M07

**Prerequisites**　P04 movement and failure-reason contracts.

**Current Implementation**　IsValidAttackTarget checks Enemy eligibility and current range together. Out-of-range enemies may still be pursuit candidates. Existing SetAttackTarget also performs AI aiming and starts attack timer.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (tasks P03 Proposed) | Approaching, Attacking, candidate selection/attack point (Proposed) | Separate eligibility, acquisition, path, firing judgment | Do not switch targets merely because a closer new enemy appears |
| Modify | Component/PetCombatComponent.h/.cpp | SetAttackTarget, StartAttack, ExecuteAttack, OnAttack, BuildAttackInfo, GetCurrentTarget | Retain received generation; check firing authority/validity on every restart/firing path | Block misfire after pool reactivation or immediately after Stop |
| Keep | Data/CombatDamageEvent.h/.cpp, Component/EnemyDetectorComponent.h/.cpp | FCombatTargetRef, GetCachedEnemies | Preserve target-reference contract and existing BT consumer path | Damage and old/new executor compatibility |
| Modify | /Game/AI/Pet/ST_PetCommand (P04 Proposed) | Approaching/Attacking | Configure range/arrival/failure transitions | Only new action grants Combat authority |
| Add | Proposed Tests/PetAITargetTests.cpp | Detection/pursuit/firing eligibility (Proposed) | Verify enemy life generation and destination | Prevent target replacement regression |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | Enemy candidates/pool generation/attack | Add phase scenarios and required isolated placement | Determine termination conditions in actual world |
| Modify | Data/PetBaseDataAsset.h, AI/Pet/PetStateTreeTasks.h/.cpp, /Game/AI/Pet/ST_PetCommand (P04 Proposed) | RoamSearchRadius, MinRoamDistance, RoamRetryInterval, MaxRoamAttempts, Roaming (Proposed) | Connect roaming settings/execution and combat/Stop transitions | Specify Free roaming lifetime |

**Implementation Details**

- Enable ObjectType Enemy range queries at bounded intervals; stagger phase per slot. Deduplicate cached candidates by Actor; check same world, alive, damageable, allowed target. Retain autonomous target while alive and a valid point exists within detection/pursuit range and tactical boundary. On invalidation revoke firing authority → evaluate other candidates once. Break ties using stable order within world.
- Do not call SetAttackTarget on out-of-range enemy. Perform §8 checks using weapon/Stat range and candidate position; move to destination. On attack entry delegate generation-fixed target to Combat. Equipment change, attack-speed change, cast completion, timer/external OnAttack also recheck current authority and generation. On leaving range exit Attacking→reapproach; Stop clears target/timer.
- Preserve compatibility entry for existing AActor* callers, capturing at SetAttackTarget time. New AI passes already-acquired FCombatTargetRef. Preserve GetCurrentTarget Actor lookup and existing tests; supply same validated target to projectile homing/weapon context. Detect Enemy death/Destroy/pool transition via reevaluation signals or periodic checks and recheck immediately before every shot.

- Per §9 provide normal attack position supply using P04 common validation. In P05 alone verify autonomous approach/firing within Guard and failures on actual Nav. P07 direct orders reuse same supply/candidate validation and limit only check batch count and termination.
- When no combat candidate, Free starts Roaming using P04 provider. Retain request while current reachable candidate valid. If combat approach to enemy detected during roam eligible, revoke current movement; reevaluate roam eligibility after combat ends.
- Verify roam revocation for Stop, Recall, approved direct intents via execution-key changes. Verify not-yet-implemented direct skill/attack execution using policy input Test Double; actual integration in P06–P07 tests.
- Apply generation-specific failed-target retry backoff and roam candidate cap separately. Idle when no reachable point; issue new query only on valid retry trigger. Verify future autonomous interaction ranking only with test candidates.

**Editor and Asset Tasks**　Bind only current Controller/Pet reads to ST Approaching/Attacking tasks. Confirm actual Enemy collision object type, range boundary, LOS channel/hit point with PetTest weapons/obstacles before fixing them. Do not include devices as new autonomous detection targets.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T05a | R04 R08–R10 | Target retention/detection range | Original enemy valid; add closer enemy | Search in Follow and Free/Guard far from Player→remove original enemy | Retain original then reselect valid candidate; distant Pet also detects around itself | Functional |
| T05b | R04 R07 R09 R10 H05 | Range/Guard autonomous movement/Stop | Candidates inside/outside Guard, disconnected Nav, different weapon ranges | Use P05 provider to check wall/boundary/actual Nav failure, attacks before/after return and post-Stop firing records | Fire only at valid path/attack point. Return↔attack loops and new autonomous firing after Stop 0. Actual skill checked P06 | Functional |
| T05c | R04 H05 | Pool reuse/out-of-range pursuit | Acquire A then reactivate same Actor with different generation | Execute old movement/attack timer; reacquire with new generation | Old-generation shots 0; only new explicit acquisition succeeds | World Automation |
| T05d | R04 R08 | Failed candidates/backoff | Simulated path results and clock | Same-generation failure→backoff→relevant change/new target→reevaluate | Repeated requests to failed enemy 0; select another enemy; actual Nav failure T05b | Policy Automation |
| T05m | F02 M07 | Distinguish device/enemy eligibility | Damageable generic Actor and ready Enemy | Call eligibility functions for autonomous acquisition and explicit attack policy | Autonomous candidates Enemy only; generic Actor explicit attack eligibility UnsupportedTarget. Actual issuance T07f | Automation |
| T05e | R08 D04 H05 M07 | Free roam/combat transitions | Nav area and reachable points, wave OFF | Start roam→activate valid Enemy→engage then remove→roam→Stop→Recall; inject direct intent in separate run | Actual reachable candidate/movement record, roam request replacement/resumption after combat, Stop Idle, Recall/direct intent precedence | Functional |
| T05f | R02 R04 R08 M07 | Roam failure/new opportunity | Disconnected Nav, new enemy and future candidate doubles | Roam cap→Idle→backoff expiry/candidate change. Separate in-progress Stop/direct order/Downed | Respect cap/backoff; can resume after condition change; stale retries after authority revocation 0; combat priority | World Automation |
| T05g | R04 R07 H05 | Lifetime of pre-Stop projectiles | Test Pet with projectile in flight | Stop immediately after firing or revoke new execution authority | New shots 0; valid existing projectile hit follows existing lifetime/damage rules | World Automation |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　New normal attacks occur only with valid target generation and firing authority. Distinguish 0 new shots after Stop from subsequent hits of already-fired projectiles. Free roams to valid points; verify request replacement and arrival positions on enemy detection/combat end/Stop/Recall.

**Build and Validation**　UHT/UBT, T05 and P02.ItemTransaction/P03.ProjectilePool/P07.WeaponAttackLease regression. Verify weapon fire/effects in world.

**Compatibility and Risks**　Existing weapon replacement can recall StartAttack. Preserve explicit target-setting authority of existing BT and standalone Combat tests.

**Rollback Boundary**　Disable only ST Pet combat leaves and reverify existing BT/equipment paths. Judge generation-protection changes in separate regression.

**Non-Goals**　New damage calculation, status-effect redesign, global Enemy registry.

<a id="progress-record"></a>

**Progress Record**

- **Status:** COMPLETE (2026-12-07 KST).
- **Implementation:** Implemented `FPetRoamSettings`/`FPetCombatAISettings` (`PetBaseDataAsset.h`), generation-fixed single firing authority & `EPetTargetEligibility` (`PetCombatComponent.{h,cpp}`), P05 StateTree leaves/backoff/priority (`PetStateTreeTasks.{h,cpp}`), unified `ActiveMove` + Pet-centered detection/retention/attack-point supply/LOS/Free roaming (`PetCompanionAIController.{h,cpp}`), `PetAITargetTests.cpp`, `PetAIWorldScenario.{h,cpp}`, and `BornToEndurePetAITestsModule.cpp`.
- **Builds:** Rebuilt `BornToEndureEditor Win64 Development` (exit code 0) and `BornToEndure Win64 Development` (exit code 0; `BornToEndurePetAITests` excluded from `Binaries/Win64/BornToEndure.target`).
- **Asset setup:** Executed `BornToEndure.PetAI.P05.SetupAssets` (`Saved/Logs/P05_SetupAssets.log`, Success; recompiled `/Game/AI/Pet/ST_PetCommand`, verified `/Game/Data/Pets/DA_Pet_AI_Pilot`, placed 3 P05 FunctionalTest actors in `/Game/Tests/PetAI/L_PetCommands`).
- **Verification:** Executed full verification pass (`Saved/Logs/P05_FullVerification.log`, exit code 0): 36/36 passed — all 8 P05 tests (`T05a`, `T05b`, `T05c`, `T05d`, `T05e`, `T05f`, `T05g`, `T05m`) and all 28 required regressions (`P02.ItemTransaction`, `P03.ProjectilePool`, `P07.WeaponAttackLease`, `CommandPolicy` 6, `CommandDispatch` 5, `P03.T03*` 5, `P04.T04*` 5, `P04.PIE.*` 4).
- **Pending user visual/Editor checks:** interactive PIE ImGui (`Alt+Q`) visual confirmation on `L_PetCommands` and live `unreal-mcp` StateTree readback after reopening Unreal Editor.
- **Next at the time of this record:** Ready to proceed to P06. See [INDEX.md](INDEX.md) for current phase status.
