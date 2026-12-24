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
| `DT_EnemyData` | `19nCthTNc32xeeiPMLF1sowbE3qGZN38H3Ejj5oQDecg` | `Test_1..3` preserved (clean UTF-8 text) + `Enemy_Slime` (`55 HP / 8 Atk / 0 Def / 4 XP / 3g`), `Enemy_Cactus` (`110 HP / 13 Atk / 25 Def / 8 XP / 6g`), `Enemy_SlimeRunner` (`35 HP / 9 Atk / 0 Def / 390 Spd / 5 XP / 4g`) | Synced Sheets ↔ `/Game/Data/DataTableRow/DT_EnemyData` |
| `DT_EnemySpawnWave` | `1deiuFnL64aHI6PhHnqQJksaM2UHG09aOrG0dCXv7qkc` | `Wave_01`–`Wave_03` (`bFinalWave=TRUE` on `Wave_03`, `60s / 1.0s / max 50`) | Audited — 100% parity, unchanged |
| `DT_Pet` | `13omT6Kt4S0fIiN5NOIMIaoIgBcfbbwfsu4e7SQ-fEeU` | `Pet_01` (`불꽃 슬라임` → `DA_Pet_AI_Pilot`), `Pet_02` (`수호 거북` → `DA_Pet_Test_02`), clean UTF-8 Korean | Synced Sheets ↔ `/Game/Data/DataTableRow/DT_Pet` (+ Pet DAs tuned) |
| `DT_StatItem` | `1G8bDNE5VLpEmA5RSor7tYxLXgwBpeGEDgNoSj-TgguQ` | 16 rows rebalanced (`bDebugOnly=FALSE`, `ItemCost` `45`–`105`g, scaled `StatModifiers`, `PoisonSet` tag wired, clean UTF-8 Korean) | Synced Sheets ↔ `/Game/Data/DataTableRow/DT_StatItem` |
| `DT_WeaponItem` | `1OCNn_N3rLFS1dpkb7zay8BFP7u8jDX6wFGc4fjpbMbk` | 5 normal weapons (`75`–`115`g) + 3 `bDebugOnly=TRUE` test weapons, zero mojibake, descriptions matched to verified `DA_Weapon_*` | Synced Sheets ↔ `/Game/Data/DataTableRow/DT_WeaponItem` |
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
  - **Design Premise & Next Planned Milestone (2026-12-24 KST):**
    - Confirmed Pet weapon premise: Pets treat equipped weapons as internal combat-behavior slots only (no external handheld weapon mesh/attachment visibility planned).
    - **Next Task:** **Unified Presentation Cue Struct** (unifying the dual legacy `FPrimaryAssetId` `USoundDataAsset`/`UNiagaraDataAsset` + `UEffectSubsystem` cue pipeline and the C03 direct `TSoftObjectPtr<UNiagaraSystem|USoundBase>` cue slots into one shared, reusable cue struct across Enemy, Pet, Weapon, Projectile, Weapon Effects, Active Skills, and Status Effects). Starts with branch-management verification (`feat/gameplay-balance-tuning` uncommitted changes vs `main`), followed by read-only code/asset analysis and a Delivery A approval plan.
