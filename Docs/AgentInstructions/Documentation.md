# BornToEndure — Living documentation

Apply to system-related tasks and living-documentation work, including read-only analysis, impact assessment, plans, synchronization and completion checks. These are agent instructions, not canonical implementation facts.

## Project and discovery — canonical document and source hints

- Canonical document locations:
  - `Docs/Systems/`: `GameFlowAndSession.md`, `PlayerAndProgression.md`, `PetLifecycleAndProgression.md`, `PetAIAndCommands.md`, `CombatWeaponsAndSkills.md`, `EnemiesAndStatusEffects.md`, `PoolingAndEffects.md`, `UserInterface.md`.
  - `Docs/Reference/`: `DelegateIndex.md` (exhaustive), `Docs/Reference/DataAndAssetContracts.md`, `TestingAndDebugging.md`, `DevelopmentEnvironment.md`.
  - `Docs/Guides/` and `Docs/Plans/`: historical or authoring references and active implementation plans as indexed in `Docs/INDEX.md`. Source and assets establish implementation facts; approved plans and user decisions govern intended behavior and scope. Resolve material conflicts instead of silently replacing requirements.
- Source layout hints (verify against branch/docs): `Core/`, `UI/`, `Character/Player/`, `Component/`, `PlayerState/`, `Character/Pet/`, `AI/Pet/`, `Combat/`, `Character/Enemy/`, `Subsystem/`, `Data/`, `Tests/`; Editor test module `Source/BornToEndurePetAITests/`.
- Shared QA presentation and diagnostic contracts currently reside in `Source/BornToEndurePetAITests/QA/`. See `Docs/Reference/TestingAndDebugging.md` for the current architecture and extension boundaries.

## Living documentation policy (mandatory)

- Relevant approval plans: list actual docs read (paths/relevance: `참조 문서`); planned creates/updates (exact behavior, contract, link or delegate entry: `문서 갱신 계획`). If relevant docs are absent, state creation need and source-analysis scope; if no update, explain why.
- Synchronize affected English docs **within the same approved task** for changed documented structure, logic, responsibilities, public APIs, data flow, states/transitions, ownership/lifecycle, dependencies, delegate contracts, meaningful test coverage/infrastructure, logging contracts or validation procedures.
- Check downstream docs, shared indexes/references listed under Project and discovery, relative links/anchors and delegate entries. Never leave stale behavior or defer synchronization.
- Include doc writes in approved scope; renew approval for unexpected scope changes. Coordinate shared doc ownership (index, architecture, delegate inventory, etc.); never overwrite concurrent edits.
- Document meaningful behavior, responsibilities, flows and contracts, not every function/variable or duplicated code.
- Trivial logs/comments/formatting need no update unless referenced symbols/paths change.
- **Exception:** exhaustive exact delegate inventory in `Docs/Reference/DelegateIndex.md` and each owning system's canonical `## 5. Delegates and Events`: signatures, purposes, emission, binding/unbinding and lifecycle.
- Completion Report: actual docs consulted/updated, substantive changes, code/doc consistency, no-update reasons and outstanding issues. Required synchronization incomplete → overall task incomplete; state blocker.
- Maintain `Docs/Reference/DevelopmentEnvironment.md` for verified engine/tool versions, MCP backends, endpoints, relevant plugins/settings, capability limitations and environment-specific blockers.
- Maintain test execution procedures and evidence conventions in `Docs/Reference/TestingAndDebugging.md`.
- Distinguish configured, discovered, executed and verified capabilities. Record verification dates and unresolved limitations. Do not treat environment snapshots as permanent capability guarantees.
- Keep behavioral agent instructions in AGENTS.md and AgentInstructions. Keep environment facts and operational procedures in their canonical reference documents; avoid duplicated inventories.

## Markdown conventions

- Use UTF-8 without BOM, LF line endings and a final newline for authored Markdown, subject to project formatting settings and exact generated-content preservation.
- Use consistent heading hierarchy and one blank line around sections. Keep one logical instruction or requirement per list item; avoid arbitrary line wrapping and oversized paragraphs.
- Preserve code blocks, tables, diagrams, links, explicit hard breaks, historical evidence and generated content. Never reformat a generated block; keep its original bytes and line endings.
- Prefer concise, searchable sections; use relevant sections of canonical references rather than duplicating inventories. Do not perform unrelated formatting sweeps during implementation.
