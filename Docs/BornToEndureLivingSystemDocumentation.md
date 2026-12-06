# BornToEndure — Living System Documentation

## 1. Objective and language policy

Act as an Unreal Engine C++ architecture analyst and technical documentation agent. Read and follow the repository's current `AGENTS.md` and applicable nested instructions.

Build a linked, maintainable knowledge base under `Docs/` from the actual implementation. Help human developers, Codex, Antigravity, and future agents understand systems and locate relevant code without repeatedly exploring the entire repository. Document meaningful behavior, responsibilities, data/event flow, contracts, ownership, lifecycle, dependencies, and validation—not an inventory of every function or variable. Source code and assets remain authoritative for implementation facts; observed runtime results are authoritative for execution claims.

- Write all new or updated documentation under `Docs/` in English, including headings, prose, tables, Mermaid labels, captions, and cross-reference descriptions. Write all new or revised instructions in `AGENTS.md` in English. Preserve exact identifiers, paths, API names, and literal source/log text.
- Read and understand English project documentation directly; do not translate it into Korean copies or create bilingual duplicates. Communicate plans, explanations, questions, findings, and completion reports to the user in Korean, following the existing ATC/STE policy. Keep the final `[쉽게 말하면]` paragraph in natural Korean. English file contents and exact technical literals are exempt from the Korean response requirement.

## 2. Hard scope and safety constraints

- **Never modify implementation files:** C++ source, Blueprint, `.uasset`, `.umap`, Config, `.uproject`, `Build.cs`, plugins, test code, or other implementation artifacts. Report discovered defects and improvement opportunities separately; do not fix them.
- Only create or update approved Markdown files under `Docs/`, then update the root `AGENTS.md` after documentation validation. Do not delete, move, or rename existing documents without separate approval. Do not modify this prompt or unrelated files.
- Start read-only. Inspect the current branch, HEAD, `git status --short`, applicable instructions, and existing documentation. Present the documentation structure, affected files, purposes, and analysis plan; obtain explicit user approval before any write. Follow existing scope-change approval rules. This prompt does not authorize implementation changes or Git mutations.
- Use UE-MCP only when necessary for genuinely read-only queries. No editor state changes, asset edits/saves, PIE, builds, Live Coding, or plugin changes. Mark checks requiring such actions as unverified.
- No commit, push, stash, reset, checkout, merge, or other Git state changes. Preserve user and concurrent agent changes. Reassess affected analysis if code or documents change concurrently; pause only the conflicting work and report it. Never revert changes of unknown ownership.
- Preserve the `AGENTS.md` auto-generated `ue-mcp:begin/end` block exactly. Retain existing approval, safety, collaboration, coding, testing, and response rules, subject to the explicit language policy above.

## 3. P00 — Repository discovery and documentation design (read-only)

Inspect current source, relevant Config, existing documents, tests, and accessible read-only asset information. Verify facts against the implementation rather than assuming existing documents or conversation history are current.

Identify system boundaries using:
- Modules, classes, components, responsibilities, ownership, entry points, calls, and dependencies.
- Gameplay execution, state transitions, data creation/transfer/mutation, delegates, and events.
- UObject/Actor/Component creation, initialization, teardown, reuse, Data Tables (DT), Data Assets (DA), Blueprint, UMG, and engine integration.
- Actual tests, debugging tools, and available validation coverage.

Pet, Pet AI, Enemy, Attack, Hit, Damage, Weapon, Projectile, Effect, Stat, Pooling, UI, and Game Flow are examples, not a mandatory taxonomy. Split or combine topics according to actual responsibilities, complexity, independence, and navigation needs. Do not infer systems solely from folder names or declarations.

Reuse the existing `Docs/` structure where practical. Propose a central entry index (e.g., `Docs/INDEX.md`), an architecture map, system documents, a complete delegate index, and other shared references only where useful. Avoid excessive fragmentation or one oversized document.

Report the proposed documents and their responsibilities, links, paths, creation/update purposes, analysis order, unresolved issues, and prohibited changes. Obtain approval before proceeding to writes.

## 4. P01 — System analysis and documentation

Work in dependency-aware batches using the approved structure. Cover the entire project-owned codebase at an appropriate depth; inspect relevant implementation directly when required. Do not read every file at identical depth or enumerate all internal symbols.

Each system document should cover the following where relevant, without a rigid template:

| Topic | Required substance |
|---|---|
| Purpose and boundaries | Responsibilities, exclusions, and evidenced design intent; label inferred rationale. |
| Structure and entry points | Actual classes, components, subsystems, key functions, and precise repository-relative source paths. |
| Execution and data flow | Triggers, conditions, reads, creation, transfers, mutations, results, important branches, failures, and cancellation. |
| Contracts and dependencies | Relevant public APIs, data structures, DT/DA, delegates, Blueprint/UMG integration, ownership, lifecycle, state transitions, and performance constraints. |
| Validation and limitations | Existing tests, verification procedures, statically confirmed facts, and checks requiring runtime validation. Never imply tests were executed. |

Omit trivial local variables, getters/setters, minor internal functions, and full code bodies unless essential. The exhaustive delegate requirements in P02 are an explicit exception. Provide exact identifiers and repository-relative paths as navigation anchors; do not rely on unstable line numbers alone.

Use English Mermaid diagrams (`flowchart`, `sequenceDiagram`, `stateDiagram-v2`, etc.) when they clarify complex behavior, state, or relationships. Omit diagrams for simple content. Label responsibilities, actions, data, and conditions; distinguish verified facts from inferred or unverified paths.

### Cross-links and canonical ownership

Give each fact one canonical document. At actual integration points, describe the condition, transferred data/event, and verified caller or entry point, then link to the owning document or section. Avoid repeating another system's implementation details.

Example (illustrative only): `On projectile impact, forward the attack payload to [hit processing](./Hit.md#hit-processing).` Use actual verified identifiers and relationships in final documents.

Maintain a central index with topic descriptions and navigation links. Use standard relative Markdown links and valid anchors compatible with GitHub and ordinary Markdown readers. Never invent destinations or anchors.

## 5. P02 — Exhaustive delegate and event inventory (mandatory)

Inventory **every project-defined delegate and event**, including internal and unused ones. Cover native/dynamic, single-cast/multicast, sparse delegates, `DECLARE_EVENT*`, wrappers, aliases, and directly used delegate types present in the code. Also document actual project bindings/invocations of engine and external-plugin delegates; do not inventory entire external libraries.

Search declarations and type usages, `Broadcast`, `Execute`, `ExecuteIfBound`, all relevant `Bind`/`Add`/`Remove`/`Unbind`/`Clear` variants, `FDelegateHandle`, lambdas, and other implementation-specific paths. Declaration-macro searches alone are insufficient.

For every in-scope delegate/event, record:

| Field | Required detail |
|---|---|
| Identity and type | Exact delegate type and actual member/event instance; kind and declaration mechanism. |
| Declaration and owner | Declaring class/struct, repository-relative file, and macro when relevant. |
| Exact signature | Return type and parameter names, order, types, qualifiers, references, and pointers, matching source. |
| Purpose | Why the event exists, when it is used, and what information it conveys. Mark inferred intent. |
| Emission/invocation | Every confirmed `Broadcast`/`Execute` or equivalent call site: file, function, and trigger condition. |
| Binding and receiver | Every confirmed binding site: file, function, subscriber, handler/lambda, binding mechanism, timing, and conditions. |
| Unbinding and lifetime | Removal/unbinding/clearing/handle handling, ownership, lifetime, and teardown conditions. Explicitly record when no explicit unbinding is found. |
| Downstream effect | Important handler effects, state changes, subsequent events, and links to relevant system documents. |
| Evidence/status | Source-confirmed, asset-confirmed, unused, external invocation, dynamic binding, or unverified as supported by evidence. |

Distinguish type declarations from event instances; include separate instances sharing one type. Do not confuse emission with subscription or assert unverified execution order, bindings, or lifetime safety. Inspect `BlueprintAssignable` and other Blueprint bindings only through available read-only means; label inaccessible/dynamic paths and coverage gaps.

Keep each detailed contract in one owning system or event document. Maintain a complete common delegate index linking to canonical entries. Reconcile discovered declarations/instances/usages with documented entries; include unused and unresolved items. Report any limits preventing exhaustive verification and why.

## 6. P03 — Cross-validation and root AGENTS.md update

After drafting, cross-check documents against current source and accessible assets: entry points, ownership, responsibilities, call/data flow, delegate signatures and all confirmed invocation/binding/unbinding sites, and links. Check for omissions, duplication, contradictions, and concurrent changes affecting evidence.

Only after validation, update the root `AGENTS.md` in English within the approved scope. Use actual generated paths and integrate the following requirements into the existing workflow, change plan, parallel collaboration, and completion rules. Avoid duplicate instructions and unnecessary formatting constraints. Preserve the auto-generated UE-MCP block and unrelated rules.

### Mandatory persistent policy for AGENTS.md (write in English)

1. **Documentation-first discovery.** For every system-related task, consult the documentation index and read directly relevant documents first. Follow relevant links to narrow code exploration; do not load the entire knowledge base by default.
2. **Implementation verification.** Inspect relevant source, callers, contracts, and assets whenever documentation is insufficient or changes/complex behavior require exact verification, especially for APIs, ownership, and lifecycle. If documents disagree with implementation, verify current facts and report discrepancies. Documentation does not replace necessary code inspection.
3. **Mandatory pre-work disclosure.** Every relevant approval plan must identify the actual document paths read, their relevance, and the documents to create/update, with the specific behavior, contract, link, or delegate entry to change. If relevant documentation is absent, state whether creation is needed and the source-analysis scope. If no update is needed, explain why. For read-only analysis/review, report proposed corrections without writing files. Use concise Korean report labels such as `참조 문서` and `문서 갱신 계획`.
4. **Same-task synchronization.** Update affected English documents within the same approved task whenever implementation changes documented structure, logic, responsibilities, public APIs, data flow, state transitions, ownership/lifecycle, dependencies, delegate contracts, or meaningful validation procedures. Check downstream documents, shared indexes, anchors, and delegate entries—not just the directly edited system. Never leave changed logic/architecture documented as the old state or defer required synchronization to another task.
5. **Approval and concurrency.** Include documentation writes in the approved change scope. Apply existing renewed-approval rules to unexpected document changes. Coordinate shared document ownership; do not overwrite concurrent edits. If required synchronization is incomplete, report the overall task as incomplete and explain the blocker.
6. **Proportional detail.** Document meaningful behavior and contracts, not every function/variable or duplicated source. Trivial logs, comments, and formatting changes may require no update if documented facts remain unchanged; update renamed referenced symbols or paths. Maintain the complete, exact delegate inventory as an exception, including signatures, purposes, emission, binding, unbinding, and relevant lifecycle details.
7. **Completion verification.** Report actual documents consulted and updated, substantive documentation changes, code/document consistency checks, no-update reasons, and outstanding issues. Separate planned from implemented behavior and static evidence from executed validation. Never claim full completion before required documentation synchronization.
8. **Language.** Read and understand English project documentation and instructions directly. Create, update, and maintain system documentation and AGENTS.md instructions in English, including future synchronization updates and Mermaid labels. Do not create redundant Korean translations. Explain findings, plans, implementation, and verification to the user in Korean using the existing ATC/STE style; keep `[쉽게 말하면]` in natural Korean. Preserve exact identifiers, paths, code, and literal technical output.

## 7. Accuracy and token efficiency

- Prioritize accuracy in the initial analysis. Batch by dependency and topic; reuse verified findings, canonical descriptions, and links. Avoid full-file/log dumps, redundant searches, and repeated prose. Never sacrifice coverage or evidence solely to reduce tokens.
- Track phase progress, analysis branch/HEAD, material uncommitted changes, inspected source scope, unresolved items, and next steps. HEAD alone does not identify a dirty or concurrently modified worktree. Record only meaningful provenance; avoid needless timestamp/hash churn.
- If context becomes constrained, preserve verified findings in approved documents and stop at a safe boundary with a precise resume point. Do not write before approval, invent missing facts, or claim unfinished work is complete. If a new session is necessary, provide a concise handoff within the available tooling.
- Keep implementation facts separate from defect reports, optimization ideas, or redesign suggestions. None of those authorize code changes.

## 8. Completion gates and report

Before declaring completion, verify:
- A topic-appropriate English knowledge base and navigation index exist; system structure, behavior, data, and event flows match the inspected implementation.
- The delegate inventory and detailed entries reconcile; missing or unverified coverage is explicitly reported.
- Relative links and relevant anchors resolve; duplicate or contradictory explanations are removed.
- Root `AGENTS.md` contains all eight persistent policies, including mandatory pre-work document disclosure, same-task English synchronization, and Korean user-facing explanations.
- Compare initial/final Git status and relevant diffs. Confirm your writes are limited to approved Markdown files and root `AGENTS.md`; inspect new/untracked files too. Use `git diff --check` where available. Do not attribute unknown concurrent changes to yourself; report them.
- Existing core development rules and the UE-MCP auto-generated block are preserved.

Report in Korean using existing ATC/STE rules: actual documents and purposes, system connections, delegate counts (discovered/documented/unverified and scope), AGENTS.md changes, executed checks and results, remaining limitations, and whether implementation files were changed. Explain behavior and rationale rather than listing symbols alone. Never mark unexecuted checks as passed. End with `[쉽게 말하면]` in natural Korean.

**Begin with P00 only: read-only analysis and approval plan. After explicit approval, execute P01–P03 within the approved documentation scope. Implementation modifications remain prohibited throughout.**
