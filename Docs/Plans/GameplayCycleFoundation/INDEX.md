# Gameplay Cycle Foundation — Plan Index

> **Created:** 2026-12-23 KST · **Baseline:** `feat/pet-ai-system` (`2192d2d`)
> **Goal:** Complete the minimal C++ structural foundation so Pets, Enemies, Skills, Weapons, Stat Items, Synergies, and Status Effects can be authored, connected, and diversified freely via Editor DataAssets (`DA_*`) and DataTables/CurveTables (`DT_*`/`CT_*`) to playtest one complete gameplay cycle and evaluate game feel.
> **Non-Goal:** This is a **test-oriented structural milestone**, not a release, final-balance, or UX-polish milestone.

---

## 1. One-Cycle Target Loop

1. **Lobby → Combat Entry:** Select a starter Pet from `DT_Pet` in `MainLobby` and travel to the combat map. The Pet spawns with its DA-configured `StartWeaponID` and `DefaultActiveSkill`.
2. **Pre-Start Countdown & Event Announcement:** After `N` seconds, a reusable Event Announcement Banner UI announces game start (same UI contract supports future wave, merchant, and boss notices).
3. **Combat, Waves, and Progression:** Enemies spawn per `DT_EnemySpawnWave` / `CT_WaveDifficulty`. Pets attack and cast skills; kills grant player XP and gold. Required level-up XP scales per level via a new CurveTable (`CT_PlayerLevelExp`).
4. **Rewards, Store, and Synergies:** Level-up choices and the Merchant Store offer both weapons (`DT_WeaponItem`) and stat items (`DT_StatItem`). Equipping items activates tag synergies (`DA_Synergy_*`) and conditional weapon/synergy `ActiveSkillOverride` transitions.
5. **End Condition:** When the player's HP reaches `0`, Game Over triggers and stops the run.
6. **Debug Control Hub:** All runtime state (game flow, waves, difficulty, player progression, weapons, Pets, stats/synergies/skills, enemies/statuses) is inspectable and controllable from one clean `AGameDebugActor` ImGui window (`#if !UE_BUILD_SHIPPING`).

---

## 2. Explicit Exclusions (Deferred to Later Milestones)

- In-run Pet recruitment (keep lobby starter selection; retain 4-slot infrastructure and debug Pet spawn/remove for testing).
- Boss encounters and victory/clear screen flows.
- Independent skill shop/reward acquisition and skill upgrade trees (keep weapon on-hit effects + default/synergy/weapon-override active skills).
- New weapon archetypes (`Melee`, `Beam`) and `AFireWeapon` multi-shot (`ProjectileCount > 1`).
- Final visual polish, UMG art direction, numerical game balance, and Shipping/Cook release packaging.
- Protected project config edits (`.uproject`, `Config/`, `Build.cs`, plugins, input mappings, `GameplayTags.ini` tag renames).

---

## 3. Google Drive & Sheets Source of Truth (`UE DataTables`)

Drive Folder: `https://drive.google.com/drive/folders/1eF0ErXBsPn3o0vqbE-WaulQfI70XXVHX`

| Sheet / Table | Spreadsheet ID | Verified Snapshot (2026-12-24 Balance Pass) | Sync Status |
|---|---|---|---|
| `CT_WaveDifficulty` | `1hfe39yv0nB2M0gOLHrqjPgvo3FYld38efNgnNI-Qw2A` | 30 wave rows × 6 multipliers (`Health`, `Attack`, `Defense`, `Speed`, `Exp`, `Gold`) | Audited — 100% parity, unchanged |
| `DT_EnemyData` | `19nCthTNc32xeeiPMLF1sowbE3qGZN38H3Ejj5oQDecg` | `14` rows: `Test_1..3` preserved + `3` baseline (`Slime`, `Cactus`, `SlimeRunner`) + `8` new (`Mushroom`, `Swarm`, `Beholder`, `ChestMimic`, `TurtleGolem`, `CubeBrute`, `FrostOrb`, `VoltSpire`), clean UTF-8 Korean | Synced 1:1 Sheets ↔ `/Game/Data/DataTableRow/DT_EnemyData` |
| `DT_EnemySpawnWave` | `1deiuFnL64aHI6PhHnqQJksaM2UHG09aOrG0dCXv7qkc` | `6` progressive waves `Wave_01`–`Wave_06` (`bFinalWave=TRUE` on `Wave_06`, `60s / 1.0→0.8s / max 50`) | Synced 1:1 Sheets ↔ `/Game/Data/DataTableRow/DT_EnemySpawnWave` |
| `DT_Pet` | `13omT6Kt4S0fIiN5NOIMIaoIgBcfbbwfsu4e7SQ-fEeU` | `Pet_01` (`불꽃 슬라임` → `DA_Pet_AI_Pilot`), `Pet_02` (`수호 거북` → `DA_Pet_Test_02`), clean UTF-8 Korean | Synced Sheets ↔ `/Game/Data/DataTableRow/DT_Pet` (+ Pet DAs tuned) |
| `DT_StatItem` | `1G8bDNE5VLpEmA5RSor7tYxLXgwBpeGEDgNoSj-TgguQ` | 22 rows (`16` baseline + `6` new playtest items covering `LightingSet`/`WaterSet`/`PoisonSet`/`WindSet`/`IceSet`; `bDebugOnly=FALSE`, `ItemCost` `45`–`115`g, clean UTF-8 Korean) | Synced 1:1 Sheets ↔ `/Game/Data/DataTableRow/DT_StatItem` |
| `DT_WeaponItem` | `1OCNn_N3rLFS1dpkb7zay8BFP7u8jDX6wFGc4fjpbMbk` | 10 normal Fire weapons (`75`–`135`g: `5` baseline + `5` new `Poison`/`Bleed`/`Ice Nova`/`Lightning Amp`/`Fire SkillOverride`) + `3` `bDebugOnly=TRUE` test weapons (`13` rows total, zero mojibake) | Synced 1:1 Sheets ↔ `/Game/Data/DataTableRow/DT_WeaponItem` |
| `CT_PlayerLevelExp` | `1QJr9qpbM2MQKO2bXU42A9k5_NkftCiDdheIvw6uCfE0` | Single `RequiredExp` row, Levels 1–20 (`32`→`1280`), bound on `BP_CombatPlayerState` | Synced Sheets ↔ `/Game/Data/CurveTable/CT_PlayerLevelExp` |

---

## 4. Phase Map

| Phase | Entry File | Core Deliverable | Dependencies |
|---|---|---|---|
| **C01** | [C01_CycleFlowAndAnnouncementUI.md](C01_CycleFlowAndAnnouncementUI.md) | Configurable map-entry auto-start countdown, reusable Event Announcement Banner UI, `CT_PlayerLevelExp` CurveTable support & initial HUD sync | None |
| **C02** | [C02_MixedItemPoolAndStore.md](C02_MixedItemPoolAndStore.md) | `UItemPoolSubsystem` mixed Weapon+Stat pool (`bDebugOnly`, GC/reset safety), `ADefaultPlayerController` Store Stat+Weapon transactions & refund guarantees | None |
| **C03** | [C03_DataDrivenPresentationFX.md](C03_DataDrivenPresentationFX.md) | Optional/nullable DA FX slots across Pet (Hit/Downed), Fire Weapon Projectile overrides, Active Skill (Cast/Launch/Travel/Hit), and Status Effects with non-blocking preloading | None |
| **C04** | [C04_UnifiedGameDebugActor.md](C04_UnifiedGameDebugActor.md) | Clean, consolidated `AGameDebugActor` ImGui hub covering game flow, waves/all 6 difficulty multipliers, player progression/store, Pet state/weapons/items/synergies/skills/debug grants, and enemies/statuses | C01, C02 |
| **C05** | [C05_DataTablesContentAndCycleVerification.md](C05_DataTablesContentAndCycleVerification.md) | Google Sheets (`CT_PlayerLevelExp`, `DT_StatItem` prices/text) & UE Editor DA/DT content authoring, regression/cycle verification, and P05 carry-forward checks | C01–C04 |

See [Architecture.md](Architecture.md) for ownership, contracts, FX matrix, and lifetime invariants.

---

## 5. Decisions Requiring Scope Approval

| ID | Decision | Proposed Default |
|---|---|---|
| **D1** | Auto-start behavior on combat map entry | `ABornToEndureGameModeBase` exposes `bAutoStartGameOnBeginPlay` (C++ default `false` to preserve existing automated/manual tests; enabled on gameplay GameMode BP) + `PreStartDelaySeconds` (default `3.0f`). |
| **D2** | Announcement Banner UI integration | Reusable `FGameAnnouncementEvent` delegate on `ABornToEndureGameModeBase` + `UPlayerHUDWidget::ShowAnnouncement(...)` with `BindWidgetOptional` text/panel and programmatic fallback widget (no mandatory WBP breakage). |
| **D3** | Player EXP CurveTable fallback | `UPlayerExperienceComponent` adds `UPROPERTY(EditDefaultsOnly) FCurveTableRowHandle LevelExpCurve` + `DefaultMaxExpForLevelUp = 6000.f` fallback so all existing unit/functional tests without a curve asset pass unchanged. |
| **D4** | Mixed Stat + Weapon Pool | Both Level-Up (`GetRandomItemData`) and Store (`RerollStoreItems`) draw from valid non-debug `DT_WeaponItem` + `DT_StatItem` rows (`ItemCost >= 0` for Store). |
| **D5** | Optional/Nullable Presentation FX | All newly added Pet, Projectile-override, Skill stage (Cast/Launch/Travel/Hit), and Status FX fields are optional soft references (`TSoftObjectPtr`) loaded in non-blocking optional preload batches; empty slots never block readiness. |
| **D6** | `AGameDebugActor` Consolidation | Consolidate item/weapon grants and Pet spawn/remove into clean tabs inside `AGameDebugActor` while preserving existing `APetItemDebugActor` / `APetAddAndRemoveDebugActor` classes intact (no unapproved class deletion). |

---

## 6. Environment & Editor Backend Note

- **Live MCP Status (2026-12-23 KST):** Neither `ue-mcp` nor Direct Epic Unreal MCP (`unreal-mcp`) is exposed in the current session (**BLOCKED** for live Editor asset inspection/mutation).
- **Execution Impact:** Phases **C01–C04** (C++ implementation + Automation tests) and Google Sheets updates (`gsheets` CLI, verified operational) are unblocked. Phase **C05** Unreal Editor `.uasset` authoring (`CT_PlayerLevelExp`, `DT_*` CSV reimport, `DA_*` creation, `BP_*` CDO assignment) requires connecting an Unreal MCP backend or executing the documented manual Editor steps.

---

## 7. Progress Record (Sole Record)

- **2026-12-23 KST — Plan Created.** Read-only code audit and Google Sheets (`UE DataTables`) inspection completed. User approved C01–C05 and D1–D6.
- **2026-12-24 KST — C01–C04 `Focused-Tested` · Google Sheets Synced · C05 Editor Assets Blocked.**
  - **C01–C04 C++:** Implemented auto-start countdown + `OnGameAnnouncement` (`BornToEndureGameModeBase`), reusable `UPlayerHUDWidget` Announcement Banner (`BindWidgetOptional` + fallback), `UPlayerExperienceComponent` `LevelExpCurve` + `UPlayerExpBarWidget` initial sync, `FStatItemDataRow::bDebugOnly` + `UItemPoolSubsystem` mixed Stat+Weapon & Store draws + `ADefaultPlayerController` Store Stat sync purchase/refund, C03 optional FX across Pet/FireWeapon Projectile overrides (with pool default restore)/ActiveSkill stages (Cast/Launch/Travel/Hit)/AreaSound/Status apply cues, and C04 consolidated 4-tab `AGameDebugActor` + `UPetDebugComponent` (`소환·장비 지급` sub-tab, all 6 wave multipliers, store status, live world enemies, `!GIsAutomationTesting` guard). Registered 5 focused Automation tests in `Source/BornToEndure/Tests/GameplayCycleFoundationTests.cpp` and `Scripts/QA/ExpectedTests.json`.
  - **Builds & Native QA (Verified):**
    - `BornToEndure Win64 Development`: **PASSED** (`Binaries/Win64/BornToEndure.exe`, exit 0).
    - `BornToEndureEditor Win64 Development`: **PASSED** (48/48 actions, both `UnrealEditor-BornToEndure.dll` and `UnrealEditor-BornToEndurePetAITests.dll`, exit 0).
    - **Focused C01–C03 NullRHI (`5/5` passedWithWarnings, 0 errors):** [Summary.json](../../../Saved/QA/Runs/20261223T161808220Z-ExplicitTests-3d6cd94e/Summary.json) (retried from sandbox block `20261223T161324366Z-ExplicitTests-9503aa5d` and isolated-world `NotifyBeginPlay`/`GFrameCounter` test-harness fixes `20261223T161351879Z-ExplicitTests-bd70045b` → `20261223T161512304Z-ExplicitTests-8cb8bdd4` → `20261223T161633660Z-ExplicitTests-2d1f07f0`; 3 expected negative-path warnings from invalid curve row, NaN stat modifier, and Director-less isolated world).
    - **Regression `BTEAutomationLogic` NullRHI (`72/72` passedWithWarnings, 0 errors, cleanup `Passed`):** [Summary.json](../../../Saved/QA/Runs/20261223T161917850Z-BTEAutomationLogic-1f88d0f1/Summary.json).
  - **Google Sheets (`UE DataTables`, verified by readback):**
    - Created `CT_PlayerLevelExp` (`1QJr9qpbM2MQKO2bXU42A9k5_NkftCiDdheIvw6uCfE0`), moved to `UE DataTables` (`1eF0ErXBsPn3o0vqbE-WaulQfI70XXVHX`), populated `RequiredExp` (Lv 1–20: `10`→`750`), exported CSV to conversation scratch.
    - Updated `DT_StatItem` (`1G8bDNE5VLpEmA5RSor7tYxLXgwBpeGEDgNoSj-TgguQ`), added `bDebugOnly=FALSE`, set `ItemCost` (`15`–`30`g across 16 rows), repaired UTF-8 Korean `ItemText`, exported CSV to conversation scratch.
  - **C05 Unreal Editor Assets:** **BLOCKED** — `unreal-mcp` returned stale session ID (`Unknown session id ... client should reinitialize: rejected by transport: Not Found`) and Editor is closed. Exact manual Editor steps and exported CSVs provided.
  - **Docs & Hygiene:** Synced `GameFlowAndSession.md`, `PlayerAndProgression.md`, `UserInterface.md`, `PetLifecycleAndProgression.md`, `CombatWeaponsAndSkills.md`, `DataAndAssetContracts.md`, `DelegateIndex.md` (44 active delegates), `TestingAndDebugging.md`, and `Docs/INDEX.md`; `git diff --check` passed.
  - **Next / Resume Point:** Open Unreal Editor → import `CT_PlayerLevelExp.csv` & `DT_StatItem.csv` and bind `LevelExpCurve` / `bAutoStartGameOnBeginPlay` per C05 manual steps → author diverse DA/DT content and run unassisted one-cycle PIE + P05 carry-forward checks.
- **2026-12-24 KST — C05 DataTable & CurveTable Sync Applied via `unreal-mcp`.**
  - Exported all 7 Google Sheets (`DT_Pet`, `DT_StatItem`, `DT_WeaponItem`, `DT_EnemyData`, `DT_EnemySpawnWave`, `CT_WaveDifficulty`, `CT_PlayerLevelExp`) as CSV via `gsheets` CLI and compared 1:1 against `/Game/Data` assets.
  - **Applied & Saved (`is_dirty=false`):**
    - `/Game/Data/DataTableRow/DT_StatItem`: Updated all 16 rows in-place (`DataTableTools.set_rows`) with `ItemCost` (`15`–`30`g), `bDebugOnly=false`, and clean UTF-8 Korean `ItemText` (`Name`/`Description`). Verified `0 Problems` in `LogCSVImportFactory`, full live readback, UTF-16LE persistence in `DT_StatItem.uasset`, and preserved referencers (`/Game/Core/BP_BornToEndureGameInstance`, `/Game/Test/BP_PetItemDebugActor`).
    - `/Game/Data/CurveTable/CT_PlayerLevelExp`: Created (`CurveTableTools.create`), populated `RequiredExp` (Lv 1–20 = `10`→`750`), removed default `Curve` row, and saved. Verified via `list_rows` (`["RequiredExp"]`), `get_keys` (20/20 keys), and `CT_PlayerLevelExp.uasset` on disk.
  - **Audited — No Mutation Needed:** `DT_EnemySpawnWave` (3 rows) and `CT_WaveDifficulty` (6 rows × 30 waves) matched 100%. `DT_Pet` (2 rows), `DT_WeaponItem` (8 rows), and `DT_EnemyData` (6 rows) matched 100% on all numeric/tag/asset fields; existing clean Korean text in Unreal was preserved because those three Google Sheets still contain mojibake strings.
  - **BP Binding Completed (2026-12-24 KST):** Added `UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Experience", meta = (AllowPrivateAccess = "true"))` to `ACombatPlayerState::PlayerExperienceComponent` (`CombatPlayerState.h`). After user rebuild and manual binding in `/Game/Core/BP_CombatPlayerState`, live `unreal-mcp` readback verified `levelExpCurve = (/Game/Data/CurveTable/CT_PlayerLevelExp.CT_PlayerLevelExp, RequiredExp)`, `is_dirty=false`, and `CT_PlayerLevelExp` referencer link.
  - **Remaining C05 Work:** Configure `BP_BornToEndureGameModeBase` (`bAutoStartGameOnBeginPlay`), author diverse test DA/DT content, and run unassisted one-cycle PIE verification.
- **2026-12-24 KST — Lightweight Playtest Balance Pass (`feat/gameplay-balance-tuning`) — `Focused-Tested`.**
  - Tuned cohesive playtest progression across Google Sheets (`UE DataTables`) first and synced in-place to Unreal Editor assets (`DT_EnemyData`, `DT_Pet`, `CT_PlayerLevelExp`, `DT_StatItem`, `DT_WeaponItem`, `DA_Pet_AI_Pilot`, `DA_Pet_Test_02`), auditing `DT_EnemySpawnWave` and `CT_WaveDifficulty` as harmonized without mutation.
  - Restored clean UTF-8 Korean with zero mojibake across all 7 Google Sheets and verified UTF-16LE / binary float32 persistence in all saved `.uasset` files (`is_dirty=false`, `LogCSVImportFactory` `0 Problems`, all icons/DAs/referencers and `BP_CombatPlayerState.PlayerExperienceComponent.LevelExpCurve` preserved).
  - **Native QA Evidence (`BTEAutomationLogic` NullRHI):** Initial run [Summary.json](../../../Saved/QA/Runs/20261224T034628204Z-BTEAutomationLogic-99be9c11/Summary.json) identified 5 `DA_Pet_Test_02` legacy test-contract assertions (`AttackSpeed >= 2.05`, `FireDamageBonus=0.1`, `IceDamageBonus=0.2`, `CriticalDamage=1.5`, no `Combat.Element.Normal` resistance); after adjusting `DA_Pet_Test_02` (`ATK 11`, `AtkSpd 2.2`, `MaxHP 300`, `Def 40`, `WaterRes 0.25`, `IceRes 0.15`), linked retry [Summary.json](../../../Saved/QA/Runs/20261224T041318721Z-BTEAutomationLogic-5ec3e98b/Summary.json) passed **`72/72`** (`30` clean + `42` `passedWithWarnings`, `0` failed, `0` errors, `Cleanup=Passed`).
  - **Pending Manual Checks:** Attended PIE playtest of Wave 1–3+ pacing, starter Pet role feel (`불꽃 슬라임` vs `수호 거북`), level-up cadence, and Merchant Store purchasing.
- **2026-12-24 KST — Unified Presentation Cue Struct Phase 1 (`refactor/unified-presentation-cue`) — `Focused-Tested`.**
  - Committed balance pass on `feat/gameplay-balance-tuning` (`e4ee58b`, 10 tracked files; `Content/FX/paths.txt` untouched) and branched `refactor/unified-presentation-cue`.
  - Implemented shared `FPresentationCue` (`Data/PresentationCueTypes.{h,cpp}`: `Niagara`, `Sound`, `LocationOffset`, `NiagaraScale`, `VolumeMultiplier`, `PitchMultiplier`), centralized `UEffectSubsystem` playback helpers (`PlayCueAtLocation`, `PlayCueWithLegacyFallback`, `SpawnAttachedNiagara`, `SpawnAttachedCue`, `SpawnPersistentCueAtLocation`, `ApplyCueToComponents`) with `Deinitialize()` handle cleanup, unified slots across Pet/Enemy/Weapon/Projectile/Explosion/Area/Skill/Status with lossless Phase 1 legacy fallback, `AWeaponAreaActor` `AreaRoot` separation + full projectile/area pool transform & audio reset, `AEnemySpawnDirector::OptionalCueAssets` non-blocking wave cue preloading, and removed 4 dead unused `SoundDelegate`/`NiagaraDelegate` declarations (`DelegateIndex.md` reconciled to 40 active delegates).
  - **Builds (Verified):** `BornToEndureEditor Win64 Development` (45/45 actions, exit 0) and `BornToEndure Win64 Development` (26/26 actions, exit 0).
  - **Native QA Evidence (`NullRHI`):**
    - Focused C03 (`2/2` clean pass, 0 warnings, 0 errors): [Summary.json](../../../Saved/QA/Runs/20261224T071941227Z-ExplicitTests-2bbd28ef/Summary.json) (`OptionalFXAndProjectilePoolReset`, `UnifiedPresentationCueContracts`).
    - Regression `BTEAutomationLogic` (`72/72` — 30 clean + 42 `passedWithWarnings`, 0 failed, 0 errors, `Cleanup=Passed`): [Summary.json](../../../Saved/QA/Runs/20261224T072100157Z-BTEAutomationLogic-e97e0bfd/Summary.json).
  - **Next / Pending Manual PIE Tests (Attended Editor PIE):**
    1. **One-Cycle Balance & Progression Feel (`MainLobby` → `PetTest`):** Verify Wave 1–3+ pacing, starter Pet role feel (`불꽃 슬라임` vs `수호 거북`), `CT_PlayerLevelExp` level-up cadence, mixed Stat/Weapon level-up & Merchant Store purchases, and Game Over flow.
    2. **Unified `FPresentationCue` Audiovisual & Fallback Check:** Confirm legacy `FPrimaryAssetId` / pre-C03 FX still play as fallback on unmigrated assets, and verify newly assigned `FPresentationCue` slots (`LocationOffset`, `NiagaraScale`, `VolumeMultiplier`, `PitchMultiplier`) across Pet Hit/Downed, Enemy Hit/Death/`SwiftAura`, Weapon Attack, Projectile Travel/Hit overrides, Explosion, Area, Active Skill (Cast/Launch/Sustained/Hit), and Status `ApplyCue`.
    3. **Pool Reuse & Cues-Off Comparison:** Confirm pooled projectiles (`ABaseProjectile`/`APetSkillProjectile`) and ground areas (`AWeaponAreaActor`) never leak prior overrides/offsets/scales/audio multipliers, and toggle `Alt+Q → 게임 진행 → 전투 효과 끄기` before start to verify all unified cues are suppressed while gameplay/damage/rewards remain intact.
  - **Deferred Follow-Ups:** Phase 2 Editor/MCP `.uasset` legacy-to-`FPresentationCue` value migration & `USoundDataAsset`/`UNiagaraDataAsset`/`DefaultGame.ini` retirement (requires live Unreal Editor), plus Status Loop/Tick cues & Area-Radius auto-scaling (D4).
- **2026-12-24 KST — Test-Oriented Gameplay Content Authoring, Unified `FPresentationCue` Wiring & Sheets 1:1 Sync (`refactor/unified-presentation-cue`) — `Focused-Tested`.**
  - **Existing Playable Assets Wired with `FPresentationCue` (`26` assets via `unreal-mcp`, all test-protected gameplay/legacy fields preserved):**
    - Pets (`2`): `DA_Pet_AI_Pilot`, `DA_Pet_Test_02` (`HitCue`, `DownedCue`).
    - Enemies (`2`): `DA_Enemy_Slime`, `DA_Enemy_Cactus` (`HitCue`, `DeathCue`; `SwiftAura` & legacy IDs untouched).
    - Projectile BP CDO (`1`): `/Game/Bluepinrts/BP_BulletProjectile` (`DefaultHitCue`).
    - Existing Fire Weapons (`5`): `DA_Weapon_Fire_01`, `Ice_01`, `Lightning_01`, `Water_01`, `Wind_01` (`AttackCue`, `ProjectilePresentation.TravelCueOverride`, `HitCueOverride`).
    - Existing WeaponEffects (`2`): `DA_WeaponEffect_Explosion_Test` (`ExplosionCue`), `DA_WeaponEffect_Fire_Area_Test` (`AreaCue`).
    - Existing Status Effects (`7`): `DA_Status_Burning`, `Frostbite`, `Wet`, `Poisoned`, `Bleeding`, `Plague`, `Stunned` (`ApplyCue`).
    - Existing Active Skills (`7`): `DA_Skill_TestPowerShot`, `TestHealingField`, `FireIncarnate`, `TestGuaranteedProc`, `TestPoisonBurst`, `TestSelfBuff`, `TestStunBurst` (`CastCue`/`LaunchCue`/`SustainedCue`/`HitCue`).
  - **Newly Authored Test Content (`27` new DAs inside AssetManager-scanned `/Game/Data/` folders + `11` DataTable rows):**
    - Status Effects (`3`, `/Game/Data/Status/`): `DA_Status_VenomStack` (4-stack Poison DoT), `DA_Status_RendingBleed` (3-stack 2.5% MaxHP Bleed DoT), `DA_Status_ShatterChill` (-15 Def & -30% MoveSpeed).
    - Weapon Effects (`8`, `/Game/Data/WeaponEffects/`): `DA_WeaponEffect_ApplyVenomStack`, `ApplyRendingBleed`, `ApplyShatterChill`, `VenomCloudArea` (6s/1s persistent Area + chained VenomStack), `RendingBlast` (Explosion + 420 cm/s knockback + chained RendingBleed), `FrostNovaExplosion` (Ice Explosion + 260 cm/s knockback + chained ShatterChill), `ExecuteAmp` (`BeforeDamage` 1.25x), `FlameOverloadSkill` (`OnEquip` +0.20 Fire bonus & `FireSet >= 2` Fire-specialty `DA_Skill_TempestNova` override).
    - Active Skills (`5`, `/Game/Data/Pets/ActiveSkills/`): `DA_Skill_FrostLance` (Projectile + ShatterChill), `DA_Skill_TempestNova` (AreaDamage + 60% Stun), `DA_Skill_TidalSanctuary` (HealingArea), `DA_Skill_GaleFrenzy` (SelfStat), `DA_Skill_VenomOverdrive` (GuaranteedHitEffects) — covering all 5 `FPetActiveSkillEffect` archetypes with 4-stage `FPresentationCue`s.
    - Fire Weapons (`5`, `/Game/Data/Items/WeaponItems/FireWeaopnItems/` + `DT_WeaponItem` → `13` rows): `DA_Weapon_Poison_01` (`105g`), `DA_Weapon_Bleed_01` (`120g`), `DA_Weapon_FrostNova_01` (`125g`), `DA_Weapon_ArcShock_01` (`130g`), `DA_Weapon_SolarOverload_01` (`135g`), all `bDebugOnly=false`, `ProjectileCount=1`, `WeaponStaticMesh=None`.
    - Stat Items (`6` new rows in `DT_StatItem` → `22` rows, `60`–`115g`, `bDebugOnly=false`): `Stat_Lightning_01`, `Stat_Lightning_02`, `Stat_Water_01`, `Stat_Water_02`, `Stat_Poison_02`, `Stat_StormCore_01` — closing `LightingSet` & `WaterSet` gaps and expanding `PoisonSet`.
    - Synergies (`6`, `/Game/Data/Synergies/`): `DA_Synergy_Lightning_02` (Tier 2), `DA_Synergy_Lightning_03` (Tier 3 + `DA_Skill_TempestNova`), `DA_Synergy_Water_02` (+ `DA_Skill_TidalSanctuary`), `DA_Synergy_Poison_02` (+ `DA_Skill_VenomOverdrive`), `DA_Synergy_Hybrid_FrostTide` (`IceSet 2 + WaterSet 2` → `DA_Skill_FrostLance`), `DA_Synergy_Hybrid_StormGale` (`WindSet 2 + LightingSet 2` → `DA_Skill_GaleFrenzy`).
  - **Persistence, Readback & Google Sheets 1:1 Sync (Verified):**
    - Saved all `55` created/modified assets (`AssetTools.save_assets`), confirmed `is_dirty == false` across all `55/55`, `0` missing FX/SFX/Texture paths across `219` scanned `/Game/` references, and UTF-16LE Korean `Name`/`Description` persistence across all `13` `DT_WeaponItem` and `22` `DT_StatItem` rows.
    - Synced `DT_WeaponItem` (`1OCNn_N3rLFS1dpkb7zay8BFP7u8jDX6wFGc4fjpbMbk`, `13` rows) and `DT_StatItem` (`1G8bDNE5VLpEmA5RSor7tYxLXgwBpeGEDgNoSj-TgguQ`, `22` rows) to Google Sheets (`UE DataTables`) and verified 1:1 readback parity (`0` mismatches, zero mojibake).
  - **Native QA Evidence (`NullRHI`, post-save cold load):**
    - Focused C03 (`2/2` clean pass, 0 warnings, 0 errors): [Summary.json](../../../Saved/QA/Runs/20261224T075845592Z-ExplicitTests-ae539771/Summary.json) (retried from sandbox block `20261224T075813261Z-ExplicitTests-b55c0633`).
    - Regression `BTEAutomationLogic` (`72/72` — 30 clean + 42 `passedWithWarnings`, 0 failed, 0 errors, `Cleanup=Passed`): [Summary.json](../../../Saved/QA/Runs/20261224T075956744Z-BTEAutomationLogic-4c569eb5/Summary.json) (retried from sandbox block `20261224T075935157Z-BTEAutomationLogic-a10a04b7`).
- **2026-12-24 KST — Persistent Status-Effect Visuals (`LoopCue` + Optional `TickCue`, Option A) (`refactor/unified-presentation-cue`) — `Focused-Tested`.**
  - **C++ Implementation:**
    - Added `FPresentationCue LoopCue`, `FPresentationCue TickCue`, and deduplicating `AppendOptionalCuePaths` on `UCombatStatusEffectDataAsset` (`Data/CombatStatusEffectDataAsset.h`), keeping `FCombatStatusEffectSpec` unchanged so `CompareScriptStruct` refresh/stack compatibility is preserved.
    - Updated `UStatusWeaponEffectDataAsset::AppendOptionalAssetPaths` and `FWeaponEffectAssetPreloader::OnBatchLoaded` to preload `ApplyCue`, `LoopCue`, and `TickCue` in the non-blocking optional cue batch (`FPetActiveSkillAssetPreloader` picks them up automatically via `UStatusWeaponEffectDataAsset::AppendOptionalAssetPaths`).
    - Added backward-compatible `ICombatReceiver::TryApplyCombatStatusWithCues`, `FWeaponEffectExecution::ApplyStatus(..., LoopCue, TickCue)`, and forwarding in `ABaseEnemyCharacter` / `APetCompanionCharacter` / `UStatusWeaponEffectDataAsset::ExecuteOnHit`.
    - Implemented GC-safe `UPROPERTY(Transient) TMap<FGameplayTag, TObjectPtr<UNiagaraComponent>> ActiveLoopComponents` in `UCombatStatusEffectComponent`: attaches `LoopCue` to `ACharacter::GetMesh()` (fallback `Owner->GetRootComponent()`) via `UEffectSubsystem::SpawnAttachedNiagara(..., bAutoDestroy = false)`, reuses live component on same-asset refresh/stack, replaces cleanly on asset change, plays optional `LoopCue.Sound` at most on initial apply, plays optional `TickCue` on periodic DoT ticks when target remains current, honors `UEffectSubsystem::AreCombatCuesEnabled`, and tears down immediately (`DeactivateImmediate()` + `DestroyComponent()`) across expiration/stale-target, `ClearAllEffects()`, pooled enemy `ActivateActor`/`DeactivateActor`, non-pooled enemy lethal `FinishCombatHit`, Pet `NotifyDowned`, and `EndPlay`. Also added a `WITH_DEV_AUTOMATION_TESTS`-only `-NullRHI` transient component fallback in `UEffectSubsystem::SpawnAttachedNiagara` for non-auto-destroy attached lifecycle tests (no change in rendered or Shipping builds).
    - Extended `BornToEndure.GameplayCycle.C03.UnifiedPresentationCueContracts` (`Tests/GameplayCycleFoundationTests.cpp`) to cover `AppendOptionalCuePaths` deduplication, mesh attachment/offset/scale, refresh pointer reuse, asset replacement, multi-status coexistence & independent expiry, `ClearAllEffects`, pooled enemy reactivation (0 leftover actor Niagara components), `bSuppressCombatCues = true` suppression with gameplay preserved, and `EndPlay` teardown.
  - **Builds & Editor/MCP Reconnect (Verified):**
    - Gracefully closed Unreal Editor before building; both `BornToEndureEditor Win64 Development` (40/40 + 4/4 incremental, exit `0`) and `BornToEndure Win64 Development` (20/20 + 3/3 incremental, exit `0`) succeeded cleanly.
    - Relaunched `UnrealEditor.exe` (listening on `127.0.0.1:8000`); after user Antigravity MCP refresh resolved the post-restart stale session ID, verified live `unreal-mcp` (`IsPIERunning = false`, `DA_Status_Burning` reflected `loopCue`/`tickCue`).
  - **Authored Custom Looping Niagara Systems (`7` assets under `/Game/FX/Status/`, `UpToDate`, `0` errors, `0` warnings, `Loop Behavior = Infinite` on all `16` emitters, zero light/ribbon renderers):**
    - `NS_Status_Burning_Loop` (from `NS_TorchFire`; `Fire` + `Embers`, rates `12`/`10`, compact rising orange-red body flames).
    - `NS_Status_Poisoned_Loop` (from `NS_Free_Spells_Aura_Healing`; `Sparks1` + `Smoke`, rates `12`/`7`, acid-green miasma + bubbles, `Scale_All = 0.65`).
    - `NS_Status_Frostbite_Loop` (from `NS_Free_Spells_Aura_Mana`; `Sparks1` + `Smoke` + `Spiral1`, rates `12`/`7`/`2.5`, icy cyan crystals + low cold mist + frost swirl, `Scale_All = 0.68`).
    - `NS_Status_Bleeding_Loop` (from `NS_Free_Spells_Aura_Fire`; `Sparks1` + `Sparks2`, rates `14`/`10`, deep crimson tight torso droplets/sparks, `Lifetime 0.35–0.75s`, `Scale_All = 0.55`).
    - `NS_Status_Wet_Loop` (from `NS_Free_Spells_Aura_Lightning`; `Sparks1` [Collision disabled] + `Wave`, rates `14`/`1.5`, translucent blue gravity-dripping droplets + subtle ripple, `Scale_All = 0.60`).
    - `NS_Status_Plague_Loop` (from `NS_Free_Spells_Aura_Soul`; `Sparks1` + `Smoke` + `Spiral1`, rates `12`/`7`/`3`, dark violet swirling corruption wisps, `Scale_All = 0.68`).
    - `NS_Status_Stunned_Loop` (from `NS_Free_Spells_Aura_Lightning`; `Sparks2` + `Ray`, rates `12`/`7`, `bLocalSpace = true`, bright yellow-white electric stun sparks/arcs, `Scale_All = 0.45`).
  - **Wired All `10` `DA_Status_*` Assets (`/Game/Data/Status/`, `LoopCue.Sound` empty, `TickCue` intentionally empty to avoid high-frequency DoT clutter, `EffectSpec`/`DisplayName`/`Description`/`ApplyCue` untouched):**
    - `DA_Status_Burning` (`NS_Status_Burning_Loop`, `Z=25`, `Scale=1.0`), `DA_Status_Poisoned` (`NS_Status_Poisoned_Loop`, `Z=20`, `Scale=0.95`), `DA_Status_VenomStack` (`NS_Status_Poisoned_Loop`, `Z=22`, `Scale=1.15`), `DA_Status_Frostbite` (`NS_Status_Frostbite_Loop`, `Z=10`, `Scale=0.95`), `DA_Status_ShatterChill` (`NS_Status_Frostbite_Loop`, `Z=12`, `Scale=1.15`), `DA_Status_Bleeding` (`NS_Status_Bleeding_Loop`, `Z=45`, `Scale=0.90`), `DA_Status_RendingBleed` (`NS_Status_Bleeding_Loop`, `Z=45`, `Scale=1.15`), `DA_Status_Wet` (`NS_Status_Wet_Loop`, `Z=20`, `Scale=0.95`), `DA_Status_Plague` (`NS_Status_Plague_Loop`, `Z=15`, `Scale=1.0`), `DA_Status_Stunned` (`NS_Status_Stunned_Loop`, `Z=100`, `Scale=0.95`).
    - Saved all `17/17` assets (`AssetTools.save_assets`), confirmed `is_dirty == false` across `17/17`, verified all 7 `.uasset` files on disk under `Content/FX/Status/`, and verified full `get_properties` readback across all 10 `DA_Status_*`.
  - **Native QA Evidence (`NullRHI`):**
    - Early C++ Focused (`3/3`, `0` errors, retried from `-NullRHI` `FApp::CanEverRender()` failure `20261224T122304376Z-ExplicitTests-e1b503d0`): [Summary.json](../../../Saved/QA/Runs/20261224T122625391Z-ExplicitTests-84ab08d0/Summary.json).
    - Post-save Cold-Load Focused (`3/3` — `1` clean + `2` `passedWithWarnings`, `0` failed, `0` errors): [Summary.json](../../../Saved/QA/Runs/20261224T124758939Z-ExplicitTests-ae933e5b/Summary.json).
    - Post-save Cold-Load Regression `BTEAutomationLogic` (`72/72` — `30` clean + `42` `passedWithWarnings`, `0` failed, `0` errors, `Cleanup=Passed`): [Summary.json](../../../Saved/QA/Runs/20261224T124829321Z-BTEAutomationLogic-01c03b79/Summary.json).
  - **Pending Manual PIE Checks:** Attended Editor PIE visual readability & performance verification of all 7 persistent `NS_Status_*_Loop` effects on Slime/Cactus/Pet meshes (hue/silhouette separation across overlapping Burning/Poisoned/Frostbite/Bleeding/Wet/Plague/Stunned, overhead Stunned `Z=100` clearance, scale contrast on `VenomStack`/`ShatterChill`/`RendingBleed`, instant vanish on expiry/death/pool reuse, frame stability at 30–100 active enemies, and `전투 효과 끄기` toggle suppression), plus one-cycle balance/progression, new weapons/Active Skills/Synergies, and pooled projectile/area cue reset checks.
- **2026-12-24 KST — Periodic Random Merchant Spawning (`feat/periodic-merchant-spawn`) — `Focused-Tested`.**
  - Implemented data-driven periodic Merchant lifecycle on `ABornToEndureGameModeBase` (`FMerchantSpawnSettings`, `EMerchantSpawnLocationMode`, `AMerchantSpawnPoint`, `IMerchantSpawnLocationProvider` / `FDefaultMerchantSpawnLocationProvider`, `OnMerchantSpawnStateChanged`, `MerchantEvent` announcements, retry on placement failure, map-placed suppression without destruction, and `EndGame`/`EndPlay` teardown), plus `AMerchant` availability/despawn gating, `ADefaultPlayerController` merchant-bound store auto-close & focus clearing, `UInteractionComponent` focus & `CanInteract()` guards, and `AGameDebugActor` status/spawn/despawn controls.
  - Updated `/Game/Core/BP_BornToEndureGameModeBase` (`bEnablePeriodicMerchant=true`, `MerchantClass=BP_Merchant`, `FixedPointsWithRandomFallback`, `GroundZOffsetCm=35`, `InitialSpawnDelaySeconds=20`, `SpawnIntervalSeconds=40`, `ActiveDurationSeconds=25`) and removed the permanently placed `BP_Merchant_C_1` from `/Game/Maps/PetTest` via `unreal-mcp` (`is_dirty=false`, readback verified).
  - **Builds & Native QA (`NullRHI`, post-save cold load):** `BornToEndureEditor` + `BornToEndure` Win64 Development exit `0`; focused `Merchant.*` `3/3` (`0` failed, `0` errors; [Summary.json](../../../Saved/QA/Runs/20261224T150915911Z-ExplicitTests-9bddae19/Summary.json)); regression `BTEAutomationLogic` `72/72` (`0` failed, `0` errors, `Cleanup=Passed`; [Summary.json](../../../Saved/QA/Runs/20261224T150945439Z-BTEAutomationLogic-fc96d12f/Summary.json)).
- **2026-12-24 KST — Expanded Enemy Variety Across Waves & Sheets 1:1 Sync (`feat/enemy-roster-expansion`) — `Focused-Tested`.**
  - Extended `UEnemyDataAsset` (`EEnemyPresentationType::SkeletalMesh`/`StaticMesh`, `StaticEnemyMesh`, `bApplyTintColor`/`TintColor`/`TintColorParameterName`) and `ABaseEnemyCharacter` (`StaticPresentationMesh`, clean SkeletalMesh ↔ StaticMesh pool swap & reset, `GetActivePresentationComponent()`).
  - Authored `8` new enemy DataAssets (`5` Polyart skeletal: `DA_Enemy_Mushroom`, `Swarm`, `Beholder`, `ChestMimic`, `TurtleGolem`; `3` primitive meshes: `DA_Enemy_CubeBrute`, `FrostOrb`, `VoltSpire`) + `3` `MaterialInstanceConstant`s under `/Game/Data/Enemies/Materials/`, and synced `DT_EnemyData` (`14` rows, preserving `Test_1..3` & baseline rows) and `DT_EnemySpawnWave` (`Wave_01`–`Wave_06`, `bFinalWave=true` on `Wave_06`) 1:1 between Google Sheets (`UE DataTables`) and Unreal `.uasset`s (`is_dirty=false`).
  - **Builds & Native QA (`NullRHI`, post-save cold load):** `BornToEndureEditor` + `BornToEndure` Win64 Development exit `0`; focused `Enemy.*` `4/4` (`0` failed, `0` errors, `Cleanup=Passed`; [Summary.json](../../../Saved/QA/Runs/20261224T152318202Z-ExplicitTests-7f36e6b6/Summary.json), retried from `20261224T152134976Z-ExplicitTests-f544a156` after restoring `EnemyData:*` primary asset types on unchanged rows); regression `BTEAutomationLogic` `72/72` (`0` failed, `0` errors, `Cleanup=Passed`; [Summary.json](../../../Saved/QA/Runs/20261224T152349455Z-BTEAutomationLogic-7acb307c/Summary.json), retried from `20261224T152206606Z-BTEAutomationLogic-713872b4`).
- **2026-12-24 KST — Per-Pet Instance Granular Combat Statistics & Game Over UI (`feat/pet-combat-statistics`) — `Focused-Tested`.**
  - Added per-Pet-instance GUID statistics types (`Source/BornToEndure/Data/CombatStatisticsTypes.{h,cpp}`: `ECombatDamageSourceCategory`, `FCombatDamageSourceKey`, `FCombatDamageSourceStat`, `FPetInstanceCombatStats`) and extended `FCombatDamageContext` (`SourcePetDisplayName`, `DamageSourceCategory`, `DamageSourceId`, `DamageSourceDisplayName`) + `FEnemyRewardPayload` (`KillerPetInstanceId`, `KillerPetDisplayName`, `PetInstanceContributions`, `RegisterInstanceDamage`) while preserving legacy `PetDamageMap`/`PetDamageStats`.
  - Wired source attribution across `UPetCombatComponent` (`Weapon` row/name & `ActiveSkill` ID/name), `FWeaponEffectExecution::MakeChildSpec` (`WeaponEffect` explosions/areas), `FWeaponEffectExecution::ApplyStatusWithMetadata` + `UCombatStatusEffectComponent::ProcessDueEffects` (`StatusEffect` DoTs), `ABaseEnemyCharacter::CommitCombatHit`, `UPlayerExperienceComponent` (`RecordEnemyRewardStats` + `ResetCombatStats` on run transition), and `ACombatPlayerState` (`PetInstanceCombatStats`, `GetSortedPetInstanceCombatStats`, `GetTotalRunDamage`, `GetTotalRunKills`, `EndPlay` cleanup).
  - Upgraded `UGameStatusWidget` (`BindWidgetOptional` `RunSummaryText`, `TWeakObjectPtr` lifecycle safety, Pet icon loading via `UItemPoolSubsystem`, duplicate-species `#1`/`#2` ordinals, legacy fallback) and `UGameStatusRowWidget` (`BindWidgetOptional` `BreakdownList`/`BreakdownSummaryText` + programmatic fallback), and wired `/Game/UI/GameOver/WBP_GameStatusWidget` (`RunSummaryText` + `ScrollBox_0`) and `/Game/UI/GameOver/WBP_GameStatusRowWidget` (`BreakdownList`) via `unreal-mcp` (`is_dirty=false`, readback verified).
  - Added `Source/BornToEndure/Tests/PetCombatStatsTests.cpp` (`BornToEndure.Stats.MultiPetInstanceSeparation`, `BornToEndure.Stats.ResetTeardownAndUIFormat`) and registered both in `Scripts/QA/ExpectedTests.json`.
  - **Builds & Native QA (`NullRHI`, post-save):** `BornToEndureEditor` + `BornToEndure` Win64 Development exit `0`; focused `Stats.*` `2/2` (`0` failed, `0` errors; [Summary.json](../../../Saved/QA/Runs/20261224T153958090Z-ExplicitTests-aa8f64e5/Summary.json)); regression `BTEAutomationLogic` `72/72` (`0` failed, `0` errors, `Cleanup=Passed`; [Summary.json](../../../Saved/QA/Runs/20261224T154028786Z-BTEAutomationLogic-2f9f9d96/Summary.json)).
