# Gameplay Cycle Foundation — Architecture & Contracts

> **Plan Index:** [INDEX.md](INDEX.md) · **Canonical References:** [Architecture](../../Architecture.md), [PlayerAndProgression](../../Systems/PlayerAndProgression.md), [PetLifecycleAndProgression](../../Systems/PetLifecycleAndProgression.md), [CombatWeaponsAndSkills](../../Systems/CombatWeaponsAndSkills.md), [DataAndAssetContracts](../../Reference/DataAndAssetContracts.md)

---

## 1. End-to-End One-Cycle Flow

```mermaid
flowchart TD
    Lobby["MainLobby\nSelect starter from DT_Pet"] --> Entry["Combat Map Entry\nSpawn Starter Pet (DA StartWeapon + DefaultSkill)"]
    Entry --> Countdown["GameMode PreStart Countdown (N sec)\nOptional AutoStart (BP enabled, C++ test-safe)"]
    Countdown --> Announce["Event Announcement Banner\n(Game Start / Wave / Future Boss & Shop)"]
    Announce --> WaveLoop["Wave Loop\nDT_EnemySpawnWave + CT_WaveDifficulty"]
    WaveLoop --> Combat["Pet Autonomous & Commanded Combat\nWeapon + OnHit Effects + Active Skill"]
    Combat --> Settlement["Enemy Kill Settlement\nXP -> CT_PlayerLevelExp | Gold -> Wallet"]
    Settlement --> LevelUp["Level-Up Reward UI\nMixed Stat + Weapon Pool"]
    Settlement --> Store["Merchant Store UI\nMixed Stat (Sync) + Weapon (Async) Purchase"]
    LevelUp --> Synergy["UPetItemComponent::RebuildSynergyState\nStat Modifiers + Synergies + ActiveSkillOverride"]
    Store --> Synergy
    Synergy --> Combat
    WaveLoop -->|"Player HP == 0"| GameOver["EndGame + Game Over UI"]
```

---

## 2. System Ownership & Lifetime Boundaries

| Concern | Owner | Lifetime & Key Invariants |
|---|---|---|
| Game cycle state, countdown, wave progression & event announcements | `ABornToEndureGameModeBase` | Owns `PreStartTimerHandle` and `WaveTimerHandle`; clears both in `EndGame()` and `EndPlay()`. Broadcasts `OnGameAnnouncement` only when `!bEndingPlay && World && !World->bIsTearingDown`. |
| Event Announcement Banner UI | `UPlayerHUDWidget` | Presentation only; binds `GameMode->OnGameAnnouncement` in `InitializeWidget`, unbinds in `NativeDestruct`. Clears auto-hide timer on `NativeDestruct`. |
| Player EXP curve & atomic gold transactions | `UPlayerExperienceComponent` (`ACombatPlayerState`) | Evaluates `LevelExpCurve` at `BeginPlay` and on level-up; falls back to `DefaultMaxExpForLevelUp` if null or invalid (`<= 0` or non-finite). Preserves `TrySpendGoldForPurchase` rollback and deferred `OnGoldChanged` guarantees. |
| Item/Pet DataTables & mixed offer pool | `UItemPoolSubsystem` (`GameInstance`) | Holds `UPROPERTY(Transient) TObjectPtr<UDataTable>` references for Pet, Stat, and Weapon tables; `Reset()`s cached lists on re-init; filters `bDebugOnly == true` rows out of random draws while keeping direct ID lookup available. |
| Store offer state & purchase orchestration | `ADefaultPlayerController` | Stores `TArray<FItemDataHandle> StoreOffers` + `StoreSold`. Weapon purchases use existing async `RequestWeaponPreparation` → `TryGivePreparedWeaponToPet`; Stat purchases cancel any pending weapon prep and execute synchronous `TrySpendGoldForPurchase` → `TryGiveItemToPet`. |
| Pet equipment, synergies, skills, and FX leases | `UPetItemComponent`, `UPetCombatComponent`, `APetCompanionCharacter` | `FWeaponEffectAssetLease` and `FPetActiveSkillAssetLease` retain optional FX soft assets for the life of in-flight projectiles and active areas. Missing optional FX never fail readiness. |
| Unified ImGui Debug Hub | `AGameDebugActor` + `UPetDebugComponent` | `#if !UE_BUILD_SHIPPING` only. Never mutates state inside ImGui draw stack (defers actions until after `ImGui::End()`). Excluded from automated worlds where required by `TestDevelopment.md`. |

---

## 3. Data-Driven Presentation / FX Matrix

All presentation cues are **optional/nullable**. An empty `TSoftObjectPtr` or invalid `FPrimaryAssetId` silently skips playback without failing asset validation or preloading, allowing content authors to add gameplay entries first and swap FX/Audio later. All runtime playback respects `UEffectSubsystem::AreCombatCuesEnabled(World)`.

| Domain | Asset Class | Existing Cues | Gaps Added in C03 |
|---|---|---|---|
| **Enemy** | `UEnemyDataAsset` | `EnemyMesh`, `EnemyMaterial`, `WalkAnimation`, `MeshOffset`, `SwiftAura`, `BonusGoldMesh`, `HitEnemySoundId`, `HitEnemyNiagaraId`, `DeathEnemySoundId`, `DeathEnemyNiagaraId` | None (already complete) |
| **Pet** | `UPetBaseDataAsset` | `PetMesh` | Optional `HitNiagara`, `HitSound`, `DownedNiagara`, `DownedSound` (`TSoftObjectPtr`, optional preload) |
| **Weapon** | `UPetWeaponItemDataAsset` | `WeaponStaticMesh`, `WeaponPrimaryAssetIds` (`Spawn`/`Attack` Sound & Niagara) | None (weapon-level cues exist) |
| **Weapon Projectile** | `UPetFireWeaponItemDataAsset` + `FProjectileData` | Only BP class defaults on `ABaseProjectile` (`ProjectileMesh`, `NiagaraComp`, `AudioComp`, `HitSoundId`, `HitNiagaraId`) | Optional DA overrides (`ProjectileMesh`, `TravelNiagara`, `TravelSound`, `HitNiagara`, `HitSound`) applied on `TryFireProjectile` and cleared on pool deactivation |
| **Weapon Effects** | `UExplosionWeaponEffectDataAsset`, `UAreaWeaponEffectDataAsset` | `ExplosionNiagara`, `ExplosionSound`, `AreaNiagara` | Optional `AreaSound` on `UAreaWeaponEffectDataAsset` |
| **Active Skill** | `UPetActiveSkillDataAsset` + `FPetActiveSkillEffect` | Single `Niagara`/`Sound` (used as travel on projectile, execute on area/buff) | Explicit optional stages: `CastNiagara`/`CastSound` (cast start), `LaunchNiagara`/`LaunchSound` (projectile fire / effect trigger), existing `Niagara`/`Sound` (travel / sustained area), and `HitNiagara`/`HitSound` (per-target impact / skill projectile hit) |
| **Status Effect** | `UCombatStatusEffectDataAsset` | `DisplayName`, `Description`, `EffectSpec` | Optional `ApplyNiagara`, `ApplySound` played on new/refreshed status application when cues are enabled |

---

## 4. Unified `AGameDebugActor` UX Architecture

Keep windows uncluttered (no nested walls of controls; fixed summary header + 4 clean tabs + collapsible detail sections):

1. **게임 진행 (Game & Wave)** — State badge, elapsed time, Wave #, Wave Timer progress bar, **all 6** `FWaveDifficultyValues` multipliers (`HP`/`ATK`/`DEF`/`SPD`/`EXP`/`Gold`), Start/End/Next Wave buttons, Test Announcement trigger, Combat Cues OFF toggle (Development PIE pre-start).
2. **플레이어 (Player & Store)** — HP bar + Invincibility toggle, Level + Curve EXP bar (`Current / CurveRequired`) + Gold, Debug grants (`+1 Level`, `+EXP`, `+Gold`), Store open state & quick inspect, Nearby Enemy count summary.
3. **Pet 관리 (Pets, Weapons & Skills)** — Existing `UPetDebugComponent` command/overlay/stat/skill controls + clean collapsible sections for:
   - **Pet Spawn / Remove** (absorbed from `APetAddAndRemoveDebugActor`, using `DT_Pet` rows via `RequestSpawnAndAddPet` / `RemovePet`).
   - **Weapon & Stat Item Grant** (absorbed from `APetItemDebugActor`, search + type filter + synergy filter + instant equip/grant for selected Pet).
4. **Enemy (Enemies & Status)** — Active enemy count by row/class, Enemy Status Overlay toggle, Manual stationary test target spawn/remove (`PetTest` standalone PIE).

---

## 5. Compatibility & Regression Safeguards

- **Existing tests stay green:**
  - `ABornToEndureGameModeBase::bAutoStartGameOnBeginPlay` defaults to `false` in C++ so all existing tests that call `StartGame()` manually observe `WatingToStart` first.
  - `UPlayerExperienceComponent` keeps `DefaultMaxExpForLevelUp = 6000.f` when `LevelExpCurve.IsNull()`, preserving existing EXP/LevelUp Automation tests.
  - Existing `UPetActiveSkillDataAsset` and `UPetFireWeaponItemDataAsset` `.uasset` files load cleanly because all new C03 FX fields are optional with `nullptr` defaults.
- **No unapproved removals:** Legacy `APetItemDebugActor` and `APetAddAndRemoveDebugActor` remain compilable until separate cleanup approval.
