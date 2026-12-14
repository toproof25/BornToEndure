# P04 — Asset migration and world proof

[Plan index](INDEX.md) · [Scope register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration) · [Decisions](ExecutionPlans/P00_ChangePlan.md#7-decision-table)

## Required Context

Use [the preceding output contract](P03_EnemySystem.md#output-contracts) and [its progress record](P03_EnemySystem.md#progress-record). Confirm compatible P03 defaults, [asset definitions and representative rows](DataAndAssetDesign.md), [P00 live readings](P00_Discovery.md#editor-and-data), [P02 proof](P02_AttackAndEffectExtension.md#extension-proof) and current [Editor environment](../../Reference/DevelopmentEnvironment.md).

## Objectives

Author and cold-read the registered packages. After Slime/Cactus pass, hash production source, add Runner via the two DTs only and compare source plus core hashes. Verify the new row by typed load, real weighted spawn, motion, contact, damage, disappearance and payout. Confirm no shader/material, mesh, table, soft reference, primary ID, BP compile or save error. Hold only affected content on material incompatibility or unresolved failures.

## Editor route after approval

Use coordinated project ue-mcp. Recheck project, map, PIE, dirty packages, source control protection and live schemas after the reflected rebuild. P00 discovered `asset.create_data_asset`, `asset.set_property`, `asset.add_datatable_row`, `asset.set_datatable_row`, `blueprint.set_class_default`, `blueprint.compile`, `asset.save` and `level.create/place_actor/set_actor_property/set_world_settings/save`. No write was tested. Apply to the registered targets only. Use supported UE 5.8 Editor APIs in the scoped Editor test fixture for typed row authoring, volume building or exact object naming if dedicated tools cannot round-trip them. Keep authoring separate from routine tests. Capture preimages and returned rollback information. Check per-item success, compile diagnostics, scoped saves, cold readback, full typed Asset Manager IDs/bundles, references, validation and dirty state. No broad save, binary rewriting or guessing on disconnect. Preserve the current map and all other sessions.

## Migration batches

| Order | Targets | Required readback before continuing |
|---|---|---|
| A. Preflight | Current map, placed director and spawners, enemy BPs, both tables, curve table and old DAs | Record package identity, pre-existing dirty state, typed values and references. Confirm no conflict or name collision. |
| B. Presentation | Create `DA_Enemy_Slime` and `DA_Enemy_Cactus` under `/Game/Data/Enemies` | Verify primary type and name, Game bundle, mesh, skeleton, walk asset, transform, material slots, hit, death, aura and pickup references. |
| C. Shared BPs | Active GameMode, common character, director and spawner from the register | Resolve all six handles, controller and collision settings, data links and spatial defaults. Compile and inspect diagnostics and resolved defaults. |
| D. First two rows | Add `Enemy_Slime` and `Enemy_Cactus` in `DT_EnemyData`. Wire Wave_01 and Wave_02 in `DT_EnemySpawnWave`. | Validate both with the actual runtime loader and permitted fixture. Keep historical references valid while staging Wave_03. |
| E. Variant proof | Freeze source and package identities, then add `Enemy_SlimeRunner` and the final Wave_03 mix | Diff only the two tables for this proof. Reuse Slime DA. Verify no C++, BP, resolver, new DA or row-name branch. Compare cold-loaded values and actual selected row. |
| F. World evidence | Save the isolated map and named tests. Reopen the approved gameplay map. | Ensure placements and object names persist, navigation is usable, the original four spawners resolve their data, and the gameplay map has no new test references. |

Treat D and E as one migration for activation. Stage the terminal flag coherently before running the final content validator. Keep intermediate simulations in isolated fixtures. Do not publish or test a partially authored production sequence as a complete migration.

## Test world

Target `/Game/Tests/Enemies/L_EnemyCombat`. Use a saved native actor for each independent scenario.

Create only the test map above, using the gameplay mode, one PlayerStart (0,0,110), a blocking `/Engine/BasicShapes/Cube` floor (0,0,-50) scale (120,120,1), one NavMeshBoundsVolume centered (0,0,250) with 12000 × 12000 × 1000 cm bounds, one BP_EnemySpawnDirector (0,0,0) and two BP_EnemySpawner actors at (±2500,0,100). Labels `EC_Start`, `EC_Floor`, `EC_Nav`, `EC_Director`, `EC_East` and `EC_West` respectively. Place four native `AEnemyCombatFunctionalTest` actors in the order below at (0,4000,100), then +200 cm X spacing. All unlisted transforms are zero rotation and unit scale. Build navigation and verify saved object names, labels, scenario identity, reachability and no manual actors. Use transient obstacles and hostile doubles owned by the test. Check production references now and verify cooked isolation in P05.

Proposed leaf prefix `Project.Functional Tests.Tests.Enemies.L_EnemyCombat.` plus these exact saved actor names. Confirm live discovery against the package and invocation identity before recording final IDs.

| Actor | Required observable result |
|---|---|
| `FT_EnemyCombat_Waves` | Normal and forced-enhanced spawns, Runner, two origins, six curve values, real nav/obstacle, skip, active cap, no old callback or broken reuse. |
| `FT_EnemyCombat_Contact` | Pursuit, enter/stay/exit/re-enter, wall and vertical separation, nearest valid Player/Pet, speed changes, stun/resume, invincibility recovery, player death and Downed. |
| `FT_EnemyCombat_Chain` | Real projectile, Pet skill and persistent area, independent hostile double, one explicit explosion → burn chain, owner loss, pool reuse, exact tick times within frame tolerance and no root retrigger. |
| `FT_EnemyCombat_Rewards` | Player and Pet lethal paths, simultaneous DoT/direct hits, one confirmation, zero corpse, exact XP/gold/bonus and Pet totals, despawn and pickup cleanup. |

Record both object path and actor label, then compare actual scenario and execution ID against the selected native leaf. Collect positive evidence of readiness, real overlap/navigation, assertions, timeout or cancellation and teardown. Verify cancellation during load and during active contact, followed by a clean rerun.

## Verification and review

Use the [PowerShell setup](Validation.md#commands-and-evidence-key). Build Development Editor, register and discover the Content leaf and four actors. Select Content by exact ID and each named Enemy leaf once with `-Tests` and `-RHI NormalRHI`. Check the actual world and terminal evidence. Include Pet controls only for changed dependencies.

- [x] Cold-load every changed package and all indirect references, including content reachable only by primary ID. Reconcile the retained Batch A–E reads and the final map report.
- [ ] Compare stat, scale, gait, marker, status, death and reward observations across normal and Swift lives. Carry the attended portion into P05.
- [x] Reuse the [P02 fixture-only extension proof](ExecutionPlans/P02_ChangePlan.md#final-production-freeze) and the table-only variant diff in the progress record.

## Output Contracts

P05 receives saved package paths, reference and validation reports, the P02 proof link and table-only comparison, stable test IDs, native run identities, placeholder inventory and attended checks still required.

## Failure and recovery

On disconnect, read back the target before deciding whether to retry. Quarantine failed batches and use only authorized package recovery with protected preimages. Keep prior user edits and original diagnostics intact. An unresolved reference or missing PIE observation remains open.

## Progress Record

**2026-12-13 KST — saved content Focused-Tested; Functional world work in progress.** Project-scoped ue-mcp opened UE 5.8 offscreen on `PetTest` with no PIE or dirty packages. The placed Director and four spawners were read back. A host temporary backup of the six pre-existing target packages was verified by SHA-256 under `BTE-P04-preimages-c09ec70376af42bf8f90d2084c711450`.

- Saved `DA_Enemy_Slime` and `DA_Enemy_Cactus` in `/Game/Data/Enemies` after a successful two-item transient dry run. Read back the mesh, animation, aura, pickup and transform references, then verified saved registry dependencies. The initial mesh offset uses the common 88 cm capsule half-height. Feet, facing, animation speed and cue quality remain rendered checks.
- Bound and saved Attack, Defense and Speed handles in `/Game/Core/BP_BornToEndureGameModeBase`. Compile passed with zero errors and warnings. Existing Health, Exp and Gold handles and all six 30-key curve rows were read before this edit. Other Blueprint packages were inspected without saving.
- Added Slime and Cactus definition rows and migrated the first two waves. The first row write rejected UE export text for the tag. Readback confirmed no row was created, and the retry used the direct `Combat.Element.Normal` tag name. The historical `Test_1`–`Test_3` rows retain their typed IDs and native compatibility defaults.
- Added `Enemy_SlimeRunner` and the explicit final `Wave_03` mix as a separate table-only batch. Readback confirmed Runner reuses `EnemyData:DA_Enemy_Slime`, has 390 cm/s base speed and appears at weight .34. The 239-file fingerprint comparison changed only the two named tables across this batch.

```json
{"scope":"P04-table-only-variant","compared":239,"changes":{"DT_EnemyData":["B5958768934FECD834B103753872D4B06653B27A57D150DF5A8A2CA31B7AE9A8","97265B3EE7B4EFBE500F10A159EE28DD1459186F56006572A1864BB01DF8CC28"],"DT_EnemySpawnWave":["1735CD0F5AC90B3008C2D32150DC08E77526DEB47694F8B2DDB6F32E68CFC5E5","F84220C9E3DF1DD78B7EC062793C53351B8030DEC632C30254318892E2489E5A"]},"productionSourceChangesInVariant":0,"coreAssetChangesInVariant":0}
```

The exact native Content check covers cold data and typed bundle loading. The saved Functional map, four actor outcomes, cancellation and runner negatives remain pending before P05 integration. Follow the [handoff fields](IntegrationAndTraceability.md#handoff-fields).


### Saved package verification

`BornToEndure.Enemy.Content` cold-loaded the two tables, the two EnemyData Game bundles and the gameplay Mode CDO. It verified historical row IDs/defaults, the final marker and all six curve handles. The initial compile required the concrete Niagara type include. The subsequent ordinary build updated the Runtime DLL only, and the native runner blocked on the older Editor test DLL timestamp. A coordinated Development Editor build relinked both modules, then the retained retry passed.

```json
{"scope":"P04-saved-content","target":"BornToEndureEditor Win64 Development","build":"succeeded","firstCompileError":"C2680: UNiagaraSystem was incomplete in EnemyDataTests.cpp","firstRun":"20261213T041803581Z-ExplicitTests-cf8373e4","firstRunStatus":"blocked by build freshness","retry":"20261213T042653928Z-ExplicitTests-b00045ac","expected":1,"completed":1,"passed":1,"warnings":0,"errors":0,"assertions":"Passed","cleanup":"Passed"}
```

[Blocked attempt](../../../Saved/QA/Runs/20261213T041803581Z-ExplicitTests-cf8373e4/Summary.json) · [Retry summary](../../../Saved/QA/Runs/20261213T042653928Z-ExplicitTests-b00045ac/Summary.json) · [Retry index](../../../Saved/QA/Runs/20261213T042653928Z-ExplicitTests-b00045ac/index.json).


### Functional world checkpoint

The Editor-only `AEnemyCombatFunctionalTest` class for the named Waves scenario compiled and linked in Win64 Development Editor. The run on those binaries again passed the exact Content leaf. See the [settlement follow-up record](ExecutionPlans/P03_ChangePlan.md#2026-12-13-kst--settlement-follow-up-during-p04) for the shared run. Two earlier build attempts for this checkpoint were stopped after their action graphs expanded to 609 and 524 actions. The coordinated retry used UnrealBuildTool's `-NoUBTMakefiles -ForceUnity` flags and completed.

```json
{"scope":"P04-functional-world","wavesSource":"compiled","mapSaved":false,"namedActorsSaved":0,"nativeFunctionalSelected":0,"nativeFunctionalCompleted":0,"p05Entry":"waiting for P04 world evidence"}
```

Resume at batch F. The map package `/Game/Tests/Enemies/L_EnemyCombat` is absent at this checkpoint. The Waves actor still requires placement, saved identity, native registration and actual NormalRHI PIE evidence. Contact, Chain and Rewards scenarios and their required world, cancellation, rerun and cleanup evidence remain pending. Rendered gait, cue quality and real Runner selection remain unverified.

### Batch F saved world

Development Editor built with the standard incremental command. The project ue-mcp endpoint identified the correct project and reported the Editor disconnected. The dedicated placement action did not expose brush geometry. The separate UE 5.8 Editor test-module authoring path saved `/Game/Tests/Enemies/L_EnemyCombat` and found a connected nav path from each requested origin to the center. The initial cold read found that the east and west spawner transforms had not persisted. A scoped Editor API repair set both instance transforms after retaining a SHA-256-verified preimage. A fresh Editor opened `PetTest` and loaded the test map from disk. The retry passed the saved mode, floor, volume, spawners, actor paths, labels, scenarios and transforms. The `PetTest.umap` SHA-256 was identical before and after both mutation sessions.

[Authoring report](../../../Saved/QA/EnemyCombatAuthoring/20261213T104001022Z-SetupAssets/index.json) · [First cold read](../../../Saved/QA/EnemyCombatAuthoring/20261213T104040196Z-WorldReadback/index.json) · [Origin repair](../../../Saved/QA/EnemyCombatAuthoring/20261213T104307379Z-RepairOrigins.SetupAssets/index.json) · [Cold read retry](../../../Saved/QA/EnemyCombatAuthoring/20261213T104327949Z-WorldReadback/index.json).

The four exact selectors are declared in `BTEEnemyFunctional` and the expected manifest. The test directory is excluded from cooking by project settings. The [authoring guide](../../Guides/EnemyAuthoring.md) covers the saved-data workflow and attended presentation checks.

The first explicit invocations stopped at the runner's conservative cross-module header timestamp check. The runner's normal `-Build` route confirmed current UBT outputs without forcing a relink. `BornToEndure.Enemy.Content` passed 1/1 with zero warnings and errors and verified cleanup. [Content retry summary](../../../Saved/QA/Runs/20261213T104437628Z-ExplicitTests-874268d8/Summary.json).

The first NormalRHI session discovered and started all four exact leaves with matching saved names, live PIE actor paths and distinct attempt IDs. Chain, Contact and Rewards stopped during Pet startup because the synchronous fixture path lacked the production start-weapon lease. Waves started 50 lives but did not meet its transition criteria and reported an invalid `Custom` collision profile lookup. All four reported cleanup passed and assertions failed. The fixture now requests asynchronous Pet preparation through the Player's Pet Manager. Placement queries now use the actual capsule channel and response container, including Blueprint overrides. [First NormalRHI summary](../../../Saved/QA/Runs/20261213T104513105Z-ExplicitTests-0d0aac2c/Summary.json).

The next NormalRHI session passed Rewards. Waves observed both origins and twelve AI movement requests with zero planar velocity. Contact timed out, and Chain did not register a physical hit from the native bullet. The floor now explicitly blocks the project's Gameplay channels, and Chain uses the starter weapon's gameplay projectile class. Fresh Editor readback passed after correcting floor collision. [NormalRHI retry](../../../Saved/QA/Runs/20261213T105010611Z-ExplicitTests-9cdc0fe6/Summary.json) · [Floor repair](../../../Saved/QA/EnemyCombatAuthoring/20261213T105445735Z-RepairFloor.SetupAssets/index.json) · [Floor and map readback](../../../Saved/QA/EnemyCombatAuthoring/20261213T105506352Z-WorldReadback/index.json).

Three synthetic exact Enemy leaf reports exercised the runner's existing structured result fallback. With native `Success`, missing assertions and missing cleanup each produced `incomplete`, and failed cleanup produced `failed`. Summaries are retained under the host temporary folder `BTE-P04-Negative-5da6b7a5b5bf47c48a4ca0846dbd0f12`.

The isolated NormalRHI Contact cancellation probes requested native Editor PIE teardown immediately after queuing Pet preparation and again in a fresh run after the first contact hit. The two native reports carry their own attempt IDs and record `Outcome=Aborted Assertions=Incomplete Cleanup=Passed`. Both Automation leaves failed as expected even though the Editor processes exited normally. [Loading cancellation](../../../Saved/QA/EnemyCombatAuthoring/20261213T105608874Z-CancelLoading/index.json) · [Active contact cancellation](../../../Saved/QA/EnemyCombatAuthoring/20261213T105635820Z-CancelActiveContact/index.json).

Chain, Contact and Rewards subsequently passed with zero native errors or warnings. Contact reached Player death and Game Over after the UI-only input route began checking Slate focus support. The grouped run exposed Unreal's same-map PIE reuse in Waves. Its Player was still at the preceding Rewards pickup position after the earlier Contact death. Each actor now requests teardown of its own test PIE after recording its terminal result. [NormalRHI three-leaf evidence and Waves failure](../../../Saved/QA/Runs/20261213T110219747Z-ExplicitTests-f90f652a/Summary.json).

The final world readback confirmed saved Recast tile bounds, the Director's two DataTables and enemy class, and all saved actor identities and transforms. The first extended readback had counted generator-owned tiles, which are unavailable in a cold package. It now inspects the serialized Recast tiles. [Final cold readback](../../../Saved/QA/EnemyCombatAuthoring/20261213T110543076Z-WorldReadback/index.json).

The Development Editor build and exact four-leaf NormalRHI run passed. Waves observed ordinary and forced Swift spawns, actual Runner selection, pursuit from the isolated test world, blocked placement and pool reuse at a peak of 50. The four native terminal events identify distinct attempts and the correct saved actor, scenario and PIE package. The final test map SHA-256 is `0DCE62BD9DA813E0325E2AB94391F52A1260DC7CEAA6E77880D32AA1C90767F4`. [Run summary](../../../Saved/QA/Runs/20261213T110604569Z-ExplicitTests-7fd7620d/Summary.json) · [Native events](../../../Saved/QA/Runs/20261213T110604569Z-ExplicitTests-7fd7620d/index.json).

**2026-12-13 KST — Batch F Focused-Tested.** On the final code, the loading and active-contact cancellation probes again reported `Aborted` with verified cleanup. A fresh exact Contact run passed 1/1 with zero warnings and errors after both cancellations. P05 can consume the saved world, Content pass, four exact NormalRHI passes and cancellation evidence. Carry forward attended foot placement, facing, gait, Swift marker, material and cue quality, including hit, death and pickup audio. [Final loading cancellation](../../../Saved/QA/EnemyCombatAuthoring/20261213T144419600Z-CancelLoading/index.json) · [Final active-contact cancellation](../../../Saved/QA/EnemyCombatAuthoring/20261213T144539422Z-CancelActiveContact/index.json) · [Clean Contact rerun](../../../Saved/QA/Runs/20261213T144614610Z-ExplicitTests-ad4dba20/Summary.json).
