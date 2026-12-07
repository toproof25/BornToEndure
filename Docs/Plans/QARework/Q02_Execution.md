# Q02 — Native groups and repeatable CLI runs

## Objective and limits

Give UI and CLI the same safe groups, isolate incompatible runs and capture original exports. No new registry or CI.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q01 output](Q01_NativeWorld.md) and Validation profile/invocation tables. Requires independently reviewed native world qualification and Q00 manifest.

## Change targets

Create Scripts/QA/RunTests.ps1; edit Scripts/QA/ExpectedTests.json and Config/DefaultEngine.ini (AutomationControllerSettings.Groups only). Edit AGENTS.md outside generated blocks to permit engine-generated evidence and scoped script-created sidecars under Saved/QA for approved runs; preserve ban on arbitrary edits to generated files. Update Docs/AgentInstructions/Testing.md (native route, authoring exclusions), Docs/Reference/TestingAndDebugging.md (commands/profile manifests), Docs/Reference/DevelopmentEnvironment.md (verified host/worker/RHI). Keep FunctionalTestingEditor and project targets.

Implement Validation invocation, create-new attempt directories, preflight and deadline. Native group filters are inclusive; use allowlists for mixed prefixes. Check preflight group expansion against reflected full test paths, not a custom scheduler. Authoring always separate exact ID, approval and map/source-control checks; runner's ordinary interface rejects writers. Discover source/build mismatch and require coordinated incremental build. For Full launch compatible children serially; wait for teardown before next. In UI select each matching native group. No silent fallback from required PIE to pure logic.

## Acceptance and verification TODO

- [ ] Prove exact leaf, group, combined safety and Full-child selection agree with manifest in UI and CLI. Discovery-only and no matches do not pass. Verify SetupAssets selected count zero for every routine group before running.
- [ ] Capture an approved normal-RHI and NullRHI actor run; compare world/actor/assertions. Exercise spaces in project/report paths, unknown group, timeout, abort and concurrent-directory collision. Preserve complete original log/export for each attempt.
- [ ] Confirm an intentionally failing test produces a failing result and clean Quit handshake; verify worker loss and missing report remain incomplete. Do not inject defects into production assets.

**Manual / coordinated:** Qualify window refresh, single selection, group selection, full eligible child set, failure events and rerun; launch fresh Editor with unique export path and verify report generation after UI run.

## Output contracts

Scripts can select exact, qualified leaves and return unique paths/launch status. Mode matrix labels supported only where observed. Q03 consumes immutable raw files and expected selections.

## Review and rollback

R2 before Q03: review filter safety, command quoting, deadline, write permissions and original evidence. If preflight or world qualification is ambiguous, block launch. Revert only new groups and launch tooling under approval; legacy manual routes remain available.

## Progress record

Planned. Implementation approval, execution evidence and review pending. On handoff record revision, changed targets, run IDs, failed or missing checks, reviewer decision and next owner here and in [the index](INDEX.md).
