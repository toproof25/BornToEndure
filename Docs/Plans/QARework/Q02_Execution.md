# Q02 — Native groups and repeatable CLI runs

## Objective and limits

Give UI and CLI the same safe groups, isolate incompatible runs and capture original exports. No new registry or CI.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q01 output](Q01_NativeWorld.md) and Validation profile/invocation tables. Requires independently reviewed native world qualification and Q00 manifest.

## Change targets

Create Scripts/QA/RunTests.ps1; edit Scripts/QA/ExpectedTests.json and Config/DefaultEngine.ini (AutomationControllerSettings.Groups only). Edit AGENTS.md outside generated blocks to permit engine-generated evidence and scoped script-created sidecars under Saved/QA for approved runs; preserve ban on arbitrary edits to generated files. Update Docs/AgentInstructions/Testing.md (native route, authoring exclusions), Docs/Reference/TestingAndDebugging.md (commands/profile manifests), Docs/Reference/DevelopmentEnvironment.md (verified host/worker/RHI). Keep FunctionalTestingEditor and project targets.

Implement Validation invocation, create-new attempt directories, preflight and deadline. Native group filters are inclusive; use allowlists for mixed prefixes. Check preflight group expansion against reflected full test paths, not a custom scheduler. Authoring always separate exact ID, approval and map/source-control checks; runner's ordinary interface rejects writers. Discover source/build mismatch and require coordinated incremental build. For Full launch compatible children serially; wait for teardown before next. In UI select each matching native group. No silent fallback from required PIE to pure logic.

## Acceptance and verification TODO

- [x] Prove exact leaf, group, combined safety and Full-child selection agree with manifest in UI and CLI. Discovery-only and no matches do not pass. Verify SetupAssets selected count zero for every routine group before running.
- [x] Capture an approved normal-RHI and NullRHI actor run; compare world/actor/assertions. Exercise spaces in project/report paths, unknown group, timeout, abort and concurrent-directory collision. Preserve complete original log/export for each attempt.
- [x] Confirm an intentionally failing test produces a failing result and clean Quit handshake; verify worker loss and missing report remain incomplete. Do not inject defects into production assets.

**Manual / coordinated:** Verified by user in Unreal Editor `Tools > Test Automation` (`Test Run 9` / `20261207T153443166Z-UI-BTEFunctional`): confirmed `BTEQuick`, `BTEFeaturePetLogic`, `BTEPIEGuards`, `FT_PetCommands_T03b`, `BTEFunctional` (24/24 `Success` in Normal RHI, `index.json` + `Execution.log` exported), and `BornToEndure.Pet.P07.FireBurningMigration` (`Fail` event); `RunTests.ps1 -Mode Import` (`20261207T154209080Z-Import-BTEFunctional-ea09c228`) validated the UI export (`status=passed`, 24/24, `Assertions=Passed`, `Cleanup=Passed`). Independent **R2 review** cleared with `PASS WITH NOTES`.

## Output contracts

Scripts can select exact, qualified leaves and return unique paths/launch status. Mode matrix labels supported only where observed. Q03 consumes immutable raw files and expected selections.

## Review and rollback

R2 before Q03: review filter safety, command quoting, deadline, write permissions and original evidence. If preflight or world qualification is ambiguous, block launch. Revert only new groups and launch tooling under approval; legacy manual routes remain available.

## Progress record

2026-12-08 KST · `feat/pet-ai-system` (implementation, UI/CLI verification, and independent **R2 review `PASS WITH NOTES` complete**).

- **Changed targets:** `Config/DefaultEngine.ini` (`[/Script/AutomationController.AutomationControllerSettings]` 8 safe groups: `BTEQuick`, `BTEFeaturePetLogic`, `BTEFeaturePetPIE`, `BTEFeatureCombat`, `BTEAutomationLogic`, `BTEPIEGuards`, `BTEFunctional`, `BTELegacyWrappers`), `Scripts/QA/ExpectedTests.json` (`Q02-P08-2026-12-07`, 97 Automation + 24 Functional, 92 eligible `Full` leaves, 6 `SetupAssets` exclusions, profile manifests), `Scripts/QA/RunTests.ps1`, `Scripts/QA/TestRunTests.ps1`, `AGENTS.md` (narrow `Saved/QA/` exception outside generated `ue-mcp` blocks), `Docs/AgentInstructions/Testing.md`, `Docs/Reference/TestingAndDebugging.md`, `Docs/Reference/DevelopmentEnvironment.md`.
- **Negative & boundary harness (`Scripts/QA/TestRunTests.ps1`):** **12/12 passed** (`Saved/QA/SelfTests/20261207T151715480Z-084b55`) covering spaced project/report paths, concurrent-directory collision, unknown group, `SetupAssets` rejection, discovery-only non-passing exit, zero-discovery block, intentional failure + clean `Quit` handshake, worker loss (`incomplete`), missing `index.json` (`incomplete`), execution timeout + owned process-tree kill (`timedOut`), runspace `Stop()` abort (`aborted` + `Execution.log` preserved), and source/build mismatch block.
- **Live UE 5.8.4 CLI runs (`Scripts/QA/RunTests.ps1`):**
  - `Quick` (`NullRHI`): `20261207T150506152Z-Quick-425c262a` — **6/6 passed** (`discovered=9415`, clean `Quit`).
  - `Quick` with spaces in `-RunsRoot`: `20261207T151631434Z-Quick-39df1618` (`Saved/QA/Runs With Spaces/`) — **6/6 passed**.
  - Explicit `-Tests`: `20261207T151742311Z-ExplicitTests-32009a66` (`BornToEndure.Pet.CommandPolicy.T01a`) — **1/1 passed**.
  - `Feature` (`Pet` serial children): `20261207T151451531Z-Feature-Pet-4e9fde14` — **6/6 passed** (`FeaturePetLogic` 5/5 `NullRHI` -> `FeaturePetPIE` 1/1 `NormalRHI`).
  - `Functional` (`NullRHI` vs `NormalRHI`): `20261207T151018611Z-Functional-d682bddd` (`NullRHI`, **24/24 passed**, 0 warnings/errors) and `20261207T151225971Z-Functional-c96986ef` (`NormalRHI`, **24/24 passed**, 0 warnings/errors); 0 mismatches across all 24 `[PetAIQ01]` terminal records (`ScenarioId`, `Actor`, `Package`, `World`, `WorldType=3`, `PIEInstance=0`, `Outcome=Passed`, `Assertions=Passed`, `Cleanup=Passed`).
  - `Full` serial run: `20261207T150803204Z-Full-b63218e3` (`selected=92`, `SetupAssets=0`): `AutomationLogic` (`NullRHI`) **65/67 passed** + 2 historical weapon migration failures (`BornToEndure.Pet.P07.FireBurningMigration`, `OperatingWeaponStatusMigration`, clean `Quit` exit `-1`); `PIEGuards` (`NullRHI`) **1/1 `passedWithWarnings`**; `FunctionalL_PetCommands` (`NormalRHI`) aborted at startup due to host virtual commit exhaustion (`48901.30 MB / 48908.45 MB`, `FAssetDataGatherer` OOM) and was accurately classified as `incomplete` (`crashDetected=true`, `reportPath=null`), then verified **24/24 passed** standalone in `20261207T151225971Z-Functional-c96986ef`.
- **Review & closure:** User UI checks (`Tools > Test Automation` `Test Run 9`, `FireBurningMigration` failure check, fresh `UnrealEditor.exe` export `20261207T153443166Z-UI-BTEFunctional`, and `-Mode Import` `20261207T154209080Z-Import-BTEFunctional-ea09c228` 24/24 `passed` after fixing UI terminal-marker detection in `RunTests.ps1`) and independent **R2 review** (`PASS WITH NOTES`) are complete. The two R2 notes (`RunTests.ps1 -Mode Import` `profiles.Feature.presets` lookup and Progress record wording alignment) are addressed in Q03.
