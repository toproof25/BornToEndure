# P02 — Attack and effect extension execution plan

**P02 passed independent R2 on 2026-12-13 KST.** P01 entered this phase with a passing independent R2 and [93/93 final Regression](P01_ChangePlan.md#recovery-and-final-r2-follow-up--2026-12-13-kst). Worktree `feat/pet-ai-system` at `b61317b` contains the verified P01 and P02 changes and earlier Pet, QA and package edits. The user approved continuation through P05.

[Phase](../P02_AttackAndEffectExtension.md) · [Combat contract](../CombatContract.md) · [Traceability](../IntegrationAndTraceability.md) · [Native QA](../../../Reference/TestingAndDebugging.md#reviewing-a-native-run)

## Contracts and scope

- Keep P01 as the HP commit authority. Damage requests carry an immutable source team and source instance where available, and a generation-bound target. Keep release, cast, target identity and in-flight resource ownership through callbacks. Native hostile receivers opt in without Enemy inheritance. Preserve existing Enemy death callbacks and the legacy Pet radar.
- Keep the serialized effect bindings and definition types. Move effect-specific validation and behavior into native virtual methods. The executor retains selection, probability and once-only emission. The post-hit context offers bounded queries, status, impulse and child delivery. PerAttack status reuses the roll on each eligible target. Direct hit, descendant and tick each preserve the correct attack, lineage, impact and asset ownership.
- Keep depth 4, 32 derived specs, 128 requests with root protection and 64 accepted targets per query. Share 32 delayed-emitter admissions across a root and its descendants. Each area uses at most 256 ticks at its stored depth, checks generation and owns its slot until teardown. Preserve gameplay on missing optional cues. Keep equipped-instance cooldown state across delays and refuse that scope in skill-only graphs.

Runtime paths are relative to `Source/BornToEndure`. Paired names identify `.h` and `.cpp`.

| Targets | Work |
|---|---|
| `Data/CombatDamageEvent`, `Data/CombatTypes.h`, `Combat/CombatReceiver.h`, `Combat/CombatHitResolver`, `Component/CombatStatusEffectComponent.cpp`, `Character/Enemy/BaseEnemyCharacter.h/.cpp`, `Character/Pet/PetCompanionCharacter.h/.cpp` | Source team and instance, hostile and generation queries, optional status capability, contact preflight and real Pet command admission. |
| `Data/WeaponEffectDataAsset`, `Combat/WeaponEffectExecutor`, `Combat/CombatCascadeBudget`, `Combat/RootAttackRuntimeState` | Native extension interface, path-aware graph validation, explicit child construction and decreasing budgets. |
| `Combat/WeaponAreaActor`, `Subsystem/WeaponAreaSubsystem`, `Combat/WeaponEffectAssetPreloader`, `Combat/PetActiveSkillAssetPreloader`, `Data/PetActiveSkillDataAsset.cpp`, `Subsystem/EffectSubsystem` | Source-neutral area slots, timers, required/optional references, resource leases and delayed ancestry. |
| `Component/PetCombatComponent.cpp`, `Character/Pet/PetCompanionAIController.cpp`, `Core/DefaultPlayerController.cpp`, `Item/Projectile/BaseProjectile.cpp`, `Item/Weapon/FireWeapon.cpp`, `Item/Weapon/BaseWeapon.cpp` | Generic hostile aim/focus/collision, stable command outcome, pooled delivery and exact authored elements. |
| `Tests/WeaponEffectTests.cpp`, Editor module `Tests/CombatExtensionFixture.h/.cpp` and `Tests/CombatExtensionTests.cpp`, `Config/DefaultEngine.ini`, `Scripts/QA/ExpectedTests.json` | Frozen production proof, independent receiver and effect, limits and matched native registration. |
| Phase and plan index, master, shared combat contract, architecture, traceability and validation; canonical Combat, Pet AI, Effects, Data, Delegate and Testing pages as affected | Sync actual API, lifetime, events, selectors and evidence before P03. |

## Verification and review

Build Development Editor and run `BornToEndure.Combat.DerivedLimits`, `BornToEndure.Combat.Extension` and focused weapon, lease, target and skill controls. Freeze production hashes before adding the independent test classes and confirm unchanged hashes. Use P05 for the comprehensive run and gameplay chain unless a focused failure requires additional evidence. R2 reviews the actual extension surface, cooldown and proc semantics, encapsulation, async/area ownership and termination before P03.

- [x] Rebuild Win64 Development Editor after the R2 source corrections and discover both new Automation IDs.
- [x] Run the derived-limit, area slot, tick, generation and cleanup checks.
- [x] Complete the independent receiver and new effect proof, including the review cases, and reconcile the production hashes.
- [x] Run focused weapon, active-skill and Pet targeting regressions.
- [x] Record independent R2 verdict.

## Progress record and resume point

The first P02 Win64 Development `BornToEndureEditor` build succeeded on UE 5.8.4 CL 58902052. UHT generated eight files and both modules linked. Runtime DLL SHA-256 is `058d54672aa274336fed0013c4868d7ece142db2add95d29eb60e05364a95251`. Editor test DLL SHA-256 is `9909672450ad87e9f255bf3f54b2c53f9bb5d0d19a8984464afc15c8b7eb46a6`. The source corrections below postdate both binaries. P02 produced no native run ID, Summary, index, or execution log. Manifest and Config membership were checked statically. Combat includes 10 IDs and the Regression and Full Logic children each contain 68 distinct IDs. The two new leaves were authored but have no live discovery, assertion, or cleanup verdict.

The source includes definition-owned validation and behavior, common proc gates, source-side and source-instance snapshots, generic hostile receiver queries, and retained delivery leases. Child hits receive new IDs, the parent's credit and a fresh target impact. Area ticks retain ancestry, the bounded shared delayed allowance and equipped cooldown state. Area admission registers by source and effect, and callback retirement invalidates the delivery token. Required effect assets are separated from optional presentation requests, and weapon release preserves registered Wind and Lightning tags.

The initial hashes were captured before authoring the independent fixture. The preliminary review subsequently required production changes, so that initial comparison cannot close the extension proof. The validator, Pet producer and projectile files below did not change during those corrections. Preserve the fixture and repeat the final comparison around completion of the review tests.

| File under the Runtime module | Initial freeze SHA-256 | At pause |
|---|---|---|
| `Combat/CombatHitResolver.cpp` | `c992453804529c4149e27b47aed8f2f3ea7181e8d38966bdc4f36f3efdae7c09` | `019e42e1fa5d682210670b9799d096599b5b2b2878907271d9b04989f77c71f2` |
| `Combat/WeaponEffectExecutor.cpp` | `2be511a32f7886123da8d40e3090d19634cc5fa85b4c1046da129ce0d1ae1207` | `7be26644bbd347cfb63114089561358d0c59cfc0d0bf82a17534ffbf13cc5ca5` |
| `Data/WeaponEffectDataAsset.cpp` | `4a953a16113561eceb8fa53db188abe71bc228c63d3f25aeb2a0d8323103bb39` | Same |
| `Component/PetCombatComponent.cpp` | `3fef57b7735c0b1c1770b3ba2845217c70ca5f9a5ffc380c7fde8c899cba8c01` | Same |
| `Item/Projectile/BaseProjectile.cpp` | `b31400d572f368ce02aa1e2322cb2f243036403069df625eca5283ebadb629da` | Same |

### Independent review handoff

The independent reviewer `p02_reviewer` delivered preliminary findings and reached its usage limit before reviewing the corrections. Source changes and test plans are recorded separately here.

| Finding | Source change present at pause | Evidence still required |
|---|---|---|
| P1. A definition could call a mutating helper while preparing, before its chance or once-only gate. | The stack context is noncopyable. Mutating helpers check executor-only authorization set after the roll and emission gate. | Add a chance-zero preparation probe and confirm the root hit applies with no child damage or budget spend. |
| P1. The nearest live receiver could deny HP writes and consume a proc while a farther eligible receiver remained. | Selection uses `FCombatHitResolver::CanReceiveHit` to test admission before rolling. | Add a nearest live write-blocked receiver with a farther eligible receiver and verify the latter receives the one child hit. |
| P1. Attack and EnemySkill still rejected a non-Enemy-class receiver at real Pet command admission. | `APetCompanionCharacter::BuildCommandEligibility` now checks Enemy-side receiver capability. | Extend the existing Editor Pet command fixture through Manager dispatch and Pet receipt. Keep the unsupported-prop control. |
| P1. Skill preparation could complete with an unresolved required effect dependency. | The skill loader checks required batch resolution, and rejects null required paths declared by definitions. | Verify missing required and missing optional paths produce different readiness outcomes without disrupting the prior valid skill. |
| P2. A callback returning or recycling an area during a child hit could leave old-area knockback or cues. | Radial execution rechecks the world and the delivery token immediately after resolving each child. | Verify the retired delivery produces no later knockback, cues, or children. |

Resume in P02 before starting P03. Recheck the worktree and rebuild both modules, complete the focused proof and existing controls, then obtain an independent review verdict against the final diff and evidence. P03–P05 implementation, asset edits, integrated gameplay, packaging and performance runs did not start. The session performed no Unreal asset mutations.

## Resume verification and first native result

The revised Win64 Development Editor build succeeded on UE 5.8.4 CL 58902052. UBT compiled 18 actions and relinked both modules in a 25-action build. The Runtime DLL SHA-256 was `f1e9c51358ffb98b1756f9c033b31ec35e38cb985fe15f32976f6bd2e81e4bed`. The Editor test DLL SHA-256 was `37e67c359dbd7e7352bbe3966c5193d72cdb5cde0675de80ca9fcee7a8022915`. The default shell was blocked at the batch lock. Build and QA used the approved host process route after checking the Editor and engine processes.

`RunTests.ps1 -Group BTEFeatureCombat` produced `20261212T223204407Z-BTEFeatureCombat-f95d66a5`. NullRHI discovered both new leaves. All 10 expected IDs were selected and started. Eight passed with warnings and two failed. `DerivedLimits` attempt `8074F670467DBB71261E048CE4338ED8` failed two area timing and expiry assertions. `Extension` attempt `79B77A8646E9AADEB592B5A4F122D51A` failed 11 assertions involving the periodic clock and the test projectile. Both attempts reported cleanup passed. Receiver and Periodic passed on the same build. [Summary](../../../../Saved/QA/Runs/20261212T223204407Z-BTEFeatureCombat-f95d66a5/Summary.json) · [Native index](../../../../Saved/QA/Runs/20261212T223204407Z-BTEFeatureCombat-f95d66a5/index.json) · [Retained log](../../../../Saved/QA/Runs/20261212T223204407Z-BTEFeatureCombat-f95d66a5/Execution.log)

The test-only review work steps the isolated clock below the world frame cap and supplies a finite lifetime to the native test bullet. It exercises the 0% preparation boundary, a live write-blocked receiver, a callback returning the active area during a radial child, and actual manager dispatch for both command kinds. A skill with a missing optional cue is prepared and cast. The failed required-dependency candidate must preserve the previously prepared skill and lease. `PetCombatComponent.cpp` now retains those on failure, keeping the existing fallback for a Pet without a ready skill. This source correction starts a new freeze for that file. The four other extension freeze paths retain their values at the pause.

### Independent source follow-up and retry history

The resumed R2 reviewer found a P1 mismatch between parent admission and child delivery, a P1 stale projectile impact after return and recheckout during HP commit, and a P2 stale cue after a synchronous knockback callback. `FWeaponEffectExecution` now preflights and retains the exact selected child request, then consumes it once after the common gate. `ABaseProjectile` carries a weak impact token on the hit request. Retirement invalidates that token before reuse. The radial cue path checks the token after knockback and between Niagara and sound playback. The fixture covers a child-only write restriction, projectile reuse during commit, and area return with same-source cap-one reacquisition. The reviewer confirmed the corrected source and held R2 open for matching native proof.

An incremental build exposed a missing `FWaveDifficultyValues` include in the area test. Linking also exposed native Niagara imports in the Editor test module. The fixture observes the rendered component through its reflected asset property and keeps the existing module dependencies. The following Development Editor build linked both modules successfully.

`20261212T224317948Z-BTEFeatureCombat-28921ff6` retried the first Combat run. All 10 expected IDs were selected and started. Eight passed with warnings. `DerivedLimits` attempt `F4D9BAAD4B3D7F5DD446A4B7040FF8FB` failed three assertions at the area timer and repeat admission boundary. `Extension` attempt `55643C4F435775BDEE4A3CB95F90542A` failed one first-tick time assertion. Both reported cleanup passed. Setup and later fixture assertions, including the projectile recheckout, proceeded without an additional assertion failure in `Extension`. The timer fixture was adjusted to sample beyond the pending timer's strict deadline. [Summary](../../../../Saved/QA/Runs/20261212T224317948Z-BTEFeatureCombat-28921ff6/Summary.json) · [Native index](../../../../Saved/QA/Runs/20261212T224317948Z-BTEFeatureCombat-28921ff6/index.json) · [Retained log](../../../../Saved/QA/Runs/20261212T224317948Z-BTEFeatureCombat-28921ff6/Execution.log)

The subsequent test-only increment relinked the Editor module. The QA freshness preflight compared the newest test source to the older Runtime DLL and blocked all three invocations before discovery. Each native index and execution log path is null for that reason. Both modules must be relinked to satisfy the current runner. [Combat blocked summary](../../../../Saved/QA/Runs/20261212T224505332Z-BTEFeatureCombat-65dfaecf/Summary.json) · [Focused controls blocked summary](../../../../Saved/QA/Runs/20261212T224505954Z-ExplicitTests-29358a7b/Summary.json) · [Normal RHI blocked summary](../../../../Saved/QA/Runs/20261212T224506347Z-ExplicitTests-1c10ea1e/Summary.json)

After relinking both modules, Combat passed 10/10 and rendered `DerivedLimits` passed 1/1. The separate 18-leaf focused run passed 13 and failed five. It exposed the lost cycle diagnosis on malformed terminal definitions, the missing explosion aggregation diagnostic, the Lightning asset's unset element, and a failed required skill candidate being reported with a lease. The loader now resolves success before moving callback arguments, the validator traverses malformed edges with a bounded path, and radial queries retain their existing once-per-scan diagnostics. The stock Lightning row produces Normal because its authored tag is unset. The in-memory weapon lease fixture verifies a registered Lightning tag through the production firing entry point. Existing gameplay assets were read by native tests. [Combat summary](../../../../Saved/QA/Runs/20261212T224651552Z-BTEFeatureCombat-4c8e70a0/Summary.json) · [Rendered summary](../../../../Saved/QA/Runs/20261212T224757337Z-ExplicitTests-3fc6e289/Summary.json) · [Focused failure summary](../../../../Saved/QA/Runs/20261212T224723364Z-ExplicitTests-2351761f/Summary.json) · [Native index](../../../../Saved/QA/Runs/20261212T224723364Z-ExplicitTests-2351761f/index.json) · [Retained log](../../../../Saved/QA/Runs/20261212T224723364Z-ExplicitTests-2351761f/Execution.log)

## Final P02 build and focused evidence

UE 5.8.4 CL 58902052, Win64 Development `BornToEndureEditor`. Both modules relinked successfully. Runtime DLL SHA-256 `dcfb6916a08c3d98bd1b80e83c3d7c9cb97efba7d9dd0cec8c210c2868e9901e`. Editor tests DLL SHA-256 `6b39493c4579778457a15f380e865ac1255ba0aaef844cb13df7223a6f86a678`. All four runs on these DLLs had no unexpected, missing or uncompleted IDs.

| Run ID | Environment and result | Evidence |
|---|---|---|
| `20261212T225235224Z-ExplicitTests-e392e603` | NullRHI. 18 expected, executed and completed. Four clean, 14 with 115 warnings, zero errors. `retryOf` `20261212T224723364Z-ExplicitTests-2351761f`, `firstFailure` `20261212T224505954Z-ExplicitTests-29358a7b` (freshness block). Includes the exact five prior failures and the required-skill rejection with preserved ready skill. | [Summary](../../../../Saved/QA/Runs/20261212T225235224Z-ExplicitTests-e392e603/Summary.json) · [Index](../../../../Saved/QA/Runs/20261212T225235224Z-ExplicitTests-e392e603/index.json) · [Retained log](../../../../Saved/QA/Runs/20261212T225235224Z-ExplicitTests-e392e603/Execution.log) |
| `20261212T225308183Z-BTEFeatureCombat-118aa6d0` | NullRHI. 10 expected, executed and completed. One clean, nine with 186 warnings, zero errors. `retryOf` `20261212T224505332Z-BTEFeatureCombat-65dfaecf`, `firstFailure` `20261212T223204407Z-BTEFeatureCombat-f95d66a5`. `DerivedLimits` `FCBD82E344BDEFE7B1C06097EE521DE9` and `Extension` `2C4496DE4D32DAB49BBD8CA307F7A39B` report assertions and cleanup passed. | [Summary](../../../../Saved/QA/Runs/20261212T225308183Z-BTEFeatureCombat-118aa6d0/Summary.json) · [Index](../../../../Saved/QA/Runs/20261212T225308183Z-BTEFeatureCombat-118aa6d0/index.json) · [Retained log](../../../../Saved/QA/Runs/20261212T225308183Z-BTEFeatureCombat-118aa6d0/Execution.log) |
| `20261212T225339691Z-ExplicitTests-40d2eeb9` | D3D11 NormalRHI. `DerivedLimits` attempt `22DBF2AB4A95AB550BBF149697DBFE24` completed assertions and cleanup. One of one with three warnings, zero errors. Rendered positive/negative Niagara control. CLI sound is disabled. | [Summary](../../../../Saved/QA/Runs/20261212T225339691Z-ExplicitTests-40d2eeb9/Summary.json) · [Index](../../../../Saved/QA/Runs/20261212T225339691Z-ExplicitTests-40d2eeb9/index.json) · [Retained log](../../../../Saved/QA/Runs/20261212T225339691Z-ExplicitTests-40d2eeb9/Execution.log) |
| `20261212T225441805Z-ExplicitTests-63440d71` | D3D11 NormalRHI. The three exact `L_PetCommands` Guard combat, skill invalidation and direct Attack leaves completed with zero warnings or errors, assertions passed and cleanup passed. Explicit selection records `PetTest` as the launch map. The named native tests require a live `L_PetCommands` PIE package before running their scenario and emitting each observed success message. | [Summary](../../../../Saved/QA/Runs/20261212T225441805Z-ExplicitTests-63440d71/Summary.json) · [Index](../../../../Saved/QA/Runs/20261212T225441805Z-ExplicitTests-63440d71/index.json) · [Retained log](../../../../Saved/QA/Runs/20261212T225441805Z-ExplicitTests-63440d71/Execution.log) |

### Final production freeze

The first freeze predates the Editor-only proof. The production changes since that freeze address review findings and focused regressions. The five paths below matched across the final native runs and contain no reference to either proof class. The proof uses the existing production ingress and definition virtuals without a registration switch. The stock weapon control supplements the transient Lightning release without saving a package.

| Runtime file | Final SHA-256 |
|---|---|
| `Combat/CombatHitResolver.cpp` | `019e42e1fa5d682210670b9799d096599b5b2b2878907271d9b04989f77c71f2` |
| `Combat/WeaponEffectExecutor.cpp` | `56cc6a26f9719329e226ff03357cfbd6c72e28d555f2d728b2aa30c2426d7402` |
| `Data/WeaponEffectDataAsset.cpp` | `74a7858dac2b2761f39c2312fc6c1f8664bd89e182464c68a5674b7f5a79efb7` |
| `Component/PetCombatComponent.cpp` | `f7c0b0071c3615bcc784cbbb5f886fd730c9f3106b24b9cca8ea84f0520f3efa` |
| `Item/Projectile/BaseProjectile.cpp` | `7d0d8ed176eb9ca61cecb1f33f6e0d925ee57b1168804dbac932423902f74b81` |

### Independent R2 verdict and P03 handoff

The independent reviewer `p02_r2` passed the gate after reviewing production and fixture changes, both build fingerprints, final structured reports and the Functional map validation path. The reviewer confirmed that actual child admission, callback retirement, active-skill leasing, diagnostic compatibility and required cleanup met the P02 exit contract. No material P02 finding remains open. The original failures and blocked runs are retained. P03 receives the P01 receiver and confirmed death contracts with bounded source-neutral P02 delivery. I03 and I04 still require the saved-world and integrated evidence in P04 and P05.
