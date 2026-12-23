# P03 — Enemy system execution plan

**Approved on 2026-12-13 KST under D1–D6.** Entry passed P02 independent R2 on `feat/pet-ai-system` at `b61317b` with the existing worktree. P01 and P02 tests and their recorded evidence remain the predecessor contract. Production content authoring is staged for P04.

[Phase design](../P03_EnemySystem.md) · [P02 evidence and review](P02_ChangePlan.md#independent-r2-verdict-and-p03-handoff) · [Data design](../DataAndAssetDesign.md) · [Master approvals](P00_ChangePlan.md#7-decision-table)

## Implementation scope

| Files | Purpose |
|---|---|
| `Source/BornToEndure/Data/DataTableRow/EnemyDataRow.h` and `.cpp`, `SpawnEnemyDataRow.h`; `Data/EnemyDataAsset.h` and `.cpp` | Compatible row defaults, typed validation, explicit final-wave flag, bundle-backed animated presentation, lifetime holder for prepared assets. |
| `Source/BornToEndure/Core/BornToEndureGameModeBase.h` and `.cpp`, `Actors/EnemySpawnDirector.h` and `.cpp`, `Item/EnemySpawner.h` and `.cpp` | Six clamped curve handles, run/wave clock, asynchronous preparation generation, global cadence and capacity, independent seeded roles, reserved-to-live accounting and validated navigable placement. |
| `Source/BornToEndure/DebugCode/GameDebugActor.cpp` | Route both existing skip controls through GameMode readiness so the player can skip warmup while preparation is pending. |
| `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h` and `.cpp`, `AI/Enemy/BaseEnemyAIController.h` and `.cpp`, `Data/CombatStatusEffectTypes.h` and `Component/CombatStatusEffectComponent.cpp` as required | Prepared life transition, same-DA presentation reset, callback-safe release, one pursuit owner, nearest eligible contact, interval and restriction changes. Preserve the manual and legacy initialization paths. |
| `Source/BornToEndure/Data/CombatDamageEvent.h`, `Combat/CombatHitResolver.cpp`, `Component/PetCombatComponent.cpp` | Carry the accountable PlayerState through Player/Pet release and delayed hits. Reuse the single receiver ingress. |
| `Source/BornToEndure/Data/GameTypes.h`, `Component/PlayerExperienceComponent.h` and `.cpp`, add `Actors/EnemyGoldPickup.h` and `.cpp`, edit `Subsystem/EffectSubsystem.h` and `.cpp` as required | Issue live settlement keys, commit immutable payloads before callbacks, settle once through the existing listener and fallback, isolate the pooled bonus claim and detached presentation. |
| Add `Source/BornToEndure/Tests/EnemyWavePolicyTests.cpp`, `EnemyLifecycleTests.cpp`, `EnemySettlementTests.cpp`; edit `Config/DefaultEngine.ini` and `Scripts/QA/ExpectedTests.json` | Register `BornToEndure.Enemy.WavePolicy`, `.Lifecycle` and `.Settlement` in the existing native Logic inventory. Preserve exact existing group membership. |
| `Docs/Systems/GameFlowAndSession.md`, `EnemiesAndStatusEffects.md`, `PlayerAndProgression.md`, `PoolingAndEffects.md`, `CombatWeaponsAndSkills.md`; `Docs/Reference/DataAndAssetContracts.md`, `DelegateIndex.md`, `TestingAndDebugging.md`; affected design and this record | Synchronize actual owners, defaults, failure semantics, event inventory and verification. Record asset and runtime acceptance that moves to P04/P05. |

Path segments abbreviated in a table cell are relative to `Source/BornToEndure/` unless the full path is given. P03 uses native source and isolated test-owned objects. P04 owns production package saves and the native Functional map.

## Operational contracts

- GameMode owns run identity and warmup. The Director holds generation-keyed pending data and successful prepared references. An active life retains its prepared asset handles through pool retirement. Capacity moves from a reservation to the tracked generation before enabling collision and allowing callbacks.
- Use a deterministic spawn stream and separate enhancement and bonus seeds. Keep curve inputs, row defaults and computed values finite. Apply per-life difficulty, Swift and then active status restrictions. Placement or preparation rejection reclaims only the attempted reservation.
- A ready Enemy's contact candidates must pass geometry, receiver admission and cooldown. One movement owner drives prepared pursuit. Retirement invalidates timers, observers, effects, pending contact and pool identity before reuse.
- GameMode owns `RunId`. The XP component allocates per-run spawn sequences, retains only open claims, committed in-flight payouts and pending bonus pickups, and stages the immutable lethal payload before callbacks. The existing reward listener and post-broadcast fallback consume the same staged key. Live-state retirement discards only uncommitted claims, and a bonus pickup owns a separate pending claim. Delayed credit keeps the originally captured PlayerState and Pet identity.

## Verification and review

- [x] Build Win64 Development Editor using the [shared setup](../Validation.md#commands-and-evidence-key). Match new IDs to Config, manifest and discovery. Build Game early only for a target-specific risk.
- [ ] Use `Invoke-BteEnemyQA -Tests` after registration for `BornToEndure.Enemy.WavePolicy`, `BornToEndure.Enemy.Lifecycle` and `BornToEndure.Enemy.Settlement`. Confirm deterministic weighting, readiness and stale-generation rejection, stat and contact transitions, exact settlement, claim races and teardown.
- [ ] Run affected existing receiver, timer, Pet command, pool and progression controls. Preserve first failures and reconcile native assertion and cleanup reports.
- [ ] Check shared row defaults, async lifetime, callback order and payment keys before P04 consumes them. Review only a concrete conflict or significant risk.

## Progress record

**2026-12-13 KST.** Design consultation recorded in the operational contracts above. Previous delegates stopped before edits. No P03 implementation, build, registration or test result yet. Resume with shared row and asset schemas, then prepared values. P04 consumes compatible runtime outputs.


### 2026-12-13 KST — schema and values

**Focused-Tested for the initial schema and value slice.** Native row validation and constructor defaults, the expanded presentation schema, copied weighted choices and scaled activation values are in place. The first sandboxed Build.bat waited on its lock and was stopped before UHT. The authorized build completed with dependency declaration warnings. All five P02 production freeze hashes matched.

```json
{"scope":"schema-and-prepared-values","build":{"target":"BornToEndureEditor Win64 Development","status":"succeeded","initialAttempt":"sandboxed Build.bat lock wait, stopped before UHT"},"runId":"20261213T034625197Z-ExplicitTests-5786708f","rhi":"NullRHI","expected":3,"executed":3,"completed":3,"passed":1,"passedWithWarnings":2,"warnings":40,"failed":0,"assertions":"Passed","cleanup":"Passed","p02ProductionHashesMatched":5}
```

[Summary](../../../../Saved/QA/Runs/20261213T034625197Z-ExplicitTests-5786708f/Summary.json) · [Index](../../../../Saved/QA/Runs/20261213T034625197Z-ExplicitTests-5786708f/index.json) · [Metadata](../../../../Saved/QA/Runs/20261213T034625197Z-ExplicitTests-5786708f/RunMetadata.json). Saved asset compatibility requires typed reads in P04.

### 2026-12-13 KST — wave preparation and life transition

The director now owns generation-keyed bundle readiness, one cadence timer, weighted selection, rotating points, capacity and transfer before combat readiness. GameMode waits for readiness and warmup, evaluates clamped curves, and cancels on end. Prepared lives retain the bundle and reapply presentation even for the same definition. This slice keeps legacy initialization and the existing reward delivery.

```json
{"scope":"wave-and-prepared-life","build":{"target":"BornToEndureEditor Win64 Development","firstFailure":["C4458: Mesh shadows ACharacter::Mesh","C2662: GetAnimClass called on const component"],"retry":"succeeded"}}
```

```json
{"scope":"wave-and-prepared-life","runId":"20261213T035339741Z-ExplicitTests-f5bfd2b4","rhi":"NullRHI","expected":6,"completed":6,"passed":1,"passedWithWarnings":5,"warnings":48,"failed":0,"cleanup":"Passed","idDiscrepancies":0}
```

[Summary](../../../../Saved/QA/Runs/20261213T035339741Z-ExplicitTests-f5bfd2b4/Summary.json) · [Index](../../../../Saved/QA/Runs/20261213T035339741Z-ExplicitTests-f5bfd2b4/index.json). The lifecycle leaf proved current-life streamable ownership, lethal commit before the death observer, deferred callback return and same-definition pool reuse. This run preceded pursuit and settlement changes.


### 2026-12-13 KST — prepared combat and settlement

The prepared path uses a single pursuit owner, bounded contact retries and fractional cooldown updates. Settlement uses a run ID, spawn sequence and captured credit. Bonus collection and expiry use the same pending claim. Retained first compilation errors in the pursuit change were `C4458` (local `Controller` shadowing `APawn::Controller`) and `C2039`/`C2065` (missing path-following enum definition). The corrected build succeeded.

```json
{"scope":"prepared-combat-and-settlement","build":{"target":"BornToEndureEditor Win64 Development","status":"succeeded"},"firstFailure":"20261213T040231531Z-ExplicitTests-999db1a3","failure":"Expiry pays once: expected 22, got 17 before the test world reached the expiry deadline","retry":"20261213T040606227Z-ExplicitTests-be93a76a","expected":10,"completed":10,"passed":3,"passedWithWarnings":7,"warnings":58,"errors":0,"failed":0,"cleanup":"Passed","idDiscrepancies":0}
```

[Initial failure](../../../../Saved/QA/Runs/20261213T040231531Z-ExplicitTests-999db1a3/Summary.json) · [Retry summary](../../../../Saved/QA/Runs/20261213T040606227Z-ExplicitTests-be93a76a/Summary.json) · [Retry index](../../../../Saved/QA/Runs/20261213T040606227Z-ExplicitTests-be93a76a/index.json). The retry verified stale preload rejection, cooldown fraction, leased asset ownership, callback-safe pool reuse, delayed attribution, reentrant base settlement, bonus expiry, overflow retry and forced-return discard. Authored navigation, wall/contact geometry, pickup collection, saved legacy rows and target wave placement still require P04 world and content evidence.


### 2026-12-13 KST — P03 handoff checks

**Focused-Tested.** Added a late-possession guard for native pursuit, suppressed the reward delegate for the manual target and verified clamped difficulty sampling. The three exact Enemy leaves and the two directly affected compatibility controls completed after the final Development Editor build.

```json
{"scope":"P03-final-focused","target":"BornToEndureEditor Win64 Development","build":"succeeded","runId":"20261213T040808643Z-ExplicitTests-27fde5c5","expected":5,"completed":5,"passed":2,"passedWithWarnings":3,"warnings":43,"errors":0,"failed":0,"cleanup":"Passed","idDiscrepancies":0}
```

[Summary](../../../../Saved/QA/Runs/20261213T040808643Z-ExplicitTests-27fde5c5/Summary.json) · [Index](../../../../Saved/QA/Runs/20261213T040808643Z-ExplicitTests-27fde5c5/index.json). P04 consumes the compatible reflected fields, prepared life contract and staged reward keys. World scenarios and rendered presentation remain separate acceptance evidence.


### 2026-12-13 KST — settlement follow-up during P04

A successful spend now retries committed base rewards and mature bonus claims that were held for balance overflow. The settlement test checks that spending completes a held claim and that explicit replay cannot pay it again. The Win64 Development Editor build and the directly affected Content, Settlement and Pet item transaction tests completed. Settlement and Content passed cleanly. The Pet transaction test passed with seven warnings.

```json
{"scope":"P03-settlement-follow-up","build":"succeeded","runId":"20261213T044129098Z-ExplicitTests-afd0407f","rhi":"NullRHI","expected":3,"completed":3,"passed":2,"passedWithWarnings":1,"warnings":7,"errors":0,"failed":0,"cleanup":"Passed","idDiscrepancies":0}
```

[Summary](../../../../Saved/QA/Runs/20261213T044129098Z-ExplicitTests-afd0407f/Summary.json) · [Native index](../../../../Saved/QA/Runs/20261213T044129098Z-ExplicitTests-afd0407f/index.json).
