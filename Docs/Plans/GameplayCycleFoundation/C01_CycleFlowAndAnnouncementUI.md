# C01 — Cycle Flow, Announcement UI, and Player EXP Curve

> **Plan Index:** [INDEX.md](INDEX.md) · **Architecture:** [Architecture.md](Architecture.md)

## 1. Objective

Enable a smooth, configurable combat-map start sequence (`N`-second delay + reusable Event Announcement Banner) and replace the hardcoded `6000.f` level-up EXP threshold with a CurveTable-driven curve (`CT_PlayerLevelExp`) that updates the HUD immediately on `BeginPlay` and level-up.

---

## 2. Planned Changes

### 2.1 Game Entry Auto-Start & Announcement Delegate (`ABornToEndureGameModeBase`)
- **Files:** `Source/BornToEndure/Core/BornToEndureGameModeBase.{h,cpp}`
- **Properties (`UPROPERTY(EditDefaultsOnly, Category = "GameFlow")`, safe defaults):**
  - `bool bAutoStartGameOnBeginPlay = false;` *(C++ default `false` preserves existing tests; enable on gameplay GameMode BP in C05).*
  - `float PreStartDelaySeconds = 3.0f;` *(clamped `>= 0.f`; delay after entering combat map before calling `StartGame()`).*
  - `float WaveWarmupSeconds = 3.0f;` *(replaces hardcoded `10.f` in `PrepareWave`, or configurable default while keeping `SkipToNextWave()` working).*
- **Reusable Event Announcement Contract:**
  - Struct `FGameAnnouncementData { FText Title; FText Subtitle; float DurationSeconds = 2.5f; EGameAnnouncementKind Kind; }` (`GameStart`, `WaveStart`, `MerchantEvent`, `BossWarning`, `Generic`).
  - Native multicast delegate `FOnGameAnnouncement` / `OnGameAnnouncement` (`void(const FGameAnnouncementData&)`).
  - Public helper `BroadcastAnnouncement(const FGameAnnouncementData& Data)` so future Merchant/Boss systems or `AGameDebugActor` can emit notices through one channel.
  - Emit announcements on `StartGame()` (game start notice) and `TryStartPreparedWave()` (Wave `N` start notice).
  - Clear `PreStartTimerHandle` in `EndGame()` and `EndPlay()`.

### 2.2 Reusable Event Announcement Banner (`UPlayerHUDWidget`)
- **Files:** `Source/BornToEndure/UI/PlayerHUDWidget.{h,cpp}`
- Add optional bindings (`UPROPERTY(meta = (BindWidgetOptional))`):
  - `TObjectPtr<UTextBlock> AnnouncementTitleText;`
  - `TObjectPtr<UTextBlock> AnnouncementSubtitleText;`
  - `TObjectPtr<UPanelWidget> AnnouncementContainer;`
- Add simple programmatic fallback (`EnsureAnnouncementWidgets()`) when optional WBP bindings are absent (matching `EnsureCommandOverlayWidgets()` pattern), so announcements render immediately in PIE without requiring immediate WBP styling.
- Subscribe to `ABornToEndureGameModeBase::OnGameAnnouncement` in `InitializeWidget`, unbind and clear `AnnouncementTimerHandle` in `NativeDestruct`.
- `ShowAnnouncement(const FGameAnnouncementData& Data)`: displays title/subtitle and auto-hides after `DurationSeconds` (latest notice replaces active notice cleanly).

### 2.3 Player EXP CurveTable & Initial HUD Sync (`UPlayerExperienceComponent`, `UPlayerExpBarWidget`)
- **Files:** `Source/BornToEndure/Component/PlayerExperienceComponent.{h,cpp}`, `Source/BornToEndure/UI/PlayerExpBarWidget.cpp`
- Add `UPROPERTY(EditDefaultsOnly, Category = "Experience") FCurveTableRowHandle LevelExpCurve;` and `UPROPERTY(EditDefaultsOnly, Category = "Experience", meta = (ClampMin = "1.0")) float DefaultMaxExpForLevelUp = 6000.f;`.
- Add `ResolveExpForLevel(int32 InLevel) const`: evaluates `LevelExpCurve` at `static_cast<float>(InLevel)` if valid and finite `> 0.f`; otherwise falls back to `DefaultMaxExpForLevelUp`.
- Call `RefreshMaxExpForCurrentLevel()` in `BeginPlay()` and immediately after `++Level` in `ApplyLevelUpIfEligible()` (before broadcasting `OnChangeExpDelegate`).
- Fix `UPlayerExpBarWidget::InitializeWidget`: unbind prior delegate handles if re-initialized, bind `OnChangeExpDelegate` and `OnLevelUpDelegate`, and immediately call `UpdateExpBar(Comp->GetCurrentEXP(), Comp->GetMaxExpForLevelUpFloat())` and `UpdateLevelText(Comp->GetCurrentLevel())`.

---

## 3. Focused Verification Criteria

- **Automation (`NullRHI`):**
  1. `ABornToEndureGameModeBase`: `bAutoStartGameOnBeginPlay == false` stays in `WatingToStart`; enabling it transitions to `Playing` after `PreStartDelaySeconds` and emits `GameStart` announcement; `EndPlay`/`EndGame` cancels pending countdown cleanly.
  2. `UPlayerExperienceComponent`: with a test `UCurveTable`, level 1 → 2 → 3 updates `MaxExpForLevelUp` according to curve keys; without a curve (or invalid/non-positive value), falls back safely to `DefaultMaxExpForLevelUp`.
  3. `UPlayerHUDWidget` / `UPlayerExpBarWidget`: initial HUD sync shows Level 1 and `0 / MaxExp`; announcement displays and auto-hides cleanly without dangling timers on `NativeDestruct`.
- **Docs to sync:** `Docs/Systems/GameFlowAndSession.md`, `Docs/Systems/PlayerAndProgression.md`, `Docs/Systems/UserInterface.md`, `Docs/Reference/DelegateIndex.md` (for `OnGameAnnouncement`).
