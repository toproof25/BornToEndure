# BornToEndure — Unreal Editor automation

Apply to Editor/asset/UMG/MCP work. Apply Testing, C++ and documentation rules as relevant. Follow the generated ue-mcp guide in root AGENTS.md only when using ue-mcp.

## Editor automation — backend selection and authority

- Apply Workflow to every MCP mutation (actors, WBP, `.uasset`, `.umap`, asset paths, settings). The approved scope specifies exact paths/purposes and precise asset/actor changes. No unrelated content changes.
- Reserve MCP for live Editor state, Blueprint, asset, level and other Editor-specific operations. Use native CLI for ordinary unattended tests. For Editor operations use the configured backend:
  - Codex: prefer existing project-scoped ue-mcp.
  - Antigravity: use direct Epic Unreal MCP when ue-mcp is unavailable.

- Read `Docs/Reference/DevelopmentEnvironment.md` for the recorded environment and capability snapshot.
- Verify the active project/worktree, engine version, client access, Editor endpoint and required live toolsets before Editor operations. Recorded capabilities are not permanent guarantees.
- Select a backend that supports the required operation. Distinguish inspection, mutation, execution and verification capabilities. Never assume feature parity or identical tool schemas across backends.
- Use an approved supported alternative when a required operation is unavailable, or report the blocker for handoff. Never bypass approval, compatibility, capability or safety restrictions.
- Backend selection grants no new edit authority. Apply root renewal criteria.
- Do not start duplicate servers, change MCP configuration, edit `ue-mcp.yml`, enable plugins or modify Asset Manager settings without approval. Keep custom rules outside generated `ue-mcp:begin/end` blocks.

## Discovery and efficient calls

### Common rules

- Discover only required actions and schemas. Reuse verified signatures and unchanged target reads within the session. Recheck after reconnect, drift or uncertain execution.
- Verify installed-engine compatibility and live Toolset Registry capabilities. Never invent action names, input types, reflected properties or paths.
- Use explicit Unreal paths (`/Game/UI/WBP_HUD`), not disk paths, for asset operations. Confirm target existence, map/PIE state and exact scope first.
- No Python, filesystem or console bypass of missing functionality, incompatibility, approval or guards.
- Prefer validated bulk operations when actually supported. Inspect per-item errors and rollback availability. Never assume atomicity or rollback.
- Read back affected values once per compatible batch. Retain per-item errors, compile, persistence, required cold reads and rollback evidence. Use screenshots or full layout only for visual diagnosis. Prefer idempotence and stable names.
- Read state after timeout/disconnect before retrying; the operation may have completed.
- No overlapping same-asset/map mutations. Apply single-operator Editor/build coordination across both backends.

### ue-mcp

- Prefer `micro` context and follow the generated guide. Check `project(get_status)` first.
- Discover actions using the actual search/describe/call schema. Prefer dedicated ue-mcp tools for supported safe bulk edits, readback and rollback; use `epic_*` when better suited or filling supported gaps.
- Check enabled Toolset Registry capabilities against installed UE5.8. Do not assume UE5.9-only `epic_*` actions are available.
- Prefer validated single-call repeated edits: `widget(build_tree)`, `widget(bulk_set_properties)`, compatible `editor(batch)`; Flow only for approved repeatable workflows.
- Use supported `select`, `omit` and scoped filters. Preserve actual rollback records and verify changes through readback.

### Direct Epic Unreal MCP

- Use the configured direct Epic Unreal MCP server.
- Use `list_toolsets` to discover enabled Toolsets, `describe_toolset` to inspect relevant actions and parameters, and `call_tool` to invoke verified tools when the server exposes this discovery interface.
- Use exact Toolset identifiers and action names returned by discovery. Do not use ue-mcp-specific category/method names, workflow resources, projection options or rollback assumptions.
- Use the available Editor, Asset, Actor, Blueprint, Object, Logs and Automation Test tools only within their verified capabilities and approved scope.
- Treat BehaviorTree and StateTree tools as inspection-only unless live discovery explicitly confirms supported mutation operations.
- For unsupported graph/asset mutations, use an approved supported Unreal Editor API/UI workflow, provide precise manual steps, or report a blocker for handoff to the ue-mcp-capable agent.
- Use the approved native CLI runner for unattended Automation. Use coordinated Editor UI for saved-asset readback and attended input, viewport or manual ImGui checks. Verify live capabilities before using MCP for Editor inspection.
- Use native Unreal Automation or approved command-line verification when direct MCP execution is unavailable or unreliable. Apply Testing policy and the relevant native execution section in `Docs/Reference/TestingAndDebugging.md`.

## UMG / WBP authoring and validation

- Existing WBP: read tree, parent class and affected widget/slot properties before edit.
- Verify native `BindWidget`, optional and animation bindings.
- When using ue-mcp, use `widget(get_bind_widget_contract)` if supported. Otherwise use verified source and supported Editor inspection.
- Preserve exact C++-required names/types, designer bindings, events and behavior unless explicitly approved.
- New assets and subtrees: prefer validated supported creation/build actions with unique names and legal panel relationships. Existing tree: specified nodes only.
- With ue-mcp, prefer supported `widget(create)`, `widget(build_tree)`, `widget(bulk_set_properties)` and `widget(set_style)` as appropriate.
- With direct Epic Unreal MCP, discover supported equivalent operations before planning edits. If unavailable, follow the approved alternative workflow or handoff policy.
- Distinguish widget/slot properties (Canvas anchors/offsets/alignment; Box padding/size rules). Discover actual schemas and color/struct formats before writing; never guess hex parsing or reflected fields. Read back values.
- Gameplay state/validation in C++ or existing components; UMG presentation. Do not add polling, event logic or unnecessary BP bindings for cosmetic requests.
- Stop PIE before structural WBP edits/compile to avoid live re-instancing. Targeted `widget(get_runtime)` only in PIE when using ue-mcp; `includeLayout=true` only for geometry debugging. Use supported equivalent inspection for direct MCP.
- Verify tree order, names/types, slot/style values, native binding contract, compile errors and saved state. Distinguish Editor compile from visual/runtime/input/focus/usability; final gameplay/UX judgment is the user's.

## Levels, content assets and completion

- Actor placement: confirm map/world, existing actors and coordinate space; specify class, label, count, location (centimeters), rotation (Pitch/Yaw/Roll), scale and spacing.
- Stable test prefixes, bounded batches and readback counts/transforms. Never alter a production map for an isolated test request.
- Move/rename via supported Unreal asset tools, never raw `.uasset`/`.umap` filesystem operations.
- Check collisions/references/redirectors; no unapproved overwrite/delete. Confirm checkpoint/source-control protection and unsaved-change coverage; never assume.
- No Editor restart, plugin toggle, source/build-setting edit, PIE or costly UBT rebuild outside approved plan.
- New reflected C++ declarations may require a full Editor restart; Live Coding may not update UHT metadata.
- Full build requires stopped Editor.
- For changed assets record exact Unreal paths, selected backend, actual tool operations, verified changes, readback, compile, persistence, failures and pending PIE/visual checks.
- Follow Testing policy (complex setup exception; group pending manual checks by behavior, retain each material check; simple BP/DA/DT structural/readback). Never invent token savings, timing or tests.
