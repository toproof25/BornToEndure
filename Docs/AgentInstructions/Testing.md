# BornToEndure — Testing and verification

Apply within the root AGENTS.md routing scope; approval, safety, collaboration and evidence rules remain active. For test authoring/infrastructure or Functional Test work, also apply `Docs/AgentInstructions/TestDevelopment.md`.

## Testing policy — mandatory, proportionate

### Strategy and organization

- Read relevant sections of `Docs/Reference/TestingAndDebugging.md` and affected system documentation. Inspect relevant tests, fixtures, maps, ImGui, runners and logs as needed.
- Select the lowest reliable test layer:
  - Logic Automation: calculations, policies, data and state.
  - Isolated-world integration Automation: object, delegate, async, pooling and lifecycle contracts.
  - `AFunctionalTest`: representative gameplay world (AI, navigation, movement, collision, combat, integration).
- Reuse coverage/fixtures; add regression tests for material changes/defects where feasible. Do not duplicate checks or run the full suite by default; explain material omissions.

### Verification TODO and Editor exceptions

- Every task requiring verification: short actionable Korean Markdown `검증 TODO` in plan; update in report.
- One action/observable check per `- [ ]`, prerequisites first when relevant; separate agent from user/manual checks.
- Use exact known tests, commands, asset/map paths, ImGui controls and concrete pass conditions; never invent. Reasoning outside checklist; scale to task.
- `[x]` only for completed actions/verified conditions. Runs may fail: state outcome; leave unmet/blocked/pending checks unchecked and state blockers.
- **Complex Editor setup exception:** For complex map/level placement or installation/setup, no dedicated test/PIE scenario merely for setup verification unless explicitly requested and approved. Perform applicable lightweight approved readback, persistence and structural checks.
  - Manual TODOs: exact targets, setup/actions, expected observations; runtime/visual pending.
  - This exception does not waive required gameplay-logic tests, existing relevant approved-scope regressions or actual Functional Test ImGui requirements.
- Simple BP/DA/DT creation/edit: appropriate approved Editor checks (values, types, references, rows/schema, bindings, compile/save as applicable); no forced new Functional Test or runtime inference from readback/compile. Follow Editor automation/coordination.

### Test logging and evidence

- Reuse Unreal logs/Automation reports/categories; follow UE_LOG.
- Stable suite/scenario IDs across ImGui/reports/logs; run ID/correlation when needed.
- Record start/end, meaningful stages, assertions, expected/actual values, failure/timeout/cancel/cleanup reasons, outcome, duration as applicable. No per-frame spam, redundant logs or unfiltered dumps.
- Run approved relevant tests when feasible in least expensive reliable environment.
- Report actual passed, failed, skipped, timed-out, aborted, blocked and not-run states, test IDs, actual log/report paths and actionable search IDs/categories/filters where available, constraints and deferred checks.
- Never invent reports or infer runtime from static/build/compile. Respect approval/coordination; user-only checks pending.
- Diagnose build and test failures before retrying.
- Revalidate failed and affected checks first, then complete the required verification and regression scope.
- Retain full logs on disk and inspect relevant diagnostics rather than repeatedly loading full logs.

### MCP and native test execution

- Select the least expensive reliable execution route: native Unreal Automation, approved command-line execution, the existing shared test runner or the available MCP backend.
- For MCP execution, apply EditorAutomation.md. Discover relevant test tools and verify their schemas before execution.
- With direct Epic Unreal MCP, use available AutomationTestToolset operations for discovery, exact test selection, execution, status and results.
- With ue-mcp, use verified supported test operations. If a reflective call or MCP execution path is unreliable, do not blindly repeat it. Use an approved native Unreal Automation route instead.
- Verify required maps, assets, fixtures, PIE state, readiness, test filters and cleanup conditions. Separate incompatible test environments or execution modes when necessary.
- Connection, discovery, schema availability and accepted execution requests are not passing results. Zero matching tests, incomplete execution, timeout, assertion failure or failed cleanup must not be reported as a pass.
- Record the actual execution backend, exact test IDs or filters, discovered/executed counts, observed outcomes, relevant logs and limitations.
- Do not substitute a lower-level test for a required Functional/PIE check or omit required ImGui integration merely because an MCP backend lacks the necessary capability.
- Treat asset-authoring tests such as `SetupAssets` as mutation operations, not routine regressions. Execute them only when required and approved. Exclude them from ordinary regression filters.

### QA infrastructure verification

- When shared QA contracts change, run the relevant QA Foundation tests and affected system regressions.
- When Functional Test integration changes, verify scenario discovery, execution identity, actual assertions, final diagnostics and cleanup.
- When dashboard or orchestration behavior changes, verify affected individual and batch controls, filtering, result retention, cancellation and reset.
- Distinguish contract Automation tests, engine builds, runtime Functional Tests and actual ImGui interaction or visual verification.
- Mock compilation and renderer-call simulation do not establish Unreal Engine, PIE, input or visual compatibility.

### Risk-based review

- Assign a review level during nontrivial phased planning, based on downstream contracts, ownership/lifetime, async/reentrancy, architecture, performance and the cost of late defects.
- Record the reason, review focus, required evidence and gate in the plan; scale review to risk, not to phase count.
- R0 — self-review: routine low-risk changes; implement, inspect diff and verify within the same task.
- R1 — conditional independent review: escalate on material deviation, unresolved test failures, repeated same-root-cause failures or uncertain contracts.
- R2 — independent review before dependent implementation: critical shared contracts, execution authority, lifecycle or high-risk integration. Review actual changes, relevant tests and evidence; green tests alone do not waive the gate.
- R3 — integrated review: cross-system milestones, migration or release-critical integration; review end-to-end contracts and required integration evidence before closure.
- Use an independent reviewer or separate review session when required and available.
- If unavailable, report the outstanding gate; do not claim it passed.
- Review is read-only unless a fix is separately authorized. Do not rerun unrelated tests or redo implementation planning without an evidence gap.
- Do not retroactively label completed phases reviewed. Preserve historical results; address only material predecessor risks required for the next approved task.
