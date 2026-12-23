# P00 — Discovery and baseline

[Plan index](INDEX.md) · [Scope register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration) · [Decisions](ExecutionPlans/P00_ChangePlan.md#7-decision-table)

## Required Context

Read the [master basis](ExecutionPlans/P00_ChangePlan.md#1-basis-and-limits) for source provenance and limits. These observations describe the audited worktree on 2026-12-12. They do not establish runtime behavior.

## Current system

### Editor and data

Project ue-mcp `project.get_status` identified the correct uproject, port 51051, initially disconnected. With no running Editor, `editor.start_editor` opened the project. `level.get_current`, `level.get_world_settings` and `editor.list_pie_instances` confirmed `/Game/Maps/PetTest`, the BornToEndure GameMode override, navigation enabled and no PIE. `blueprint.read` confirmed `/Game/Core/BP_DefaultGameModeBase` derives from the stub, while `/Game/Core/BP_BornToEndureGameModeBase` derives from the active mode. This resolves an uncertainty in Architecture. The map has no readable level script. The mode EventGraph summary showed no StartGame call. `DebugCode/GameDebugActor.cpp:366–386,746–758` provides a native manual start and skip. This does not establish automatic packaged wave startup.

`asset.read_datatable`, `asset.read_curvetable`, `asset.read_properties`, `blueprint.get_variable_default` and `level.get_actor_details` returned the following. The runtime getter required PIE even with editor scope, so instance values below come from level reads.

| Evidence | Observation | Consequence |
|---|---|---|
| `/Game/Data/DataTableRow/DT_EnemyData` | `Test_1/2/3` point by name to `DA_TestEnemy/1/2` respectively. HP 5/100/100, attack 10, defense 10, speed 300, XP 1, gold 500/200/200. Only Test_1 has Fire .1, Water .9, Wind .5. PrimaryAssetType exported as an empty object. | Verify full typed IDs through Asset Manager. Do not infer invalid IDs from JSON or treat placeholder values as balance. |
| `/Game/Data/Enemies/DA_TestEnemy`, `DA_TestEnemy1`, `DA_TestEnemy2` | TutorialTPP, SkeletalCube with TerrainCollisionMaterial, MESH_PC_00 with Velocity buffer material. All share the same two impact IDs. | Debug materials, no walk, enhancement or death fields in `Data/EnemyDataAsset.h`. Keep these historical assets intact. |
| `/Game/Data/DataTableRow/DT_EnemySpawnWave` | Three rows, all 60 s, 1 s, 50. Wave_01 selects Test_1, Wave_02 mixes Test_2/1 at .5/.5, Wave_03 Test_3/2/1 at .34/.33/.33. | Only three authored waves. Transition past 03 needs explicit behavior. |
| `/Game/Data/CurveTable/CT_WaveDifficulty` | Six linear rows with 30 keys each. Health, Gold, Exp, Attack, Defense and Speed each have a `Multiplier` suffix and start at 1. Only the first three are bound on the active GameMode CDO. | Additional difficulty data exists without consumers. |
| `/Game/Bluepinrts/BP_EnemySpawnDirector`, `BP_EnemySpawner`, `BP_TestBaseEnemyCharacter` | Placed director points at both tables. Director and four inspected spawners use that character. `BP_EnemySpawner` and labels suffixed 2, 3, 4 each have 1500 cm radius, 2 s interval, 10 max. Character auto-possesses `/Game/AI/Enemy/BP_BaseEnemyAIController` on place/spawn and references `/Game/AI/Enemy/BT_BaseEnemy`. | Four timers contend for the same class count. Table cadence and cap are not effective. AttackCooldown is native, not a readable CDO property. |

### Runtime paths

1. **Waves.** `Core/BornToEndureGameModeBase.cpp:8–131` schedules 10 s and 60 s, evaluates three curves and dereferences the director without consistent guards. Skip immediately calls EndWave then StartWave. `Actors/EnemySpawnDirector.cpp:23–112` chooses one weighted row per spawner, caches raw row pointers, returns before clearing old rows on missing data, and has an empty load callback. `Item/EnemySpawner.cpp:23–136` owns timers, scans the class pool for counts, uses reachable points and registers XP before readiness. A failed next wave can reuse old data. No load barrier proves readiness.
2. **Lifecycle.** `Character/Enemy/BaseEnemyCharacter.cpp:136–387` gates collision and AI, advances activation generations and special-cases placed actors. Mesh/material and effect IDs are assigned on DA changes, with a same-pointer shortcut. `CurrentEnemyDataAsset` lacks reflected retention. Preloads on changes and release of only current IDs at EndPlay risk imbalance. `Subsystem/ObjectPoolSubsystem.cpp:68–145,203–225` scans hidden actors and grows on misses. Visibility governs reuse. Hiding early during callbacks risks a new activation. No measured bottleneck is claimed.
3. **Outgoing attacks.** `Component/PetCombatComponent.cpp:418–539,629–757,867–982,1178–1280` supplies cast generations, normal-attack authority, reciprocal speed timer, snapshot, proc state and leases. `Item/Weapon/FireWeapon.cpp:15–51` requests one pooled projectile per shot. `Combat/PetSkillProjectile.cpp:27–33` shares the projectile firing path. `Item/Projectile/BaseProjectile.cpp:257–275` preserves aimed generation but only submits concrete enemies. Healing areas, timed buffs and guarantees are separate non-damage operations. `README.md` describes universal player radar sharing. `Character/Pet/PetCompanionAIController.cpp:791,1586` uses Pet-centered detection in StateTree. The typed cache is still used by legacy `AI/Pet/BTService_PetRadar.cpp` and debug displays.
4. **Damage divergence.** `Combat/CombatHitResolver.cpp:15–50` gates on a concrete enemy, applies pre-effects, calls virtual TakeDamage and dispatches results. `Data/CombatDamageEvent.cpp:8–31` only checks enemy generations. Enemy contact (`BaseEnemyCharacter.cpp:605–750`) picks the nearest valid overlapping Player/Pet and reserves a 3 s cooldown before generic damage 10. `Component/CombatStatusEffectComponent.cpp:187–281` directly calls TakeDamage for DoT. `Character/Player/PlayerCharacter.cpp:65` forwards to `Component/PlayerHealthComponent.cpp:15–33` which broadcasts before death/clamping and returns requested damage. `Character/Pet/PetCompanionCharacter.cpp:716–780` checks authority, friendly fire and readiness, mitigates, enters Downed and returns applied HP loss.
5. **Stats and death.** `BaseEnemyCharacter.cpp:391–515,568–603,635–687` records accepted IDs before immunity, tracks actual Pet damage, handles stun and speed but only logs other modifiers. `Component/ElementCombatComponent.cpp:27–44` falls back to Normal for Wind and Lightning despite `Config/DefaultGameplayTags.ini`. Death confirmation is independent of the Pet-only reward broadcast. `Component/PlayerExperienceComponent.cpp:28–77` directly grants XP/gold and updates `PlayerState/CombatPlayerState.cpp:13–18` by Pet row. No probability drop in that path. Per-life ID sets grow until reset. Collision and delegate callbacks can invalidate the victim before rewards.
6. **Effect boundaries.** `Combat/WeaponEffectExecutor.cpp:56–90,152–253,262–480` casts targets and definitions. `Data/WeaponEffectDataAsset.cpp:132–158,222–277` repeats type rules despite graph traversal. Explosion and area tick children omit impact/weapon lease forwarding. `Subsystem/WeaponAreaSubsystem.cpp:38–83` requires a Pet ID. `Combat/WeaponAreaActor.cpp:35–127` resets depth to one, and ticks use fresh cascades. `Combat/RootAttackRuntimeState.cpp` requires an actual bound cooldown owner. Fresh state alone cannot guarantee termination across timers or support weapon cooldowns.
7. **Real assets.** Under `/Game/Data/`, `Items/WeaponItems/FireWeaopnItems/DA_Weapon_Fire_Explosion_Test` uses `/Game/Bluepinrts/BP_BulletProjectile` and a 10% PerAttack explosion. `WeaponEffects/DA_WeaponEffect_Explosion_Test` and `WeaponEffects/DA_WeaponEffect_Fire_Area_Test` each bind `WeaponEffects/DA_WeaponEffect_ApplyBurning` at 20%. `Status/DA_Status_Burning` is fixed Fire 5, 1 s interval, 5 s duration, refresh, one stack, no immediate tick. `Pets/ActiveSkills/Test/DA_Skill_TestPowerShot` uses a Fire projectile (50), `DA_Skill_TestPoisonBurst` uses Poison area damage (40, 350 cm). These values prove configuration only. No edit to these assets is planned.

## Acceptance and remaining uncertainty

- [x] Identify the GDD version, existing worktree changes and applicable project instructions.
- [x] Trace combat ingress, targeting, status ownership, death, progression, wave loading and pooled reuse.
- [x] Check the live project and map, placed spawn settings, representative DAs, BP defaults, table rows, curves and matching mesh dependencies.
- [x] Inspect installed UE headers and the current [native inventory](Validation.md#baseline-and-selection).
- [x] Record the user's architecture, scope and D1–D7 decisions in the [master approval record](ExecutionPlans/P00_ChangePlan.md#7-decision-table).

The level-script lookup reported no existing Level Blueprint. Do not create one to verify absence. Asset dependency matches cannot establish walk alignment, sounds, timing or visual readability. No observed native run, performance baseline, package validation or independent implementation review belongs to P00.

## Output Contracts

P01 receives the current caller inventory, existing failure modes and a proposed migration boundary. P04 receives the names and values to re-read before saving. P05 receives the distinction between historical observations and a fresh baseline.

## Failure and recovery

If HEAD, ownership, registered assets or test membership change, refresh affected rows and preserve this snapshot. Do not repair implementation during discovery.

## Progress Record

**2026-12-12 KST.** Discovery performed. Plan split into English phase and contract documents by user request. Approval of gameplay, scope and D1–D7 remains open. No production, asset or QA execution authority inferred. Next consumer — [P01](P01_CombatFoundation.md).

**2026-12-13 KST.** User approved the architecture, P01–P05 execution scope and recommended D1–D7 defaults. The dated discovery observations above remain the pre-implementation snapshot.
