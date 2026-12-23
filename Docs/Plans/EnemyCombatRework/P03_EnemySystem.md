# P03 — Enemy system

[Plan index](INDEX.md) · [Scope register](ExecutionPlans/P00_ChangePlan.md#5-change-register-and-editor-migration) · [Decisions](ExecutionPlans/P00_ChangePlan.md#7-decision-table)

## Required Context

Use [the preceding output contract](P02_AttackAndEffectExtension.md#output-contracts) and [its progress record](P02_AttackAndEffectExtension.md#progress-record). Read [data ownership](DataAndAssetDesign.md), [runtime boundaries](Architecture.md#runtime-ownership), D1–D6 and the [hit contract](CombatContract.md#authority-identity-and-ordering). P01 supplies receiver semantics. P02 supplies bounded effects and source-neutral delivery.

## Entry and sequence

Implement schemas, safe legacy defaults, validation, pursuit, contact, preparation, presentation and loot. Isolate test data from production until validated. Require deterministic seeded weights, chance 0/1, invalid data refusal, missing nav, failed load, skip/end/travel races, capped counts across points, exact stat restoration and no double grant after reentrant death, repeated overlaps or reuse. Test partial payments, overflow, simultaneous kills, shop deferral, forced despawn, direct Player/Pet/DoT credit, collected/expired/capped drops and no retained FX. Check cue-independent outcomes locally and compare gameplay in P05.

Implement validation and prepared values first. Then integrate wave transitions, spawn reservations, pursuit/contact and death settlement. Keep historical and manual target defaults usable while the Editor migration is pending. Add typed asset validation before changing content.

## Wave and activation

**Wave contract.** Keep explicit `StartGame` and the 10 s warmup. Mode owns clock, state, six curve evaluations and transition request. Director owns prepared row copies, generation-keyed load barrier, one spawn timer, seeded weighted choice per spawn, rotating origin, active reservations and count across surviving waves. Spawners supply validated reachable nav positions and placement, with capsule clearance, floor offset and no forced spawn on failure. Use seconds per global attempt, not per point. Scale base stats by wave then enhancement, then runtime modifiers. Floor gold once, preserve floating XP. Wait for readiness and warmup before starting the duration. Skip bypasses warmup only. Supersede stale requests, cancel on end/travel, release handles after last consumer. Missing director, invalid intermediate row or failed preload stops affected spawning with a diagnostic. Explicit final row repeats while wave index advances to clamped curve endpoints. Never reuse an invalid cache.

**Lifecycle.** Reserve capacity → pool activation with collision off → set definition, independent seeded enhancement roll and effective values → reset visuals even on same DA → place, bind reward recipient and track generation → combat-ready → pursue/contact. Roll back all steps on failure. Keep `ACharacter`, capsule, CharacterMovement and controller. Use one tracked `MoveToActor` goal for ordinary pursuit, stagger bounded retries after invalidation/path failure, suspend on stun, and avoid running the BT concurrently. Keep the existing BT path for legacy fixtures. Throttle offscreen animation and stop inactive movement/animation ticks. Query contact from overlap candidates with height, capsule separation and wall checks. Reserve cooldown before applying damage, recheck while touching even after temporary invulnerability, no per-frame damage or catch-up. Attack speed changes preserve remaining cooldown fraction. Abort timers, movement, AI, status, references, bindings and FX on return/EndPlay. Balance pool and effect retention, never hide a still-owned actor for culling.

```mermaid
stateDiagram-v2
    [*] --> Inactive
    Inactive --> Preparing : Reserve and activate
    Preparing --> Inactive : Invalid placement or initialization
    Preparing --> Ready : Bind and publish generation
    Ready --> Restricted : Active restriction
    Restricted --> Ready : Last restriction removed
    Ready --> Dying : Lethal commit
    Restricted --> Dying : Lethal commit
    Ready --> Retiring : Forced cleanup
    Restricted --> Retiring : Forced cleanup
    Dying --> Retiring : Snapshot and settle once
    Retiring --> Inactive : Invalidate and release
```

The diagram tracks combat availability. An action-only restriction may still permit movement. Check `active + reserved` before checkout and reserve before callbacks. A successful activation transfers the reservation into one live key. On failure, release the exact reservation once. A smaller next-wave cap pauses admissions until the count falls below the limit. End-game cleanup must not convert a live enemy into a paid kill.

## Contact and restrictions

- Pursue the Player through one movement owner. Replan on path failure or invalid target with bounded staggered retries. Disable the legacy behavior tree for this path.
- On entry, schedule one next-tick evaluation. Before each attempt check authority, current generation, overlap, capsule reach, vertical separation, obstruction, living status and immunity. Use nearest valid candidate with stable name tie-break. Reserve the cooldown before submitting the hit.
- Preserve fractional progress when attack speed changes. With 1.5 s of a 3 s interval remaining, switching to 2.4 s leaves 1.2 s. At zero attack speed, suspend and retain progress. Stun cannot bank extra attacks.
- On release, recheck overlaps without depending on another begin-overlap event. End contact work when candidates leave. A temporary invalid target must recover without per-frame polling. Verify moving targets and repeated callbacks across a frame hitch.

## Settlement

**Death and settlement.** Latch generation once before callbacks, capture location, definition, enhancement, kill key, killer/credit and contribution map. Disable attacks, motion and collision. Preserve `OnEnemyDeathConfirmed(ABaseEnemyCharacter*, uint32)` before eligible `OnEnemyKilled(const FEnemyRewardPayload&)`. Route the existing XP listener and the post-broadcast fallback to the same `TrySettleEnemyReward(const FEnemyRewardPayload&) -> bool` on the registered XP component. Keep a value snapshot and weak recipient outside the victim, deduplicate by run and spawn sequence before notifications and compact settled sequences as lifetimes close. This protects payment if a callback destroys the victim. Defer pool reuse until dispatch ends. Recycle immediately with detached optional disappearance FX. No corpse, loot from debug targets, payment for pool cleanup or false Pet statistics. Keep direct XP/gold, level-up and merchant notification order. Roll a separate seeded bonus once. A pooled gold pickup at death position claims only on Player collection, disables collision before credit, auto-credits on cap/expiry, clears on world teardown and never crosses runs. No chest inventory system.

| Cause | Confirmed death | Payment | Attribution |
|---|---|---|---|
| Player direct or owned Pet | Once | Base and one eligible bonus roll | Stable credit owner and actual Pet contributions |
| Delayed owned hit after source loss | Once | Same eligibility as its snapshot | Original source, latest successful applier for refreshed status |
| Environment lethal | Once | None under D5 | No synthetic Pet killer |
| Pool return, failed initialization or map cleanup | None | None | Discard activation data |
| Manual target | As dictated by its life | No reward or bonus | Preserve manual hit diagnostics |

Hold the kill snapshot independently of the actor. A reentrant listener and the safety fallback must contend for the same payment key. Separate the base-paid and bonus-pending states. An overlap racing expiry or teardown cannot pay a second time.

## Verification and review

Use the [P03 checklist and progress record](ExecutionPlans/P03_ChangePlan.md#verification-and-review). Cover skip/end/travel during preload, missing tables and curves, failed placement, same-DA and cross-DA reset, stale timers, freeze and contact recovery, and all settlement rows including duplicate notifications and pickup saturation. Verify migration defaults and callback-safe reservation transfer before dependent authoring.

## Output Contracts

P04 receives the approved reflected field names, units, defaults, validation rules, expected primary IDs, stable actor class and tested wave/reward transitions. Record which historical rows need authored values and how failed migration leaves gameplay safe.

## Failure and recovery

Do not activate a partially prepared wave. Invalidate pending work and reclaim only owned reservations and resources. Keep production tables intact until the approved Editor pass. Trace payment discrepancies from immutable claim keys rather than granting substitute rewards.

## Progress Record

See the [owning record](ExecutionPlans/P03_ChangePlan.md#progress-record).
