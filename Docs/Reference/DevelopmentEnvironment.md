# BornToEndure — Development Environment

## 1. Purpose

This document records the configured development environment, verified tool capabilities, limitations and environment-specific blockers.

It is an environment reference, not a source of edit authority. Apply AGENTS.md and the relevant AgentInstructions before performing work.

Verify live project, Editor and tool state before use. Recorded capabilities may change after updates, plugin changes or server restarts.

## 2. Engine and development tools

| Component | Recorded value |
|---|---|
| Engine | Unreal Engine 5.8.4 |
| Platform | Windows |
| IDE | Visual Studio 2022 |
| Runtime module | BornToEndure |
| Primary implementation | C++ |
| Asset authoring | Unreal Editor / Blueprint |
| ue-mcp | 1.4.15 (previously verified) |
| Official MCP | Epic Unreal MCP |
| Agent clients | Codex / Google Antigravity |

Recheck installed versions when relevant to compatibility, implementation or verification.

## 3. MCP backend configuration

| Agent | Preferred available backend |
|---|---|
| Codex | Project-scoped ue-mcp |
| Antigravity | Direct Epic Unreal MCP |

### ue-mcp

- Existing connection: operational in Codex.
- Antigravity connection: currently unavailable.
- Bridge port: 51051 (previously verified).
- Context mode: prefer micro.
- Follow the generated ue-mcp instructions in AGENTS.md when using this backend.
- Discover actual capabilities before use.

### Direct Epic Unreal MCP

- Connection: operational in Antigravity.
- Server identifier: `unreal-mcp`.
- Transport: HTTP.
- Endpoint: `http://127.0.0.1:8000/mcp`.
- Tool discovery interface: verified.
- Official Automation Test discovery: verified.
- Actual test execution through this backend: NOT RUN during the capability inspection.
- Live MCP connection: VERIFIED on 2026-12-07 KST.
- The EditorAppToolset.IsPIERunning call succeeded and returned false.
- The physical Antigravity MCP configuration file location remains UNVERIFIED.
- Do not infer a configuration file location from the working endpoint or server identifier.
- Preserve the operational connection configuration.

Configured Antigravity server entry:

~~~json
{
  "mcpServers": {
    "unreal-mcp": {
      "serverUrl": "http://127.0.0.1:8000/mcp"
    }
  }
}
~~~

Do not change working server configuration or start duplicate servers without approval.

## 4. Editor plugins and settings

The following table records the intended configuration. Verify actual plugin and preference values locally before treating them as confirmed.

| Plugin or setting | Recorded state |
|---|---|
| UE MCP Bridge | Operational in Codex |
| Unreal MCP (`ModelContextProtocol`) | Enabled in .uproject |
| All Toolsets | Intended: Enabled |
| Toolset Registry (`ToolsetRegistry`) | Toolset discovery operational; dependency configuration not independently verified |
| Python Editor Script Plugin | Intended: Enabled |
| Functional Testing Editor (`FunctionalTestingEditor`) | Enabled in .uproject |
| Auto Start Server | Intended: Enabled |
| Server URL Path | /mcp |
| Server Port Number | 8000 |
| Enable Tool Search | Discovery interface operational |

Editor preference location:

`Edit > Editor Preferences > General > Model Context Protocol`

### Game Features dependency

- A GameFeatureData Asset Manager registration prompt was observed after enabling MCP-related plugins.
- Verify the actual Game Features plugin dependency and `PrimaryAssetTypesToScan` configuration.
- Registration state: CONFIGURED.
- Verified on 2026-12-07 KST in `Config/DefaultGame.ini`.
- `PrimaryAssetTypesToScan` contains a registration for `GameFeatureData`.
- Runtime Game Feature activation was not tested.
- GameFeatureData registration does not imply architectural adoption of Game Feature Plugins.
- Do not introduce Game Feature Plugins into gameplay systems without separate approval.
- Inspect relevant `.uproject` and `Config/` diffs before accepting configuration changes.
- Do not modify plugin or Asset Manager settings without approval.

## 5. Verified direct Epic Unreal MCP capabilities

Inspection date: 2026-12-07 KST.

Source: Antigravity live tool discovery, schema inspection and Automation Test discovery.

### Discovery interface

- `list_toolsets`
- `describe_toolset`
- `call_tool`

Use exact identifiers and parameters returned by live discovery.

### Automation Test

Verified Toolset:

`AutomationTestToolset.AutomationTestToolset`

Discovered operations:

- DiscoverTests
- ListTests
- RunTests
- RunTestsByFilter
- GetTestStatus
- GetTestResults
- StopTests

Discovery and listing: VERIFIED.

Execution schemas: VERIFIED.

Actual test execution through direct Epic Unreal MCP: NOT RUN during this inspection.

### Editor

Verified Toolsets:

- `EditorToolset.EditorAppToolset`
- `EditorToolset.LogsToolset`

The inspection also discovered Python-based Editor Toolsets, including Actor, Asset, Blueprint, Object and Scene tools.

EditorAppToolset exposes 21 operations, including:

- StartPIE
- StopPIE
- IsPIERunning
- CaptureViewport
- SearchCVars

Inspect exact schemas and operation support before use.

### BehaviorTree

Verified Toolset:

`aimodule_toolset.toolsets.behavior_tree.BehaviorTreeTools`

Discovered operations:

- list_nodes
- get_children
- get_subtree
- get_blackboard
- get_root_decorators
- get_node_depth
- get_node_depths

Capability: inspection only in the discovered Toolset.

Direct BehaviorTree mutation was not exposed by the inspected Toolset.

### StateTree

Verified Toolset:

`state_tree_toolset.toolsets.state_tree.StateTreeTools`

Discovered operations:

- get_editor_data
- get_root_states
- get_children
- get_tasks
- get_enter_conditions
- get_transitions
- get_global_tasks
- get_evaluators
- get_node_description

Capability: inspection only in the discovered Toolset.

Direct StateTree mutation was not exposed by the inspected Toolset.

### ImGui

- Direct ImGui widget discovery and interaction: UNVERIFIED.
- Do not assume Slate or UMG tooling can inspect or operate Dear ImGui widgets.
- Prefer the existing shared test runner and supported Unreal test execution routes.
- Preserve required Functional Test ImGui integration.

## 6. Backend capability and handoff boundaries

- Use live-discovered supported operations.
- Do not assume feature parity across MCP backends.
- For unsupported mutations, use an approved supported Editor workflow or report a handoff requirement.
- StateTree and BehaviorTree mutations may require the ue-mcp-capable agent or an approved manual or supported Editor API workflow.
- Do not bypass missing capabilities through unapproved Python, console or filesystem operations.
- Preserve one-operator Editor and build coordination across both backends.
- Do not mutate the same world, asset or map concurrently.

## 7. Pet AI test discovery snapshot

Inspection date: 2026-12-07 KST.

Discovery call:

`DiscoverTests(bForceRediscover=false)`

Observed status: `ready`.

Listing parameters:

- nameFilter: BornToEndure.PetAI
- tagFilter: empty string
- limit: 200

Observed result:

- Total: 10
- Returned: 10
- Executed during inspection: 0
- Runtime pass/fail: NOT RUN

Discovered test paths:

- BornToEndure.PetAI.P04.PIE.Boundary
- BornToEndure.PetAI.P04.PIE.Return
- BornToEndure.PetAI.P04.PIE.Roam
- BornToEndure.PetAI.P04.PIE.Terrain
- BornToEndure.PetAI.P04.T04d.ReturnSettings
- BornToEndure.PetAI.P04.T04d.RoamSettings
- BornToEndure.PetAI.P04.T04e.LateExitState
- BornToEndure.PetAI.P04.T04e.MoveLifecycleDouble
- BornToEndure.PetAI.P04.T04f.ArrivalPredicates
- BornToEndure.PetAI.P04.SetupAssets

This is a discovery snapshot, not the complete project regression inventory.

The inspection does not supersede historical P04 verification evidence recorded in the phase plan.

For execution procedures, see [TestingAndDebugging.md](TestingAndDebugging.md).

## 8. Environment verification and maintenance

- Revalidate relevant capabilities after engine, plugin, MCP server or agent client changes.
- Update this document only with observed environment facts and clearly identified intended settings.
- Distinguish configured, discovered, executed, verified, failed and unverified states.
- Preserve historical test evidence and actual execution records in their owning documents.
- Report unresolved environment blockers and supported alternatives.

## 9. Native execution snapshot

### EnemyCombatRework P01 and P02 resume (2026-12-13 KST)

Project-scoped ue-mcp resolved the correct project and port 51051 during discovery. The Editor was disconnected at that status check. P01 used the UE 5.8.4 CLI on Win64. A host sleep during Normal RHI startup caused the original watchdog timeout. Isolated Functional and final Regression retries passed with the original deadlines. P02 relaunched the UE 5.8.4 Win64 CLI from the resumed worktree and built both modules. The default sandbox did not succeed at the batch lock. The approved host process route ran the build and native QA. The current runner gates on the older of the Runtime DLL, Editor test DLL and receipt timestamps, so a later test-only relink can leave its freshness preflight blocked. See the [P01 recovery evidence](../Plans/EnemyCombatRework/ExecutionPlans/P01_ChangePlan.md#recovery-and-final-r2-follow-up--2026-12-13-kst) and [P02 resume evidence](../Plans/EnemyCombatRework/ExecutionPlans/P02_ChangePlan.md#resume-verification-and-first-native-result).

The final P02 focused Normal RHI worker reported D3D11 SM5 on an NVIDIA GeForce RTX 3070. A read-only `project.get_status` during native QA returned the correct project and port in live mode, with 64 advertised methods missing from the connected bridge and 119 parameter specifications differing. The status is an observed compatibility snapshot. No authoring endpoint or P04 mutation was verified. See the [final P02 evidence](../Plans/EnemyCombatRework/ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence).

- **Historical P06 record:** The P06 [Execution Plan](../Plans/PetAIRework/ExecutionPlans/P06_ChangePlan.md#8-execution-and-completion-record-2026-12-07-kst) records `D:\EpicGames\UE_5.8\Engine`, `Build.bat` and `UnrealEditor-Cmd.exe` with `-unattended -nop4 -nosplash -NullRHI` (2026-12-07 KST).
- **Q02 verified CLI host and worker (2026-12-07–08 KST):**
  - Engine binary: `D:\EpicGames\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe` (`5.8.4-58902052+++UE5+Release-5.8`), resolved via `EngineAssociation` `"5.8"` or `BTE_ENGINE_ROOT`.
  - Host hardware / OS: Windows 11 (`Build 26300`), 12th Gen Intel Core i5-12400, 32 GB RAM, NVIDIA GeForce RTX 3070.
  - Verified RHI modes via `Scripts/QA/RunTests.ps1`:
    - `-NullRHI`: verified for `Automation List;Quit` discovery (`9415` discovered tests), `BTEQuick` (6/6), `BTEFeaturePetLogic` (5/5), `BTEPIEGuards` (1/1 with warnings), `BTEAutomationLogic` (65 passed, 2 historical migration failures), and `BTEFunctional` (24/24 zero-warning pass).
    - Normal RHI (`D3D11` `SM5`, `-NoSound`, omitting `-NullRHI`): verified for `BTEFeaturePetPIE` (1/1) and `BTEFunctional` (24/24 zero-warning pass, 0 world/actor/assertion/cleanup mismatches vs `-NullRHI`).
  - **Environment constraints observed:**
    - `D:\EpicGames\UE_5.8` sits outside the agent workspace sandbox (`Access is denied` inside standard sandbox), so CLI invocations targeting `UnrealEditor-Cmd.exe` require `BypassSandbox: true`.
    - Normal RHI `UnrealEditor-Cmd.exe` requires sufficient host Windows virtual commit memory (`~3.8 GB` virtual + D3D11 resources); when host paging file commit is nearly exhausted (`48.9 GB` total commit observed during a chained `Full` run), `D3D11RHI` / `FAssetDataGatherer` can OOM before test start, which `RunTests.ps1` classifies as `incomplete` (`crashDetected=true`). Running `Functional` in a fresh Normal RHI session succeeded 24/24 once host commit recovered.
- See [TestingAndDebugging.md](TestingAndDebugging.md#native-groups-profiles-and-cli-runner) and [TestingAndDebugging.md#native-build-and-test-procedure](TestingAndDebugging.md#native-build-and-test-procedure) for invocation details.

### Q05 native cutover environment (2026-12-11 KST)

The installed Windows engine reports UE 5.8.4 CL 58902052. The Editor test module uses native named Functional Tests and no longer links ImGui. The Runtime module still provides manual ImGui. Before the cutover, project-scoped ue-mcp identified the correct project but reported the Editor disconnected. Use the approved CLI for unattended QA and a coordinated Editor UI session for attended verification. See the [Q05 record](../Plans/QARework/Q05_Cutover.md#progress-record) for execution status.

### Q06 execution environment (2026-12-11 KST)

Win64 Development Editor and Game succeeded on UE 5.8.4 CL 58902052 with Visual Studio 2022 and Windows SDK 10.0.22621.0. The initial Editor link failed with `LNK1104` while an Editor session held the DLLs. The retry after normal shutdown passed. The native CLI executed the Combat and Automation Logic groups in NullRHI and the named Pet Functional group in Normal RHI. See the [Q06 record](../Plans/QARework/Q06_Integration.md#progress-record) for exact run IDs, outcomes and Release status.

Win64 Shipping build, cook, and IoStore staging succeeded. The initial cook hit an unexpected `ShaderCompileWorker` exit. A clean output directory and the invocation-only `-AdditionalCookerOptions=-noshaderworker` allowed the retry to finish. The Shipping receipt and packaged inventory verified native QA isolation. This stage predates the Burning and Wind asset corrections. The later R3 candidate used a fresh platform-qualified cook output directory ending in Cooked/Windows. Both corrected chunks were staged, QA isolation passed and the Shipping game window responded. The user confirmed attended lobby, travel, movement, HUD and pet display. Q06 defers the remaining packaged Pet_01 StateTree runtime check until release validation resumes.
