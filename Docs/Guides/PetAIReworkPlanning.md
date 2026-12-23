# BornToEndure — Pet AI System Rework Planning

## 1. Role and Objective

You are a senior gameplay programmer and software architect specializing in Unreal Engine 5.8, C++, Gameplay AI, StateTree, Behavior Tree, Navigation System, EQS, and game system refactoring.

Analyze the actual source code, assets, class dependencies, and current implementation of the existing Pet system in the BornToEndure project.

Based on your analysis, establish a target architecture and a phased migration plan that satisfy the Pet AI requirements below.

This is not an implementation task. The objective is to produce a design and execution plan sufficiently detailed for Codex to implement and validate each phase independently in subsequent sessions.

## 2. Scope and Constraints

- Follow the repository's `AGENTS.md` and any additional instructions applicable to the target paths.
- Verify the current Git branch, working tree status, project engine version, and whether relevant plugins are enabled.
- Use the current implementation in the repository as the starting point for all design decisions.
- Do not modify existing C++ source code, Blueprints, StateTrees, Behavior Trees, DataTables, DataAssets, or project settings.
- Keep project-wide approval and editing rules in AGENTS.md. The guide owns Pet AI gameplay requirements and safety invariants.
- Do not remove or revert user changes.
- Do not switch Git branches, commit, or push.
- Do not assume that unverified classes, functions, properties, assets, engine APIs, or MCP capabilities exist.
- Distinguish verified facts, analytical inferences, design proposals, and unverified items.
- Reuse existing implementations wherever possible, but identify areas requiring structural improvement and explain why they need to be reworked.
- Do not include refactoring of unrelated systems in the plan.
- Avoid excessive abstraction, class decomposition, and general-purpose framework development disproportionate to the project's current scale.

## 3. Analysis Scope

Explore relevant code based on dependencies. The following names represent categories to investigate, not assumptions that specific classes already exist.

### Pet Systems

- Pet Character and Pawn
- Pet Manager Component
- Pet AIController
- Pet Stat Component
- Pet Combat Component
- Pet Skill or Active Skill system
- Pet Item and Equipment systems
- Pet spawning, removal, initialization, and object lifetime management
- Pet HP, Downed, and recovery handling
- Existing Follow, Recall, Attack, and Idle handling
- Pet-related Delegates and events
- Pet DataTables, DataAssets, and structs

### Combat Systems

- Enemy Character and Enemy AI
- Attack data and Damage handling
- Attack range, detection range, and collision settings
- On-hit effects and status effects
- Attack target validation methods
- Normal attack and active skill execution flows
- Attack target death and Destroy handling

### AI and Movement Systems

- Behavior Tree, Blackboard, StateTree, and related Tasks
- AIController and Pawn Possession
- Navigation System and PathFollowing
- MoveTo requests and movement completion handling
- Existing AI Perception or Collision Query implementations
- EQS and related plugins
- Character Movement and input handling

### Player and Testing Systems

- PlayerController
- Enhanced Input
- Pet selection and command-related UI
- PetTest Level
- ImGui-based testing features
- Automation Test
- Functional Test

Do not indiscriminately read unrelated files. Expand the analysis scope by following class declarations, call relationships, Delegate subscriptions, data references, and asset dependencies.

## 4. UE5.8 and ue-mcp Usage

Verify engine capabilities and asset states required for the design against the currently installed UE5.8 environment.

- Verify the project's actual EngineAssociation and the version of the running editor.
- Verify required engine modules, plugins, headers, and APIs.
- Validate the availability of StateTree, GameplayStateTree, AIController, Navigation System, EQS, and other relevant features.
- Analyze `.Build.cs`, `.uproject`, and related settings.
- If ue-mcp is connected, inspect the tools it actually provides and their input schemas.
- Investigate necessary Blueprints, StateTrees, Behavior Trees, DataAssets, Levels, and other assets in a read-only manner.
- Verify actual asset paths, parent classes, major references, and existing settings.
- Do not assume MCP supports capabilities that it does not provide.
- If MCP access is unavailable, continue the analysis using source code and other verifiable data, and explicitly document the limitations.

Distinguish the availability of APIs and MCP tools from their actual capabilities.

Use official UE documentation, installed engine source code, plugin source code, and actual tool schemas as primary verification evidence.

## 5. Final Functional Specification

This section is the source of truth for gameplay policy. The [implementation plan](../Plans/PetAIRework/INDEX.md) records engine choices, phase scope, and evidence. Names for new APIs and values are proposed.

### R01. Pet Selection and Command Dispatch

Give up to four owned Pets stable slots 1–4. Reserve a slot before asynchronous creation, commit it on readiness, and release it on failure or removal. Surviving Pets keep their numbers. Select a single slot or all currently occupied slots. Select the first eligible Pet automatically. Preserve the separate inspection, shop, and reward selections. Snapshot recipient slot and GUID, then revalidate ownership, world, readiness, life, and sequence before each recipient call. Return per-recipient results for partial success.

### R02. Idle

Idle keeps the current position when no action is eligible. Free with Stop enabled idles immediately. Autonomous Free tries combat, eligible future interaction, then reachable roaming before falling back to Idle. Re-evaluate on a relevant event or a bounded retry.

### R03. Returning

Follow and Guard return to their respective anchors using distinct entry and arrival thresholds. An unsuccessful autonomous return leaves the boundary restriction in force even while the Pet waits in Idle. A valid direct order may preempt it under its movement and boundary permissions.

### R04. Normal Combat

Detect combat-ready enemies around the Pet. Retain a valid target across nearer candidates and reject stale activation generations. Approach actual firing range and line of sight on a valid path, respecting the tactic unless the accepted order grants an exception. Reuse current weapon, damage, projectile, status-effect, and pool contracts. Revoking permission blocks new shots. In-flight projectiles and emitted effects retain their existing lifetime.

### R05. Active Skill

AutoSkill gates eligible autonomous casts together with combat permission. A manual skill uses the captured enemy target for an Enemy skill or the existing eligibility and target rules for a Self/support skill. Require a valid skill identity and available resources on acceptance. If approach is needed, use the actual skill range and relevant sight conditions without consuming cooldown. Revalidate the target generation, skill identity, resources, life, cooldown, range, and sight just before casting. A replaced skill invalidates the approach if the requested identity cannot be used. An already started cast keeps its captured definition and lease. Ordinary inputs leave the cast in progress and compete for the pending intent. Downed and removal terminate it. Treat synchronous completion, delayed completion, failed effects, and cancellation as distinct outcomes.

A direct Enemy skill requires a valid captured Focus. When issued under Stop, it grants only skill approach and cast permission. Normal completion returns any of Follow, Free, and Guard to Follow and clears Stop, subject to newer user intent. D02 is the scoped Guard exception. Recovery, buffs, and failed or cancelled attempts preserve tactic and Stop. During combat permission, manual skill completion preserves tactic and can resume a valid attack under D08. Keep AutoSkill unless explicitly set.

### R06. Downed

The Pet Character owns life state. At zero HP, invalidate active, pending, and resume intent before stopping movement, attack, cast and subscriptions, and revoking Pet interaction authority. Resolve target-owned reservations according to R13. Refuse new actions and stale completions. Ownership and existing equipment follow the current life contract.

### R07. Stop

Stop preserves tactic and anchor. Block new autonomous acquisition, firing, casts, roaming, and future autonomous acquisition of items or interactions. Follow and Guard still maintain their anchors. Free idles. Stop received after Attack cancels it and invalidates older manual skill approach or pending intents. A later direct Attack, UseSkill, or InteractTarget has its own narrow permission. A running cast is protected, while newer Stop prevents an older completion effect from clearing it. D01–D08 govern completion.

### R08. Free

Free has no Player activity anchor. Autonomous priority is eligible enemy combat, future autonomous interaction, reachable roaming, then Idle. This release implements Pet-centered combat and roaming. Select bounded reachable NavMesh points using Pet-relative radius, minimum displacement, pacing, and capped retries. Detect enemies while roaming, cancel roaming on combat, eligible command or Recall, and resume it after combat if eligible. Defer failed targets so they cannot starve roaming. Future autonomous interaction approach yields to combat. The target-specific contract controls cancellation once its action has started.

### R09. Follow

Follow uses the live Player anchor and slot formation. A direct attack may temporarily exceed its boundary. Apply only the order-specific exemptions stated here for skill and interaction. On termination, re-evaluate the current tactic and anchor, returning if required.

### R10. Guard

Guard stores a validated projected position and derives its marker from that position. On an explicit Guard assignment, use the new Guard combat radius as the horizontal entry boundary. A Pet already inside immediately evaluates combat under the new anchor. A Pet outside moves toward the new anchor and ends the assignment movement as soon as it enters the radius. Evaluate combat in the same AI evaluation, before reaching the center, when Stop and protected orders allow it. For each direct normal attack allow one bounded position-search batch. Use actual firing and movement eligibility and report distinct failure reasons. A fresh explicit order permits a new batch. Autonomous reacquisition honors existing failure and retry conditions for the same target life. When the attack fails, retain Guard, anchor, and marker, then return inside as necessary. Revalidate an accepted position during execution. Guard return can enter from outside, while ordinary Guard combat movement remains inside. D02 and D06 define scoped exceptions.

### R11. Focus Selection and Direct Attack

`SetFocusTarget` and `ClearFocusTarget` act on the Player's selection. They leave Pet movement, tactic, attack, cast, and direct orders unaffected. Attack and enemy-targeted UseSkill copy the current valid selection into their payload at issue time. InteractTarget similarly carries a validated interaction target. A stale or failed selection produces explicit failure. For a combined select-and-attack input, dispatch only from the successful selection result of that same input.

`AttackTarget` approaches and uses normal Combat against its captured enemy, taking priority over autonomous acquisition. Keep attacking through nearer candidates until death, loss, activation change, path failure, cancellation, or replacement. Report confirmed completion and distinguish target loss from path failure. Focus changes act independently of each Pet's accepted target. A valid AttackTarget may replace Recall or auto-return, while Focus selection leaves both running. Apply the boundary rules in R09 and R10.

### R12. Reset and Recall

Reset restores Follow and combat permission, removes Guard anchor and marker, and clears older pending, active continuation, and resume intent. Retain AutoSkill and newer valid input. Protect a running cast except for terminal life events. Recall is a single direct return to Player, preserving tactic, Guard, Stop, and AutoSkill. Re-evaluate the original tactic on arrival. A newer eligible direct order can replace Recall and vice versa.

### R13. Direct Interaction

`InteractTarget` works in any tactic. Snapshot and validate the target and Pet capability, approach an approved interaction position, revalidate range, authorization and reservation, invoke the target, and return its completion or failure. D06 permits temporary boundary bypass. Suppress autonomous targeting, fire, and all auto skills while the direct order is active. Incoming damage remains effective. A newer eligible order can replace approach or safely cancellable execution. While a committed execution cannot be cancelled, defer the latest eligible order. Downed or removal revokes the Pet's authority immediately. The target owns settlement of a committed effect and releases its reservation on confirmed termination or safe cancellation. Stale results cannot change newer Pet intent. Normal completion and failure preserve tactic and Stop. Deliver the initial contract with a test actor or test double. Production chests, pickup, digging, destruction, and map devices remain future work.

### Approved Gameplay Decisions

| ID | Condition | Required Result |
|---|---|---|
| D01 | Direct normal attack completes during Stop | Keep Stop |
| D02 | Guard + Stop, manual Enemy skill against a target outside Guard | Temporarily bypass Guard for skill access and cast only. Normal completion restores default Follow and clears Stop, subject to newer input |
| D03 | Recovery or buff completes during Stop | Keep Stop and the existing tactic |
| D04 | Free + Stop | Cancel roaming and idle at the current position |
| D05 | Direct interaction completes | Keep tactic and Stop |
| D06 | Direct interaction is outside Follow or Guard bounds | Temporarily bypass the boundary for that order |
| D07 | Direct skill or interaction fails | Keep tactic and Stop, applying any newer explicit settings |
| D08 | Manual skill interrupts normal attack | Re-evaluate and resume the previous target only if it remains valid and consistent with newer intent, tactic, permission, and life. A suspended direct attack retains its order identity and receives one terminal result |

## 6. Future Extension Requirements

### F01. Mounted

Only eligible Pets can mount. Player movement ownership suppresses AI movement, tactic movement, and Recall. A permitted in-place Attack or skill may run with valid range and sight. Reject movement-required commands with `MovementOwnedByPlayer`. Allow Player Focus selection. On dismount re-evaluate tactic and latest intent. Downed forcibly terminates action and mount. Decide actual possession mechanics in the future feature.

### F02. Map Mechanism

Separate auto-attack, direct attack, autonomous interaction, and direct interaction eligibility. A damageable Actor alone does not qualify as Enemy or as a supported device. Teach production devices an explicit capability when designed.

### F03. EQS and Tactical Decision-Making

Future EQS can supply candidates for combat, skill range, roaming, or interaction through the same input, projection, validation, result, and cancellation contract. Pair query ID with action generation. Leave EQS execution disabled in this release.

### F04. Autonomous Interaction and Reservations

A future provider can expose Pet capabilities, target lifetime, candidate points, range, concurrency or reservation, start, completion, and cancellation. Reuse target-specific systems when compatible. The R13 test target proves their smallest contract. Keep production content, a general manager, and autonomous transactions deferred.

### F05. Exploration and Failure Feedback

Keep future visit memory and candidate scoring behind the roaming provider. Deliver reason codes such as `ProvenOutside`, `SearchExhausted`, and `Unreachable` for future emotes, markers, sounds or animation. Those presentation systems remain deferred.

## 7. Architectural Invariants and Implementation Freedom

| Classification | Scope |
|---|---|
| REQUIRED | R01–R13, D01–D08, F01–F05 scope, one active Brain, independent Pet execution data, single ownership of command and action authority, safe cancellation and preserved combat contracts |
| DEFAULT | C++ decision policy, Character-owned intent, Controller execution record, shared StateTree, bounded queries, test isolation and per-DA rollout |
| DELEGATED | Concrete names, record shape, engine or custom Tasks, event/Timer/Tick mix, fixture layout, test module choice and internal helper boundaries |
| DEFERRED | Numeric tuning and measured cost, production interaction content, Mounted and EQS implementation, editor/runtime validation tracked by phase |

C++ owns authoritative decisions and StateTree executes the selected action. Update execution when the effective target, purpose or owner changes. Protect a running cast and validate async identity before applying any result. Invalidate displaced execution before cancellation and process synchronous and delayed completions once. The [implementation plan](../Plans/PetAIRework/INDEX.md) records technical defaults, order and execution lifetimes, phase dependencies and verification.

## 8. Migration and Validation

Keep legacy BT assets and existing data contracts through per-DA rollout. Use isolated values for policy tests, independent worlds for World Automation by default, and reset-verified Fixtures for Functional and ImGui. Use a fresh world or level when state cannot be restored. PetTest is the developer's entry point for supported individual scenarios and Run All, with a route to isolated fixtures when needed. Ordinary failure or Timeout can continue after verified cleanup. Cleanup failure stops the batch.

A phase needs its own reachable validation path. Use parameterized policy cases and representative engine scenarios, explicitly recording what a test double proves. Keep test-only classes and asset dependencies outside production Cook. Track actual evidence, unknowns and rollback in the implementation plan. Follow AGENTS.md for phase approval. Proposed details can be refined against code and engine evidence within its approval rules.
