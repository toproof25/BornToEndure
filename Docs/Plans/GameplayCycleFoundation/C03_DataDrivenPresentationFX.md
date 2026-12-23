# C03 — Data-Driven Presentation & FX Architecture

> **Plan Index:** [INDEX.md](INDEX.md) · **Architecture:** [Architecture.md](Architecture.md)

## 1. Objective

Ensure every gameplay content category authored via DA/DT — **Pet, Enemy, Weapon, Projectile, Weapon Effect, Active Skill, and Status Effect** — exposes clean, optional/nullable Niagara VFX, Sound, and Mesh hooks in C++ so designers can create diverse content in Unreal Editor without C++ edits or per-variant Blueprints.

---

## 2. Design Principle: Optional, Non-Blocking, Cue-Suppressed-Aware

- Every new FX field uses `TSoftObjectPtr<UNiagaraSystem>`, `TSoftObjectPtr<USoundBase>`, or `TSoftObjectPtr<UStaticMesh>` (null by default).
- Empty FX fields **never** fail `IsDataValid`, `ValidateDefinition`, or async preloading.
- Optional assets load in the existing optional preload batch (`FWeaponEffectAssetPreloader` / `FPetActiveSkillAssetPreloader` / Pet async spawn) and stay alive via existing leases.
- All new playback sites check `UEffectSubsystem::AreCombatCuesEnabled(World)` so the P05 cues-off comparison toggle remains exact.

---

## 3. Planned Changes by Content Type

### 3.1 Pet Presentation Cues (`UPetBaseDataAsset`, `APetCompanionCharacter`, `UPetManagerComponent`)
- **Files:** `Data/PetBaseDataAsset.h`, `Character/Pet/PetCompanionCharacter.cpp`, `Component/PetManagerComponent.cpp`
- Add optional fields on `UPetBaseDataAsset` (`Category = "Presentation"`):
  - `TSoftObjectPtr<UNiagaraSystem> HitNiagara;`
  - `TSoftObjectPtr<USoundBase> HitSound;`
  - `TSoftObjectPtr<UNiagaraSystem> DownedNiagara;`
  - `TSoftObjectPtr<USoundBase> DownedSound;`
- Queue non-null paths as optional loads during Pet spawn preloading (non-blocking).
- Play `HitNiagara`/`HitSound` on positive committed damage in `APetCompanionCharacter::CommitCombatHit` and `DownedNiagara`/`DownedSound` in `NotifyDowned` (guarded by `AreCombatCuesEnabled`).

### 3.2 Fire Weapon Projectile DA Overrides (`UPetFireWeaponItemDataAsset`, `AFireWeapon`, `ABaseProjectile`, `FWeaponEffectAssetPreloader`)
- **Files:** `Data/PetFireWeaponItemDataAsset.h`, `Item/Weapon/FireWeapon.cpp`, `Item/Projectile/BaseProjectile.{h,cpp}`, `Combat/WeaponEffectAssetPreloader.cpp`
- Add optional override struct `FProjectilePresentationOverrides` on `UPetFireWeaponItemDataAsset` (`Category = "WeaponItem Data|Projectile|Presentation"`):
  - `TSoftObjectPtr<UStaticMesh> MeshOverride;`
  - `TSoftObjectPtr<UNiagaraSystem> TravelNiagaraOverride;`
  - `TSoftObjectPtr<USoundBase> TravelSoundOverride;`
  - `TSoftObjectPtr<UNiagaraSystem> HitNiagaraOverride;`
  - `TSoftObjectPtr<USoundBase> HitSoundOverride;`
- Collect non-null paths in `FWeaponEffectAssetPreloader` optional batch so the weapon lease retains them while projectiles are in flight.
- On `AFireWeapon::OnAttack` / `ABaseProjectile::TryFireProjectile`: apply non-null overrides (preserving BP class defaults when null). On `ABaseProjectile::OnProjectileHit`: prefer `HitNiagaraOverride`/`HitSoundOverride` when set, else fall back to existing `HitNiagaraId`/`HitSoundId`. Restore original default mesh/Niagara/Audio on `DeactivateActor_Implementation()` so pooled projectiles never leak overrides across weapons.

### 3.3 Active Skill Stage FX (`UPetActiveSkillEffectTypes`, `UPetCombatComponent`, `APetSkillProjectile`, `FPetActiveSkillAssetPreloader`)
- **Files:** `Data/PetActiveSkillEffectTypes.h`, `Component/PetCombatComponent.cpp`, `Combat/PetSkillProjectile.{h,cpp}`, `Combat/PetActiveSkillAssetPreloader.cpp`
- Extend base `FPetActiveSkillEffect` (`Category = "Presentation"`):
  - `CastNiagara`, `CastSound`: played at Pet location when `TryUseActiveSkill` begins casting (when `CastSeconds > 0`, or on instant cast).
  - `LaunchNiagara`, `LaunchSound`: played at Pet location when the skill fires/activates (`CompleteActiveSkillCastInternal`).
  - Existing `Niagara`, `Sound`: retained as sustained/travel cue (flight VFX/SFX on `APetSkillProjectile`, area VFX on `APetSkillHealingAreaActor`, or execution fallback for AreaDamage/SelfStat/GuaranteedHitEffects if `Launch*` is unset).
  - `HitNiagara`, `HitSound`: played at hit target/impact location for `FPetSkillProjectileEffect` (on `APetSkillProjectile` impact) and `FPetSkillAreaDamageEffect` (on accepted targets or impact points).
- Collect all non-null stage FX paths in `FPetActiveSkillAssetPreloader` optional batch (retained in `FPetActiveSkillAssetLease`).
- Clear projectile hit-override pointers in `APetSkillProjectile::DeactivateActor_Implementation()`.

### 3.4 Weapon Area & Status Effect Optional Cues (`UAreaWeaponEffectDataAsset`, `UCombatStatusEffectDataAsset`)
- **Files:** `Data/WeaponEffectDataAsset.{h,cpp}`, `Combat/WeaponAreaActor.cpp`, `Data/CombatStatusEffectDataAsset.h`, `Component/CombatStatusEffectComponent.cpp`
- Add optional `TSoftObjectPtr<USoundBase> AreaSound` on `UAreaWeaponEffectDataAsset` (included in `AppendOptionalAssetPaths`).
- Add optional `TSoftObjectPtr<UNiagaraSystem> ApplyNiagara` and `TSoftObjectPtr<USoundBase> ApplySound` on `UCombatStatusEffectDataAsset` (played on status application when loaded & `AreCombatCuesEnabled`).

---

## 4. Focused Verification Criteria

- **Automation (`NullRHI`):**
  1. Backward compatibility: existing Pet, Weapon, Skill, and Status DAs with all new FX fields null pass `ValidateDefinition` / preload / execution identically.
  2. Pool hygiene: firing a `FireWeapon` with projectile `MeshOverride`/`TravelNiagaraOverride`/`HitNiagaraOverride` and then returning the projectile to `UObjectPoolSubsystem` restores the BP default mesh/FX before reuse by another weapon.
  3. Lease & cue gating: `FPetActiveSkillAssetPreloader` and `FWeaponEffectAssetPreloader` include optional stage FX paths without failing when null or invalid; `bSuppressCombatCues = true` suppresses all new cue spawns while preserving damage/status/cooldown outcomes.
- **Docs to sync:** `Docs/Systems/CombatWeaponsAndSkills.md`, `Docs/Systems/PetLifecycleAndProgression.md`, `Docs/Systems/EnemiesAndStatusEffects.md`, `Docs/Reference/DataAndAssetContracts.md`.
