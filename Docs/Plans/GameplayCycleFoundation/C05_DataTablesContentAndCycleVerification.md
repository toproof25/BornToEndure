# C05 — DataTables, Editor Content Authoring, and Cycle Verification

> **Plan Index:** [INDEX.md](INDEX.md) · **Architecture:** [Architecture.md](Architecture.md)

## 1. Objective

Synchronize Google Sheets (`UE DataTables`), bind the new CurveTable and GameMode settings in Unreal Editor, author an initial diverse test roster (Pets, Enemies, Weapons, Stat Items, Synergies, Status Effects, Active Skills) using DA/DT alone, and verify one complete unassisted gameplay cycle.

---

## 2. Google Sheets (`UE DataTables`) Work

Drive folder: `https://drive.google.com/drive/folders/1eF0ErXBsPn3o0vqbE-WaulQfI70XXVHX`

| Action | Target Sheet | Details |
|---|---|---|
| **Create** | `CT_PlayerLevelExp` | New CurveTable sheet inside `UE DataTables` folder. Row `RequiredExp`, columns `1..20` (e.g. Level 1 = `15`, Level 2 = `30`, Level 3 = `50`, progressively scaling for rapid test playability; easily tuned later). |
| **Update** | `DT_StatItem` (`1G8bDNE5VLpEmA5RSor7tYxLXgwBpeGEDgNoSj-TgguQ`) | Add `bDebugOnly` column (`FALSE` for normal rows), assign non-zero `ItemCost` (`10`–`40g`) so stat items are purchasable in Store, and repair garbled Korean `ItemText` strings with clean UTF-8 text. |
| **Expand (Test Variety)** | `DT_Pet`, `DT_WeaponItem`, `DT_EnemyData`, `DT_EnemySpawnWave` | Add test variety rows once C01–C03 schemas are compiled so fun/game-feel evaluation can iterate purely in Sheets + Editor. |

> **Rule:** Mutating Google Sheets (`gsheets mutate` / `gdrive mutate`) requires explicit user approval and plugin permission grant.

---

## 3. Unreal Editor Asset Checklist (Requires MCP or Manual Editor Steps)

> **Current Backend Status (2026-12-24 KST):** Direct Epic Unreal MCP (`unreal-mcp`) connected and verified. `/Game/Data/CurveTable/CT_PlayerLevelExp` (`RequiredExp`, Lv 1–20), `/Game/Data/DataTableRow/DT_StatItem` (16 rows: `ItemCost` `15`–`30`g, `bDebugOnly=false`, UTF-8 Korean `ItemText`), and `/Game/Core/BP_CombatPlayerState` (`PlayerExperienceComponent.LevelExpCurve` → `CT_PlayerLevelExp` / `RequiredExp`, after adding `UPROPERTY` on `ACombatPlayerState::PlayerExperienceComponent`) are all saved (`is_dirty=false`) and readback-verified. `BP_BornToEndureGameModeBase` auto-start settings and DA variety authoring remain pending.

| Target Unreal Path | Operation | Verification / Rollback |
|---|---|---|
| `/Game/Data/CurveTable/CT_PlayerLevelExp` *(created & saved 2026-12-24)* | Created via `CurveTableTools.create`, populated `RequiredExp` (Lv 1–20 = `10`→`750`), removed default `Curve` row, saved. | Verified via `list_rows`, `get_keys`, `is_dirty=false`, disk `.uasset`; delete asset to roll back. |
| `/Game/Core/BP_CombatPlayerState` *(bound & saved 2026-12-24)* | Added `UPROPERTY(VisibleAnywhere, BlueprintReadOnly)` on `ACombatPlayerState::PlayerExperienceComponent`; user rebuilt and bound `LevelExpCurve` → `CT_PlayerLevelExp` / `RequiredExp`, saved. | Verified via live readback (`curveTable=/Game/Data/CurveTable/CT_PlayerLevelExp.CT_PlayerLevelExp`, `rowName=RequiredExp`), referencers, and `is_dirty=false`; reset handle to `None` to roll back. |
| `BP_BornToEndureGameModeBase` *(or `PetTest` World Settings GameMode)* | Set `bAutoStartGameOnBeginPlay = true`, `PreStartDelaySeconds = 3.0`, `WaveWarmupSeconds = 3.0`. | Compile, save, verify in `PetTest` PIE; revert BP defaults to roll back. |
| `/Game/Data/DataTableRow/DT_StatItem` *(updated & saved 2026-12-24)* | Applied all 16 rows in-place via `DataTableTools.set_rows` (`ItemCost` `15`–`30`g, `bDebugOnly=false`, UTF-8 Korean `ItemText`), saved. | Verified `0 Problems` in `LogCSVImportFactory`, live readback + UTF-16LE `.uasset` Name/Description check, referencers preserved, `is_dirty=false`; Git revert `.uasset` to roll back. |
| `/Game/Data/Pets/DA_Pet_*`, `/Game/Data/Items/.../DA_Weapon_*`, `/Game/Data/Pets/ActiveSkills/.../DA_Skill_*`, `/Game/Data/Status/DA_Status_*`, `/Game/Data/Enemies/DA_Enemy_*` | Author test variety using C03 optional FX slots (Cast/Launch/Travel/Hit Niagara & Sound, Pet Hit/Downed FX, Projectile overrides). Missing FX may remain null and be filled iteratively. | Run `IsDataValid` / Data Validation on modified DAs; verify zero preload errors in PIE. |

---

## 4. Cycle Verification & P05 Carry-Forward Checks

1. **Automated Suite (`Scripts/QA/RunTests.ps1`):**
   - Run all new C01–C03 focused Automation tests (`NullRHI`).
   - Run existing Combat, Pet AI, and Enemy Functional regressions (`Regression` / targeted groups) to confirm zero regressions.
2. **Unassisted One-Cycle PIE Playtest (`MainLobby` → `PetTest`):**
   - Test both starters (`Pet_01`, `Pet_02`) with no debug grants or invincibility.
   - Verify: starter Pet + starting weapon spawn → `N`-sec countdown + Game Start announcement banner → enemies spawn & combat begins → kills grant XP/Gold → Level 2 reached via `CT_PlayerLevelExp` → Level-Up shows mixed Stat + Weapon choices → Merchant Store sells Stat + Weapon items (and refunds on failure) → Synergy & conditional `ActiveSkillOverride` activate → FX play cleanly (and null FX slots cause zero warnings/crashes) → Player death triggers Game Over cleanly.
   - Verify `AGameDebugActor` inspects and controls all cycle states cleanly.
3. **P05 Carry-Forward Preservation:**
   - Record natural starter observations (elapsed time, wave, gold/min, first level-up time, first affordable/completed purchase) and cues-off comparison (`전투 효과 끄기`) in [P05_IntegrationAndPerformance.md](../EnemyCombatRework/P05_IntegrationAndPerformance.md#progress-record) when observed.
