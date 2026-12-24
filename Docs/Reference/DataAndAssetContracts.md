# Data and Asset Contracts

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, with uncommitted Pet AI StateTree/CommandPolicy changes in the worktree). `.uasset` row contents and Blueprint CDO overrides are **unverified (UE-MCP unavailable during the original inspection)** unless backed by C++ or `.ini` definitions.

This document is the canonical reference for project-wide `UDataTable` row schemas, `UPrimaryDataAsset` / `UDataAsset` hierarchies, `AssetManager` primary asset registrations, GameplayTags, and custom collision channels. System-specific runtime behavior lives in the corresponding system documents under [`../Systems/`](../INDEX.md).

---

## 1. DataTable Row Schemas

All runtime DataTables are loaded either via `UBornToEndureGameInstance` into `UItemPoolSubsystem` (Pets, Stat Items, Weapon Items) or via `AEnemySpawnDirector` (Enemy definitions and wave spawn schedules).

| DataTable Asset (Unverified Rows) | Row Struct | Source Header | Primary Consumer(s) | Key Fields |
|---|---|---|---|---|
| `DT_Pet` (`Content/Data/DataTableRow/DT_Pet.uasset`) | `FPetDataRow` | `Source/BornToEndure/Data/DataTableRow/PetDataRow.h` | `UItemPoolSubsystem`, `UBornToEndureGameInstance`, `ULobbyPetSelectionWidget`, `UPetManagerComponent` | `RowID`, `Name`, `Description`, `PetIcon` (`TSoftObjectPtr<UTexture2D>`), `PetBaseDataAsset` (`TSoftObjectPtr<UPetBaseDataAsset>`) |
| `DT_StatItem` (`Content/Data/DataTableRow/DT_StatItem.uasset`) | `FStatItemDataRow` : `FItemDataRow` | `Source/BornToEndure/Data/DataTableRow/StatItemDataRow.h` | `UItemPoolSubsystem`, `UPetItemComponent`, `UItemEntryWidget`, `UPetItemSlotWidget`, `UPetItemTooltipWidget`, `ULevelUpRewardWidget`, `ADefaultPlayerController` | Base `FItemDataRow` (`ItemID`, `ItemText`, `ItemType`, `ItemCost`, `ItemIcon`) + `StatModifiers` (`TArray<FStatModifier>`), `SynergyTags` (`FGameplayTagContainer`), `bDebugOnly` (`bool`, excludes row from store/level-up draws) |
| `DT_WeaponItem` (`Content/Data/DataTableRow/DT_WeaponItem.uasset`) | `FWeaponItemDataRow` : `FItemDataRow` | `Source/BornToEndure/Data/DataTableRow/WeaponItemDataRow.h` | `UItemPoolSubsystem`, `ADefaultPlayerController`, `UPetManagerComponent`, `UPetItemComponent`, `UPetCombatComponent` | Base `FItemDataRow` + `WeaponItemDataAsset` (`TSoftObjectPtr<UPetWeaponItemDataAsset>`), `WeaponType` (`EWeaponType`: `None`, `Fire`, `Melee`, `Beam`), `bDebugOnly` (`bool`, excludes row from store/level-up draws) |
| `DT_EnemyData` (`Content/Data/DataTableRow/DT_EnemyData.uasset`) | `FEnemyDataRow` | `Source/BornToEndure/Data/DataTableRow/EnemyDataRow.h` | `AEnemySpawnDirector`, `AEnemySpawner`, `ABaseEnemyCharacter` | `EnemyID`, `EnemyName`, `Description`, `EnemyPrimaryDataAsset` (`FPrimaryAssetId`), `Health`, `AttackPower`, `DefensePower`, `MovementSpeed`, `RewardExp`, `RewardGold`, `ElementResistances` (`TArray<FEnemyElementResistanceEntry>`), `ContactInterval`, `ContactReach`, `ContactElement`, `SwiftChance`, `SwiftSpeedMultiplier`, `SwiftCooldownMultiplier`, `SwiftGoldMultiplier`, `BonusGoldChance`, `BonusGoldAmount` |
| `DT_EnemySpawnWave` (`Content/Data/DataTableRow/DT_EnemySpawnWave.uasset`) | `FSpawnEnemyDataRow` | `Source/BornToEndure/Data/DataTableRow/SpawnEnemyDataRow.h` | `AEnemySpawnDirector`, `ABornToEndureGameModeBase` | `WaveDuration` (default `60.0f` s), `SpawnInterval` (default `1.0f` s), `MaxAliveEnemies` (default `50`), `Enemies` (`TArray<FEnemySpawnEntry>`: `EnemyRowName`, `Weight`), `bFinalWave` (defaults to false) |

### Shared Item Handle & Wave Difficulty Curve

- **`FItemDataHandle`** (`Source/BornToEndure/Data/DataTableRow/ItemDataRow.h`): Lightweight value reference (`EItemType ItemType`, `FName ItemRowName`) passed across `UItemPoolSubsystem`, UI widgets (`UItemEntryWidget`, `UItemStoreWidget`, `UPetItemSlotWidget`), `ADefaultPlayerController`, and `UPetManagerComponent::TryGiveItemToPet`.
- **`CT_WaveDifficulty`** (`Content/Data/CurveTable/CT_WaveDifficulty.uasset`): Bound via `FCurveTableRowHandle` (`HealthCurve`, `GoldCurve`, `ExpCurve`, `AttackCurve`, `DefenseCurve`, `SpeedCurve`) on `ABornToEndureGameModeBase` to evaluate `FWaveDifficultyValues` per wave. See [Game Flow and Session](../Systems/GameFlowAndSession.md).
- **`CT_PlayerLevelExp`** (`Content/Data/CurveTable/CT_PlayerLevelExp.uasset`, Google Sheet `1QJr9qpbM2MQKO2bXU42A9k5_NkftCiDdheIvw6uCfE0`, verified 2026-12-24 KST via `unreal-mcp`: single `RequiredExp` row, Lv 1–20 = `32`→`1280`): Bound via `UPlayerExperienceComponent::LevelExpCurve` (`RequiredExp` row) to scale required player EXP per level, falling back to `DefaultMaxExpForLevelUp` (`6000.f`) when unset. See [Player and Progression](../Systems/PlayerAndProgression.md).

---

The P01 Enemy receiver reads `DT_EnemyData.DefensePower` at activation and combines it with the existing Defense status adjustment. Direct and periodic hits use the same row resistance and defense inputs.

## 2. PrimaryDataAsset & DataAsset Hierarchy

### AssetManager PrimaryAssetType Registrations

Configured in `Config/DefaultGame.ini` (`[/Script/Engine.AssetManagerSettings]`):

| `PrimaryAssetType` | Base Class | Scanned Directory | Owner / Loader |
|---|---|---|---|
| `SoundDataAsset` | `USoundDataAsset` | `/Game/Data/Sounds` | `UEffectSubsystem` (`PreloadEffectAssets`, `SpawnSoundAtLocation`) |
| `NiagaraDataAsset` | `UNiagaraDataAsset` | `/Game/Data/Niagara` | `UEffectSubsystem` (`PreloadEffectAssets`, `SpawnNiagaraAtLocation`) |
| `PetData` | `UPetBaseDataAsset` | `/Game/Data/Pets` | `UPetManagerComponent`, `APetCompanionCharacter` |
| `PetItem` | `UPetItemDataAsset` | `/Game/Data/Items` | `UPetItemComponent`, `FWeaponEffectAssetPreloader` |
| `PetSynergy` | `UPetSynergyDataAsset` | `/Game/Data/Synergies` | `UPetItemComponent` (AssetManager scan for synergy evaluation) |
| `EnemyData` | `UEnemyDataAsset` | `/Game/Data/Enemies` | `AEnemySpawnDirector`, `ABaseEnemyCharacter` |

### DataAsset Class Hierarchy

```mermaid
flowchart TD
    PDA["UPrimaryDataAsset"]
    DA["UDataAsset"]

    PDA --> SoundDA["USoundDataAsset\n(SoundDataAsset)"]
    PDA --> NiagaraDA["UNiagaraDataAsset\n(NiagaraDataAsset)"]
    PDA --> EnemyDA["UEnemyDataAsset\n(EnemyData)"]
    PDA --> PetBaseDA["UPetBaseDataAsset\n(PetData)"]
    PDA --> PetSynergyDA["UPetSynergyDataAsset\n(PetSynergy)"]
    PDA --> PetItemDA["UPetItemDataAsset\n(PetItem)"]

    PetItemDA --> PetStatItemDA["UPetStatItemDataAsset\n(StatModifiers)"]
    PetItemDA --> PetProjItemDA["UPetProjectileItemDataAsset\n(FProjectileModifierData)"]
    PetItemDA --> PetWeaponItemDA["UPetWeaponItemDataAsset\n(Element, OnHit/EventEffects, WeaponClass)"]
    PetWeaponItemDA --> PetFireWeaponDA["UPetFireWeaponItemDataAsset\n(ProjectileClass, FProjectileData)"]

    DA --> StatusDA["UCombatStatusEffectDataAsset\n(FCombatStatusEffectSpec)"]
    DA --> SkillDA["UPetActiveSkillDataAsset\n(Target, Range/Cast/CD, Effects)"]
    DA --> WeaponEffectDA["UWeaponEffectDataAsset\n(Recursive OnHitEffects)"]

    WeaponEffectDA --> WDamageMod["UWeaponDamageModifierEffectDataAsset"]
    WeaponEffectDA --> WStatus["UStatusWeaponEffectDataAsset"]
    WeaponEffectDA --> WExplosion["UExplosionWeaponEffectDataAsset"]
    WeaponEffectDA --> WArea["UAreaWeaponEffectDataAsset"]
    WeaponEffectDA --> WActiveSkill["UPetWeaponActiveSkillEffectDataAsset"]
```

Key contract details per DataAsset family:
- **`UPetBaseDataAsset`** (`Source/BornToEndure/Data/PetBaseDataAsset.h`): Defines visual `PetMesh`, `BaseStats` (`FPetBaseStatSheet`), `ElementResistances`, `AIExecutorType` (`EPetAIExecutorType::BehaviorTree` default vs `StateTree`), `BehaviorTree` / `StateTree` soft references, `StartWeaponID`, `DefaultActiveSkill`, and `SpecialtyElementTag`. See [Pet Lifecycle and Progression](../Systems/PetLifecycleAndProgression.md) and [Pet AI and Commands](../Systems/PetAIAndCommands.md).
- **Saved Pet executor data.** `/Game/Data/DataTableRow/DT_Pet` routes `Pet_01` to `DA_Pet_AI_Pilot` and `Pet_02` to `DA_Pet_Test_02`. `/Game/Bluepinrts/BP_PetCompanionCharacter2` has `DA_Pet_Test_01` as its `PetBaseData` default. All three DAs select `/Game/AI/Pet/ST_PetCommand` and have an empty `BehaviorTree` field. The Power Shot and Healing Field assets under `/Game/Data/Pets/ActiveSkills/Test` remain gameplay dependencies.
- **`UPetWeaponItemDataAsset` / `UPetFireWeaponItemDataAsset`**: Holds `AttackElement` (`Combat.Element.*`), `OnHitEffects` / `EventEffects` (`TArray<FWeaponEffectBinding>`), `WeaponClass`, `WeaponStaticMesh`, unified `AttackCue` (`FPresentationCue`), legacy `WeaponPrimaryAssetIds` fallback, and for fire weapons `ProjectileClass` + `FProjectileData` + `FProjectilePresentationOverrides` (`MeshOverride`, `TravelCueOverride`, `HitCueOverride`). See [Combat, Weapons, and Skills](../Systems/CombatWeaponsAndSkills.md).
- **`FPresentationCue`** (`Source/BornToEndure/Data/PresentationCueTypes.{h,cpp}`): Shared optional presentation struct (`Niagara`, `Sound`, `LocationOffset`, `NiagaraScale`, `VolumeMultiplier`, `PitchMultiplier`) unified across `UPetBaseDataAsset` (`HitCue`/`DownedCue`), `UEnemyDataAsset` (`HitCue`/`DeathCue`), `UPetWeaponItemDataAsset` (`AttackCue`), `FProjectilePresentationOverrides` (`TravelCueOverride`/`HitCueOverride`), `ABaseProjectile` (`DefaultHitCue`), `UExplosionWeaponEffectDataAsset` (`ExplosionCue`), `UAreaWeaponEffectDataAsset` (`AreaCue`), `FPetActiveSkillEffect` (`CastCue`/`LaunchCue`/`SustainedCue`/`HitCue`), and `UCombatStatusEffectDataAsset` (`ApplyCue`/`LoopCue`/`TickCue`). Legacy `FPrimaryAssetId` and pre-C03 `TSoftObjectPtr` fields remain as Phase 1 fallbacks.
- **`UWeaponEffectDataAsset` subclasses** (`Source/BornToEndure/Data/WeaponEffectDataAsset.h`, `PetWeaponActiveSkillEffectDataAsset.h`): Composable definitions for damage, status, explosion, persistent area and skill override. Required effect paths and the acyclic depth-bounded graph gate readiness. Leases retain loaded dependencies and available presentation assets. The P02 focused evidence includes missing optional and required skill dependency controls, graph rejection and in-flight lease retention. See [P02 evidence](../Plans/EnemyCombatRework/ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence).
- **`UCombatStatusEffectDataAsset`** (`Source/BornToEndure/Data/CombatStatusEffectDataAsset.h`): Defines status tag, duration, stack cap, refresh policy, periodic damage / stat modifier entries, and optional `ApplyCue`, `LoopCue`, and `TickCue` (`FPresentationCue`), collected via `AppendOptionalCuePaths`. `FCombatStatusEffectSpec` excludes cues so `CompareScriptStruct` refresh/stack matching stays invariant. See [Enemies and Status Effects](../Systems/EnemiesAndStatusEffects.md) and the authoring guide in `Docs/Guides/EnemyStatusEffectDataAsset.md`.
- **`USoundDataAsset` / `UNiagaraDataAsset`** *(legacy Phase 1 fallback)* wrap `USoundBase*` and `TObjectPtr<UNiagaraSystem>`. Location playback applies `VolumeMultiplier` (default 1, editor range 0–1) on both load paths. Pitch, attenuation and concurrency retain their existing playback defaults.

---

### Pet return, roam, and combat AI settings

`UPetBaseDataAsset` defines three StateTree tuning structs (all distances in centimeters, intervals in seconds):
- **`ReturnSettings` (`FPetReturnSettings`):** `ArrivalRadius = 250`, `ReturnStartRadius = 800`, `ActivityRadius = 1000` (`0 <= ArrivalRadius < ReturnStartRadius <= ActivityRadius`), 4 finite Player-local `FollowOffsets` (`(+130, -130)`, `(+130, +130)`, `(-130, -130)`, `(-130, +130)` cm), `RecheckSeconds = 0.25`, `RetrySeconds = 1.0`.
- **`RoamSettings` (`FPetRoamSettings`):** `RoamSearchRadius = 600`, `MinRoamDistance = 150` (`0 < MinRoamDistance <= RoamSearchRadius`), `MaxRoamAttempts = 8` (`>= 1`), `RoamRetryInterval = 2.0` (`> 0`), `RoamAcceptanceRadius = 60` (`> 0`).
- **`CombatSettings` (`FPetCombatAISettings`):** `DetectionRadius = 1000` (`> 0`), `DetectionInterval = 0.25` (`> 0`), `FailedTargetRetrySeconds = 1.5` (`> 0`), `MaxAttackPointCandidates = 8` (`>= 1`), `GuardBoundaryTolerance = 40` (`>= 0`).

The P05 asset setup (`BornToEndure.PetAI.P05.SetupAssets`) compiles `/Game/AI/Pet/ST_PetCommand` with Runtime leaves (`Returning`, `Approaching`, `Attacking`, `Roaming`, `Idle`) and verifies `/Game/Data/Pets/DA_Pet_AI_Pilot` references `ST_PetCommand` with valid `ReturnSettings`, `RoamSettings`, and `CombatSettings`. The separate `/Game/Tests/PetAI/ST_PetTransitionProbe` remains available for Editor transition tests.

## 3. GameplayTags Registry

Configured in `Config/DefaultGameplayTags.ini` (`ImportTagsFromConfig=True`, `WarnOnInvalidTags=True`):

| Tag Namespace | Registered Tags | Primary Usage |
|---|---|---|
| `Combat.Element.*` | `Normal`, `Fire`, `Ice`, `Lightning`, `Water`, `Wind`, `Poison`, `Bleed` (plus root `Combat`) | Weapon `AttackElement`, Pet `SpecialtyElementTag`, Enemy/Pet `ElementResistances`, exact receiver tag lookup for direct and periodic damage |
| `Combat.Status.*` | `Burning`, `Wet`, `Frostbite`, `Poisoned`, `Bleeding`, `Plague`, `Stunned` | `UCombatStatusEffectDataAsset` / `UCombatStatusEffectComponent` active status keys and `OnStatusChanged` broadcasts |
| `Item.Element.*` | `Fire`, `Ice` | Item element classification |
| `Item.Projectile.*` | `Modifier` | Projectile modifier item classification |
| `Item.Stat.*` | `AttackPower`, `Health` | Stat item classification |
| `Item.Synergy.*` | `FireSet`, `IceSet`, `LightingSet` *(note spelling without 'n')*, `WaterSet`, `WindSet`, `PoisonSet` | Item `SynergyTags` counted by `UPetItemComponent` to activate `UPetSynergyDataAsset` tiers |

> **Observed naming note (source/config fact):** `Config/DefaultGameplayTags.ini` registers `Item.Synergy.LightingSet` (missing `n` compared to `Combat.Element.Lightning`). Any synergy asset referencing lightning synergy tags must match the registered tag spelling.

---

## 4. Custom Collision Channels and Engine Defaults

Configured in `Config/DefaultEngine.ini`:

### Custom Trace & Object Channels

| Engine Channel | Custom Name | Type | Default Response | Typical Usage |
|---|---|---|---|---|
| `ECC_GameTraceChannel1` | `Interaction` | Trace (`bTraceType=True`) | `ECR_Ignore` | Player interaction sweep/line trace (`UInteractionComponent`) |
| `ECC_GameTraceChannel2` | `Projectile` | Object (`bTraceType=False`) | `ECR_Ignore` | Projectiles (`ABaseProjectile`, `APetSkillProjectile`) |
| `ECC_GameTraceChannel3` | `Enemy` | Object (`bTraceType=False`) | `ECR_Ignore` | Enemy capsules, `UEnemyDetectorComponent`, explosion/area sphere overlaps |
| `ECC_GameTraceChannel4` | `Player` | Object (`bTraceType=False`) | `ECR_Ignore` | Player character collision |

### Default Maps & Framework Classes (`[/Script/EngineSettings.GameMapsSettings]`)

- `GameInstanceClass`: `/Game/Core/BP_BornToEndureGameInstance.BP_BornToEndureGameInstance_C`
- `GameDefaultMap`: `/Game/Maps/MainLobby.MainLobby`
- `EditorStartupMap`: `/Game/Maps/PetTest.PetTest`
- `GlobalDefaultGameMode`: `/Game/Core/BP_DefaultGameModeBase.BP_DefaultGameModeBase_C`
- `ActiveGameNameRedirects`: Redirects legacy `TP_Blank` / `/Script/TP_Blank` to `/Script/BornToEndure`.

---

## 5. Validation and Limitations

- **Source-confirmed:** All row structs, DataAsset UPROPERTY definitions, `PrimaryAssetType` paths, GameplayTags, and custom collision channels above are verified directly from C++ headers and `Config/*.ini`.
- **Live-verified (2026-12-24 KST via `unreal-mcp` & `gsheets` CLI, branch `feat/gameplay-balance-tuning`):**
  - All 7 tables (`DT_EnemyData` 6 rows, `DT_Pet` 2 rows, `DT_StatItem` 16 rows, `DT_WeaponItem` 8 rows, `DT_EnemySpawnWave` 3 rows, `CT_WaveDifficulty` 6×30 keys, `CT_PlayerLevelExp` `RequiredExp` Lv 1–20 = `32`→`1280`) verified 1:1 between Google Sheets (`UE DataTables`) and saved `.uasset` files (`is_dirty=false`, clean UTF-8/UTF-16LE Korean text, preserved referencers and icons).
  - Starter Pet DataAssets verified and saved: `DA_Pet_AI_Pilot` (`Pet_01` Fire striker: `ATK 16`, `MaxHP 220`, `Def 15`, `CritRate 0.15`, `CritDmg 1.5`, `AtkSpd 2.0`, `MoveSpd 480`, `FireBonus 0.15`, `FireRes 0.25`) and `DA_Pet_Test_02` (`Pet_02` Guardian/Support: `ATK 11`, `MaxHP 300`, `Def 40`, `CritRate 0.5`, `CritDmg 1.5`, `AtkSpd 2.2`, `MoveSpd 430`, `FireBonus 0.1`, `IceBonus 0.2`, `WaterRes 0.25`, `IceRes 0.15`), with `ReturnSettings`/`RoamSettings`/`CombatSettings` and `ST_PetCommand` unchanged.
  - `/Game/Core/BP_CombatPlayerState` `PlayerExperienceComponent.LevelExpCurve` verified bound to `CT_PlayerLevelExp` / `RequiredExp`.
  - Automated regression `BTEAutomationLogic` NullRHI passed (`72/72`, 0 errors, `Cleanup=Passed`; run `20261224T041318721Z-BTEAutomationLogic-5ec3e98b`).
- **Live-verified (2026-12-24 KST via `unreal-mcp` & `gsheets` CLI, branch `refactor/unified-presentation-cue`):**
  - Wired unified `FPresentationCue` slots across `26` existing assets (`DA_Pet_AI_Pilot`, `DA_Pet_Test_02`, `DA_Enemy_Slime`, `DA_Enemy_Cactus`, `/Game/Bluepinrts/BP_BulletProjectile` CDO `DefaultHitCue`, `DA_Weapon_{Fire,Ice,Lightning,Water,Wind}_01`, `DA_WeaponEffect_{Explosion_Test,Fire_Area_Test}`, `7` `DA_Status_*`, `7` `DA_Skill_*` under `ActiveSkills/Test`) without altering test-protected gameplay or legacy fallback fields.
  - Authored `27` new test-oriented DataAssets inside existing AssetManager-scanned folders: `3` Status Effects (`DA_Status_{VenomStack,RendingBleed,ShatterChill}`), `8` Weapon Effects (`DA_WeaponEffect_{ApplyVenomStack,ApplyRendingBleed,ApplyShatterChill,VenomCloudArea,RendingBlast,FrostNovaExplosion,ExecuteAmp,FlameOverloadSkill}`), `5` Active Skills covering all 5 `FPetActiveSkillEffect` structs (`DA_Skill_{FrostLance,TempestNova,TidalSanctuary,GaleFrenzy,VenomOverdrive}`), `5` Fire Weapons (`DA_Weapon_{Poison,Bleed,FrostNova,ArcShock,SolarOverload}_01`), and `6` Synergies (`DA_Synergy_{Lightning_02,Lightning_03,Water_02,Poison_02,Hybrid_FrostTide,Hybrid_StormGale}`).
  - Updated and synced 1:1 with Google Sheets (`UE DataTables`): `DT_WeaponItem` (`13` rows: `10` playable `75`–`135g` + `3` `bDebugOnly=true`) and `DT_StatItem` (`22` rows: `45`–`115g`, `bDebugOnly=false`, full coverage of all 6 `Item.Synergy.*` tags including `LightingSet` and `WaterSet`), verified clean UTF-8/UTF-16LE Korean (`Name` & `Description`) and `is_dirty=false` across all `55/55` saved assets with `0` missing FX/SFX/Texture references.
  - Post-save `NullRHI` QA passed: focused C03 `2/2` clean (`20261224T075845592Z-ExplicitTests-ae539771`) and regression `BTEAutomationLogic` `72/72` (`0` failed, `0` errors, `Cleanup=Passed`; `20261224T075956744Z-BTEAutomationLogic-4c569eb5`).
  - **Persistent Status-Effect Visuals (`2026-12-24 KST`, via `unreal-mcp` & `NiagaraToolset_System`):** Authored `7` custom infinite-looping `NS_Status_*_Loop` Niagara systems under `/Game/FX/Status/` (`Burning`, `Poisoned`, `Frostbite`, `Bleeding`, `Wet`, `Plague`, `Stunned`; all `UpToDate`, `0` compile/stack errors or warnings, zero light/ribbon renderers) and wired `LoopCue` across all `10` `/Game/Data/Status/DA_Status_*` assets (`VenomStack`/`ShatterChill`/`RendingBleed` use boosted scales `1.15`; `Stunned` uses overhead `Z=100` with `bLocalSpace=true`; `LoopCue.Sound` and `TickCue` left empty to avoid audio/DoT clutter; `EffectSpec`/`DisplayName`/`Description`/`ApplyCue` preserved). Verified `is_dirty=false` across all `17/17` saved assets, full `get_properties` readback, and post-save `NullRHI` QA: focused `3/3` (`20261224T124758939Z-ExplicitTests-ae933e5b`) and `BTEAutomationLogic` `72/72` (`0` failed, `0` errors, `Cleanup=Passed`; `20261224T124829321Z-BTEAutomationLogic-01c03b79`).
  - **Expanded Enemy Roster & Progressive Waves (`2026-12-24 KST`, branch `feat/enemy-roster-expansion`):** Extended `UEnemyDataAsset` and `ABaseEnemyCharacter` to support both `EEnemyPresentationType::SkeletalMesh` and `StaticMesh` (Engine primitives/custom static meshes with optional material & dynamic tinting). Authored `8` new `UEnemyDataAsset`s under `/Game/Data/Enemies/` (`5` Polyart skeletal: `DA_Enemy_Mushroom`, `DA_Enemy_Swarm`, `DA_Enemy_Beholder`, `DA_Enemy_ChestMimic`, `DA_Enemy_TurtleGolem`; `3` geometric primitives: `DA_Enemy_CubeBrute`, `DA_Enemy_FrostOrb`, `DA_Enemy_VoltSpire`) plus `3` `MaterialInstanceConstant`s under `/Game/Data/Enemies/Materials/` (`MI_Enemy_CubeBrute`, `MI_Enemy_FrostOrb`, `MI_Enemy_VoltSpire`). Synced `DT_EnemyData` (`14` rows: `Test_1..3` preserved + `3` baseline + `8` new) and `DT_EnemySpawnWave` (`6` progressive waves `Wave_01`–`Wave_06`, `bFinalWave=true` on `Wave_06`) 1:1 between Google Sheets (`UE DataTables`) and Unreal `.uasset`s (`is_dirty=false`). Verified post-save cold-load `NullRHI` QA: focused `Enemy.*` `4/4` (`20261224T152318202Z-ExplicitTests-7f36e6b6`) and `BTEAutomationLogic` `72/72` (`20261224T152349455Z-BTEAutomationLogic-7acb307c`).
- **Remaining unverified:** Blueprint collision preset overrides on `BP_*` actors and live interactive PIE audiovisual/playtest feel remain pending manual verification.
