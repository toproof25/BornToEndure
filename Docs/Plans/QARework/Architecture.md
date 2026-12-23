# Execution architecture and evidence

## Current map behavior and historical world-selection evidence

The user confirms that all tests currently placed in L_PetCommands run as intended in the existing workflow. Preserve those scenarios, fixtures and assertions. The following logs describe earlier invocations and explain which world-selection branch to inspect if a migration route fails.

The historical Execution.log equivalent, Saved/Logs/BornToEndure.log, contains explicit native actor failures for FT_PetCommands_T04_Boundary, Return, Roam and Terrain at the missing-GameInstance guard. The P03-Functional-Retry.log contains a successful raw T03b. P07_Verification_Final.log contains successful P07 wrapper results. These runs exercised different paths. They cannot establish raw-to-wrapper equivalence.

In the installed Engine/Source/Developer/FunctionalTesting/Private/FunctionalTestingModule.cpp, OnGetAssetTagsForWorld writes TestNames or TestNamesEditor with actor label, object name and tags. GetMapTests derives a display path and a command containing package and object name; check saved tags after placement/rename. Private/Tests/ClientFuncTestPerforming.cpp registers both complex ProductFilter tests under Project.Functional Tests. FClientFunctionalTestingMapsEditor::RunTest can reopen the map in the Editor, find the named actor, and request PIE via AutomationOpenMap when IsEditorOnlyLoadedInPIE() or the non-editor-only class condition holds. Unnamed map entries do not take that named-actor branch. Engine/Source/Runtime/Engine/Classes/GameFramework/Actor.h defaults the virtual predicate to false. The Q00 snapshot had no Pet override. The saved Blueprint instance properties and tags were read back during Q00.

FStartFTestOnMap appends start/wait work (FunctionalTestingHelper.cpp). RunTestOnMap picks the first PIE or Game context, otherwise GWorld. UFunctionalTestingManager::TriggerFirstValidTest waits for initialized actors, navigation build, controller and pawn/spectator in gameplay, but bypasses those checks in Editor World. The manager starts a matching actor, observes finish and calls CleanUp via NotifyTestDone. AFunctionalTest::FinishTest reports Invalid/Failed as errors. Manager idleness alone does not prove the right actor started or cleanup succeeded. No multi-PIE support is assumed.

Before Q01, Source/BornToEndurePetAITests/PetAIWorldScenario.cpp owned both routes. APetCommandsFunctionalTest::StartTest passes its own world, scenario, pilot asset, time limit and anchor to FPetAIWorldScenarioRunner. Tick progresses the runner; FinishTest, CleanUp and EndPlay close the lifecycle. StartScenario rejects navigation cases without a GameInstance. Other cases can create an owned standalone GI/world; PrepareWeaponFixture needs the GI item subsystem and a private weapon table. Missing terrain labels set Skipped. Cleanup invalidates pending spawn, removes owned Pets, actors and result bindings, releases resources and shuts down owned worlds. The actor's CleanUp discarded the bool. Inspect terminal, partial-start and abort paths independently.

Before Q01, FRunPetP04PIEScenario waited for GEditor->PlayWorld and HasBegunPlay, could borrow the Return actor or default position/asset, started a separate runner, ticked it and turned skipped results into warnings. Seventeen literal P04–P07 wrappers load L_PetCommands, FStartPIECommand(false), run, then FEndPlayMapCommand. Q00 must include T03b, which has a native actor and no matching wrapper in this set. FBornToEndurePetAITestsModule registers world tick/cleanup and per-world ImGui draw, discovers actors, queues commands and calls RunTestOnMap; QA/GameQADashboard draws caller-owned snapshots. Removing the renderer alone would leave orchestration active.

## Q01 routing and lifetime

This section records Q01 while both legacy routes still existed. Q05 removed the wrapper and automated ImGui entry. The current named-actor and manual-debug boundaries are documented in [Testing and Debugging](../../Reference/TestingAndDebugging.md#named-native-pet-functional-tests-q01).

The Q00 build had no Pet PIE predicate override. On that build both the Blueprint-generated and native placed actors reached the Editor-world path. The class check follows the Editor-only native class/package, even with the instance's Editor-only actor property cleared. Q01 implemented `APetCommandsFunctionalTest::IsEditorOnlyLoadedInPIE()`. The candidate named route subsequently resolved the 18 Q00 actors in gameplay PIE on the identical saved map. Use the [Q01 record](Q01_NativeWorld.md) for individual outcomes and outstanding qualification.

At the scenario boundary, the actor and legacy wrapper validate the expected package, single standalone PIE context, actor, Pilot DA and map readiness. They use the same runner assertions. The wrapper no longer substitutes a different actor, position or fixture. Terminal diagnostics preserve the attempt identity and distinguish assertion completion from cleanup and from Unreal's final verdict. A failed cleanup blocks subsequent starts in the same PIE world.

The native actor accepts a matching named Automation leaf in a PIE world started while a named L_PetCommands leaf was active. Apply this qualification only with one operator and an idle Editor at run start. The native controller itself can request the end of active PIE when it stops or completes and Keep PIE Open is disabled. The actor guard controls scenario execution. It cannot change the controller's session ownership behavior. The actor listens for the Automation attempt's end after actor preparation begins. The ImGui adapter explicitly authorizes its own actor preparation. An engine timer that reaches the actor after the Automation attempt has ended therefore has no permission to start a scenario. UE can wait for some prerequisites before the actor itself enters preparation. Retain separate worker/watchdog evidence for that stage. For the wrapper, request PIE teardown only when the recorded world still matches the active one.

## Target ownership

The manager's Editor-world bypass is visible in the retained log as “Running BP_FT_PetCommands_C_1 in Editor World” followed by the Boundary failure. Saved tags include enabled, non-external actors on this collection path, so inspect saved package metadata as well as live placements. A label stabilizes the reported leaf; the object name selects the actor. For cancellation, SAutomationWindow calls FAutomationControllerManager::StopTests, which clears distribution, stops report scheduling and sends FAutomationWorkerStopTests. A Ready controller is insufficient evidence that an actor's pending async work, delegates or fixtures have been released. Q01/Q04 must observe that separately.

```mermaid
flowchart TD
    UI[Tools > Test Automation] --> Controller[Native discovery and selection]
    CLI[UnrealEditor-Cmd] --> Controller
    Controller --> Logic[Automation or Spec in compatible context]
    Controller --> Actor[Named map actor in single PIE world]
    Actor --> Ready{World and fixtures ready?}
    Ready -->|Yes| Runner[Pet runner owns scenario and assertions]
    Ready -->|No| Block[Record environment failure]
    Runner --> Clean[Finish and verify cleanup]
    Clean --> Report[Native events and complete log]
    Block --> Report
    Logic --> Report
    Report --> Summary[Local summary and comparison]
```

First observe which world the unmodified named actor enters through each required native route. Preserve working routing. If a required route selects an ordinary Editor world, confirm that the CDO, BP generated class and placed instance take the documented editor-only branch. In that case, propose overriding bool APetCommandsFunctionalTest::IsEditorOnlyLoadedInPIE() const to return true and recheck the actual first world. No Engine patch, new PIE manager, Runtime-to-Editor dependency or test UCLASS rename. Select named actors only in group manifests. Verify map package after stripping PIE prefix, WorldType, begun play, GI/item subsystem, pilot DA, actor ID, expected pawn, scenario-specific nav data and reachable/disconnected projections. Set bounded condition waits under existing case budgets; time out with the unmet predicate. Never synthesize GI/nav to satisfy a representative-world check. Retain isolated initialization only for an explicitly isolated test caller proven to need it. Reject ambiguous world or a busy interactive session before starting. Do not end someone else's PIE. If native selection cannot meet these conditions, keep wrappers and pause retirement for a reviewed route change.

Assign an attempt ID before prerequisites can fail. Emit scenario/actor path, world, test ID, stage and final assertion outcome separately from cleanup. Fence callbacks by world and execution ID, release on cancellation/EndPlay, make cleanup idempotent, preserve first error. On unsafe cleanup, poison that execution environment before another scenario may spawn anything. Stop queued work where supported; otherwise subsequent leaves must fail closed before scenario start. Verify zero new scenario starts. Only reuse after verified teardown and fresh environment. UI stop and forced process termination have distinct evidence outcomes. Reject duplicate start or a stale terminal event. Engine owns scheduling; this guard belongs at the scenario boundary.

## Coverage and extension decisions

| Layer / tool | Use, environment and cost |
|---|---|
| Automation Tests / Spec | Adopt existing simple tests for cheap deterministic policies, items/stats, attack math and Pet command arbitration. Optional Spec for genuinely independent parameterized behavior. No wholesale conversion. |
| Isolated-world integration | Adopt for damage dispatch, equipment, projectile/pool leases, enemies/status, player components and delegates. Own GI/world only when needed, initialize subsystems, tick latent work and release in reverse order. Moderate setup cost. |
| Functional Testing / latent PIE | Adopt for AI/navigation, collisions, interacting combatants and world/game-flow fixtures. Tests own setup, assertions and teardown. Latent commands await predicates. Map lifecycle dominates cost. |
| End-to-end / UI | For travel, UI/input focus, HUD and player interaction, use normal RHI and actual viewport/input. Manual until the input path is repeatable. Defer Automation Driver to a demonstrated Slate case. Screenshot Comparison requires a stable visual reference and hardware/render settings. Neither proves gameplay state by itself. |
| Stress, soak and performance | Separate repeated lifecycle, pool and frame-time budgets by device/build/RHI and sample window. Use Insights for measured traces; defer Content Stress Tests until there is a content-loading risk. Legacy benchmark actors alone do not qualify a performance profile. |
| Test Groups | Adopt Engine config groups shared by window and CLI; controller owns filtering and execution. Full eligible coverage spans multiple environment runs. |
| Low-Level Tests | Defer separate target/harness until an engine-independent library justifies its maintenance. |
| Gauntlet / CI | Defer multi-process packaged orchestration until manual release checks or repeated workload justify automation. |
| Gameplay Debugger, Visual Logger, ImGui | Debug/manual observations, AI path diagnosis and bug reproduction. Never prerequisites for assertions or cleanup. |

System owner adds a permanent behavior ID, test declarations in the existing owning module, fixture prerequisites, required checks and fail/cleanup outcomes. Use BornToEndure.<System>.<Behavior> for new code leaves; preserve existing IDs. Use frozen map package and actor label for native fullTestPath and immutable ScenarioId for log correlation. Preserve object names for invocation and BP references. Keep a reviewed one-to-one alias mapping for retired wrappers; changed assertions require a new contract revision. Add the leaf to eligible groups and update the verification manifest in the same change. Engine flags describe worker compatibility (e.g. EditorContext); they do not establish PIE, an initialized GI or GPU support.

Use Source/BornToEndure/Tests/WeaponEquipTestFixture.h::InstallEffectlessWeaponFixture only when effects are outside the assertion. It duplicates a weapon into a test-owned table and retains a strong reference. Preserve real effects in effect/damage tests. Follow WeaponEffectTests.cpp and PetDamageTests.cpp for the second consumer. Share only proven fixture setup or evidence selection across systems. Avoid a common base actor, new Runtime dependency, generic combat runner or standalone QA module.

## Source boundaries

Project ownership verified from BornToEndure.uproject, Source/{BornToEndure,BornToEndurePetAITests}/*.Build.cs, runtime Tests and the Editor module above. The Editor test module privately depends on UnrealEd and NavigationSystem and publicly on FunctionalTesting and BornToEndure. Q05 removed its private ImGui dependency. The Runtime module retains its independent ImGui dependency. Content/Tests/PetAI contains L_PetCommands.umap, BP_FT_PetCommands.uasset and ST_PetTransitionProbe.uasset. Config/DefaultGame.ini asset scanning alone gives no production cook exclusion guarantee. Inspect cook manifests and asset references at Q06.

Consulted [project index](../../INDEX.md), [module architecture](../../Architecture.md), [testing reference](../../Reference/TestingAndDebugging.md), [environment](../../Reference/DevelopmentEnvironment.md), [Pet system validation](../../Systems/PetAIAndCommands.md), [Pet AI index](../PetAIRework/INDEX.md), [P08 obligations](../PetAIRework/P08_InputAndImGui.md), [historical dashboard design](../GameQAFramework.md), root AGENTS.md and its seven routed instruction documents. The environment reference's ten discovered PetAI entries are a dated subset. Neither that snapshot nor older JSON exports define today's inventory. No Editor connection, asset mutation, setup, build or runtime test was performed for planning. Inspect exact asset properties and live UI under phase approval.
