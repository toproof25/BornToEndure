# Shared combat contract

[Plan index](INDEX.md) · [Ownership](Architecture.md) · [P01](P01_CombatFoundation.md) · [P02](P02_AttackAndEffectExtension.md)

**P01–P05 design approved on 2026-12-13 KST.** The P01 receiver foundation and P02 extension interface passed native verification and independent R2. See the [P02 final evidence](ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence).

## Authority, identity and ordering

- Native `ICombatReceiver` on Player, Pet and ordinary Enemy exposes readiness, combat side, `GetCombatGeneration() const -> uint32`, `WasCombatGenerationKilled(uint32) const -> bool`, and optional status application. Admission and the private receiver commit are native. P02 can implement these capabilities on an independent receiver.
- `FCombatTargetRef` holds a weak actor and its combat generation. Pet Downed and EndPlay, Player EndPlay, and Enemy activation, deactivation and EndPlay invalidate the prior life. A valid actor alone does not grant combat admission. Existing damage attribution keeps the immutable Pet instance GUID, row, origin and element with weak source references. P02 extends the source snapshot for its new delivery paths.
- `FCombatHitResolver::ResolveHit(const FCombatHitRequest&, const FCombatAttackSpec&, FRootAttackRuntimeState*)` runs on the game thread. Admission validates the world, authority, target, relation, life, amount, write eligibility, replay and reentrancy. The exact synchronous internal event completes the reservation once. Revalidate the originally reserved input at the virtual forwarding boundary before spending the budget, rolling, or writing HP. Keep that dispatch stack-local and give Unreal notifications an event without the private write capability. External UE, debug and legacy events are normalized at the receiver with no implicit weapon effects.
- The receiver computes with finite double intermediates, `amount × (1 − clamp(resistance, 0, 1)) × 100 / (100 + max(0, defense))`, limited by remaining HP. The result reports the actual stored HP decrease. Registered sub-tags, including Wind and Lightning, resolve exactly; missing or malformed runtime tags use Normal. Player uses zero mitigation, Pet consumes final Defense and its resistance, and Enemy uses row DefensePower plus the existing Defense adjustment and elemental resistance. Direct, contact and periodic damage use the same mitigation.
- Native producers issue one capability per hit, bound to its target life and attack instance. Copies share the same spent state, including on full resistance. An issued ID cannot fall back to the legacy GUID route. Legacy GUID admission keeps up to 1,024 accepted IDs in the current life, rejects further legacy IDs when full, and never evicts an accepted ID in that life. ID-less UE calls are independent intents outside the active synchronous guard.
- The commit finalizes HP, terminal state and the result before notifications. Return paths use the copied identity and payload. Eligible Enemy death and reward subscribers are captured before callbacks, and the same Enemy is held out of pool reuse through notification and deactivation. Destroyed actors skip subsequent project-owned actor effects; the committed terminal notifications still reach live subscribers. The existing Unreal damage call is one engine notification bundle in stock UE order. The Player keeps component-only health/death events. Pet Downed does not confirm a kill.

- Keep Pet StateTree firing authority, range/LOS, cast cancel/resume, cooldown and single-shot timing. Retain existing shot count. Move enemy-only targeting tests at aim, focus, AI eligibility, projectile, radial query and status boundaries to receiver checks. Preserve channel 3 for hostile bodies, channel 2 projectiles, channel 4 Player and existing Pet collision. Friendly and hostile queries select eligible sides before deterministic distance/path ordering. Keep world-static LOS and accepted-target caps. Use receiver confirmation history for generic direct orders and keep existing enemy death callbacks for compatibility. Independent bosses opt in without subclassing common enemies. Legacy BT cache and manual enemy displays can remain ordinary-only, explicitly outside boss AI scope.

### Identity across deliveries

| Field | Created or refreshed | Carried through |
|---|---|---|
| `RootAttackId` | Once at release of a shot or cast | Explicit descendants, timed areas and origin tracing |
| `AttackInstanceId` | Distinct delivery or derived attack instance | Its target requests, never reused by another projectile |
| `AttackId` | Each intended target hit, including each scheduled periodic execution | Retry or duplicate callback for that hit keeps the same ID |
| `ProcAttackScopeId` | At the authored roll boundary | Combined with `EffectOwnerId` and `BindingId` for cached outcomes |
| `CascadeId` | Root execution and each independent area tick | Synchronous children within that execution |
| Target life | Capture at aim, or at discovery of a different intercepted actor | Never recapture the same aimed actor to sidestep a stale generation |
| Credit | Snapshot at release, successful status refresh or explicit transfer | Reward owner, original Pet instance and row remain independent of the physical causer |

Keep the Pet command system's `uint64` life and order keys separate from the receiver's generation. Never narrow a command key to serve as proof of identity. Clear command targets on invalidation and distinguish confirmed death from replacement or removal.

### Transaction states

| Observed outcome | Accepted | Applied | Killed | Downed | Trigger eligibility |
|---|---|---|---|---|---|
| Invalid, duplicate, blocked, stale or invincible | No | 0 | No | No | None |
| Valid, fully resisted | Yes | 0 | No | No | Confirmed only |
| Surviving damage | Yes | Actual HP loss | No | No | Confirmed and damage |
| Lethal Pet damage | Yes | Remaining HP | No | Yes | Confirmed and damage |
| Confirmed fatal damage | Yes | Remaining HP | Yes | No | Confirmed, damage and kill |

The table defines predicates. DoT is terminal even when those predicates hold. It can cause death and rewards. An invalidated target cannot accept a new status. A kill-triggered location effect can use the captured impact after return.

1. Normalize external UE events at the recipient. A raw event without a supplied hit ID represents a new intent. Never generate an ID to forgive a known duplicate.
2. Validate before consuming budget or chance. Reserve a transaction with a single matching commit. The internal event must not permit a second commit through a callback.
3. Resolve callback-free pre-effects and mitigation, then commit in the HP owner. Snapshot terminal state and subscribers before notifications. Block nested HP changes throughout the existing engine notification bundle and project notifications.
4. Close the transaction on success, rejection and destruction. Dispatch explicit post-effects only when the result permits them. Revalidate any live target after callback execution.
5. A confirmed death survives a callback that destroys or requests return of the target. The pool can publish that Actor only after the old life completes notification and deactivation. Disposal alone creates no kill.
6. Contact reserves the attacker's cooldown through synchronous forwarding. A rejected hit releases the reservation for the same live generation and rechecks on the next tick or after stun clears.

## Extension and termination

1. Generators own cadence, reserve/cancel and target selection. Delivery owns collision, impact, instance ID and release. New patterns, resonance or chains construct the same spec and submit one fresh hit ID per intended recipient. No source switch in resolver. Keep existing DA paths and serialized binding fields. For a new effect, subclass `UWeaponEffectDataAsset` and override trigger/scope support, parameter validation, asset enumeration and native pre-modifier or post-hit execution. The common executor owns eligibility, chance, scope, cooldown and once-only execution. Give implementations a read-only hit view and constrained child/status/impulse operations. No raw damage callback. Skill-specific heal/buff/cast layout stays in the producer.
   A definition that selects one alternate receiver can use `PrepareOtherTarget` with its radius and damage multiplier. The preflight uses the actual child origin, damage and fresh identity. After the gate opens, `HitSelectedTarget` consumes that prepared request once.
2. Preserve root, instance, proc scope, binding owner/path, cascade and hit IDs. Derive children from a clean spec using only the selected definition's explicit children. Forward source, impact, relevant leases, guarantee policy and level of ancestry. Never copy root slots/pre-modifiers. Keep depth-first sequence, authored order, per-attack success/failure cache, per-hit draws, 0/1 behavior, equipped-instance cooldown ownership and post-hit knockback. Reject cooldown scopes lacking that owner during validation. No shared mutable DA state.
3. Reject cycles, invalid/duplicate bindings, unsupported scopes, invalid timing, missing gameplay dependencies and depth overflow before activation. Preserve `Combat/CombatCascadeBudget.h` limits of depth 4, 32 derived specs, 128 requests with root protection, 64 accepted targets/query, plus 48 world areas and configured source/effect cap (default 3). Across delayed boundaries retain ancestry and a shared root allowance of 32 spawned delayed emitters, decremented before creation. Each area also needs finite duration and a validated maximum tick count (proposed ceiling 256). Ticks keep independent immediate cascades and original schedule without catch-up bursts. Increment depth on child edges, never on elapsed time. Generation, area ID and world guard every continuation.
4. Status component owns copies, stacks, revisions and one next-event timer. Preserve refresh ownership by latest successful applier, next-tick phase, expiry before same-time damage, bounded eight executions/callback and skipped missed ticks. DoT submits a fresh terminal hit with saved credit and no child triggers. Existing stat entries compose from base using `max(0,base + flat) × multiplier` with finite bounds. Stun suspends movement/contact, honors remaining cooldown and rechecks overlap on release. Independent movement/action restrictions use explicit flags on the status spec. Player/Pet retain supported capabilities, reject unsupported modifiers at validation instead of pretending success.
5. Keep async asset owners alive until completion/cancellation. Weapon/skill leases or a retained prepared definition own referenced UObjects through callbacks, impacts and delayed work. A non-reflected shared pointer alone does not root UObjects. No per-hit synchronous loads. Split optional visuals/audio from gameplay dependencies, including preloader validation. Missing optional cues must leave the same HP, timing, proc and reward results. Provide visible fallback presentation for approved shipping candidates before calling content complete.

### Extension recipes

| Addition | Configuration or new code | Proof of isolation |
|---|---|---|
| Weapon or skill with established delivery | Configure bindings, owner, triggers, parameters and references. Producer builds the normal spec. | Same hit contract and result, no new damage overload |
| New delivery or boss pattern | Implement timing, target sampling and impact production outside the resolver. Preserve cancellation and lease lifetime. | Tests submit normal hit requests and intercept through the same receiver |
| New effect mechanic | Implement definition validation, required assets, supported scopes, eligibility and bounded execution on a subclass. | No dispatcher cast list, registry switch or graph validator edit |
| New receiver | Supply generation, relation, readiness, HP commit, supported status and optional movement response. | Independent actor can be targeted, damaged and retired without enemy inheritance |
| New periodic configuration | Author a compatible status entry and stack policy. | Owner timer submits terminal hits. No duplicate damage timer |

### Worked trace

A deterministic fixture forces a root impact, one explosion and one Burning binding. Give the victim 100 HP, zero mitigation and no competing hits. A 10-damage root and 10-damage explosion leave 80 HP if the victim remains inside the blast. The explosion uses its own effect list. It never rolls the weapon's explosion again. With an application at time zero, 1 s interval, 5 s duration, no immediate tick and expiry winning ties, hits at 1, 2, 3 and 4 s leave 60 HP. At exactly 5 s remove the record. Re-run with refresh and a hitch separately. This is an expected result for controlled game time, not a runtime observation.

A delayed emitter must retain a decreasing allowance across timer boundaries even when the immediate cascade changes. Reject cyclic content during validation. At runtime refuse excess children without canceling already committed parent damage. Verify that a new eligible root still functions after prior budget exhaustion.
