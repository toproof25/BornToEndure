# Task — Engine-native QA Architecture and Migration Plan

Design an implementation-ready QA migration for BornToEndure after Pet AI development is complete. Prefer Unreal's native testing capabilities and the simplest reliable architecture suitable for a solo developer. Optimize total implementation, maintenance, execution and agent-context cost without reducing test coverage or reliability.

## 1. Scope and authority

- Expected environment: UE 5.8, Windows, Visual Studio 2022, C++ with Blueprint support; Codex and Google Antigravity. Project root: `D:\UnrealEngineProject\BornToEndure`. Verify actual engine installation/version, branch and worktree; local implementation takes precedence over remote or historical snapshots.
- Follow `AGENTS.md` and applicable routed instructions. Preserve unrelated changes, existing contracts and generated UE-MCP blocks. Read relevant canonical documents and source; expand inspection when a material decision requires more evidence.
- This task authorizes investigation and creation of new English planning documents under `Docs/Plans/QARework/` only. Do not modify existing project files, implement changes, mutate Git/assets or run mutating setup tests. Preserve existing plans; if a target plan already exists, request authorization before overwriting it. Follow project approval and Editor/build coordination rules for verification; no broad execution is required for design.
- Existing mandatory ImGui integration remains in force until its approved migration. Plan the policy transition explicitly; do not bypass current instructions.
- Make ordinary design decisions independently. Ask only for consequential user-owned decisions, required permissions or blockers that prevent a reliable plan; continue independent analysis where possible.

## 2. Target outcomes

- Use UE Tools > Test Automation as the primary developer interface for individual, system-group and full eligible regression runs, failure inspection and reruns.
- Enable agents to execute the same underlying tests and assertions through native CLI, including headless modes where compatible.
- Support incremental testing of Pet/AI, weapons/attacks, damage, projectiles/pools, enemies/AI, player, items/stats, combat interactions, world/navigation, game flow, UI/input and performance.
- Reuse fixtures, execution and reporting infrastructure where justified. Do not recreate Unreal's test registry, scheduler, filters, reporting or test UI.
- Produce structured native test reports, complete execution logs, compact agent summaries and reliable regression comparisons.

### Testing and manual debugging boundaries

- Use native Automation Tests for unit, logic and integration verification at the lowest reliable test layer.
- Use Functional Tests for gameplay scenarios requiring a representative or isolated test world.
- Keep dedicated Functional Test maps and isolated automated test worlds free of ImGui interfaces, QA-specific ImGui actors and ImGui execution dependencies.
- Fully retire the legacy ImGui-based GameQA Dashboard and automated test orchestration after native execution, coverage and diagnostic parity are established.
- Remove obsolete QA-specific ImGui widgets, execution controls, result presentation, adapters, callbacks, state management and dependencies.
- Preserve reusable test scenarios, assertions, runners, fixtures, Functional Test actors and test maps independently of ImGui.
- Preserve ImGui as an independent manual gameplay debugging and control tool for live state inspection, Pet spawning/removal, item grants/removal, stat adjustment, gameplay control and bug reproduction.
- Relocate useful manual debugging controls to an appropriate gameplay or dedicated manual-debug environment where necessary.
- Retain the ImGui plugin and legitimate manual debugging integrations. Automated testing must not require ImGui for execution, assertions, diagnostics or cleanup.
- Synchronize affected code, assets, module dependencies, AGENTS.md and canonical documentation throughout the approved migration.

## 3. Resolve architecture-critical questions

### Investigation scope

Prioritize QA architecture, test registration, execution infrastructure and documentation. Do not perform a general gameplay code review.

Inspect:
- AGENTS.md, applicable instructions and relevant QA documentation.
- Existing Automation and Functional Test declarations, runners, fixtures, PIE wrappers and test modules.
- GameQA Dashboard, test maps, asset configuration and test-related build dependencies.
- Existing execution scripts, reports and relevant Unreal Engine testing APIs.

Use canonical documentation (`Docs/INDEX.md`, testing/environment references and relevant active plans) as a navigation aid, not implementation evidence.

Inspect production gameplay code only when a specific test dependency, initialization requirement, lifecycle contract or migration decision requires it. Limit inspection to relevant symbols and call paths.

Do not analyze unrelated gameplay algorithms, entire systems, future features or the full repository.

Expand investigation only when necessary to resolve a material QA architecture decision. Stop exploring once sufficient evidence exists.

Use GitHub only when required information is unavailable locally. Avoid repeated reads, exhaustive scans, raw tool dumps and unnecessary MCP discovery.

### Current test infrastructure

The reported starting point is C++ Automation, `AFunctionalTest`, `FPetAIWorldScenarioRunner`, `APetCommandsFunctionalTest`, `L_PetCommands`, PIE latent Automation wrappers and GameQA ImGui.

Verify actual registration, implementation, responsibilities and ownership. Preserve existing gameplay behavior and test assertions unless a necessary migration change is explicitly identified.

### Functional Test execution defect

Prioritize the reported environment defect: direct execution in an ordinary Editor World lacks the GameInstance and navigation prerequisites required by some scenarios.

Trace discovery, PIE wrappers, Functional Testing Manager, world selection, startup/tick/termination, readiness, fixtures and cleanup.

Determine how native UI and CLI can execute the same underlying scenarios and assertions in the correct gameplay world. Investigate duplicate discovery and execution of raw Functional Tests and PIE wrappers.

Preserve prerequisites and coverage. Do not make an invalid environment pass by weakening tests.

### Evidence and engine verification

Verify architecture-critical APIs, registration, discovery, flags, filters, reporting and completion semantics against installed UE source and version-matched official documentation.

Investigate only engine features relevant to material design decisions.

Use targeted verification when necessary and permitted; otherwise define a concrete later validation gate.

Distinguish engine/documented facts, project-source facts, observed execution, proposals and unverified claims.

Record exact source paths, symbols and authoritative references for material decisions. Never invent APIs, paths, approvals or test outcomes.

## 4. Native test architecture and execution

Select the lowest reliable test layer: unit/logic; isolated-world integration; representative-world Functional; end-to-end; stress/soak/performance; manual. Treat regression as a purpose spanning layers. Define responsibilities, prerequisites, environments, relative cost, limitations and selection criteria. Evaluate Automation Framework/Spec, Functional Testing, latent commands, PIE Automation, Test Groups, Low-Level Tests, Automation Driver, Screenshot Comparison, Content Stress Tests, Gauntlet, Unreal Insights, Gameplay Debugger and Visual Logger. Classify as adopt, defer, debug/manual or unsuitable; focus detailed research on capabilities that affect near-term decisions.

Define stable test identities, registration/grouping, system ownership and extension procedures. Evaluate existing fixtures, world setup, object lifetime, cleanup, async waits, timeouts, assertions and failure reproduction before proposing shared helpers. Keep scenario behavior system-specific. Use Pet as the first case and attack/damage as the second reuse case; extract only demonstrated commonality. Avoid speculative frameworks, base classes and modules. Preserve Runtime/Editor dependency direction, UCLASS/Blueprint references and test maps where practical; verify Shipping exclusion and production cooking rules rather than relying on folders.

Provide a compatibility matrix separating UI/CLI, interactive/headless, normal RHI/NullRHI and Editor World/PIE/Standalone/packaged contexts. Specify world, rendering/input prerequisites, supported combinations, exclusions and evidence. Verify UE command executable, flags, filter/group syntax, discovery completion, report export, timeout, cancellation and exit semantics. Include correctly quoted Windows/PowerShell examples; label unexecuted commands. Resolve current paths dynamically; prefer CLI over UI/MCP for agent test execution.

Design Quick, Feature, Functional, Regression, Full, Performance and Release profiles (adjust names/implementation if evidence warrants). Define selection, expected manifests, prerequisites, exclusions and acceptance. Full means all eligible regression coverage across compatible runs, not every registered test indiscriminately. Exclude mutating `SetupAssets` operations from routine filters; run only in separately approved setup. Keep manual, expensive performance and release checks explicit. Use targeted checks during iteration, affected regressions at completion and full eligible regressions at milestones.

## 5. Reporting, baselines and agent efficiency

Prefer native report export and logging. Verify `-ReportExportPath`, `-ABSLOG`, actual UE filenames/schema and incomplete/crash behavior. Preserve original reports and complete logs. Use lightweight PowerShell orchestration and parsing; do not build parallel C++ JSON logging, databases or report UI without demonstrated need.

Evaluate this proposed layout against existing conventions:

```text
Scripts/QA/
  RunTests.ps1
  CompareResults.ps1
Saved/QA/
  Runs/<RunId>/
    index.json          # If confirmed native filename
    Execution.log
    RunMetadata.json
    Summary.json
  Baselines/
```

Define minimal schemas, parser inputs/outputs, failure handling and one concise failure example. Use unique timestamp/profile/run identifiers; never overwrite prior runs. Separate incompatible environments into identifiable runs with an aggregate reference if needed. Keep generated outputs out of source control; define retention and baseline preservation, including required generated-output permissions.

- Metadata: run ID, engine version, Git branch/commit/dirty state, sufficient source/build identity, profile/filter, execution/world/RHI modes, start/end, actual command, exit code and completion status. A dirty tree is not reproducible by commit alone.
- Summary: expected/discovered/selected/executed/completed counts; passed, failed, not run, skipped, timeout, aborted, blocked or unknown as applicable; completion/crash/report validity; regression classifications; failing full test IDs, concise diagnostics, original evidence paths. Distinguish unavailable from zero; reconcile counts and preserve first failures/retries. Do not duplicate successful test details or full logs.
- Baselines: compare stable full test identities across compatible engine, test contracts, profiles, configurations and execution environments. Allow intentional source/build changes under test while recording their identities. Classify regression, persistent failure, fixed, stable, new, missing and not run; keep other outcomes distinct. Mark incompatible comparisons non-comparable. Promote only verified, appropriately approved baselines; never auto-replace a valid baseline with a failed/incomplete run.
- Agent evidence order: Summary -> relevant native JSON events -> filtered log excerpts -> targeted source/call paths. Parse locally before loading context; preserve full evidence on disk. Log test/run identity, meaningful transitions, prerequisites, expected/actual values and failure locations; avoid repeated Tick output.
- Prefer incremental builds, verify artifact freshness after external source replacement, diagnose failures before retrying and rerun affected checks before required regressions. Preserve attempts and first failures; avoid repeated checks on unchanged evidence without cause.

### Automatic test evidence discovery

- Discover runs through compact metadata or a lightweight run index. Do not recursively read historical JSON reports and logs merely to locate the relevant execution.
- Define a canonical mechanism for agents to discover test runs, reports, logs and approved baselines without requiring user-supplied paths.
- The test execution script must return the RunId, result status and exact artifact paths in a compact machine-readable format.
- Prefer artifacts from the current invocation. For historical analysis, automatically select the latest relevant run matching the required test scope, build identity, profile and execution environment.
- Never select evidence solely by file modification time. Distinguish current results, historical results, approved baselines and incomplete runs.
- Resolve report and log paths dynamically from run metadata. Read Summary.json first and expand into original evidence only when necessary.
- Define how developer-initiated Test Automation runs can export or expose results for subsequent agent analysis using verified native capabilities.
- If required evidence is missing, stale or incompatible, report the limitation and execute the appropriate tests when authorized.
- Integrate these rules into Testing.md and document the canonical artifact locations and discovery procedure in TestingAndDebugging.md. Do not duplicate operational rules across documents.

## 6. Acceptance invariants

- Preserve existing assertions, prerequisites and verification scope; no weakening or arbitrary timeout inflation to obtain a pass. Coverage reductions require explicit approval.
- Zero matching tests, missing required fixtures, unexecuted required checks, invalid/partial reports, crashes or incomplete runs cannot satisfy acceptance. Exit code, discovery and static/build evidence alone are insufficient.
- Distinguish environment/setup errors from gameplay defects and assertion outcomes from cleanup. Required cleanup failure invalidates successful completion.
- Prefer bounded condition/event waits, independent scenarios and safe cleanup of actors/UObjects, timers, delegates, async tasks, pools and global state. Prevent stale execution and cross-world effects. Preserve reproducible evidence.
- Do not retire GameQA test management before native parity and approved instruction migration. Preserve useful manual tools and existing coverage during every phase.

## 7. Planning deliverables and completion

Create the canonical English plan in `Docs/Plans/QARework/`: `INDEX.md`, architecture and validation references, and numbered phase documents following existing project conventions. Determine phase names, count, boundaries and order from actual dependencies, risks and independently verifiable outcomes. Do not force a phase count or implement unrelated future systems.

Cover baseline/inventory, native registration and PIE/world correction, CLI/headless, JSON/LOG/summary and regression comparison, native parity, ImGui migration, demonstrated reuse and final validation. Defer CI/Gauntlet and additional performance/release infrastructure until justified. Combine or split work as evidence warrants.

For each phase, provide objective/non-goals, Required Context, prerequisites and predecessor Output Contracts, exact keep/modify/create/remove targets (files, symbols, assets, scripts, configuration and docs), material design decisions, measurable acceptance, required verification and manual TODOs, rollback boundary, risks, review level/gate under the existing R0–R3 policy, and progress record. Use actual identifiers or clearly label proposed ones. Resolve shared contracts now; leave routine implementation details to the implementing agent. Make each phase executable in a fresh session with relevant context only; reference shared architecture/validation rather than duplicating it. Identify review gates before dependent work where required.

Include a concrete migration of affected `AGENTS.md`, `Docs/AgentInstructions/{TestDevelopment,Testing,Reporting,Documentation,EditorAutomation}.md`, `Docs/Reference/{TestingAndDebugging,DevelopmentEnvironment}.md`, `Docs/INDEX.md` and relevant system/phase/historical plans, where applicable. Specify exact policy changes and phase timing, including mandatory ImGui integration, P08 QA obligations, asset-authoring filters, report permissions and native execution/evidence. Keep instructions and canonical facts synchronized within each phase; do not duplicate unchanged rules.

Before delivery, check requirement coverage, phase dependencies, output contracts, approval boundaries, test parity gates, internal links and consistency. Record actual evidence, consulted documents, unresolved uncertainties and targeted validation steps. Stop only after producing the complete plan or identifying a genuine blocker; do not implement it. Return a concise Korean approval summary with paths, decisions, migration order, risks and unresolved issues. Do not reproduce the full English plan in chat or create a second design report.
