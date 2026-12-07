# BornToEndure — Change plans and completion reports

Apply before drafting approval plans, completion/work reports or test reports. Root response style and evidence rules remain active; apply documentation and verification instructions where relevant.

## Change Plan — approval scope

- Lead with goal/user decision. By feature, behavior or stage, explain current behavior/problem, proposed change, why/how and expected player/operator observation.
- Nontrivial changes: relevant entry conditions, order, data, responsibilities, ownership/lifetime, state transitions, events, integration, material failures/regressions. Explain end-to-end flow once; use identifiers to clarify decisions/contracts.
- Per work unit specify operation, target and method (existing code edit, new source, test authoring, asset/map/settings work).
- For Editor work, identify the selected supported route: Unreal Editor UI, supported API, ue-mcp or direct Epic Unreal MCP.
- For MCP operations, specify the verified backend, relevant action or toolset/method, exact target and intended read/change.
- Disclose material capability limitations and required handoffs before approval.
- One concise scope table: every affected file/doc/asset with individually identifiable name, concrete purpose and add/edit/move/remove as applicable.
- Project-relative paths for ambiguity; exact Unreal paths for assets/maps. Group coupled files only with explicit names/purposes. Include affected config/module/BP/UMG/Docs.
- For Editor/MCP work, report the actual backend, material tool operations, observed results, unsupported operations, approved alternatives and handoff requirements. Distinguish connection, capability discovery, execution and verified success. Do not report an unavailable or unexecuted check as complete.
- Approval-relevant contracts: public/cross-component APIs/signatures, delegates, schemas, UObject ownership/lifetime, BP exposure, `BindWidget`.
- Exact types, params, returns, defaults, units/access where design/compatibility/verification depends on them.
- Short contract block if clearer. Omit routine private helpers/locals/accessors/logs unless approval-relevant/requested; never omit files/purposes.
- Include doc disclosures and applicable `검증 TODO`.
- Distinguish test authoring/execution; identify existing tests/fixtures, proposed changes, layer, scenario/target, method, expected result, Functional Test map/ImGui integration and diagnostics as applicable.
- Explain when new coverage/execution is unnecessary; relevant operations only.
- Give verification, material risks/open decisions and enough approval evidence. Scale depth (small fix: short explanation, one-row table, focused TODO). End with `[쉽게 말하면]`.

## Completion Report

- Lead with delivery: material before/after behavior/flow, decisions, player/operator impact and unfinished plans.
- Distinguish confirmed code/asset implementation, expected effects and observed execution.
- Concise actual-change table/list: every file/doc/asset edited by this agent, concrete purpose including grouped minor edits; actual contract changes. Include Living documentation policy and Multi-agent handoff disclosures.
- Report executed checks/outcomes by relevant type: static, UHT/UBT, BP compile, asset readback/save, Automation, Functional Test, PIE/game, manual.
- For QA runner or comparison reports, return the exact `runId`(s) (including `retryOf` / `firstFailure` linkage and `baselineId` when compared or promoted) plus `Summary.json`, `index.json`, and `Execution.log` paths, or explicit `null` with absent reason (`missingArtifactReasons`) for missing artifacts. Report incomplete/missing evidence, UI-limited sessions lacking `-ReportExportPath`, and manual checks separately from verified automated passes.
- Update `검증 TODO`; report evidence per Testing policy and Status and evidence, including constraints and deferred checks. End with `[쉽게 말하면]`.

## Execution Plan handoff

- Keep Change Plans concise and inline by default. Persist a standalone English Execution Plan when requested or justified by task complexity, context pressure or session handoff.
- Obtain approval for document creation unless already explicitly authorized. Store phased Execution Plans under the owning plan directory's `ExecutionPlans/` folder using `P{NN}_ChangePlan.md`.
- When persisting a plan, report only its path, key decisions, material risks and approval requirements. Do not duplicate the full plan in chat; retain the applicable Korean approval summary and verification TODO.
- Preserve requirements, contracts, implementation decisions, exact change targets, dependencies, validation criteria, risks and approval status. Include branch/base snapshot, relevant worktree changes and review gates when applicable.
- Remove redundant analysis, exploration history, raw tool output and duplicated instructions. Reference canonical documents instead.
- Verify completeness against the governing Phase Plan and any existing Change Plan or established implementation decisions. Do not repeat completed analysis unnecessarily.
- Execution Plan creation does not imply implementation approval. Preserve existing plans and approval records; never overwrite them without authorization.
- When resuming an approved Execution Plan, verify relevant current state and continue from recorded progress.
- Do not recreate the Change Plan or repeat completed work without a material reason.
- If already complete, report its recorded outcome and remaining checks instead of reimplementing it.
- Request renewed approval for material changes to approved scope, contracts or approach under AGENTS.md.
- Maintain actual approval, implementation and verification status separately throughout execution. On completion or handoff, record completed work, evidence, remaining tasks and limitations.
- Synchronize Execution Plan status with the owning Phase Plan and plan INDEX within the approved scope.
- Preserve historical decisions and approval evidence.
- Never invent an approval or mark pending checks as passed; distinguish recorded implementation completion from outstanding required or deferred checks.
