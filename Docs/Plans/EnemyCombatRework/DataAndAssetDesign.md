# Enemy data and asset design

[Plan index](INDEX.md) · [Baseline](P00_Discovery.md#editor-and-data) · [Runtime](P03_EnemySystem.md) · [Migration](P04_AssetMigration.md)

**Proposed schema and tuning.** [D1–D6](ExecutionPlans/P00_ChangePlan.md#7-decision-table) govern the defaults. The [scope register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration) identifies exact source and package changes.

## Definition and runtime ownership

**Data authority.** `FEnemyDataRow` owns stable row/EnemyID, display text, primary DA ID, HP, attack, defense, speed in cm/s, exact resistance entries, contact interval in seconds, reach in cm, element, enhanced chance/profile, XP/gold and bonus drop. Validate unique IDs/tags, finite ranges, integer overflow, nonnegative stats, positive HP and interval, chance in [0,1], positive weighted choices, valid row links and required gameplay fields. Preserve existing field names and safe struct defaults for placed/manual/test characters. `UEnemyDataAsset` supplies Game-bundle soft mesh, `UMaterialInterface` override, local mesh offset/scale, looping walk and reference speed, hit and death cues, and enhanced cue. Validate material type migration, skeleton match, bounds, sockets if used and full primary ID resolution. No new asset taxonomy.

| Owner | Fields or proposed group | Validation and application |
|---|---|---|
| `DT_EnemyData` / `FEnemyDataRow` | `EnemyID`, display text, `EnemyPrimaryDataAsset` | Row key equals stable ID. Resolve type `EnemyData` and a compatible object. Preserve row names referenced by old content. |
| Base stats | `Health`, `AttackPower`, `DefensePower`, `MovementSpeed`, `ElementResistances` | HP positive, attack/defense/speed nonnegative. One entry per registered child tag. Missing resistance means zero. Reject non-finite inputs. |
| Contact group | Interval in seconds, capsule reach in cm, damage element | Positive finite interval, nonnegative finite reach, valid element. No animation notify required. |
| Enhancement group | Chance, speed, cooldown and gold factors, presentation override | Chance in [0,1], positive finite factors. Roll once per new life. Never persist a roll into the definition. |
| Reward group | `RewardExp`, `RewardGold`, bonus probability and amount | Finite nonnegative XP, integer nonnegative currency, validate scaled output before activation. Roll bonus once per eligible kill. |
| `DT_EnemySpawnWave` / `FSpawnEnemyDataRow` | `WaveDuration`, `SpawnInterval`, `MaxAliveEnemies`, `Enemies`, terminal marker | Positive timing and capacity, unique valid references, finite positive weights and total. Exactly one terminal row in the migrated sequence. |
| `CT_WaveDifficulty` | `HealthMultiplier`, `AttackMultiplier`, `DefenseMultiplier`, `SpeedMultiplier`, `ExpMultiplier`, `GoldMultiplier` | Six handles on the active mode. Validate first, intermediate and clamped last key. Reject unusable results. |
| `UEnemyDataAsset` | Game-bundle soft assets, walk speed reference, mesh transform, material override, cues and pickup display | Validate class, skeleton, playback rate basis, compatible slots, soft references and cook reachability. Distinguish missing required content from optional effects. |
| Prepared wave and live actor | Value copies, retained dependencies, derived stats, current HP, deadlines, status, life and claim keys | Never serialized into shared definitions. Reset on every activation, including repeated use of one DA. |

## Native compatibility defaults

`FEnemyDataRow` initializes omitted HP to 1 and omitted attack, defense, speed, XP, gold and resistance values to zero. `ContactInterval` defaults to 3 s and `ContactReach` to 12 cm. An unset `ContactElement` resolves to Normal in prepared values. `SwiftChance`, `BonusGoldChance` and `BonusGoldAmount` default to zero. The default Swift speed, cooldown and gold factors are 1.25, 0.8 and 2. `FSpawnEnemyDataRow::bFinalWave` defaults to false. P04 authors the new row chances, bonus amounts and terminal marker explicitly.

`FEnemyPreparedWave` validates timing, capacity, row type and unique weighted references before publishing value copies. `FEnemyPreparedValues` combines the six difficulty values and an independently seeded Swift roll. It preserves floating XP, floors gold after all factors and rejects overflow without replacing the prior result. Legacy initialization remains available during the P03 runtime transition. The schema test uses synthetic rows and class defaults. Saved asset compatibility is a P04 typed read.

## Resolution order

1. Resolve the requested wave and clamp only the curve sample after the last key. For repeated final content, keep the actual advancing wave number for scaling and RNG.
2. Sample difficulty once for a prepared wave. Build a validated weighted list. Publish only after required references are ready.
3. Choose a definition per successful reservation. Record seed, wave, attempt and spawn ordinal. Keep selection, enhancement, attack and loot draws independent.
4. Multiply row stats by curve factors and applicable enhancement. Derive attacks per second from the adjusted interval before composing stat modifiers. Apply the contact clock rules in [P03](P03_EnemySystem.md#contact-and-restrictions).
5. Store scaled XP and gold in the activation snapshot. Apply enhancement before flooring base gold once. Treat the additional coin as a separate claim. Reset visuals, credit and status even when the previous life used the same mesh.

## Representative content, proposed tuning only

Use the same `BP_TestBaseEnemyCharacter` and simple pursuit behavior for all rows. Keep Test_1/2/3 and their DAs for compatibility outside migrated waves. Require explicit bypass only for designated manual/test targets with no presentation DA. The `EnemyData` scan already covers `/Game/Data/Enemies`.

| New row ID | DA suffix | HP / attack / defense / cm per s | Resistance | XP / gold | Authoring proof |
|---|---|---|---|---|---|
| `Enemy_Slime` | Slime | 40 / 10 / 0 / 300 | Water .25 | 1 / 2 | Baseline |
| `Enemy_Cactus` | Cactus | 80 / 12 / 20 / 210 | Wind .50 | 2 / 4 | Armored alternative |
| `Enemy_SlimeRunner` | Slime | 25 / 8 / 0 / 390 | Water .10 | 1 / 2 | Add last by row and wave edit alone, after code freeze |

- Ordinary contact uses Normal, 3 s, 12 cm beyond capsule surfaces. Each row can roll Swift once (5%, speed ×1.25, cooldown ×0.8, gold ×2, distinct scale ×1.15 on mesh only and Air aura). Base and Swift use separate 10% bonus coin roll worth 5 gold. Cap 64 pickups and expire after 15 s. Limits are editable defaults. Seed separate streams per wave and spawn ordinal for selection, enhancement and loot independent of FX and attack RNG.
- Wave_01 Slime only, Wave_02 Slime and Cactus equally, Wave_03 Runner/Cactus/Slime .34/.33/.33, final marker only on 03. Global interval 1 s and cap 50, duration 60 s. Preserve curve keys. Profile higher loads outside gameplay tuning.
- Under `/Game/FabAsset/MonsterForSurvivalGame/` reuse `Mesh/Polyart/Slime_SK` with `Animation/Polyart/Slime/Slime_Walk_ANIM` and `Mesh/Polyart/Cactus_SK` with `Animation/Polyart/Cactus/Cactus_WalkFWD_ANIM`. `asset.get_dependencies` confirms respective `Slime_Skeleton` and `Cactus_Skeleton` matches and shared `Material/DefaultPBR_MAT`. Start with mesh slot defaults and single-node looping playback scaled to actual ground speed. Fit feet, yaw, capsule and scale in Editor, pause at idle. These matches do not prove animation or silhouette quality.
- Reuse `/Game/Data/Niagara/DA_TestEnemyHitNiagara` → `/Game/FX/Combat/Impact/Unclassified/NS_Shuriken_02_Hit` and `/Game/Data/Sounds/DA_TestEnemyHitSound` → `/Game/FabAsset/EffortVocalizations/cues/07_NYKO_-_Jump_Cue` at .6 volume. Temporary hit and detached death cues, substitute one death cue for a duplicate lethal impact. `/Game/FX/Ability/Aura/Wind/NS_Free_Spells_Aura_Air` is cosmetic. Use `/Game/FX/Library/SplineEffects/Unclassified/SplineParticles/NS_Spline_Coin/Resources/Meshes/SM_Coin_02` as pickup visual. Verify bounds/material before use. Final monster audio, disappearance burst, custom enhanced art, reward pickup feedback and balance remain content gaps. Cap transient voices/FX by distance and concurrency without suppressing gameplay or the enhanced silhouette.

## Authoring checks

- Treat the three historical Test rows as compatibility data. Validate or migrate their new defaults before strict validation. Do not infer an empty primary type from a lossy table export.
- For an established behavior, duplicate an eligible row, assign a unique name and ID, reuse or create a DA, add a positive wave weight and validate the full dependency chain. A new native class is unnecessary.
- A genuinely new behavior belongs at a documented extension point. Do not encode behavior by comparing enemy row names, mesh paths or presentation flags.
- Record every functional placeholder, its exact package and replacement criterion. A missing effect may degrade presentation gracefully while still blocking content acceptance if the required fallback cannot be demonstrated.
