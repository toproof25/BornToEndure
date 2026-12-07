# Common Verification and Path Conventions

> Source: original Part II introduction. Use with the applicable phase test table and [IntegrationAndTraceability.md](IntegrationAndTraceability.md). Candidate commands are historical examples; verify the active project path, editor and build target under AGENTS.md before execution. Do not treat them as authorization.

## Part II. Phase Execution Plans

Paths beginning with Source or Config in tables are repository-root-relative. Other C++ paths are relative to `Source/BornToEndure/`. Target.cs paths are Source-root-relative. `.h/.cpp` means two files in the same directory; `/Game` is the content root. New symbols proposed for existing files and all new files/assets are marked Proposed. Each phase uses previous-phase results and its own tables as inputs.

**Common verification procedure.** Use the current [native build and test procedure](../../Reference/TestingAndDebugging.md#native-build-and-test-procedure) for path discovery, target coordination and evidence. The commands below are preserved as historical examples, not current installation paths. In subsequent sessions, after closing Editor run UHT/UBT, then run specified tests and asset compilation in Editor, followed when needed by Functional/PIE in a world with actual NavMesh. The following are **candidate commands** whose install path, target, and existing test name were checked. No builds/game tests were executed during original document authoring.

```powershell
$engineRoot = 'C:/Program Files/Epic Games/UE_5.8/Engine'
$projectFile = 'E:/Unreal Projects/BornToEndure/BornToEndure.uproject'
& "$engineRoot/Build/BatchFiles/Build.bat" BornToEndureEditor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE
& "$engineRoot/Binaries/Win64/UnrealEditor-Cmd.exe" $projectFile -unattended -nop4 -nosplash '-ExecCmds=Automation RunTests BornToEndure.Pet.P01.Lifecycle' '-TestExit=Automation Test Queue Empty' -log
```

For each run reconcile build exit code, discovered test count, individual names/pass/fail, assertions/errors, termination reason and log path. Zero matching tests or timeout cannot count as pass. Automation prepares isolated GameInstance/World, AI, required Nav and equipment; reclaim spawned Actors, delegates, timers, world, and pool leases on both success and failure. Async checks use conditions/events plus explicit time limits. Store timeout in scenario data; on failure record Pet GUID, request ID, active leaf, latest reason. Pure policy uses value data; World Automation defaults to independent World. Functional and ImGui may reuse a World in a Fixture whose initial state and Cleanup have been verified. If pool/wave/Subsystem state cannot be restored, use separate World or level. Block next execution on Cleanup failure.
