# Authoring enemies and waves

Use [Data and Asset Design](../Plans/EnemyCombatRework/DataAndAssetDesign.md) for the schema and approved tuning. Use [Enemies and Status Effects](../Systems/EnemiesAndStatusEffects.md) for activation, combat and retirement.

## Presentation and definition

1. Reuse a compatible presentation or create a `UEnemyDataAsset` under `/Game/Data/Enemies`. Confirm the full `EnemyData:<asset name>` primary ID and load the `Game` bundle. Choose a mesh and a walk animation bound to its skeleton. Set mesh offset and reference ground speed in cm/s. Check material slots, hit and detached death cues, the Swift scale and aura, and the bonus pickup mesh.
2. Add a unique `FEnemyDataRow` to `DT_EnemyData`. Reference the full primary ID. Author HP, attack, defense, movement speed, element resistances, contact interval and reach, XP and gold. Set the Swift and bonus probabilities explicitly. Preserve the typed IDs and compatibility defaults of `Test_1`, `Test_2` and `Test_3`.
3. Add the row to the intended `DT_EnemySpawnWave` entry with a positive weight. Keep one explicit final wave. The final row repeats after its wave number. Confirm the gameplay GameMode resolves all six curve handles and that wave duration, cadence and global population cap agree with the intended encounter.

`Enemy_SlimeRunner` is the data-only example. It reuses `EnemyData:DA_Enemy_Slime`, sets 390 cm/s base movement speed and has weight .34 in `Wave_03`. The Director still selects the row through the weighted table and activates the common enemy Blueprint.

## Validate before use

- Cold-load the saved tables, GameMode and all Game-bundle presentation dependencies. Run `Scripts/QA/RunTests.ps1 -Tests BornToEndure.Enemy.Content` and check the native result and cleanup. This check covers the registered migration contract.
- Exercise placement from both spawn origins in a navigable Gameplay world. Observe weighted selection, pursuit, contact, mitigation, status, death, settlement and pool reuse. Confirm generation boundaries and inspect the native Functional evidence in the [P04 record](../Plans/EnemyCombatRework/P04_AssetMigration.md#progress-record).
- In rendered play, inspect foot placement, facing and gait at actual movement speeds. Confirm material quality, Swift readability, hit and death timing, and pickup cues. The current temporary hit Niagara and sound use `DA_TestEnemyHitNiagara` and `DA_TestEnemyHitSound`. Replace them when the final enemy cues are ready. Retain the [presentation inventory](../Plans/EnemyCombatRework/DataAndAssetDesign.md) with any replacement criteria.

## Adding new behavior

Use the existing data fields for variants of pursuit or contact. For a new combat effect, extend the documented [effect contract](../Plans/EnemyCombatRework/CombatContract.md) and test it with an independent receiver. A status or effect should keep gameplay admission, attribution and retirement independent of its presentation assets.
