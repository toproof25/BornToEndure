# Translation and Decomposition Audit

> Historical record of the original modular translation package, not the current project status or archive inventory. See [INDEX.md](INDEX.md) for current phase status and the repository documentation for current implementation. Original mapping and verification limitations are retained below.

This is a non-operative audit of document migration, not a new project policy or verification result. Source: `PetAIRework(6).md` (latest supplied revision). All source line numbers below are physical UTF-8 text lines after newline normalization, not generated display line numbers.

## Coverage

| Output file | Original lines (inclusive) |
|---|---:|
| `Architecture.md` | 1–165 |
| `Validation.md` | 166–180 |
| `P00_Baseline.md` | 181–230 |
| `P01_CommandPolicy.md` | 231–285 |
| `P02_CommandDispatch.md` | 286–353 |
| `P03_StateTreeExecutor.md` | 354–452 |
| `P04_MovementAndAnchor.md` | 453–537 |
| `P05_CombatAndRoaming.md` | 538–599 |
| `P06_ActiveSkill.md` | 600–657 |
| `P07_DirectCommands.md` | 658–715 |
| `P08_InputAndImGui.md` | 716–777 |
| `P09_Migration.md` | 778–834 |
| `IntegrationAndTraceability.md` | 835–962 |

Source SHA-256: `a1f20780780ba561b8dd366e5d662c0b636c9ccdb2a617e50d15b534423537fe`. Source file size: 146,264 bytes. Source lines: 962. Every source line was assigned exactly once to a translated source section; English-only source lines were retained, except link rebasing/heading navigation adjustments. The package adds INDEX, Required Context and Output Contracts headers, stable section anchors, Quick Start, and this audit. These are navigation/handoff aids; no gameplay behavior, implementation scope, acceptance criteria or approval authority was intentionally changed.

## Mechanical checks

- Full source-line coverage: PASS (962 of 962).
- Original per-line R/D/F/H/M/A/I/P/T identifiers: PASS (exact token occurrence check).
- Test table ID sequence: PASS (90 original and translated rows, including integration).
- Original table pipe counts: PASS for each row.
- Original backtick literals: PASS except the translated radius inequality `0 ≤ completion < return start ≤ activity`.
- Internal relative links and linked Output Contracts anchors: PASS (147 links checked before audit insertion).
- Phase dependency references: exact file names, all prior-phase references are acyclic.
- Korean prose: translated. Exact existing UI/log labels are preserved where needed for actual control or log matching (`Pet AI 시험`, `시험 실행`, `등록=1`).

## External repository dependencies

The archive deliberately does not recreate or change existing AGENTS.md, `Docs/Guides/PetAIReworkPlanning.md`, Source, Saved logs, or actual assets. Relative links to the planning guide, source files and logs were rebased by one directory for the new folder depth. Their current existence and contents cannot be verified from this supplied plan alone. The candidate build path in the source remains unchanged; confirm the actual local project path before execution.

## Preserved status and limitations

- P00–P04 COMPLETE; P05–P09 PLANNED; I01–I09 unexecuted. Historical failure logs, baseline and pending items were not converted to passes. Earlier phase descriptions of planned work remain historical; later Progress Records reflect subsequent observations.
- The source guide's approved policy and actual implementation are external; their exact current state was not independently checked. P03/P04 earlier planned statements and later completion records are retained rather than silently reconciled.
- This is a direct technical English translation with structural routing; mechanical coverage cannot prove perfect semantic equivalence. No independent second translator or live coding-agent execution was performed. The added output summaries are navigation aids; consult the full original-derived phase text and actual code for authoritative details.
- No project source code or assets were changed; no UBT, PIE, MCP or Automation checks were performed in this document migration. All prior execution claims are attributed to the source plan.
