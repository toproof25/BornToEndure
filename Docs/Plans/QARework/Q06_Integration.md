# Q06 — Prove second-system reuse and release isolation

## Objective and limits

Prove the same native profiles and evidence work for attack/damage, then verify release isolation. No new combat system, dashboard, general test framework or CI.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q05 output](Q05_Cutover.md), Q00 manifest and Docs/Systems/CombatWeaponsAndSkills.md for affected ownership. Requires reviewed cutover and coordinated incremental build, test and package access.

## Change targets

Modify Config/DefaultEngine.ini and Scripts/QA/ExpectedTests.json for Combat/AttackDamage group and final full membership. Keep Source/BornToEndure/Tests/{PetDamageTests.cpp,WeaponEffectTests.cpp,WeaponEquipTestFixture.h}: use existing assertions and fixtures. Update Docs/Reference/TestingAndDebugging.md and Docs/Systems/CombatWeaponsAndSkills.md with observed coverage; Docs/Reference/DevelopmentEnvironment.md with qualified configurations. Inspect Source/{BornToEndure.Target.cs,BornToEndureEditor.Target.cs}, both module Build.cs, BornToEndure.uproject and Config/DefaultGame.ini. If cook rules are insufficient, approve Config/DefaultGame.ini packaging DirectoriesToNeverCook for /Game/Tests after dependency audit; additional production referencer fixes require exact-target renewed approval. Preserve legitimate production StateTree and Pet Data Assets.

Second use case: run BornToEndure.Pet.P07.HitResult, BornToEndure.Pet.P03.DamageLifecycle and ProjectilePool, plus relevant WeaponEffectDispatch, WeaponAreaDamage, WeaponAttackLease and migration leaves. Keep effect-bearing data where required. Verify independent fixtures and real damage/pool release, not simulated result events. Share artifact/index/profile code by use; extract fixture logic only for two demonstrated compatible owners with separately approved exact files. Defer further maps/modules until a representative scenario needs them. Stage a clean Shipping package outside the repository's source inputs; use actual build/cook outputs, not Editor module type or test folder as proof.

## Acceptance and verification TODO

- [ ] Run affected combat and Pet leaves first; compare original failures before retry. Complete Full across every qualified child, reconcile all required cases and open manual items. Prove compatibility comparison survives an intentional build change and rejects incompatible modes.
- [ ] Verify Development Editor and game targets, Shipping build receipt/staged binaries exclude BornToEndurePetAITests and production cooked package inventory excludes /Game/Tests and Editor-only probes/BP references. Audit WITH_DEV_AUTOMATION_TESTS/WITH_EDITOR guards and unintended QA runtime registration. Record command, manifest and staged package evidence. Missing cook or client evidence leaves Release open.
- [ ] Validate releasable gameplay assets still load and final docs, current ID manifests, baseline authority and rollback instructions agree. No unresolved regression/cleanup failure, omitted case or unapproved coverage reduction at closure.

**Manual / coordinated:** Run packaged gameplay smoke for launch/travel and needed player/input/HUD behavior using representative RHI; verify manual-debug behavior in its supported development environment. Performance remains separate until hardware, budget and workload are approved.

## Output contracts

Full and Release evidence by environment, second-system adoption record, measured gaps and final integrated review. New systems can add a leaf/group through the existing native extension procedure.

## Review and rollback

R3 final integrated review of coverage, attack/damage assertions, baseline comparison and actual Shipping/cook isolation before closure. Remove only new groups or incorrect cook exclusion under approval and retest both included production references and excluded QA references. Keep prior accepted evidence and baseline.

## Progress record

Planned. Implementation approval, execution evidence and review pending. On handoff record revision, changed targets, run IDs, failed or missing checks, reviewer decision and next owner here and in [the index](INDEX.md).
