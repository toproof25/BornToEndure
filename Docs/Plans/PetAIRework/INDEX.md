# Pet AI Rework — Execution Index

> **2026-12-11 KST (QA Q05):** Native Test Automation and the CLI replace the historical dashboard execution controls. P08 gameplay input, HUD, fixture/cleanup and manual debug obligations remain. See [Q05](../QARework/Q05_Cutover.md) for verification status.

> **2026-12-12 KST (P09):** The two DA migrations are saved. The final non-PIE Automation group passed 64/64, including 39 leaves with warnings. Win64 Shipping built, cooked and staged successfully. The current lobby route requires the staged `PetTest` map, which also contains manual debug actor placements. Final integration acceptance is open. See the [P09 progress record](P09_Migration.md#progress-record) for evidence and the deferred play checks. Review P08 R1 with P09 R3 after the remaining integration evidence is available.

> **P09 StateTree acceptance update:** Production uses StateTree for both starter rows and the default Pet Blueprint. The Development Regression `20261212T100003164Z-Regression-aea7138f` passed 91/91, including the named Enhanced Input and four-Pet StateTree actors and 26/26 Normal RHI Functional assertions and cleanup. See [P09 current gates](P09_Migration.md#current-development-and-release-gates) for the StateTree restoration, performance baseline, and packaged release obligations.


Baseline: 2026-12-06 KST · `main@b5341ca`. Status snapshot: P00–P07 COMPLETE; P08 IMPLEMENTATION & VERIFICATION COMPLETE (2026-12-07 KST: `-NullRHI` automated/PIE 11/11 P08 + 27/27 regressions passed, manual Editor PIE confirmed complete by user; R1 review pending); P09 PLANNED. I01–I09 remain unexecuted.

**Development target (2026-12-11 KST):** Use the normal lobby selection `Pet_01` for ongoing StateTree development and verification. The saved `DT_Pet.Pet_01` row selects `DA_Pet_AI_Pilot` and `/Game/AI/Pet/ST_PetCommand`. Apply StateTree to the remaining Pets through P09 after StateTree development is complete. See the [starter route readback](../QARework/Q06_Integration.md#attended-shipping-smoke-and-starter-identity) and the [P09 entry conditions](P09_Migration.md#required-context).

**Development verification (2026-12-11 KST):** UE 5.8.4 Development Editor built successfully. The strengthened `BornToEndure.Pet.P01.Lifecycle` and the existing `BornToEndure.Pet.P03.T03a.BTSTCoexistence` passed 2/2 in NullRHI (`20261211T115044105Z-ExplicitTests-241deb64`, 12 warnings from the Lifecycle failure-path checks). The retry preserves the initial freshness block (`20261211T114841996Z-ExplicitTests-258f5391`). Normal RHI `BTEFunctional` passed 24/24 with assertions and cleanup passed (`20261211T115132066Z-BTEFunctional-7b2e9f67`). See each run's `Saved/QA/Runs/<RunId>/Summary.json`. In the attended Editor session, read-only inspection found one live Pet in `PetTest` with its Controller Brain bound to `PetStateTreeAIComponent` and `ST_PetCommand`. The operator reported that Follow, Recall, Guard, and the Guard marker worked on the Pet_01 playthrough. Reissuing Guard at a second point did not move the Pet, and enemy skill targeting was not confirmed. The Pilot DA readback showed an 800 cm return start radius and a 250 cm arrival radius. The distance to the second Guard point and the command result were not captured. A stationary, non-attacking enemy for attended skill targeting is a follow-up candidate. The original P08 R1 review remains open.

**Guard reassignment follow-up (2026-12-11 KST):** In Normal RHI `BTEFeaturePetPIE` (`20261211T121557955Z-BTEFeaturePetPIE-e9496e55`), both new anchors were accepted. The Pet stayed idle at 525.1 cm and returned from 1,050.0 cm to 27.5 cm from the new anchor. Normal RHI `BTEFunctional` (`20261211T121713262Z-BTEFunctional-39c183ec`) passed 24/24, including traversal to 25.5 cm on the outside case. Both runs reported passed assertions and cleanup. The original check used an Editor console command. The current [PetTest Enemy tab](../../Reference/TestingAndDebugging.md#manual-enemy-target-in-pettest) spawns a 99,999 HP target and displays its hit count. In attended `Pet_01` PIE, the operator reported that the target was hit and did not move or attack. Live target health readback was 4,688.8 of 5,000. The subsequent collision correction applies `NoCollision` after combat activation while disabling attack overlaps before activation. On 2026-12-12 KST, a new PIE session from `MainLobby` verified that the corrected target had no controller, used `MOVE_None`, had attack overlap generation disabled, and returned `NoCollision` from the live attack component. The command removed the only target, PIE ended, and no content or map packages were dirty. The attended T/E input and health drop were recorded before this collision-only correction.

**Guard combat handoff (2026-12-12 KST):** Explicit Guard assignment switches to the new anchor on receipt and completes travel at the horizontal combat boundary. It evaluates eligible combat immediately on entry. The earlier center-arrival runs above are historical coverage. The Win64 Development Editor build succeeded. Normal RHI `BTEFeaturePetPIE` (`20261211T225134144Z-BTEFeaturePetPIE-bfe3211f`) passed 1/1. It observed a new Guard combat target at 797.2 cm and a hit at the same distance. Normal RHI `BTEFunctional` (`20261211T225339670Z-BTEFunctional-b1e64a4e`) passed 24/24 and repeated the handoff and hit at 798.7 cm. Both runs had no warnings or errors, and assertions and cleanup passed. Independent R2 source review passed. The user confirmed in attended `PetTest` PIE that the Pet moved as intended for the designated Guard locations. The Guard follow-up is complete.

**Manual Enemy target (2026-12-12 KST):** The `GameDebugActor` Enemy tab now spawns or removes one transient test target in manual Standalone `PetTest` PIE. The target starts at 99,999 HP, takes normal damage, and shows HP and applied-hit count. Win64 Development Editor built successfully. Native Regression `20261212T081322631Z-Regression-8d300465` passed 89/89, with warnings on 40 leaves and passed assertions and cleanup for all 24 Normal RHI Functional actors. `BornToEndure.Pet.P03.DamageLifecycle` verified target eligibility, aim sweep, damage, and removal. `FT_PetCommands_T07a_DirectAttackTactics` verified approach and basic-attack damage against the same target class. The run retains a retry link to the earlier build-freshness block. On 2026-12-12 KST, the operator reported normal operation of the Enemy-tab target and direct attack workflow in attended PetTest PIE.

**Attended starter play and commands (2026-12-12 KST):** The operator reported normal behavior for both real-lobby starters, four-Pet commands, command replacement during casting, and Pet removal followed by a fresh spawn. In a two-Pet session, the remaining Pet retained its tactic when the other Pet was removed. The Pet attacked the tested inside Guard target and did not attack the tested outside target. See [P09 progress](P09_Migration.md#progress-record) for the remaining integration checks.

**Basic Pet overlay (2026-12-12 KST):** The world overlay displays the Pet slot, tactic, Stop and Auto Skill settings, order target, and committed execution phase. Pending orders and resume candidates appear when present. Win64 Development Editor built successfully. T08g Automation `20261212T084027529Z-ExplicitTests-2a783e69` passed 1/1 with the same six warnings as the prior Regression. Normal RHI T08g Functional `20261212T084100349Z-ExplicitTests-6b8babdc` passed 1/1 with clean assertions and cleanup. See the [manual viewport checks](../../Reference/TestingAndDebugging.md#basic-pet-overlay-in-pettest) for the pending overlay readability and input checks.

## Authority and routing

- Project-root `AGENTS.md` controls approvals, scope, safety, testing, reporting and documentation. This package is a plan, not permission to edit. It does not create another approval process.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md) remains the authoritative approved R01–R13 / D01–D08 policy and F01–F05 extension-contract source. It is included in the project documentation at the linked path; retain its authoritative approved policy and extension contracts.
- [Architecture.md](Architecture.md) preserves the overall design, baseline observations, ownership and common contracts.
- [Validation.md](Validation.md) preserves common build/test conventions; [IntegrationAndTraceability.md](IntegrationAndTraceability.md) preserves all traceability, integration and legacy retirement criteria.
- The phase files preserve exact source requirements, Proposed implementation details, scenarios, acceptance criteria, rollback and records. Their navigation headers identify prior phase outputs. The live source and assets establish implementation facts, not a license to change approved behavior. If a relevant plan/implementation conflict affects approved behavior or scope, follow AGENTS.md.
- Select the requested phase; read its Required Context before preparing the change plan. Read only relevant prior phase sections and relevant architecture/guide/traceability sections. Recheck HEAD, worktree, applicable instructions and actual contracts. Treat completed phases as evidence unless the user requests review or fixes. Update approved documentation and phase evidence as applicable; keep this index status consistent with verified Progress Records.

## Phase Context Loading

- Read the active phase document in full.
- Read only the relevant architecture and validation sections required by that phase.
- For predecessor phases, read Output Contracts and relevant Progress Records first.
- Read full predecessor documents only when required to resolve dependencies, inconsistencies or risks.
- Verify current source and asset state instead of relying solely on historical implementation records.
- Do not reload unrelated completed or future phases.

## Phase map

| Phase | Exact entry file | Snapshot status | Prior phase context (see each file for scope) |
|---|---|---|---|
| P00 | [P00_Baseline.md](P00_Baseline.md) | COMPLETE | None |
| P01 | [P01_CommandPolicy.md](P01_CommandPolicy.md) | COMPLETE | [P00_Baseline.md](P00_Baseline.md) |
| P02 | [P02_CommandDispatch.md](P02_CommandDispatch.md) | COMPLETE | [P01_CommandPolicy.md](P01_CommandPolicy.md), [P00_Baseline.md](P00_Baseline.md) |
| P03 | [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md) | COMPLETE | [P02_CommandDispatch.md](P02_CommandDispatch.md), [P01_CommandPolicy.md](P01_CommandPolicy.md), [P00_Baseline.md](P00_Baseline.md) |
| P04 | [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md) | COMPLETE | [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md), [P00_Baseline.md](P00_Baseline.md), [P02_CommandDispatch.md](P02_CommandDispatch.md), [P01_CommandPolicy.md](P01_CommandPolicy.md) |
| P05 | [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md) | COMPLETE | [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md), [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md), [P02_CommandDispatch.md](P02_CommandDispatch.md), [P01_CommandPolicy.md](P01_CommandPolicy.md), [P00_Baseline.md](P00_Baseline.md) |
| P06 | [P06_ActiveSkill.md](P06_ActiveSkill.md) | COMPLETE | [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md), [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md), [P02_CommandDispatch.md](P02_CommandDispatch.md), [P01_CommandPolicy.md](P01_CommandPolicy.md), [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md), [P00_Baseline.md](P00_Baseline.md) |
| P07 | [P07_DirectCommands.md](P07_DirectCommands.md) | COMPLETE (R2 CLEARED) | [P02_CommandDispatch.md](P02_CommandDispatch.md), [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md), [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md), [P06_ActiveSkill.md](P06_ActiveSkill.md), [P01_CommandPolicy.md](P01_CommandPolicy.md), [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md) |
| P08 | [P08_InputAndImGui.md](P08_InputAndImGui.md) | IMPL & PIE VERIFIED (R1 PENDING) | [P00_Baseline.md](P00_Baseline.md), [P02_CommandDispatch.md](P02_CommandDispatch.md), [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md), [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md), [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md), [P06_ActiveSkill.md](P06_ActiveSkill.md), [P07_DirectCommands.md](P07_DirectCommands.md), [P01_CommandPolicy.md](P01_CommandPolicy.md) |
| P09 | [P09_Migration.md](P09_Migration.md) | DA MIGRATION SAVED · INTEGRATION OPEN | [P00_Baseline.md](P00_Baseline.md), [P01_CommandPolicy.md](P01_CommandPolicy.md), [P02_CommandDispatch.md](P02_CommandDispatch.md), [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md), [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md), [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md), [P06_ActiveSkill.md](P06_ActiveSkill.md), [P07_DirectCommands.md](P07_DirectCommands.md), [P08_InputAndImGui.md](P08_InputAndImGui.md) |

## Risk-based review gates

Apply the review policy in `Docs/AgentInstructions/Testing.md`. The following are planned gates, not completed reviews. Earlier phase completion records are preserved; inspect predecessor evidence only as needed for the active task.

| Phase | Review level | Focus and required evidence | Gate |
|---|---|---|---|
| P07 | R2 | Direct commands, generation/authority, reservation/cleanup, P05/P06 compatibility; review actual diff, affected tests and evidence | Before dependent P08 implementation |
| P08 | R1; R2 if shared execution or cross-module/lifetime contracts change | Input focus and HUD lifecycle, PetTest access, native QA isolation and cleanup, actual diff and T08 evidence | Review with P09 R3 after P09 development and evidence collection, per the approved P09 plan |
| P09 | R3 | End-to-end I01–I09, DA rollout/rollback, legacy references, Shipping/Cook isolation and outstanding evidence | Before final closure or legacy removal authorization |

## Completion and handoff

Use each phase's original Acceptance Criteria, test table and Progress Record. Report executed checks and pending/failed checks accurately. Do not assume a test ID or a passing build is runtime proof. P09 and final acceptance require the current I01–I09 evidence, verified StateTree restoration and performance baseline, and candidate Shipping/Cook isolation and runtime evidence. No legacy deletion without the original reference audit and separate approval.

[QUICKSTART.md](QUICKSTART.md) provides example user commands. [TRANSLATION_AUDIT.md](TRANSLATION_AUDIT.md) records the migration mapping and limitations; it is not an execution prerequisite.
