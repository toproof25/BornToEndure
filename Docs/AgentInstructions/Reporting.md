# BornToEndure — Change plans and completion reports

Apply before drafting approval plans, completion/work reports or test reports. Root response style and evidence rules remain active; apply documentation and verification instructions where relevant.

## Change Plan — approval scope
- Lead with goal/user decision. By feature, behavior or stage, explain current behavior/problem, proposed change, why/how and expected player/operator observation.
- Nontrivial changes: relevant entry conditions, order, data, responsibilities, ownership/lifetime, state transitions, events, integration, material failures/regressions. Explain end-to-end flow once; use identifiers to clarify decisions/contracts.
- Per work unit specify operation, target and method
  (existing code edit, new source, test authoring,
  asset/map/settings work). For Editor work, identify
  the selected supported route: Unreal Editor UI,
  supported API, ue-mcp or direct Epic Unreal MCP.
  For MCP operations, specify the verified backend,
  relevant action or toolset/method, exact target and
  intended read/change. Disclose material capability
  limitations and required handoffs before approval.
- One concise scope table: every affected file/doc/asset with individually identifiable name, concrete purpose and add/edit/move/remove as applicable. Project-relative paths for ambiguity; exact Unreal paths for assets/maps. Group coupled files only with explicit names/purposes. Include affected config/module/BP/UMG/Docs.
- For Editor/MCP work, report the actual backend,
  material tool operations, observed results,
  unsupported operations, approved alternatives and
  handoff requirements. Distinguish connection,
  capability discovery, execution and verified success.
  Do not report an unavailable or unexecuted check as
  complete.
- Approval-relevant contracts: public/cross-component APIs/signatures, delegates, schemas, UObject ownership/lifetime, BP exposure, `BindWidget`. Exact types, params, returns, defaults, units/access where design/compatibility/verification depends on them. Short contract block if clearer. Omit routine private helpers/locals/accessors/logs unless approval-relevant/requested; never omit files/purposes.
- Include doc disclosures and applicable `검증 TODO`. Distinguish test authoring/execution; identify existing tests/fixtures, proposed changes, layer, scenario/target, method, expected result, Functional Test map/ImGui integration and diagnostics as applicable. Explain when new coverage/execution is unnecessary; relevant operations only.
- Give verification, material risks/open decisions and enough approval evidence. Scale depth (small fix: short explanation, one-row table, focused TODO). End with `[쉽게 말하면]`.

## Completion Report
- Lead with delivery: material before/after behavior/flow, decisions, player/operator impact and unfinished plans. Distinguish confirmed code/asset implementation, expected effects and observed execution.
- Concise actual-change table/list: every file/doc/asset edited by this agent, concrete purpose including grouped minor edits; actual contract changes. Include Living documentation policy and Multi-agent handoff disclosures.
- Report executed checks/outcomes by relevant type: static, UHT/UBT, BP compile, asset readback/save, Automation, Functional Test, PIE/game, manual. Update `검증 TODO`; report evidence per Testing policy and Status and evidence, including constraints and deferred checks. End with `[쉽게 말하면]`.

## Execution Plan handoff

- When requested, persist the current Change Plan
  as a concise, standalone English Execution Plan
  for implementation in a separate agent session.

- Store phased Execution Plans under the owning
  plan directory's `ExecutionPlans/` folder using
  `P{NN}_ChangePlan.md`.

- Preserve requirements, contracts, implementation
  decisions, exact change targets, dependencies,
  validation criteria, risks and approval status.

- Remove redundant exploration history, raw tool
  output and duplicated instructions. Reference
  canonical documents instead.

- Verify the Execution Plan against the original
  Change Plan for material omissions or changes.

- Execution Plan creation does not imply
  implementation approval.

- When resuming an approved Execution Plan,
  verify relevant current state and proceed without
  unnecessary rediscovery or replanning.

- Request renewed approval for material changes
  to the approved scope, contracts or approach.