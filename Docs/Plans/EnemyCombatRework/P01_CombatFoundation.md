# P01 — Combat foundation

[Plan index](INDEX.md) · [Scope register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration) · [Decisions](ExecutionPlans/P00_ChangePlan.md#7-decision-table)

## Required Context

Use [the preceding output contract](P00_Discovery.md#output-contracts) and [its progress record](P00_Discovery.md#progress-record). Review [transaction states](CombatContract.md#transaction-states), [runtime ownership](Architecture.md#runtime-ownership), D1, D2 and D5. Confirm the current baseline includes the user's uncommitted enemy and Pet test changes.

## Objective and boundaries

Use the recorded baseline. Migrate all three receivers, generic ingress, contact submission and periodic submission together. Keep old contact tuning until P03. Registered `BornToEndure.Combat.Receiver` and `BornToEndure.Combat.Periodic` verify invincibility, stale/cross-world/friendly/invalid/reentrant rejection, immunity and trigger semantics, overkill, lethal callback ordering, Pet Downed, refresh ownership, expiry ordering and no DoT recursion. Verify exactly one commit and no RNG on rejection. Test both raw and resolved UE paths.

P01 owns the interface, shared math, event and result types, receiver adapters and normalized status/contact submission. Preserve asset layouts, weapon firing, proc ordering, Pet tactics and current reward eligibility until their owning phases.

## Implementation order

1. Reuse the recorded pre-migration Development baseline. Trace calls into `TakeDamage`, `HealthTakeDamage`, health subtraction and periodic scheduling. Trace potential bypasses from production C++ and keep inherited Unreal damage entry points compatible. Blueprint graph enumeration requires separate Editor evidence.
2. Introduce the native receiver and value math in the registered headers. Preserve event type checks and the existing resolver signature. Separate a target's liveness from whether a specific source can damage it.
3. Introduce a synchronous receiver transaction. Generic engine damage enters once. An internally dispatched combat event completes that reservation exactly once. Reject replay of a spent event and clear guards on every exit. No retained stack pointer.
4. Migrate Player, Pet and enemy in the same buildable change. Keep HP storage on the existing components or actor. Observe result fields from the receiver. Do not infer acceptance or death from the float returned by UE.
5. Route nearest-contact and `ProcessDueEffects` through the resolver. Maintain existing next-tick overlap scheduling, cooldown reservation and status timing. Preserve the standalone manual target and unrelated debug calls.
6. Update the owning combat, enemy, player and Pet docs, event inventory and QA manifest. Compare before/after call paths and retain warnings and failures.

## Acceptance scenarios

| ID | Setup and stimulus | Required observation |
|---|---|---|
| C01 | Apply 100 to 80 HP with .25 Wind resistance and 50 defense. Fill the legacy ledger and issue native hits beyond that limit. | Apply 50 and retain 30 HP. The oldest previously accepted requests still cannot change HP. Native issuance remains available. |
| C02 | Apply lethal damage against each notification boundary. Reenter, destroy, or request pool return in Player health, Pet Downed/HP, Enemy UE damage, hit cues, overlap end, confirmed death, reward and pool cleanup. | The callback reads committed HP and state. Exactly one confirmed death and eligible payout. Pool return cannot republish the Actor until cleanup. A new generation keeps its HP. |
| C03 | Try friendly Pet damage, invincibility, a foreign world, non-authority, stale generation, NaN, zero and Pet stat notification write denial. | Reject before consuming probability, cooldown or guaranteed execution. No HP event or reward. |
| C04 | Compare full resistance, Player invincibility and lethal Pet damage. | Accepted zero permits only the confirmed-hit predicate. Invincibility rejects. Downed applies actual loss and never sets killed. |
| C05 | Compare general UE, Point, Radial, legacy combat, explicit requests and contact. | Preserve event fields, apply radial falloff once and report the actual HP change in one eligible UE notification bundle. |
| C06 | Refresh Burning from a second applier just before a scheduled tick. | Keep tick phase and stack policy, attribute future damage to the successful new applier and discard stale revisions. |
| C07 | Expire, remove or recycle a recipient during a due callback. | Expiry wins ties. No catch-up burst, recursion, stale-generation tick or remaining scheduled callback. |

## Verification and review

Use the [recorded baseline and final checks](ExecutionPlans/P01_ChangePlan.md#acceptance-checklist). For changes select affected C01–C07 and [existing controls](IntegrationAndTraceability.md#existing-controls). Check one receiver write, UE notification count, actual HP and terminal event order.

## Output Contracts

P02 may rely on generation-aware receiver admission and an authoritative result with separate accepted, applied, killed and Downed fields. P03 inherits a single mutation boundary and the existing timing semantics. Hand off the measured event order, public signatures and any compatibility wrappers.

## Failure and recovery

If a caller can bypass admission, trace the outermost event and repair that adapter before expanding dispatch. Keep legacy entry points callable through normalization. Do not run two damage implementations for comparison in a live world.

## Progress Record

See the [owning record](ExecutionPlans/P01_ChangePlan.md#recovery-and-final-r2-follow-up--2026-12-13-kst).
