# Pet combat, content authoring and progression

2026-12-21 KST · Source baseline `2192d2d` · Planning context only. Implementation scope remains open.

## Antigravity handoff — planning only

Prepare one scope proposal for user approval under [AGENTS.md](../../AGENTS.md), Delivery A. Keep the investigation read-only. Check branch, worktrees, ownership and nested instructions. Load the applicable instructions under `Docs/AgentInstructions/` and follow [Reporting.md](../AgentInstructions/Reporting.md). Recheck this snapshot against current source, canonical docs and prior evidence. Flag discrepancies and unverified asset values.

1. Trace a normal run from starter selection through Pet attacks, wave kills, XP and gold, level-up rewards, merchant purchases, skill acquisition or replacement, and subsequent combat. Identify what designers can configure through DA/DT alone and where C++, UI or asset changes are needed.
2. Separate confirmed gaps from design choices. Compare options for stat-item availability, skill acquisition and progression pacing. Explain how each affects Pet ownership, synergies, equip failures and purchase refunds. Treat new weapon types and multi-shot support as open scope decisions.
3. Propose the smallest coherent scope, exclusions, responsibilities, data contracts, object lifetimes, phases, dependencies, risks and measurable acceptance criteria. Distinguish existing evidence from proposed focused checks and unassisted play with both starters. Preserve outstanding P05 checks.

Before planning Editor operations, verify live capabilities against [DevelopmentEnvironment.md](../Reference/DevelopmentEnvironment.md). Use direct Epic Unreal MCP if ue-mcp is unavailable. Identify exact proposed asset targets, operations, rollback and verification where supported. Mark blocked details explicitly and continue unaffected analysis.

Present the proposal and material decisions in concise Korean using the required reporting format. Request explicit scope approval and stop. Do not implement changes, mutate assets, run builds or PIE, delegate work or perform Git mutations.

## Current baseline

**Current play loop.** The player selects a starter Pet, enters combat and directs the Pet. Enemy kills grant player XP and gold. Level-up choices and merchant purchases can replace the selected Pet's weapon while waves continue. Both offer pools currently contain weapons only.

## What designers can configure

| System | Data and current limits |
|---|---|
| Pet | `DT_Pet` and Pet DA define base stats, starting weapon and default active skill. The Pet owns equipment and casts skills. The player owns progression and purchases. |
| Weapons and projectiles | `DT_WeaponItem`, weapon and effect DAs define projectile settings, elements, damage, status effects, explosions and persistent areas. The current fire weapon emits one projectile per attack regardless of `ProjectileCount`. Melee and beam enum values alone provide no attack implementation. |
| Items and skills | `DT_StatItem` provides modifiers and synergy tags. Synergy and weapon effects can replace the active skill conditionally. Each skill DA accepts one primary effect from projectile, area damage, healing area, self buff or guaranteed hit-effect activation. |
| Enemies and waves | Enemy DAs, `DT_EnemyData`, `DT_EnemySpawnWave` and `CT_WaveDifficulty` cover presentation, stats, contact attacks, rewards, weighted spawns and scaling. |

## Gaps that affect normal play

- **Stat items.** `UItemPoolSubsystem::GetRandomItemData` delegates to weapon selection for level-ups. The store requests weapons directly and validates weapon rows. Stat items can be applied to Pets, but adding rows alone cannot make them appear in either pool. This also limits access to synergies requiring stat items.
- **Skills.** The current model supports a default skill and conditional replacement. Independent skill acquisition and upgrades have no reward path. Whether players should earn skills directly or through equipment and synergies remains open.
- **Pacing.** The native level-up threshold defaults to 6,000 XP. The three documented enemy rows grant 1–2 base XP before wave scaling. Natural time to first level and first affordable purchase remains unverified.

## Existing evidence

[Enemy rework P05](./EnemyCombatRework/P05_IntegrationAndPerformance.md#progress-record) records user confirmation of combat, rewards and defeat with both starters. An assisted Pet_02 run started at 5,999.5 XP with invincibility, reached level 2 on a kill, selected ice and bought lightning for 20 gold. This confirms the transactions only. Natural progression with both starters and the effects-off comparison remain open. No fresh Editor asset readback or PIE run accompanied this review.

[Data contracts](../Reference/DataAndAssetContracts.md) · [Player progression](../Systems/PlayerAndProgression.md) · [Pet items and synergies](../Systems/PetLifecycleAndProgression.md) · [Combat and skills](../Systems/CombatWeaponsAndSkills.md)
