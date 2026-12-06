# Quick Start — Codex / Antigravity

Install this folder at `Docs/Plans/PetAIRework/` in the repository. Keep the existing project-root AGENTS.md, routed instruction files, canonical system documents, and `Docs/Guides/PetAIReworkPlanning.md`. This archive contains planning documents only. It does not replace those files. The original monolithic plan may be archived separately only after checking its external references and obtaining any required approval; do not automatically delete it.

Open the correct project/worktree. Start a new agent conversation for a phase when useful. Give the exact entry filename below. The phase header routes the agent to the required shared contracts and prior outputs. Existing AGENTS.md governs the approval plan; approve the actual scope before any edits. A request to execute a phase does not waive approval.

## Example commands

The current next phase is P05. Example:

```text
Proceed with Docs/Plans/PetAIRework/P05_CombatAndRoaming.md.
```

For a completed phase, use the review form rather than asking for a fresh implementation. For a planned phase, proceed only when its source prerequisites are satisfied. The same prompts work across Codex and Antigravity when the files and AGENTS.md are available.

| Phase | Command |
|---|---|
| P00 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P00_Baseline.md.` |
| P01 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P01_CommandPolicy.md.` |
| P02 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P02_CommandDispatch.md.` |
| P03 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P03_StateTreeExecutor.md.` |
| P04 | `Review the recorded implementation and evidence against Docs/Plans/PetAIRework/P04_MovementAndAnchor.md.` |
| P05 | `Proceed with Docs/Plans/PetAIRework/P05_CombatAndRoaming.md.` |
| P06 | `Proceed with Docs/Plans/PetAIRework/P06_ActiveSkill.md.` |
| P07 | `Proceed with Docs/Plans/PetAIRework/P07_DirectCommands.md.` |
| P08 | `Proceed with Docs/Plans/PetAIRework/P08_InputAndImGui.md.` |
| P09 | `Proceed with Docs/Plans/PetAIRework/P09_Migration.md.` |

To resume an interrupted phase:

```text
Resume Docs/Plans/PetAIRework/P05_CombatAndRoaming.md from its Progress Record. Check the current worktree and remaining verification before proposing any changes.
```

To perform the final review without editing:

```text
Review the implementation and evidence against Docs/Plans/PetAIRework/IntegrationAndTraceability.md. Report gaps without modifying files.
```

For phase transitions, retain the original prerequisites and acceptance criteria. Do not mark a phase complete solely because a model finished its response.
