# BornToEndure — Unreal Editor automation

Apply to Editor/asset/UMG/MCP work. Follow the generated ue-mcp guide in root `AGENTS.md` when using ue-mcp. Apply Testing, C++ and documentation rules as relevant.

## Editor automation — ue-mcp / Epic Native Tools
- Apply Workflow to every MCP mutation (actors, WBP, `.uasset`, `.umap`, asset paths, settings); Change Plan gives exact paths/purposes and precise asset/actor changes. No unrelated content changes.
- Use existing project-scoped ue-mcp from either agent; verify client access, project/worktree and Editor endpoint before mutation. Epic Native Tools via `epic_*`; no duplicate Epic HTTP MCP server start/setup, `ue-mcp.yml` edits or plugin enabling without approval. Keep custom rules outside generated `ue-mcp:begin/end` block.

### Discovery and efficient calls
- Prefer `micro` context; follow generated guide. Search/describe task-relevant actions/schemas only; no full tool catalog/project/reflection/log dumps. Reuse verified signatures within task.
- Check live enabled Toolset Registry for UE5.8 compatibility (UE5.9-only `epic_*` actions unavailable). Prefer dedicated ue-mcp for supported safe bulk edits/readback/rollback; `epic_*` for better fit/gaps. Never invent action names, input types, reflected properties or paths.
- Explicit Unreal paths (`/Game/UI/WBP_HUD`), not disk paths. Confirm target exists, map/PIE state and exact scope first. No Python/filesystem/console bypass of missing functionality, incompatibility, approval or guards.
- Prefer validated single-call repeated edits: `widget(build_tree)`, `widget(bulk_set_properties)`, compatible `editor(batch)`; Flow only for approved repeatable workflows. Batch to reduce compile/save; inspect per-item errors/rollback. No overlapping same-asset/map mutations.
- Small results via `select`, `omit`, scoped filters/reads; retain errors, compile, persistence, rollback. Screenshots/full layout only for meaningful visual diagnosis. Prefer idempotence/stable names. **Read state after timeout/disconnect before retrying**; edit may have completed.

### UMG / WBP authoring and validation
- Existing WBP: read tree, parent class, affected widget/slot properties before edit; use `widget(get_bind_widget_contract)` for native `BindWidget`, optional and animation bindings. Preserve exact C++-required names/types, designer bindings, events/behavior unless explicitly approved.
- New asset: `widget(create)`; prefer one validated `widget(build_tree)` for new subtree, unique names/legal panel relationships. Existing tree: specified nodes only. Repeated properties: `widget(bulk_set_properties)`; structured brushes/fonts/styles: `widget(set_style)`.
- Distinguish widget/slot properties (Canvas anchors/offsets/alignment; Box padding/size rules). Discover actual schemas/color/struct formats before writing; never guess hex parsing/reflected fields. Read back values.
- Gameplay state/validation in C++ or existing components; UMG presentation. Do not add polling, event logic or unnecessary BP bindings for cosmetic requests. **Stop PIE before structural WBP edits/compile** to avoid live re-instancing. Targeted `widget(get_runtime)` only in PIE; `includeLayout=true` only for geometry debugging.
- Verify tree order, names/types, slot/style values, native binding contract, compile errors and saved state. Distinguish Editor compile from visual/runtime/input/focus/usability; final gameplay/UX judgment is user's.

### Levels, content assets and completion
- Actor placement: confirm map/world, existing actors, coordinate space; specify class, label, count, location (centimeters), rotation (Pitch/Yaw/Roll), scale, spacing. Stable test prefixes, bounded batches, readback counts/transforms; never alter a production map for an isolated test request.
- Move/rename via Unreal asset tools, never raw `.uasset`/`.umap` filesystem ops. Check collisions/references/redirectors; no unapproved overwrite/delete. Confirm checkpoint/source-control protection and unsaved-change coverage; never assume.
- No Editor restart, plugin toggle, source/build-setting edit, PIE or costly UBT rebuild outside approved plan. New reflected C++ declarations may require a full Editor restart; Live Coding may not update UHT metadata. Full build requires stopped Editor.
- Completion Report: exact Unreal paths, verified changes, readback, compile, persistence, failures, pending PIE/visual checks. Follow Testing policy (complex setup exception; group manual TODOs by behavior, retain each material check; simple BP/DA/DT structural/readback). Never invent token savings, timing or tests.
