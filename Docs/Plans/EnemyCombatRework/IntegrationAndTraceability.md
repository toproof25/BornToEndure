# Integration and traceability

[Plan index](INDEX.md) · [Decision table](ExecutionPlans/P00_ChangePlan.md#7-decision-table) · [Verification procedure](Validation.md)

## Requirement matrix

Use [validation dispositions](Validation.md#validation-dispositions) for timing and [phase records](INDEX.md#phase-map) for outcomes. Each matrix row inherits its producer checks. Integration reconciles results without repeating valid proof.

| ID | Requirement and decision | Producer → consumer | Minimum closure evidence |
|---|---|---|---|
| I01 | Common damage, resistance and actual HP loss · D2 | P01 → P02, P03 | [C01–C05](P01_CombatFoundation.md#acceptance-scenarios), Player/Pet/Enemy controls and one ingress per hit |
| I02 | Periodic ownership, modifiers and restrictions · D1, D2 | P01, P03 → P04 | C06–C07, refresh and expiry traces, contact suspension and restoration |
| I03 | Future attack and receiver · D2 | P02 → P04 | Independent hostile double, new bounded effect and frozen production hashes |
| I04 | Existing attacks, delivery, leases and finite chains | P02 → P04 | Existing weapon/skill regressions, child-limit cases and `FT_EnemyCombat_Chain` |
| I05 | Spawn, weighted mix, preparation and reuse · D3 | P03 → P04 | `WavePolicy`, `Lifecycle` and `FT_EnemyCombat_Waves` with stale load and cap checks |
| I06 | Pursuit, contact and enhancement · D1, D4 | P03 → P04, P05 | `FT_EnemyCombat_Contact`, nearest recipient, height/obstruction, normal/Swift comparisons |
| I07 | Death, credit, disappearance and loot · D5 | P03 → P04, P05 | `Settlement`, `FT_EnemyCombat_Rewards`, pickup races, exact progression and HUD |
| I08 | Data-only variant and full Editor pipeline · D6 | P04 → P05 | Typed content test, table-only diff, saved readback, playable Runner, cook references |
| I09 | Presentation independence and quality · D4, D6 | P02–P04 → P05 | Cue-off comparison, actual walk, visible enhancement and detached death, audible recording |
| I10 | High-density operation · D7 | P03–P04 → post-rework optimization | Matched traces, counts, percentiles, teardown and stress diagnosis. Retain P05 diagnostic samples and control lifecycle evidence. |
| I11 | Regression and isolation | All → P05 | Build receipts, unchanged original membership, aggregate results and test-free packaged inventory |
| I12 | Maintainability and handoff | All → P05 | Current docs, exact event inventory, extension and authoring walkthroughs, review findings and limitations |

## Existing controls

Use the full native prefixes shown here. Run groups and select individual leaves through the [validation procedure](Validation.md#baseline-and-selection). These are selected anchors, not a replacement inventory.

| Prefix | Existing suffixes | Contract to preserve |
|---|---|---|
| `BornToEndure.Pet.` | `P03.DamageLifecycle`, `P03.Element`, `P03.ProjectilePool`, `P04.EnemyNearestTarget`, `P04.Health`, `StatusEffects` | Applied HP, pool reuse, nearest valid contact, Downed and status timing |
| `BornToEndure.Pet.P07.` | `HitResult`, `WeaponEffectDispatch`, `WeaponEffectRuntime`, `WeaponEffectValidation`, `WeaponExplosion`, `WeaponAreaCapacity`, `WeaponAreaDamage`, `WeaponAreaLifecycle` | Trigger predicates, graph validation, splash and timed work |
| `BornToEndure.Pet.P07.` | `WeaponAttackLease`, `WeaponPreparation`, `WeaponPreparedCommit`, `FireBurningMigration`, `OperatingWeaponStatusMigration` | In-flight ownership, transactional equip and real content |
| `BornToEndure.PetAI.` | `P06.T06a.FocusEligibilityAndAutoSkill`, `P06.T06d.SkillReplacementDuringCast`, `P07.T07c.TargetLossAndStalePath`, `P07.T07f.UnsupportedAttackTarget` | No new auto-resume, stale command acceptance or arbitrary prop targeting |
| `Project.Functional Tests.Tests.PetAI.L_PetCommands.` | `FT_PetCommands_T05b_GuardCombat`, `FT_PetCommands_T06g_SkillApproachInvalidation`, `FT_PetCommands_T07a_DirectAttackTactics` | Real movement, protected casting, direct-order completion and cleanup |

## Ownership at integration boundaries

- **P01 → P02.** Keep attack eligibility independent of status support. Receiver checks alone do not grant firing authority. Consume the generation-bound commit result and the last confirmed death query independently of weak target validity. Existing Enemy listeners identify the original object and generation from the committed notification.
- **P02 → P03.** A direct-command completion must distinguish killed, despawned and stale lives. Status ticks, delayed children and contact share admission. P03 must not add another generic damage path.
- **P03 → P04.** Verify typed IDs, row defaults and validation before authoring. Do not repurpose old Test rows or overwrite manual PetTest actors.
- **P04 → P05.** Use the same saved assets for functional, attended and packaged checks. Invalidate dependent results after any source, package, schema, config or fixture change.

## Documentation synchronization

| Stage | Canonical updates when implemented |
|---|---|
| P01 | Combat, enemy, Player and Pet health, authority, result and event ordering |
| P02 | Combat extension rules, Pet command support, pooling, source retention and validation |
| P03 | Session waves, enemy lifecycle, XP and gold, settlement, restrictions and data schemas |
| P04 | Editor environment observations, test registrations, exact authoring guide and placeholders |
| P05 | Integrated architecture, release isolation evidence, measured limits and index reconciliation |

Use the [file register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration) for exact destinations. Update the owning system's section 5 and delegate index together for changed event contracts.

## Handoff fields

Record progress only in the [owning entry](INDEX.md#phase-map) using [the four evidence states](../../AgentInstructions/Reporting.md#be--one-record). Include relevant I-IDs, significant changes, build and focused result, JSON path, gaps and next step. Preserve failures and retries in runner artifacts.
