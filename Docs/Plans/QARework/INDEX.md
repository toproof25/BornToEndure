# Native QA migration

**Decision requested.** Adopt the native Test Automation window and command-line Automation Controller as the two clients of one set of tests. Use saved-map, individually named Functional Test actors for representative Pet scenarios. Keep ImGui for hands-on gameplay debugging. Approve implementation one phase at a time. Q00 is complete against the current project baseline.

## Entry and authority

**Current map baseline (2026-12-07).** The user confirms that every test currently placed in `/Game/Tests/PetAI/L_PetCommands` runs as intended in their existing workflow. Preserve that behavior throughout migration. The launch route and RHI were unspecified. Q01 qualifies the proposed native entry points; change world selection only if a required route demonstrates a gap.

Planning snapshot: Windows, VS 2022 Community installation, UE 5.8.4 CL 58902052, project worktree D:\UnrealEngineProject\BornToEndure, branch feat/pet-ai-system at dc4c709a9c15785fe05645b19ce585d320d2a6b5. P07 code, StateTree, map, tests and documents include local changes. The Pet AI index records P07 complete with R2 cleared and P08/P09 planned. On 2026-12-07 KST the user approved the current project state as the QARework baseline. Later Pet AI additions can enter a subsequent manifest revision when delivered. Each future phase needs its own approved targets, test/build access and generated-output permissions. Preserve concurrent edits and historical records.

Read the [task](../BornToEndure_QA_Astra_Optimized_Prompt.md), [architecture and source evidence](Architecture.md), [execution and evidence contract](Validation.md) and the active row below. Follow root routing. Phase records use project-relative paths. Each phase owns its progress record and updates this index after approved work. Read only the listed predecessor contracts and linked evidence. R2/R3 review actual changes and execution evidence in a separate review before dependent work. An unavailable reviewer leaves the gate open.

| Phase and entry | Required predecessor | Output consumed downstream | Gate |
|---|---|---|---|
| [Q00 — Freeze coverage](Q00_Baseline.md) | Approved current baseline | Frozen inventory of matched tests, fixtures and obligations | Complete; R1 closed |
| [Q01 — Qualify native world selection](Q01_NativeWorld.md) | Q00 | Named actor execution, readiness and lifecycle proof alongside existing routes | 18/18 native CLI parity green in both RHIs; 26/26 wrappers/guards/regressions green; Stop logs recorded with UI confirm & Run 25 EnsureFailed disposition open; R2 pending |
| [Q02 — Select and run profiles](Q02_Execution.md) | Q01 | Safe native groups, exact expected leaves, isolated launches and original evidence | R2 |
| [Q03 — Interpret and compare evidence](Q03_Evidence.md) | Q02 | Validated run summaries, discovery, comparisons and immutable baselines | R2 |
| [Q04 — Prove parity](Q04_Parity.md) | Q03 | Per-case equivalence, negative paths, manual controls and signed cutover scope | R3 |
| [Q05 — Retire the dashboard](Q05_Cutover.md) | Q04 and explicit policy/retirement approval | One maintained execution path, synchronized instructions and clean test worlds | R2 |
| [Q06 — Reuse and release isolation](Q06_Integration.md) | Q05 | Attack/damage reuse, full eligible regression and Shipping/cook evidence | R3 |

**Plan validation.** The dependency chain preserves both legacy entry points until parity. Q04 uses the new CLI and reporting contracts before their results can authorize removal. Q05 migrates the instruction and implementation together. Q06 consumes the post-cutover manifests. Conditions still requiring execution are the named gates in each phase. The Q00 inventory is frozen for the current project baseline. Later implementation stages and migration runs remain pending.

Delivery checks on 2026-12-07: inspected the seven phase documents for entry conditions, outputs, target scope, review/rollback and verification. Resolved the relative Markdown links across all ten documents and checked LF endings and trailing whitespace. Compared the inventory seed to targeted source declarations and retained actor paths. This planning check did not cover runtime verification, live Blueprint/level readback, full regression, Shipping/cook or independent implementation review. See the Q00 record above for the later Editor readback and discovery.
