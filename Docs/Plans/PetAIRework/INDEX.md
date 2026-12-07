# Pet AI Rework — Execution Index

Baseline: 2026-12-06 KST · `main@b5341ca`. Status snapshot: P00–P07 COMPLETE; P08–P09 PLANNED. P07 completion evidence and R2 review clearance (`PASS WITH MINOR NOTES`) are dated 2026-12-07 KST (manual Editor PIE `Alt+Q` ImGui handoff pending). The next phase is **P08**, not a rerun of P07. Production Pets still use their existing Behavior Trees; Pilot uses `/Game/AI/Pet/ST_PetCommand` (with P06 `Casting`, P07 `Interacting`, and P05 combat/roaming leaves). I01–I09 remain unexecuted.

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
| P08 | [P08_InputAndImGui.md](P08_InputAndImGui.md) | PLANNED | [P00_Baseline.md](P00_Baseline.md), [P02_CommandDispatch.md](P02_CommandDispatch.md), [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md), [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md), [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md), [P06_ActiveSkill.md](P06_ActiveSkill.md), [P07_DirectCommands.md](P07_DirectCommands.md), [P01_CommandPolicy.md](P01_CommandPolicy.md) |
| P09 | [P09_Migration.md](P09_Migration.md) | PLANNED | [P00_Baseline.md](P00_Baseline.md), [P01_CommandPolicy.md](P01_CommandPolicy.md), [P02_CommandDispatch.md](P02_CommandDispatch.md), [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md), [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md), [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md), [P06_ActiveSkill.md](P06_ActiveSkill.md), [P07_DirectCommands.md](P07_DirectCommands.md), [P08_InputAndImGui.md](P08_InputAndImGui.md) |

## Risk-based review gates

Apply the review policy in `Docs/AgentInstructions/Testing.md`. The following are planned gates, not completed reviews. Earlier phase completion records are preserved; inspect predecessor evidence only as needed for the active task.

| Phase | Review level | Focus and required evidence | Gate |
|---|---|---|---|
| P07 | R2 | Direct commands, generation/authority, reservation/cleanup, P05/P06 compatibility; review actual diff, affected tests and evidence | Before dependent P08 implementation |
| P08 | R1; R2 if shared execution or cross-module/lifetime contracts change | Input focus and HUD lifecycle, PetTest access, GameQA reuse, isolation/cleanup; review actual diff and T08 evidence if triggered | Resolve triggered gate before P09 |
| P09 | R3 | End-to-end I01–I09, DA rollout/rollback, legacy references, Shipping/Cook isolation and outstanding evidence | Before final closure or legacy removal authorization |

## Completion and handoff

Use each phase's original Acceptance Criteria, test table and Progress Record. Report executed checks and pending/failed checks accurately. Do not assume a test ID or a passing build is runtime proof. P09 and final acceptance require the original I01–I09 evidence, migration and Shipping/Cook isolation. No legacy deletion without the original reference audit and separate approval.

[QUICKSTART.md](QUICKSTART.md) provides example user commands. [TRANSLATION_AUDIT.md](TRANSLATION_AUDIT.md) records the migration mapping and limitations; it is not an execution prerequisite.
