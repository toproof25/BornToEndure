# Enemy and combat rework

The user approved P01–P05 and [D1–D7](ExecutionPlans/P00_ChangePlan.md#7-decision-table) on 2026-12-13 KST. Follow [project instructions](../../../AGENTS.md) and the [scope register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration). Use actual outputs for dependencies.

## Phase map

| Design | Dependency and deliverable | Sole progress record |
|---|---|---|
| [P00](P00_Discovery.md) | Discovery and approval history | [Baseline](P00_Discovery.md#progress-record) |
| [P01](P01_CombatFoundation.md) | Single HP commit and periodic ingress | [Focused-Tested, historical R2](ExecutionPlans/P01_ChangePlan.md#recovery-and-final-r2-follow-up--2026-12-13-kst) |
| [P02](P02_AttackAndEffectExtension.md) | P01 receiver → bounded extensions | [Focused-Tested, historical R2](ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence) |
| [P03](P03_EnemySystem.md) | P02 delivery → prepared lives, pursuit and settlement | [Runtime checkpoint](ExecutionPlans/P03_ChangePlan.md#progress-record) |
| [P04](P04_AssetMigration.md) | Compatible tested P03 schema → saved content and world proof | [Migration](P04_AssetMigration.md#progress-record) |
| [P05](P05_IntegrationAndPerformance.md) | P04 saved inputs → integration, then stabilization | [Acceptance](P05_IntegrationAndPerformance.md#progress-record) |

## Read by responsibility

| Question | Owning document |
|---|---|
| Who owns data, callbacks, runtime state and cosmetics? | [Architecture](Architecture.md) |
| Which hit is legal and how does an extension run? | [Combat contract](CombatContract.md) |
| Which rows, units, packages and references are required? | [Data and asset design](DataAndAssetDesign.md) |
| Which tests prove each requirement and which systems consume the result? | [Integration and traceability](IntegrationAndTraceability.md) |
| How do I run the commands and interpret a result? | [Validation](Validation.md) |

Read the active phase, needed predecessor outputs and relevant contracts. Use the [validation dispositions](Validation.md#validation-dispositions) and [handoff fields](IntegrationAndTraceability.md#handoff-fields). Preserve first failures. Change decisions only on new evidence and synchronize affected contracts.

Paths under the runtime module are relative to `Source/BornToEndure/`. Unreal package names preserve project spelling, including `Bluepinrts` and `FireWeaopnItems`.
