# BornToEndure — Change plans and completion reports

Apply before drafting approval plans, completion/work reports or test reports. Root response style and evidence rules remain active; apply documentation and verification instructions where relevant.

## Change Plan — approval scope
- Lead with goal/user decision. By feature, behavior or stage, explain current behavior/problem, proposed change, why/how and expected player/operator observation.
- Nontrivial changes: relevant entry conditions, order, data, responsibilities, ownership/lifetime, state transitions, events, integration, material failures/regressions. Explain end-to-end flow once; use identifiers to clarify decisions/contracts.
- Per work unit specify operation, target, method (existing code edit, new source, test authoring, asset/map/settings work). Editor: UI, supported API or ue-mcp; each ue-mcp action: verified category/method, exact target, intended read/change.
- One concise scope table: every affected file/doc/asset with individually identifiable name, concrete purpose and add/edit/move/remove as applicable. Project-relative paths for ambiguity; exact Unreal paths for assets/maps. Group coupled files only with explicit names/purposes. Include affected config/module/BP/UMG/Docs.
- Approval-relevant contracts: public/cross-component APIs/signatures, delegates, schemas, UObject ownership/lifetime, BP exposure, `BindWidget`. Exact types, params, returns, defaults, units/access where design/compatibility/verification depends on them. Short contract block if clearer. Omit routine private helpers/locals/accessors/logs unless approval-relevant/requested; never omit files/purposes.
- Include doc disclosures and applicable `검증 TODO`. Distinguish test authoring/execution; identify existing tests/fixtures, proposed changes, layer, scenario/target, method, expected result, Functional Test map/ImGui integration and diagnostics as applicable. Explain when new coverage/execution is unnecessary; relevant operations only.
- Give verification, material risks/open decisions and enough approval evidence. Scale depth (small fix: short explanation, one-row table, focused TODO). End with `[쉽게 말하면]`.

## Completion Report
- Lead with delivery: material before/after behavior/flow, decisions, player/operator impact and unfinished plans. Distinguish confirmed code/asset implementation, expected effects and observed execution.
- Concise actual-change table/list: every file/doc/asset edited by this agent, concrete purpose including grouped minor edits; actual contract changes. Include Living documentation policy and Multi-agent handoff disclosures.
- Report executed checks/outcomes by relevant type: static, UHT/UBT, BP compile, asset readback/save, Automation, Functional Test, PIE/game, manual. Update `검증 TODO`; report evidence per Testing policy and Status and evidence, including constraints and deferred checks. End with `[쉽게 말하면]`.
