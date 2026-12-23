# Quick Start — Codex / Antigravity

Install this folder at `Docs/Plans/PetAIRework/` in the repository. Keep the existing project-root AGENTS.md, routed instruction files, canonical system documents, and `Docs/Guides/PetAIReworkPlanning.md`. This plan directory contains planning documents only. Its instructions do not replace the project-root rules or canonical system documents. The original monolithic plan may be archived separately only after checking its external references and obtaining any required approval; do not automatically delete it.

Open the correct project/worktree. Start a new agent conversation for a phase when useful. Give the exact entry filename below. The phase header routes the agent to the required shared contracts and prior outputs. Existing AGENTS.md governs the approval plan; approve the actual scope before any edits. A request to execute a phase does not waive approval.

## Example commands

Check [INDEX.md](INDEX.md) for the active phase and current recorded status. At the 2026-12-07 snapshot, the next phase is P07. Example:

```text
Proceed with Docs/Plans/PetAIRework/P07_DirectCommands.md.
```

For a completed phase, use the review form rather than asking for a fresh implementation. For a planned phase, proceed only when its source prerequisites are satisfied. The same prompts work across Codex and Antigravity when the files and AGENTS.md are available.

| Phase | Command |
|---|---|
| P00 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P00_Baseline.md.` |
| P01 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P01_CommandPolicy.md.` |
| P02 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P02_CommandDispatch.md.` |
| P03 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P03_StateTreeExecutor.md.` |
| P04 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P04_MovementAndAnchor.md.` |
| P05 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P05_CombatAndRoaming.md.` |
| P06 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P06_ActiveSkill.md.` |
| P07 | `Proceed with Docs/Plans/PetAIRework/P07_DirectCommands.md.` |
| P08 | `Proceed with Docs/Plans/PetAIRework/P08_InputAndImGui.md.` |
| P09 | `Proceed with Docs/Plans/PetAIRework/P09_Migration.md.` |

To resume an interrupted phase:

```text
Resume the approved Execution Plan for the active phase from its recorded progress. Check the current worktree and remaining verification; do not recreate the plan or repeat completed work without a material reason.
```

To perform the final review without editing:

```text
Review the implementation and evidence against Docs/Plans/PetAIRework/IntegrationAndTraceability.md. Report gaps without modifying files.
```

For phase transitions, retain the original prerequisites and acceptance criteria. Do not mark a phase complete solely because a model finished its response.

When an Execution Plan already exists, use its exact path and approval status. To approve a pending plan, explicitly approve that document and scope; to review a completed phase, use the review form. Do not treat approval of document creation as implementation approval. Follow `Docs/AgentInstructions/Reporting.md`.
