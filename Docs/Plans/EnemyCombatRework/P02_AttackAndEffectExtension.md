# P02 — Attack and effect extension

[Plan index](INDEX.md) · [Scope register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration) · [Decisions](ExecutionPlans/P00_ChangePlan.md#7-decision-table)

## Required Context

Use [the preceding output contract](P01_CombatFoundation.md#output-contracts) and [its progress record](P01_CombatFoundation.md#progress-record). Review [identity and scope](CombatContract.md#identity-across-deliveries), [extension rules](CombatContract.md#extension-and-termination) and [ownership](Architecture.md#lifetime-boundaries). Check the receiver signatures when changing delivery.

## Objective

Migrate production projectile, skills, target admission, area and explosion dispatch, validation and ownership. Test roots, nested impact and leases, cooldown refusal, stale aimed reuse vs interception, same-frame callbacks, async cancellation, teardown, exact limits and zero orphan areas. Verify no child replays parent slots. Preserve unequip-in-flight and existing StateTree/legacy controls.

## Migration sequence

| Step | Change | Compatibility check |
|---|---|---|
| 1. Target capture | Use receiver eligibility for controller focus, Pet admission, StateTree candidates, direct attack, projectile collision, status and radial queries. | Preserve actor-only interaction, stale target failure, generation-based death and range/LOS. A generic damageable prop remains unsupported. |
| 2. Launch | Snapshot IDs, stats, source, owner, effects and weapon or skill lease at release. Make pooled projectile owner and instigator assignment symmetric with reset. | Preserve normal attack cadence, cooldown state, aim, projectile count and cast completion/cancellation. |
| 3. Definition execution | Move type-specific validation and behavior out of the shared executor and graph traversal. Provide a restricted execution context to definitions. | Existing binding IDs, triggers and saved assets remain valid. No new switch for the proof effect. |
| 4. Derived attack | Build a clean child with impact, lease and lineage. Validate eligible targets before chance, then reserve and execute once for the selected scope. | Preserve sorted distance/path order, accepted-target cap, LOS and post-hit knockback. |
| 5. Timed area | Generalize Pet-only slot accounting to source instance plus definition. Retain root allowance and depth through fresh tick cascades. | Preserve area floor test, no replay of missed intervals, source isolation and slot rollback on failed activation. |
| 6. Teardown | Retain required assets past unequip. Verify area ID and generation after callbacks. Release all slots, handles, attachments and timers on cancel or travel. | A reused projectile or area cannot complete old work. Missing optional cues leave outcomes unchanged. |

## Extension proof

Freeze resolver, dispatcher, validation traversal and production producer hashes before adding the Editor-only fixture. Add a transient guaranteed explosion → Burning configuration plus a new test-only effect subclass that selects one unvisited hostile for a single extra hit. Prove independent receiver compatibility, correct parent credit and trigger counts, deterministic HP, blocked cycle and unchanged frozen hashes. Do not edit production dispatch to register the fixture.

Use the [worked trace](CombatContract.md#worked-trace) for the guaranteed fixture. For the new effect, set up one prior target and two valid secondaries with known ordering. Mark the visited target before delivery. Require exactly one extra accepted hit on the nearest unvisited candidate, no second hop and original credit. Repeat with no eligible secondary. The new definition and independent receiver live only in the Editor test module.

## Verification and review

Use [recorded focused proof](ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence) and affected [controls](IntegrationAndTraceability.md#existing-controls). Check validation and runtime limits at and above the boundary, timed cycles, 0/1 and cached rolls, guarantees, cooldown owner isolation and refusal, stale aim versus valid interception, duplicate kill procs, slots and stale leases. Repeat the freeze comparison only if the proof changes.

## Output Contracts

P03 receives a common source-neutral path for contact and future enemy abilities. P04 receives the independent hostile double, controlled chain definition, expected trigger counts and verified extension boundary. Record the exact file hashes and fixture-only diff.

## Failure and recovery

If the proof requires another resolver branch, revisit the definition interface and repeat the proof from a new documented freeze. A failed load must discard the candidate while retaining the current valid loadout. Never mask a gameplay dependency as an optional cue.

## Progress Record

See the [owning record](ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence).
