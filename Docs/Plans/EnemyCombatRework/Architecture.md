# Architecture and ownership

[Plan index](INDEX.md) · [Observed baseline](P00_Discovery.md) · [Combat contract](CombatContract.md) · [Data design](DataAndAssetDesign.md)

**P01 and P02 verified with independent R2.** The C++ resolver, original HP owners, bounded delayed emitters and definition-owned extensions provide the verified foundation. The wave and settlement sections describe the approved [P03 work](ExecutionPlans/P03_ChangePlan.md), which begins at the shared schemas.

## Runtime ownership

| Owner | Owns | Must release or invalidate |
|---|---|---|
| GameMode | Run identity, wave clock, curve evaluation, start/skip/end | Wave timer and requests on end, defeat and travel |
| Director | Prepared wave snapshot, async generation, weighted selection, shared reservations and active lives | Superseded handles, active keys, pool registration when last use ends |
| Spawner | Spatial origin, reachable point and clearance query | Temporary placement work. No raw DT row or private spawn clock |
| Enemy character and controller | Per-life stats, combat readiness, movement, overlap candidates, contact cooldown and appearance | Movement request, AI, status, collision, callbacks and visuals before reuse |
| Player and Pet | Existing HP owners, invincibility, Pet readiness, Downed, action authority and command state | Receiver identity when the life becomes invalid |
| Generator and delivery | Launch snapshot, shot/cast timing, collision, aimed reference, leases | Cancel before launch, release in-flight resources after impact or expiry |
| Resolver and receiver | One accepted transaction and one HP mutation | End transaction after receiver notifications and before legitimate children |
| Effect executor and delayed actors | Explicit child rules, rate and lineage limits, timed area slots | Slots and timers on every exit, independently of presentation |
| Status component | Active records, applier, stack, revision, next deadline and one timer | Remove on expiry, reset or invalid life. Notify once per actual transition |
| XP component and PlayerState | Settlement identity, progression, gold and Pet contribution aggregates | Run-scoped deduplication and pending bonus claims on teardown |
| Effect subsystem | Presentation references, playback and admission limits | Matching unload, stop attached cues and detach finite one-shots |

## Proposed hit flow

```mermaid
flowchart TD
    S["Weapon, skill, contact or status timer"] --> D["Snapshot source, definition, IDs and lease"]
    D --> Q["Delivery captures candidate and impact"]
    Q --> R["ResolveHit validates authority, target and budget"]
    R -->|Rejected| X["No HP, reward or proc"]
    R -->|Eligible| B["Ordered pre-damage modifiers"]
    B --> T["Receiver rechecks and commits once"]
    T --> M["Shared mitigation and actual HP loss"]
    M --> L["Finalize target state and immutable result"]
    L -->|Confirmed death| K["Existing death and eligible reward notifications"]
    K --> QP["Finish Enemy pool return"]
    L -->|Survived or Downed| P["Dispatch accepted hit triggers"]
    QP --> P
    P -->|Explicit child with budget| Q
    P -->|Current status target| U["Target owns stack, expiry and timer"]
    U -->|Terminal periodic hit| D
    L -.-> V["Optional presentation from copied values"]
```

An accepted zero-damage result can still satisfy the confirmed-hit trigger. Terminal periodic hits traverse the same ingress with no children. The death node passes copied facts onward even if the actor is no longer available.

## Lifetime boundaries

- **Definition lifetime.** Validate a coherent row and asset graph before publishing it. Never write per-spawn values into a shared DA or keep a pointer into a mutable table across reloads.
- **World lifetime.** One authoritative game-thread execution path. Revalidate weak world and request generation on completion. No UObject access from a background completion until marshalled to the game thread.
- **Activation lifetime.** Separate pending capacity from ready actors. A pooled actor is not reusable until callbacks, status, timed work and collision have been retired. The generation travels with all delayed target references.
- **Attack lifetime.** Released weapons may leave projectiles or areas alive. Each remaining consumer retains its immutable dependencies. An actor pointer alone cannot identify the original attacker after reuse.
- **Presentation lifetime.** Destroying a cosmetic cannot change a hit, timing, RNG draw or payout. Attached loops end with the life. Detached cues use copied transforms and do not retain the victim.

## Migration boundaries

P01 changes ingress while keeping existing delivery and legacy adapters callable. P02 replaces source-specific hit dispatch and generalizes hostile targeting. P03 activates data-backed runtime behavior behind safe defaults. P04 publishes content only after typed validation. P05 measures integrated outcomes. Keep automatic lobby start, Pet tactical policy, inventory, UI bindings, engine dependencies and unrelated legacy retirement outside this migration.

A future storage change can reuse value-based mitigation, lineage and eligibility rules. Actor references, engine damage notifications, overlap queries and CharacterMovement remain UE-specific adapters in this design. No alternate backend or performance benefit is assumed.
