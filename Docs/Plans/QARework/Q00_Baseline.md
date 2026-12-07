# Q00 — Freeze coverage and ownership

## Objective and approval

COMPLETE. On 2026-12-07 KST the user confirmed that the current project state is the QARework baseline. Use the user-confirmed normal operation of every currently placed test in L_PetCommands as the behavioral expectation. The frozen inventory covers the recorded source and asset inputs.

## Change targets and output contract

[ExpectedTests.json](../../../Scripts/QA/ExpectedTests.json) is a versioned acceptance manifest. It records the source inputs, Automation registrations, candidate named Functional Test identities, ScenarioId mappings, assertion references, prerequisites, environment requirements and migration roles. Unreal owns runtime discovery. A required scenario has one canonical candidate and may retain a wrapper ID as a legacy alias. An alias records shared scenario identity. Equivalence, eligibility by RHI and cutover require their own downstream decisions.

The English [project index](../../INDEX.md) and [testing reference](../../Reference/TestingAndDebugging.md) describe this inventory. [Architecture](Architecture.md) and [validation](Validation.md) govern later work. Q00 work is limited to inventory and documentation. The user-confirmed map expectation requires no new execution or comparison of route results.

## Current inventory

- **Automation:** 84 source-declared registrations. Retain 62 independent checks, including the 3 GameQA Foundation cases during coexistence. Record 17 PIE wrapper IDs as legacy aliases. Exclude 5 asset-authoring registrations from routine selection: P03 SetupAssets and P04–P07 SetupAssets.
- **Functional:** 18 named L_PetCommands actors, including T03b with no wrapper. The saved TestNamesEditor labels and object names agree with the loaded actors and Automation List. The manifest records object paths, scenario IDs, time limits, enabled flags and anchors. For example, the T04 Terrain label maps to ScenarioId T04cd_DisconnectedAndOffset and wrapper ID BornToEndure.PetAI.P04.PIE.Terrain.
- **Fixtures:** Preserve L_PetCommands, BP_FT_PetCommands, the Pilot DA and its StateTree, and the separate ST_PetTransitionProbe for probe checks. The Terrain runner requires PetAI_P04Fixture_IslandA, PetAI_P04Fixture_IslandB and PetAI_P04Fixture_NarrowLedge. The P07 builder declares a placed PetAI_P07Fixture_InteractionTarget. The interaction scenarios spawn their own APetTestInteractionTarget instances. Editor readback confirmed all three terrain labels and the placed P07 interaction target. The Pilot DA uses ST_PetCommand.
- **Test content and cook:** Both target declarations and module Build.cs files are provenance inputs. Config/DefaultGame.ini scans /Game/Maps and configured data locations. Test dependencies under /Game/Data and PetTest under /Game/Maps require the reference audit and actual Shipping/cook inspection at Q06. RunTests.ps1 and CompareResults.ps1 are future targets.
- **Historical exceptions:** The [Pet AI P00 record](../PetAIRework/P00_Baseline.md) documents FireBurningMigration and OperatingWeaponStatusMigration failures on b5341caf. Keep both in scope. Their result on this snapshot is unknown. Source-to-binary freshness is unknown. The discovery module identities are recorded in the manifest.
- **Scope of the freeze:** The [Pet AI index](../PetAIRework/INDEX.md) records P08/P09 as planned. Future changes to tests, fixtures, or access surfaces can be reconciled in a new manifest revision when delivered.

### Existing controls

| Role | Controls and preservation decision |
|---|---|
| Manual gameplay observation | Preserve attended game input, HUD/marker checks and ImGui access via the documented Alt+Q binding where supported. Future PetTest QA controls are outside this inventory. |
| Execution | Preserve RunSelected, RunAll, RetryFailed, Abort and Reset through coexistence. Search and display filtering preserve execution scope. |
| Diagnostics | Preserve status, live state, results, failure lookup and logs. ClearDiagnostics explicitly removes retained results. |

## Acceptance and verification TODO

- [x] Reconcile source registration IDs, the candidate ScenarioId set and the one-to-one legacy alias mapping.
- [x] Identify source-declared asset-authoring IDs and fixture references. Record historical weapon exceptions with original provenance.
- [x] Parse the JSON and verify distinct IDs, assertion symbols, the alias mapping, asset package paths on disk, input hashes and local documentation links.
- [x] Reconcile saved L_PetCommands tags with actor object paths, ScenarioId, enabled/editor-only flags, time limits, BP defaults, Pilot overrides and required fixture labels.
- [x] Reconcile the local Editor worker discovery list and record module identities. Automation List exposes IDs; the manifest retains declared flags from source and leaves per-mode eligibility for downstream qualification.
- [x] Resolve independent review findings for the current snapshot and freeze the approved baseline for Q01.

## Review and rollback

The independent review of the current snapshot confirmed the 84 Automation IDs, 18 map IDs and recorded input hashes. It identified missing shared weapon fixture dependencies and an imprecise executable-identity note. The manifest now includes the shared fixture, production asset and row inputs identified in source. R1 is closed for this snapshot following the shared-fixture and provenance corrections. Transitive asset auditing and execution-mode qualification remain downstream checks. With approval, roll back only the manifest and the Q00 documentation changes. Preserve Pet AI handoff records and prior evidence.

## Progress record

2026-12-07 KST · feat/pet-ai-system at dc4c709a9c15785fe05645b19ce585d320d2a6b5, with local Pet AI changes. The manifest records input SHA-256 hashes, including the saved map and relevant test-source files. Source inventory and documentation are available. An owned offscreen UE 5.8.4 Editor session read the saved registry tags, all 18 actors, the Blueprint and native class defaults, the Pilot DA and four fixture actors. Native Automation List matched 84 scoped Automation IDs and 18 map IDs with no missing, extra or duplicate IDs. Saved/Logs/BornToEndure.log records the list command at 2026.12.07-08.38.12:712 and the queue completion at 2026.12.07-08.38.23:067 with 0 tests performed. Module hashes identify the discovery host. Source-to-binary freshness remains unverified. Q00 is complete. Q01 consumes this manifest under its own phase approval. No tests ran during the freeze.

## Planning inventory seed

Literal IDs found in the targeted test source (not live discovery). P03 plus P04–P07 SetupAssets author or resave assets; never include them in ordinary groups. Dashboard-specific Foundation tests remain mandatory during coexistence.

| Source | Observed ID literals |
|---|---|
| Source/BornToEndure/Tests/PetActiveSkillTests.cpp | BornToEndure.Pet.ActiveSkill.Definition |
| Source/BornToEndure/Tests/PetAINavigationTests.cpp | BornToEndure.PetAI.P04.T04d.ReturnSettings, BornToEndure.PetAI.P04.T04d.RoamSettings, BornToEndure.PetAI.P04.T04e.MoveLifecycleDouble, BornToEndure.PetAI.P04.T04f.ArrivalPredicates |
| Source/BornToEndure/Tests/PetAITargetTests.cpp | BornToEndure.PetAI.P05.T05c.PoolReuseGeneration, BornToEndure.PetAI.P05.T05d.FailedTargetBackoff, BornToEndure.PetAI.P05.T05f.RoamFailureAndPriority, BornToEndure.PetAI.P05.T05g.PreStopProjectileLifetime, BornToEndure.PetAI.P05.T05m.TargetEligibility, BornToEndure.PetAI.P07.T07c.TargetLossAndStalePath, BornToEndure.PetAI.P07.T07f.UnsupportedAttackTarget |
| Source/BornToEndure/Tests/PetCommandDispatchTests.cpp | BornToEndure.Pet.CommandDispatch.T02a, BornToEndure.Pet.CommandDispatch.T02b, BornToEndure.Pet.CommandDispatch.T02c, BornToEndure.Pet.CommandDispatch.T02d, BornToEndure.Pet.CommandDispatch.T02e |
| Source/BornToEndure/Tests/PetCommandPolicyTests.cpp | BornToEndure.Pet.CommandPolicy.T01a, BornToEndure.Pet.CommandPolicy.T01b, BornToEndure.Pet.CommandPolicy.T01c, BornToEndure.Pet.CommandPolicy.T01d, BornToEndure.Pet.CommandPolicy.T01e, BornToEndure.Pet.CommandPolicy.T01m |
| Source/BornToEndure/Tests/PetDamageTests.cpp | BornToEndure.Pet.P03.DamageLifecycle, BornToEndure.Pet.P03.Element, BornToEndure.Pet.P03.ProjectilePool, BornToEndure.Pet.P07.HitResult |
| Source/BornToEndure/Tests/PetHealthTests.cpp | BornToEndure.Pet.P04.EnemyNearestTarget, BornToEndure.Pet.P04.Health |
| Source/BornToEndure/Tests/PetItemStatTests.cpp | BornToEndure.Pet.P02.ItemTransaction, BornToEndure.Pet.P02.StatContract |
| Source/BornToEndure/Tests/PetLifecycleTests.cpp | BornToEndure.Pet.P01.Lifecycle |
| Source/BornToEndure/Tests/PetStatusEffectTests.cpp | BornToEndure.Pet.StatusEffects |
| Source/BornToEndure/Tests/PetSynergyTests.cpp | BornToEndure.Pet.P06.Synergy |
| Source/BornToEndure/Tests/WeaponEffectTests.cpp | BornToEndure.Pet.P07.FireBurningMigration, BornToEndure.Pet.P07.OperatingWeaponStatusMigration, BornToEndure.Pet.P07.WeaponAreaCapacity, BornToEndure.Pet.P07.WeaponAreaDamage, BornToEndure.Pet.P07.WeaponAreaLifecycle, BornToEndure.Pet.P07.WeaponAttackLease, BornToEndure.Pet.P07.WeaponEffectDispatch, BornToEndure.Pet.P07.WeaponEffectRuntime, BornToEndure.Pet.P07.WeaponEffectValidation, BornToEndure.Pet.P07.WeaponExplosion, BornToEndure.Pet.P07.WeaponPreparation, BornToEndure.Pet.P07.WeaponPreparedCommit |
| Source/BornToEndurePetAITests/PetAIDirectCommandTests.cpp | BornToEndure.PetAI.P07.T07b.GuardNavUnavailable, BornToEndure.PetAI.P07.T07h.InteractionLifecycle |
| Source/BornToEndurePetAITests/PetAISkillExecutionTests.cpp | BornToEndure.PetAI.P06.T06a.FocusEligibilityAndAutoSkill, BornToEndure.PetAI.P06.T06c.AbnormalTerminationAndSyncCast, BornToEndure.PetAI.P06.T06d.SkillReplacementDuringCast, BornToEndure.PetAI.P06.T06e.StopSkillPolicyTable, BornToEndure.PetAI.P06.T06f.SelfSkillAndAttackResume |
| Source/BornToEndurePetAITests/PetAIWorldScenario.cpp | BornToEndure.PetAI.P04.PIE.Boundary, BornToEndure.PetAI.P04.PIE.Return, BornToEndure.PetAI.P04.PIE.Roam, BornToEndure.PetAI.P04.PIE.Terrain, BornToEndure.PetAI.P04.SetupAssets, BornToEndure.PetAI.P04.T04e.LateExitState, BornToEndure.PetAI.P05.PIE.FreeRoam, BornToEndure.PetAI.P05.PIE.GuardCombat, BornToEndure.PetAI.P05.PIE.TargetRetention, BornToEndure.PetAI.P05.SetupAssets, BornToEndure.PetAI.P06.PIE.T06b_CastProtection, BornToEndure.PetAI.P06.PIE.T06e_StopSkillTactics, BornToEndure.PetAI.P06.PIE.T06g_SkillApproachInvalidation, BornToEndure.PetAI.P06.SetupAssets, BornToEndure.PetAI.P07.PIE.T07a_DirectAttackTactics, BornToEndure.PetAI.P07.PIE.T07b_GuardDirectAttackBatch, BornToEndure.PetAI.P07.PIE.T07d_RecallReplacementAndSkill, BornToEndure.PetAI.P07.PIE.T07e_AttackDuringAutoReturn, BornToEndure.PetAI.P07.PIE.T07g_DirectInteractionPriority, BornToEndure.PetAI.P07.PIE.T07h_InteractionCancellation, BornToEndure.PetAI.P07.PIE.T07i_SkillGuardInteractCrossover, BornToEndure.PetAI.P07.SetupAssets |
| Source/BornToEndurePetAITests/PetStateTreeExecutionTests.cpp | BornToEndure.Pet.P03.SetupAssets, BornToEndure.Pet.P03.T03a.BTSTCoexistence, BornToEndure.Pet.P03.T03c.PreloadFailure, BornToEndure.Pet.P03.T03d.BrainOwnershipLifecycle, BornToEndure.Pet.P03.T03e.EventAndSameLeaf, BornToEndure.Pet.P03.T03f.FourPetInstanceDataIsolation |
| Source/BornToEndurePetAITests/QA/GameQATestTypesTests.cpp | BornToEndure.QA.Foundation.DashboardFilter, BornToEndure.QA.Foundation.DashboardPresentedState, BornToEndure.QA.Foundation.StateContract |

The existing native prefix is `Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_`. Historical log leaf suffixes were T03b, T04_Boundary, T04_Return, T04_Roam, T04_Terrain, T05a_TargetRetention, T05b_GuardCombat, T05e_FreeRoam, T06b_CastProtection, T06e_StopSkillTactics, T06g_SkillApproachInvalidation, T07a_DirectAttackTactics, T07b_GuardDirectAttackBatch, T07d_RecallReplacementAndSkill, T07e_AttackDuringAutoReturn, T07g_DirectInteractionPriority, T07h_InteractionCancellation and T07i_SkillGuardInteractCrossover. Associate by the actor's ScenarioId and runner branch (e.g. T04_Terrain → T04cd_DisconnectedAndOffset → P04.PIE.Terrain). Do not derive object names from labels. Raw logs explicitly show BP_FT_PetCommands_C_1 running in Editor World.
