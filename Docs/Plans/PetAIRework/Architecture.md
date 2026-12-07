# Pet AI Redesign and Migration Plan

Historical baseline: 2026-12-06 KST · main baseline commit `b5341ca` · **P00 COMPLETE · P01 COMPLETE · P02 COMPLETE · P03 COMPLETE · P04 COMPLETE · P05 PLANNED** at that snapshot. See [INDEX.md](INDEX.md) for current phase status.

Use R01–R13 and D01–D08 in the [planning guide](../../Guides/PetAIReworkPlanning.md) as the source of approved policy. F01–F05 are extension contracts. The guide governs approved policy; this plan governs technical defaults and verification. Select Proposed names, internal data structures, engine Tasks, and test module organization based on evidence. Apply AGENTS.md to phase implementation and change approval; this plan creates no additional approval process.

## Part I. Overall Design

> This section preserves the original baseline, design defaults and historical verification statements. Current phase status and later evidence are in [INDEX.md](INDEX.md) and each phase Progress Record. Section numbers are retained for cross-references.

### 1. Summary

The player sets Focus; AttackTarget, UseSkill, and InteractTarget receive a target snapshot at issuance. C++ policy determines each Pet's commands and execution authority; one Controller-owned StateTree Brain executes behavior. Character owns life, tactics, and commands; Combat owns attacks, casting, and cooldowns.

Guard retains its original anchor after a bounded search fails. Free roams when no enemy is available for engagement. An explicit enemy-targeted skill during Stop obtains only skill authority to approach and cast; on normal completion, apply Follow and enable combat. Newer user input takes precedence over those completion effects. Prove the executor using a test DA, then migrate production DAs one at a time.

### 2. Repository and Environment Baseline

| Evidence | Confirmed facts | Remaining verification |
|---|---|---|
| Git | `main@b5341ca`. Both planning documents contained prior working changes at the start of final review | Recheck HEAD and change status at the start of subsequent phases |
| Installed engine and modules | `C:/Program Files/Epic Games/UE_5.8/Engine/Build/Build.version` reports 5.8.4 CL 58902052. uproject EngineAssociation is 5.8 and GameplayStateTree is enabled. Build.cs contains AIModule, NavigationSystem, EnhancedInput, StateTreeModule, ImGui | P03 GameplayStateTreeModule linkage/UHT/UBT. Compare live Editor version string and plugin state in P00 |
| Installed StateTree headers | GameplayStateTreeModule `Components/StateTreeAIComponent.h`, `StateTreeAIComponentSchema.h`, `StateTreeComponent.h` expose AI schema, Start/Stop, auto-start, and `SendStateTreeEvent`. StateTreeModule `StateTreeTaskBase.h` exposes EnterState, ExitState, Tick, `bShouldStateChangeOnReselect`; `StateTreeTypes.h` exposes OnEvent/OnStateCompleted | Prove transition layout, same-Leaf reselection, Instance Data, and completion results in a new asset in P03 |
| Installed movement source | AIModule `AIController.cpp` calls `RequestMoveWithImmediateFinish` inside `MoveTo` for AlreadyAtGoal/some failures. `PathFollowingComponent.cpp` broadcasts `OnRequestFinished` from `OnPathFinished`. Automatic start on Possess follows `bStartAILogicOnPossess` | Verify completion before/after return, Abort, and actual Nav validity in P04 |
| Nav, EQS, input | Inspected `NavigationSystem.h` `ProjectPointToNavigation`/`GetRandomReachablePointInRadius`, AIModule `EnvQueryManager.h`, EnhancedInput `EnhancedInputComponent.h` | P04 sample selection/projection; P08 key conflicts/focus. Actual EQS execution out of scope |
| Installed testing framework | Inspected Core `Misc/AutomationTest.h`, Developer/FunctionalTesting `FunctionalTest.h` and Build.cs, and `FunctionalTestingEditor` Editor module and default-disabled descriptor | P00: live enablement, BP creation availability, discovery/execution, need for Editor module. Build/execution NOT RUN |
| ue-mcp | Previous revision's `project/get_status` confirmed live connection to this project. Read Blueprint parents/CDO data and saved Asset Registry referencers. Project exposure list showed statetree/pie/epic restrictions | P00: inspect current map, graph, and Functional Tests through approved Editor route. Registry excludes unsaved/runtime references |

| Asset | Confirmed evidence | Follow-up inspection |
|---|---|---|
| `/Game/Bluepinrts/BP_PetCompanionCharacter` | Parent PetCompanionCharacter; PetBaseData None. Saved references: AttckHitLevel, PetAITest_BP_CPP | Placed instance overrides and actual initialization path |
| `/Game/Bluepinrts/BP_PetCompanionCharacter2` | Same parent; PetBaseData is DA_Pet_Test_01. Confirmed saved BP_PlayerCharacter reference and load paths in PetLifecycleTests, PetHealthTests, PetDamageTests, PetItemStatTests, WeaponEffectTests | Actual player Manager template value and spawn-time DA precedence |
| Both Pet BPs and `/Game/AI/Pet/BP_PetCompanionAIController` | Both CDOs use PlacedInWorldOrSpawned and that Controller BP. Controller parent PetCompanionAIController, BehaviorTreeAsset BT_Pet, bStartAILogicOnPossess False | BP overrides and actual runtime Brain during migration |
| `/Game/AI/Pet/BT_Pet`, `/Game/AI/Pet/BB_Pet` | BT referencers: Controller BP, DA_Pet_Test_01/02. BB referencers: BT_Pet and `/Game/Test/AI_BP_vs_CPP_Performance/BT_TestPet_Blueprint` | Active nodes, BB types, service intervals, observers, actual use of custom movement task |
| `/Game/Data/DataTableRow/DT_Pet`, `/Game/Data/Pets/DA_Pet_Test_01`, `/Game/Data/Pets/DA_Pet_Test_02` | Packages exist. Earlier inspection confirmed names DA_Skill_TestPowerShot and DA_Skill_TestHealingField | References per DT row, effective DA values, skill overrides |
| `/Game/Maps/PetTest`, `/Game/Maps/PetAITest_BP_CPP`, `/Game/EnhacedInput/IMC_PlayerInputMappingContext`, `/Game/EnhacedInput/IMC_UIInputMappingContext`, `/Game/UI/Main/WBP_PlayerHUDWidget` | Repository packages exist. PetTest is the existing integrated observation environment | World, Nav, input, WBP bindings, actual focus mode |

### 3. Existing Implementation and Call Flow

Source paths below are relative to `Source/BornToEndure/`. Numbers in parentheses are entry lines at the baseline commit.

| Flow | Entry → owner → result | Preserve during migration |
|---|---|---|
| Spawn → AI | `Character/Player/PlayerCharacter.cpp` → `Component/PetManagerComponent.cpp` RequestSpawnAndAddPet(58) → asynchronous DA/weapon/Mesh/BT preparation → CompletePendingPetSpawn(122) rechecks world, Owner, class, paths → SpawnPreparedPet(150). Synchronous SpawnAndAddPet joins the same spawn function | Actually calls TryInitializePet after SpawnActor; reclaim on failure. Register by GUID, bind OnDestroyed, SetFollowOwner, broadcast OnPetAdded after TryStartPetAI succeeds. Recheck before returning because synchronous subscribers can remove the Pet |
| Initialization and ownership | `Character/Pet/PetCompanionCharacter.cpp` TryInitializePet(81) requires BT/BB, Mesh, weapon; connects Stat/Item/Combat and initializes HP/skill. `Character/Pet/PetCompanionAIController.cpp` OnPossess/SetPlayerTarget → OwnerActor key → TryStartPetAI → RunBehaviorTree | Possess may occur first. Support late Owner supply, repeated readiness calls, and initial HP 0. Even in Free, retain owning Player for lifecycle/recovery |
| Input → selection | PlayerCharacter::SetupPlayerInputComponent binds movement, basic attack, interaction, Pet detail input. DefaultPlayerController::SetUpPlayerInputMode adds IMC. PetSelectionWidget OnPetSelected → PlayerHUDWidget::HandlePetSelected → update details | GetActivePet returns PetList[0]. ImGui SelectedPetId is for inspection. No shortcut 1–4 → combat selection set → individual results path found in inspected native code. Preserve shop/reward recipient selection |
| Detection → approach → normal attack | `Component/EnemyDetectorComponent.cpp` UpdateEnemyList performs Player-centered Enemy object-type overlap → weak-reference cache. `AI/Pet/BTService_PetRadar.cpp` TickNode updates nearest ready enemy and approach point within owner radius at C++ default 0.1s. `AI/Pet/BTTask_PetAttack.cpp` changes Combat target on BB target change → SetAttackTarget → StartAttack → timer ExecuteAttack → existing weapon/projectile/damage context | Radar uses range +30cm; Combat::IsValidAttackTarget uses final AttackRange XY distance. Clamp result does not guarantee Nav path or firing point. Separate BTTask_MoveToAttackPosition source reissues MoveTo every Tick and treats Idle as success; whether production BT uses it is unverified |
| Skill → completion | `AI/Pet/BTService_PetActiveSkill.cpp` checks return key and life → `Component/PetCombatComponent.cpp` TryUseActiveSkill(449). Captures skill/target/effect resources and attack context, starts cooldown, stops normal attack. CastSeconds=0 completes in same call; otherwise timer and generation | CompleteActiveSkillCast(502) rechecks target/world then applies effect or failure. Completion and CancelActiveSkill(629) contain StartAttack paths. Self healing finds injured allies through FollowPawn's Manager; some Self effects also require enemy candidates. Manual must pass existing data validation |
| Damage → Downed | Character::TakeDamage → Stat deducts HP → EnterDowned(352) if HP≤0. MaxHealth changes and initial spawn can also enter it. Change life state first, clear status effects/cast/attack, AI::StopForDowned, disable movement, OnPetLifeStateChanged | Preserve ownership/equipment. Heal only permits Alive. No revival in inspected paths. Enemy AI uses separate BaseEnemyAIController BT; ABaseEnemyCharacter owns activation generation and combat readiness |
| Removal → cleanup | Manager::RemovePet → list/delegate cleanup → restore on Destroy failure. External Destroy uses HandlePetDestroyed; Manager::EndPlay cancels pending loads on world shutdown. Character::EndPlay unbinds Stat, ShutdownCombat, UnPossess; Controller::OnUnPossess clears movement/Focus/Brain/BB | Destroy alone cannot detect already-dispatched completion events or pool return. `Data/CombatDamageEvent.cpp` FCombatTargetRef::Capture/IsCurrent checks Enemy reactivation generation. Normal attack currently retains a weak reference then recaptures in BuildAttackInfo; strengthen old/new life distinction |
| Player interaction | `APlayerCharacter::Interact` → `UInteractionComponent::TestInteraction` → `PerformInteractionTrace` → `IInteractable::Interact(APlayerCharacter*, ADefaultPlayerController*)` | Preserve player/shop paths. Separately verify contract expressing Pet eligibility, cancellation, reservation, completion |
| Equipment, stats, synergy | PetItemComponent::TryAddItemInternal/TryRemoveItem → RebuildSynergyState → PetStatComponent::ApplyModifierBatch applies reversible stats. RefreshActiveSkillOverride → PetCombatComponent::RefreshActiveSkillLoad → PetActiveSkillAssetPreloader lease | Item owns equipment/synergy; Stat owns final range/HP; Combat owns effective skill/lease. New AI reads definitions and final stats without participating in existing transactions |
| Projectile and pool | Combat::BuildAttackInfo/SpawnWeapons → weapon firing → ObjectPoolSubsystem::RequestPoolActor/ReturnPoolActor. Enemy ActivateActor/DeactivateActor updates activation generation; damage context checks generation with FCombatTargetRef | Immediately revoke movement/firing authority from old generations. Already-delivered persistent effects and projectile leases are reclaimed according to existing lifetimes |
| Observation and tests | PetDebugComponent::DrawManagementTab/ApplyPendingAction defers operations on current world. PetLifecycleTests checks BP_PetCompanionCharacter2 and BT readiness; PetActiveSkillTests verifies current definitions | ImGui invokes common runner and displays results. Preserve legacy Automation; add new movement/cast/executor tests in their respective phases |

Evidence: [Manager](../../../Source/BornToEndure/Component/PetManagerComponent.cpp), [Character](../../../Source/BornToEndure/Character/Pet/PetCompanionCharacter.cpp), [AIController](../../../Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp), [Radar](../../../Source/BornToEndure/AI/Pet/BTService_PetRadar.cpp), [Combat](../../../Source/BornToEndure/Component/PetCombatComponent.cpp), [existing lifecycle tests](../../../Source/BornToEndure/Tests/PetLifecycleTests.cpp). Separate UPetManager is a simple ActorComponent; the owning manager created by PlayerCharacter is UPetManagerComponent.

### 4. Requirement Gaps

| ID | Status | Observation → required change |
|---|---|---|
| R01 | Partial | PetList/GUID/detail view → fixed slots, snapshot dispatch, recipient results |
| R02 | Unverified | Wait name in BT → idle at current location, wait on Free roaming failure |
| R03 | Partial | Owner distance key → actual arrival/return hysteresis and direct-order replacement |
| R04 | Conflict | Player-centered Radar overwrites with nearest enemy → Pet-centered, generation-based retention and actual firing point |
| R05 | Partial | Reuse cast snapshot/cooldown → skill approach authority, condition revalidation, latest intent |
| R06 | Partial | Character Downed and BT/combat cleanup → new Brain and all intent/reservation cleanup |
| R07–R10 | Partial/missing | Only Follow distance behavior confirmed → Stop authority, Free roaming, Guard anchor and bounded checks |
| R11–R12 | Missing | Combat aim rotation/some return → independent Focus, direct attack, Reset/Recall |
| R13 | Missing | Player-only Interact call → test Pet interaction target, reservation, result |
| F01–F05 | Extension only | Some foundational API contracts exist → movement authority, target eligibility, candidate provision, reservation/result reason boundaries |

### 5. Executor Migration

StateTree adoption is final. Only the test DA uses the new executor. Older DAs retain serialized default BT and existing spawn path; new commands return `UnsupportedExecutor`. Compare different Pets in the same world; prohibit simultaneous execution on the same Pawn. Keep Enemy BT unchanged.

### 6. Target Architecture and Data Ownership

~~~mermaid
flowchart LR
    PC[PlayerController Focus] -->|Snapshot at issuance| PM[PetManagerComponent]
    PM -->|Slot GUID and order sequence| PET[PetCompanionCharacter]
    PET --> POLICY[PetCommandPolicy]
    POLICY -->|Execution intent| AI[PetCompanionAIController]
    AI -->|Reevaluation event| ST[StateTree Leaf]
    ST -->|Movement request| AI
    ST --> COMBAT[PetCombatComponent]
    ST --> TARGET[Interaction target]
    COMBAT -->|Cast result| AI
    TARGET -->|Execution ID and result| AI
~~~

Store PlayerController Focus independently from each Pet's target. Manager owns PetList, fixed slots, ownership generations, and dispatch sequence. Character owns LifeState, ControlMode, Tactic, Stop, AutoSkill, and Active/Pending/Resume. Policy derives acceptance results and effects from value inputs. Controller owns current Pawn execution records and request lifetime. Derive Action State from actual Leaf and execution records. Combat manages weapons, negotiated firing authority, casting, cooldowns, and leases. DA provides only executor selection and tuning values. The test interaction target owns its execution, result, and reservation.

### 7. Commands and Execution Authority

Apply [guide R01–R13 and D01–D08](../../Guides/PetAIReworkPlanning.md#5-final-functional-specification) as the policy source.

1. Validate aiming input and set Player Focus. Combined attack input uses only a snapshot successfully captured by this designation. Attack and enemy-targeted skills pass `FCombatTargetRef` captured once at issuance. Self uses Combat eligibility rules. Interaction target weak references/lifetime tokens are separate from combat generations.
2. Before dispatch, Manager fixes the sequence and recipient GUIDs once. Validate ownership, world, life, Ready, order eligibility, movement authority, and sequence for each recipient. `Rejected` preserves existing orders. Finalize policy and invalidation before broadcasting; revalidate the next recipient.
3. Default: Character holds one Active, one newest Pending during protection, and one D08-only resume record. Track latest settings per field and sequence barriers such as Reset/Stop. An older group dispatch must not overwrite a newer reentrant order. Pre-cast skill movement can be replaced by Recall. Actual Casting defers the newest valid order; sequence-based replacement associates `Superseded` with the original order.
4. Record completion once for the same life/execution generation. Process Downed/removal first. If a newer direct order or Reset was accepted, skip the older enemy-cast default Follow/Stop-release effects. Otherwise, newer tactic and combat-allowance settings take precedence over their respective completion effects. After applying the newest valid order, reevaluate D08's prior attack. Death, pool reuse, failure, and cancellation terminate with reasons; do not recursively start new commands.
5. Controller checks command ownership separately for normal attack, skill approach/activation, interaction, return, and roaming. Revoke new execution on Stop or eligibility loss. Already-launched projectiles and persistent effects follow their existing lifetimes.

**Order termination versus execution interruption.** When a manual skill interrupts direct Attack, revoke only the attack execution then active. Retain its original OrderSequence as a resume candidate; do not emit Superseded or another terminal result at interruption. On resume, use a new ActionGeneration for the same order without emitting Accepted again. A new valid direct order terminates the retained order as Superseded; Stop, Reset, tactic change, Downed, or removal cancels it; loss of target generation terminates as Failed(TargetLost). An already-terminated order cannot resume; emit exactly one final result. Autonomous attack has no order sequence and reevaluates only its existing target candidate. Allowing attack resumption after skill failure subject to equivalent revalidation is a DEFAULT compatible with D07 preservation of settings. Approach/cast failure terminates the skill order independently.

### 8. StateTree, Movement, and Asynchronous Execution

**Execution hierarchy (Proposed).** Root → Alive → Autonomous contains Casting, Returning, Approaching, Attacking, Interacting, Roaming, Idle. Interacting extends only through the test contract. Handle future Mounted via separate movement authority. Parents handle reads and shared conditions; only Leaves execute. Character immediately stops execution on Downed.

**Transition contract (Proposed).** Controller finalizes authority/intent first and requests reevaluation with `SendStateTreeEvent`. A common Autonomous OnEvent transition compares the active execution key with the new intent and reselects within the same branch. Each Leaf entry condition checks resolved behavior and ownership. Keep the state without transition for an identical key. Receive arrival/completion/failure first as the owned execution result, then evaluate next intent. Waiting Tasks return Running; return Succeeded or Failed once when owned work is verified complete. Leaf OnStateCompleted transitions lead to reselection; Idle is a valid default. Diagnose and stop execution if mandatory bindings are unavailable. Overlapping event and completion triggers must not apply the same result twice. Reselection during Casting retains the current cast key. Transition arrangement, Task returns, and reselection are defaults to verify in P03 asset tests.

**Changes within the same Leaf.** Execution key includes action, order sequence or autonomous owner, target/life generation, approach purpose, and destination revision. Approaching A→B, A attack→A skill, consecutive Attacking target replacement, Player→Guard return, a new Roam point, and interaction→enemy transition increment generation and replace authority only when the key changes. `bShouldStateChangeOnReselect` exists in installed headers. Test same-active-Leaf reentry/Exit guarantees in P03; if insufficient, explicitly apply key changes in Controller's single execution record. Store handles in Task Instance Data or Controller records. Do not retain mutable runtime data or `FStateTreeExecutionContext&` in shared Task definitions or asynchronous callbacks.

**Environment reevaluation.** Controller detects or receives source changes and updates execution intent only when needed. Detection checks enemy entry in Idle/Roaming. Check Anchor movement/settings and changes to current position/target boundaries/range in combat at bounded intervals. Use existing stat-change notifications and effective equipment/skill replacement; signal Combat cooldown expiry via calculated expiry time or bounded checks. Handle target termination/activation generation, path completion/invalidation, return/roam retries through notifications or bounded rechecks. Check idle/return/detection authority, coalesce events, and retain identical execution keys. Determine exact intervals and notification methods from actual behavior/cost in P03–P06.

| Movement purpose | Actual completion conditions |
|---|---|
| NormalAttack | Target generation, XY attack range, weapon-specific LOS and boundary authority |
| ActiveSkill | Requested skill/target generation, actual CastRangeCm, LOS, state conditions |
| Interaction | Valid target/reservation, interaction distance/location and approval |
| Return | Anchor revision, completion radius, valid arrival path |
| Roam | Reachable designated point and acceptance radius, authority retained |

**Movement request.** Resolve intent → reserve ActionGeneration → detach old ID/authority → Abort → prepare completion reception for current generation → MoveTo → resolve return code and ID → reconcile early notifications → revalidate arrival conditions → finalize original order result. Use callbacks recorded before return only if their ID matches the returned ID. Merge notification and return into one result for AlreadyAtGoal and immediate failure. Check PossessGeneration, ActionGeneration, FAIRequestID, and GoalRevision for in-progress requests. Partial paths/Abort do not mean actual arrival success. ExitState cleans up only handles and requests it opened. Recovery, boundary, skill, and interaction use the same movement owner.

**Lifetime and engine integration.** Strongly reference the Controller-owned AI component. Disable both StateTree component auto-run and Controller auto-run on Possess; verify selected asset, AI Schema, and current Pawn context. Clean up old Brain before connecting the new one; confirm Ready, Alive, Owner before StartLogic. Ignore duplicate starts for the same generation. Downed, Owner loss, UnPossess, EndPlay invalidate external asynchronous authority first and clean up before releasing Pawn Context. Independently validate Pet GUID/ownership generation, enemy ActivationGeneration, skill ActiveSkillCastGeneration, future EQS QueryID, and interaction execution ID. Use weak references for external targets and reflected references or existing leases for owned resources.

### 9. Combat, Skills, and Direct Search

- Reuse P05 normal attack execution for P07 direct AttackTarget. Separate only autonomous versus direct attack authority. Retain the same-generation target during AttackTarget. Check prevention of new firing separately from results of projectiles already fired.
- Evaluate Guard attack points via low-cost radial overlap → current position → bounded candidates → actual range, LOS, height, complete path after projection. Geometric proof qualifies as `ProvenOutside` only if consistent with Combat XY range. Search budget exhaustion is `SearchExhausted`; unavailable Nav is `NavUnavailable`. No failure releases Guard. Distinguish return from outside to inside from normal Guard combat paths within the boundary.
- P06 reuses existing Combat skills but separates CastRangeCm-based approach from cast start. Current Enemy eligibility uses 3D distance; no independent LOS gate was observed. Verify applicability of weapon LOS rules in P06 and distinguish skill-specific conditions. Do not infer identical assets from skill ID alone; revalidate effective definition and replacement generation. Limit OwnerPlayer and effect-type support to ValidateDefinition and effect branches.
- The test interaction target exposes only approach point, range, Pet eligibility, reservation, execution ID, result, and cancellation availability. Preserve player purchase/interaction interfaces. Once external side effects begin, follow target cancellation/result contracts; do not apply late post-cancellation results to the Pet's new intent.

**Guard position provision and shared failures.** Use P04 common projection/boundary/path validation to supply normal attack locations and Guard autonomous candidates in P05. P07 applies one batch per direct order and termination contract to the same computation. Autonomous/direct attacks share failure records keyed by target life generation, Anchor/range, and other relevant conditions. For ProvenOutside, exclude until relevant position/range changes or perform only cheap checks. Retry SearchExhausted/Unreachable after backoff. Reevaluate NavUnavailable when Nav is ready or via bounded rechecks. Discard old generations on TargetLost. Permit one separate batch for a new valid direct order.

**Non-cancellable interaction.** Replace approach and cancellable work with a new valid order. Protect already-started non-cancellable work until target-confirmed termination; defer one newest valid direct order. Downed/removal immediately invalidate only Pet authority/callbacks. The target finalizes and cleans up external effects/reservation using the original execution ID; do not transfer reservation before actual termination or confirmed safe cancellation. Later signals must not affect new Pet execution. Prove both paths on the test target; defer additional content-specific policy.

### 10. Detection, Roaming, and Performance

Reuse Pet-centered ObjectType Overlap and evaluate cheap conditions first. Stagger detection phase per slot; deduplicate candidates, retain existing target, and back off retries for failed targets. Suppress unnecessary detection during Stop/direct search. Free obtains candidates via `GetRandomReachablePointInRadius` and checks minimum movement, Nav agent, and world compatibility. Put search radius, minimum distance, retry interval, max attempts, and detection interval in DA after removing duplication with existing settings. Bound failures per roam batch and wait in Idle. Reevaluate on observable triggers: backoff expiry, relevant Nav/obstacle changes, new enemies/candidates. Stop, tactic change, direct order, Downed invalidate roaming requests and retries.

Record performance in two groups. For equivalent-function comparison, align map, wave, seed, equipment, detection frequency, candidates/active enemies, movement, and skill conditions for 1/4 BT/ST Pets. Record unalignable differences and measurement windows to limit interpretation of executor cost. Measure new-feature load separately for Free roaming, Guard, direct skills, and mixed input across four Pets. Record overlap count, unique candidates, attack-point candidates, Nav projections, path queries, MoveTo, Leaf transitions, same-Leaf restarts, target changes, and frame time separately. Do not assert numerical results or improvements before measurement.

### 11. Compatibility and Extension

Preserve DT rows and existing equipment, stats, synergy, status effects, attack, cast, reward, and shop contracts. Migrate production DAs one at a time and retain rollback points for original BT references. Reference checks include both Pet BPs, AIController CDO, performance-test BP/BT/BB, and source tests. Remove legacy only with separate approval.

Mounted contract is limited to Player movement authority, stationary actions within range, and Recall rejection. EQS is a replacement point for the verified location-candidate provider contract. Actual device attacks/autonomous interaction, reservation extension, search-location memory/evaluation, and failure reactions are for approved subsequent content scope.

**Default test isolation design (original baseline).** BornToEndure was the only project module in Game/Editor targets and uproject at the baseline; core Pet/Debug classes were declared `BORNTOENDURE_API`. The Editor test module was proposed to own reflected test types and Functional adapters and reference Runtime. Current documents record `BornToEndurePetAITests` as the Editor test module with the shared GameQA presentation layer. See [Testing and Debugging](../../Reference/TestingAndDebugging.md#shared-gameqa-dashboard-architecture) for current boundaries. Verify actual member exports and loading/unloading in P03. P07 Runtime interaction depends on minimal eligibility/start/result contract, implemented by the test Actor. Default P08 ImGui queries common execution callbacks valid in the World; verify registration/unregistration/World shutdown. Distinguish Editor Development from Game Development targets to check reverse references from Runtime. A simpler structure offering equivalent isolation and verification is also acceptable. In P09 verify recursive production DA/ST dependencies, actual Cook output, and Shipping build isolation.

### 12. Design Review and Unverified Items

| Severity | Section | Issue | Evidence | Resolution and verification phase |
|---|---|---|---|---|
| High | §7/R11 | Existing Focus also owns attack and return cancellation | Earlier plan and Combat SetFocus aiming role | P01–P02 separate objects/snapshots; P07–P08 actual attack/input |
| High | §9/R10 | Existing Guard failure triggers Follow and marker removal | Conditional transition in earlier document and T07b/I02 expected results | Bounded checks and Guard preservation, verify P07 |
| High | §7–§9/R05 | Existing automatic StartAttack on completion bypasses command authority | CompleteActiveSkillCast/CancelActiveSkill | P05 firing gate; P06 apply latest policy and resume eligibility on completion |
| High | §8 | MoveTo completion can arrive before return | Installed engine ImmediateFinish call | P04 early queue, returned ID reconciliation, Abort verification |
| Medium | §8 | Event transitions and same-Leaf reentry not yet proven in test asset | API confirmed in installed headers; new ST not yet authored | P03 test-state transitions/updates and four-Pet isolation |
| Medium | §9/R13 | Existing player interface cannot guarantee Pet dispatch, cancellation, reservation | IInteractable::Interact arguments/void return | P07 minimal contract in Test Double/test Actor |
| Medium | P00/P08/P09 | Functional Test enablement/discovery, Cleanup/Cook isolation not proven | Installed modules and connection only | P00 tools/discovery; P08 isolation/cleanup failure; P09 Shipping/Cook |

Approved gameplay follows guide D01–D08. Unresolved values: key bindings, candidate/retry budgets, test environment configuration. Determine from P00 baseline and measurements in responsible phases.
