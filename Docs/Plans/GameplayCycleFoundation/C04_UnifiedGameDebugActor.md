# C04 — Unified GameDebugActor (Clean ImGui Hub)

> **Plan Index:** [INDEX.md](INDEX.md) · **Architecture:** [Architecture.md](Architecture.md)

## 1. Objective

Consolidate runtime game-state inspection and testing controls into **`AGameDebugActor`** with a clean, low-clutter ImGui layout so testers can inspect and drive every part of the gameplay cycle (game flow, waves, weapons, Pets, items, synergies, skills, enemies, and status effects) from one window without needing multiple overlapping debug windows.

---

## 2. UX & Safety Rules

- Strictly `#if !UE_BUILD_SHIPPING`.
- Defer all gameplay mutations until after `ImGui::End()` (existing `EGameDebugAction` / `FPendingPetAction` pattern) to avoid ImGui stack corruption or reentrancy.
- Keep each tab scannable: status summary header + compact action row + collapsible detail sections (no giant ungrouped checklists).
- Automated worlds must not register manual ImGui overlays or alter automated test behavior (preserve `TestDevelopment.md` isolation rules).
- Keep legacy `APetItemDebugActor` and `APetAddAndRemoveDebugActor` intact in source until separate removal approval.

---

## 3. Planned Tab Structure (`AGameDebugActor` + `UPetDebugComponent`)

### Tab 1: `게임 진행` (Game Flow & Waves)
- **Status summary:** GameState badge, Wave #, elapsed time, Wave timer progress bar, Pre-start countdown timer (when waiting).
- **Wave difficulty table (compact 1-line or 2x3 grid):** Display **all 6** `FWaveDifficultyValues` multipliers (`HP`, `ATK`, `DEF`, `SPD`, `EXP`, `Gold` — currently `ATK`/`DEF`/`SPD` are hidden).
- **Controls:** `게임 시작`, `게임 종료`, `다음 웨이브로 건너뛰기`, `안내 문구 테스트` (calls `GameMode->BroadcastAnnouncement`), `전투 효과 끄기` checkbox (Development PIE pre-start).

### Tab 2: `플레이어` (Player, Curve EXP & Store)
- **Status:** HP bar, Invincibility state, Level, EXP progress bar (`CurrentEXP / CurveMaxEXP` + active CurveTable row indicator), Gold.
- **Controls:** Invincibility toggle, `레벨업 +1`, `EXP +100` / `+1,000`, `골드 +100`.
- **Store / Summary (collapsible):** Current store open state, current offer handles & sold flags (read-only), Nearby detected enemy count, Owned Pet quick summary.

### Tab 3: `Pet 관리` (`UPetDebugComponent` — Roster, State, Equipment & Skills)
- Retain existing compact Pet slot selector, command header, overlay/debug-shape toggles, selected Pet stats/AI phase/command telemetry, active skill cooldown/override source, and inventory removal.
- Add two clean collapsible sections (replacing the need to open separate windows):
  1. **`Pet 소환 / 제거` (Collapsible, default closed):** Lists `DT_Pet` row names from `UItemPoolSubsystem::GetPetRowNames()`, button to spawn via `RequestSpawnAndAddPet` into free slot (up to 4), and button to remove selected Pet via `RemovePet`.
  2. **`무기 / 스탯 아이템 지급` (Collapsible, default closed):** Compact search box + `Weapon` / `Stat` filter reading live `UItemPoolSubsystem` tables; clicking an item grants it to the selected Pet (`RequestWeaponPreparation` + `TryGivePreparedWeaponToPet` for weapons, `TryGiveItemToPet` for stat items) and displays last action status + active synergy list.

### Tab 4: `Enemy` (Enemies & Status Effects)
- Active enemy total + per-row/class count table (live `ABaseEnemyCharacter` scan in world, not just player detector radius).
- `Enemy 상태이상 표시` world overlay checkbox.
- Standalone `PetTest` PIE stationary manual test target spawn/remove + HP/hit counter (preserved as-is).

---

## 4. Focused Verification Criteria

- **Static & Build:** Compiles cleanly in both `Development Editor` and `Shipping` (`#if !UE_BUILD_SHIPPING` clean).
- **Automation (`NullRHI`):** Verify no crash/registration leak in automated worlds; existing `T08` / `DamageLifecycle` tests unaffected.
- **Attended Editor PIE:** Verify all 4 tabs render cleanly without clipping, all 6 wave multipliers match `CT_WaveDifficulty`, inline Pet spawn/remove and Weapon/Stat item grants work on live Pets, and `Announcement` test button triggers the HUD banner.
- **Docs to sync:** `Docs/Reference/TestingAndDebugging.md` (manual debugging controls section).
