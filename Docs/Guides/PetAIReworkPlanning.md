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
- Only the creation of analysis and planning documents is permitted during this task.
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

The following requirements define the target behavior that Pet AI must provide after the rework.

### R01. Pet Selection and Command Dispatch

- Manage up to four Pets in individual slots.
- Allow individual Pet selection using keyboard keys 1, 2, 3, and 4.
- Allow tactics, direct orders, and skill-use commands to be dispatched only to selected Pets.
- Allow all Pets to be selected and the same command to be dispatched to all of them.
- Use the same command-processing path for individual and group commands wherever possible.
- When some Pets cannot execute a group command, allow the remaining Pets to execute it normally.
- Make each Pet's command acceptance result and rejection reason observable.

### R02. Idle

- Enter the Idle state when there is no action to perform.
- Initially, remain at the current location.
- Allow Idle animations, autonomous behaviors, and interactions with the player to be added in the future.
- Design Idle extensions so that they do not require modifications to existing movement, combat, or command-processing logic.

### R03. Returning

- Return when leaving the activity boundary defined by the current tactic or when receiving a direct return order.
- Do not initiate new attacks, automatic skills, or other autonomous behaviors while returning.
- Once the return is complete, reevaluate behavior according to the current tactic and valid commands.
- If a skill is already being cast, return after the cast completes normally.
- Handle forced interruption conditions such as Downed separately.

### R04. Normal Combat

- While autonomous combat is permitted, search for valid enemies within the detection range.
- If a valid attack target is outside attack range, move to an appropriate attack position.
- When attack conditions are satisfied, attack through the existing Combat system.
- Handle target death, Destroy, unreachable targets, and targets that cannot be attacked.
- Do not unnecessarily switch existing attack targets merely because a new enemy has been detected.
- Account for tactic-specific activity boundaries when selecting attack positions.

### R05. Active Skill

- By default, use active skills automatically when cooldowns and usage conditions are satisfied.
- Allow automatic skill usage to be enabled or disabled individually for each Pet.
- Even when automatic usage is disabled, allow skills to be used through explicit player orders.
- Allow manual skill-use commands to be dispatched to individual Pets or all Pets.
- Do not interrupt an already-started skill because of ordinary tactic changes or direct orders.
- Preserve commands received during casting in a valid form and process them after casting completes.
- Safely terminate casting in exceptional circumstances such as Downed, removal, or forced termination.
- Clear the casting state and associated action restrictions across normal completion, abnormal termination, and cancellation paths.

### R06. Downed

- Enter the Downed state when Pet HP reaches zero or below.
- Interrupt ongoing movement, attacks, skills, and interactions.
- Do not execute new tactics, direct orders, or skill-use commands.
- Safely clear previous attack targets and pending commands.
- If an existing Pet recovery or revival system exists, consider integration with that system.
- Do not arbitrarily introduce a new revival system into the current requirements.

### R07. Stop

Stop disables autonomous combat while preserving the existing tactic.

- Stop automatic enemy detection, pursuit, and normal attacks.
- Stop automatic skills and other autonomous combat behaviors.
- Under Follow, preserve player tracking and boundary-based returning.
- Under Free, remain idle at the current location.
- Clearly define the combination with Guard and its priority relative to direct orders as separate design rules.
- If a skill is already being cast, apply ordinary Stop commands after the cast completes.

Compare implementing Stop as an independent tactic versus implementing it as a combat permission policy, prioritizing the latter for consideration.

### R08. Free

- Act independently of the player's position and distance.
- Search for, pursue, and attack valid enemies within detection range.
- Transition to Idle when no attack target exists.
- Do not automatically return to the player even when far away.
- Allow future additions such as item collection, map mechanisms, and autonomous interactions.

### R09. Follow

- This is the default tactic.
- Use the player as the activity anchor.
- Return when the distance from the player exceeds the permitted range.
- Do not initiate new combat behaviors while returning.
- If a skill is being cast, return after casting completes.
- Within the activity range, search for enemies, approach appropriate attack positions, and attack.
- Prevent the Pet from unnecessarily leaving its permitted activity range during normal autonomous combat.
- Transition to Idle when no attack target exists.
- Account for multiple Pets crowding the same return location.

### R10. Guard

- Use a player-designated world position as the activity anchor.
- Search for, pursue, and attack enemies within the permitted range of the designated position.
- When leaving the boundary, return to within the activity range of the designated position.
- Do not automatically return to the player even when far away.
- Consider Guard Marker creation, updates, removal, and valid position checks.
- Prioritize evaluating shared activity anchor and returning logic that can also be used by Follow.

### R11. Focus

- Prioritize attacking a target explicitly designated by the player.
- Prioritize the Focus target over existing automatic attack targets.
- If outside attack range, approach a position from which the target can be attacked.
- If a skill is being cast, execute Focus after casting completes.
- Handle Focus target death, Destroy, inability to attack, and path access failure.

Tactic-specific requirements:

- Follow: Preserve the base tactic while prioritizing the Focus target. Resume Follow after processing the target is complete.
- Free: Preserve the base tactic while prioritizing the Focus target. Resume Free after processing the target is complete.
- Guard: Preserve Guard if the target can be attacked from within the Guard range.
- Guard: If the target cannot be attacked from within the Guard range, change the tactic to Follow and execute Focus.
- If Guard changes to Follow, retain Follow after Focus completes.

Do not determine whether an attack is possible within the Guard range solely from the enemy's position. Consider actual valid attack positions, attack range, paths, and line of sight when necessary.

Propose a resolution to conflicts between the Follow boundary and Focus commands according to the command arbitration rules below.

### R12. Reset and Recall

- When resetting the tactic, change it to the default tactic, Follow.
- Consider Recall as a temporary direct order that forces the current Pet to return to within the player's range.
- Do not confuse the roles of Reset and Recall.
- Clearly define whether existing Focus, Guard Marker, Stop, automatic skill settings, and pending commands should each be retained or reset.

## 6. Future Extension Requirements

The following features are not part of the current full implementation scope. However, design extension points so that they can be added later without reworking the entire existing AI system again.

### F01. Mounted

- Only certain Pets can be used as mounts.
- Transfer movement control to the player when mounted.
- Disable autonomous movement associated with Follow, Free, and Guard while mounted.
- Allow attacks against enemies within attack range while mounted.
- Allow Focus target designation while mounted.
- Prevent AI path-following movement from conflicting with player movement input.
- Consider how Possession changes affect the AIController and the AI execution lifetime.
- Consider control transitions during dismounting and Downed situations.

### F02. Map Mechanism

- Normal Enemies can be selected as automatic attack targets.
- Do not select specific map Actors or mechanism devices as automatic attack targets.
- Allow attacks against these targets only when an explicit Focus order is received.
- Avoid excessive coupling between attack target types and a specific Enemy class.
- Prioritize reuse if a common target Interface or damage-handling contract already exists in the project.
- Distinguish attacks from general interactions.

### F03. EQS and Tactical Decision-Making

Establish the following extension points in consideration of introducing EQS:

- Appropriate attack positions for melee and ranged Pets
- Obstacles and attack line of sight
- Reachable positions
- Follow and Guard activity boundaries
- Position overlap with other Pets
- Hazard avoidance
- Optimal positions for support and area-of-effect Pets

Avoid unnecessary EQS execution in the initial implementation. Propose an adoption phase that considers actual functional benefits and execution costs.

## 7. Architectural Design Direction

The following are initial design hypotheses to validate, not a finalized class structure.

### 7.1 AI Execution Approach

Compare the following implementation approaches against the actual project:

- Retain and improve the existing Behavior Tree.
- Migrate to StateTree.
- Implement a C++ hierarchical state machine.
- Use a limited hybrid architecture if necessary.

Consider StateTree as the leading candidate, but do not adopt it unconditionally.

Comparison criteria:

- Command and tactic transitions
- Action protection during skill casting
- Forced termination on Downed
- Asynchronous movement and attack handling
- Reuse of existing code
- Scope of asset changes
- Debugging and automated testing
- EQS integration
- Future Mounted and Map Mechanism extensions
- Maintenance and runtime costs

Select the final recommended approach and document the rationale and disadvantages of the alternatives.

If the existing AI uses Behavior Tree, propose the safest approach among complete replacement, incremental migration, and partial reuse.

### 7.2 Separation of Data Responsibilities

Do not combine the following concepts into a single monolithic state Enum:

- Tactic: Follow, Free, Guard
- Life State: Alive, Downed
- Action State: Idle, Returning, Chasing, Attacking, Casting, Interacting
- Control Mode: Autonomous, Mounted
- Combat Permission: Enabled, Disabled
- Skill Policy: Automatic, Manual
- Direct Order: Focus, Recall, UseSkill

Clearly define the owning class, modification authority, lifetime, and access path for each piece of data.

Do not independently maintain duplicate representations of the same state across Components, AIControllers, Blackboards, StateTrees, and Gameplay Tags.

Establish a Single Source of Truth and use other representations as derived data when necessary.

If an existing class or Component already fulfills a responsibility appropriately, do not unconditionally introduce a new class.

### 7.3 Command Arbitration

Separate command receipt, validation, preservation, actual execution, and completion handling.

Include the following:

- Command data and Payload structure
- Validation for each command type
- Individual and group dispatch
- Results such as Accepted, Deferred, and Rejected
- Command deferral and replacement policies
- Command cancellation and completion conditions
- Protection against stale asynchronous callbacks
- Lifetime validation of command recipients and targets

Rather than storing every command in a FIFO Queue, prioritize evaluating an approach that distinguishes tactic settings from temporary action orders and preserves the player's latest intent.

### 7.4 Action Priorities and Conflict Rules

The current specification leaves some command priorities undefined.

Establish explicit rules and state transition conditions for the following conflicts:

- Downed during Casting
- Stop during Casting
- Focus during Casting
- Recall during Casting
- Tactic changes during Casting
- Multiple consecutive commands during Casting
- Manual skill use during Returning
- Focus during Returning
- Focus during Stop
- Manual skill use during Stop
- Combination of Stop and Guard
- Focus targets outside the Follow boundary
- Focus targets outside the Guard boundary
- Automatic skill use during Focus
- Manual skill use during Focus
- Focus target death or Destroy
- Failure to reach a Focus target
- Invalid Guard Marker
- Group commands while Downed
- Existing Focus, Stop, Guard Marker, and AutoSkill settings when Reset is issued
- Conflicts among movement, attacks, skills, and direct orders while mounted

Prioritize evaluating the following principles:

- Downed takes precedence over ordinary action protection.
- Already-started skills are not interrupted by ordinary commands.
- Control Mode determines movement authority.
- Stop is treated as a combat permission policy.
- Focus takes precedence over normal autonomous combat target selection.
- New autonomous combat actions are prohibited during forced returning.
- Consider allowing an explicit Focus during Follow to temporarily override normal Follow boundary restrictions.
- Arbitrate manual skill orders separately from normal combat actions, including Focus.

These rules are initial design hypotheses. Distinguish behaviors explicitly established by the user's specification from additional design policies, and separately document decisions requiring user confirmation.

Do not resolve every concept through a single linear priority list. Resolve conflicts by distinguishing life state, control authority, action restrictions, command priorities, and action selection.

### 7.5 Anchor-Based Activity Boundaries

Evaluate an activity anchor abstraction based on the common characteristics of Follow and Guard.

- Follow: Moving Player Actor
- Guard: Fixed world position
- Free: No activity anchor

Consider the following:

- Activity range
- Return initiation range
- Return completion range
- Prevention of repeated state transitions at boundaries
- Boundary restrictions on valid attack positions
- Changes to the anchor during movement
- NavMesh projection and unreachable positions
- Formation Offsets for multiple Pets

Do not hardcode initial values. Use appropriate existing data or configuration structures.

### 7.6 Enemy Detection and Target Selection

Analyze the current combat structure and expected enemy density to select an appropriate approach.

Approaches to compare:

- Collision Overlap Query
- Overlap Component
- AI Perception
- Existing Enemy Registry
- EQS
- Spatial partitioning-based detection, if necessary

Consider the following:

- Detection intervals and event-driven updates
- Enemy detection costs
- Retention of valid targets
- Target switching frequency
- Attack range checks
- Target death and Destroy
- Pathfinding failure
- Distinction between normal Enemies and explicit Focus-only targets
- Future target scoring or Utility-based evaluation

Account for the current scale of up to four Pets. Do not implement complex optimization systems in advance based on unmeasured performance problems.

### 7.7 Data-Driven Extensibility

Evaluate whether the following settings can be integrated into the existing Pet data system:

- Detection range
- Attack range
- Preferred attack distance
- Follow and Guard activity ranges
- Return initiation and completion ranges
- Target selection weights
- AI update intervals
- Whether EQS is enabled
- Whether the Pet is mountable
- Pet-specific behaviors

Do not duplicate values already managed by weapon or skill data.

Distinguish the common AI architecture from Pet-specific data variations.

### 7.8 Object Lifetime and Asynchronous Handling

Explicitly analyze the following:

- Pet Actor and AIController lifetimes
- Initialization and cleanup during Pet spawning and removal
- UObject references and ownership
- Appropriate use of TObjectPtr and TWeakObjectPtr
- Delegate registration and unregistration
- Timer registration and cleanup
- StateTree or Behavior Tree execution lifetime
- Asynchronous MoveTo, EQS, and skill callbacks
- Stale callbacks arriving after command or target changes
- Resource cleanup during Downed and EndPlay

Evaluate a structure that can identify whether a movement request or skill completion event belongs to a previous command.

## 8. Existing System Preservation and Migration Principles

Investigate existing Pet functionality and classify it into the following categories:

- Keep: Retain without modification.
- Modify: Modify the existing implementation.
- Move: Relocate a responsibility or implementation.
- Replace: Replace with the new architecture.
- Remove: Remove after replacement and reference cleanup.
- Add: Introduce a new implementation.

When changing existing functions, member variables, Delegates, Blueprints, or DataAssets, trace their callers and references.

Consider the following in particular:

- Blueprint compatibility when changing UPROPERTY and UFUNCTION declarations
- Existing serialized data when changing Enums and structs
- Asset references and class renaming
- Preservation of existing Pet Stat, Item, Weapon, and Skill functionality
- Preservation of existing UI and ImGui functionality
- Compatibility between existing and new tests
- Prevention of duplicate AI execution during migration
- Timing of legacy implementation removal
- Core Redirects or asset data migration when necessary

Design each phase to remain independently buildable and verifiable wherever possible.

If the old and new architectures must coexist during intermediate phases, document their integration approach, usage paths, removal timing, and rules for preventing duplicate execution.

## 9. Automated Testing and Validation Plan

Investigate the existing PetTest Level and ImGui-based testing architecture and reuse them wherever possible.

Do not make test logic dependent on ImGui itself. Where possible, design common test logic that can be reused by Automation Tests, Functional Tests, and ImGui.

### Automation Test

Prioritize validating logic with low dependency on world execution, including:

- Command validity
- Individual and group command dispatch
- Tactic changes
- Command conflicts and priorities
- Command deferral and replacement
- Command rejection while Downed
- Target validity
- Anchor boundaries and returning conditions
- Target selection evaluation
- Configuration data validity

### Functional Test

Validate the following behaviors in an actual world:

- Pet spawning and initialization
- Follow movement and returning
- Independent activity under Free
- Guard boundary maintenance
- Stop application
- Enemy detection and attacks
- Tactic-specific Focus behavior
- Recall
- Automatic skill use
- Manual skill use
- Command changes during casting
- Downed during casting
- Attack target death and Destroy
- Movement failure and recovery
- Concurrent behavior of multiple Pets

### ImGui

Develop an extension plan that makes the following information observable and allows the necessary tests to be executed in the existing PetTest environment:

- Selected Pet
- Life State
- Tactic
- Action State
- Control Mode
- Combat Permission
- AutoSkill setting
- Current Target
- Focus Target
- Anchor position and distance
- Attack and detection ranges
- Movement request status
- Skill casting status
- Active direct order
- Pending commands
- Latest command-processing result
- State transition and command history
- Execution results for each test scenario

Each automated test must initialize its required environment before starting and clean up resources after completion.

Do not rely excessively on fixed Sleep durations for asynchronous movement, skills, or AI transitions. Use completion events, condition checks, and explicit Timeouts.

Include implementation and validation in each phase rather than postponing all tests until the final phase.

## 10. Analysis and Planning Procedure

### A. Current Architecture Analysis

Analyze the following flows in the current implementation using actual code evidence:

- Pet spawning → initialization → AI execution
- Player input → Pet selection → command dispatch
- Enemy detection → target selection → movement → attack
- Skill use → casting → completion
- Damage received → HP changes → Downed
- Pet removal → asynchronous task and reference cleanup

Identify the actual file paths, classes, functions, and data owners involved in each flow.

Where possible, cite function names and relevant code locations as evidence.

### B. Gap Analysis

Evaluate the current implementation against R01–R12 and F01–F03 using the following statuses:

- Implemented
- Partially Implemented
- Missing
- Conflicting
- Unverified

Clearly identify where the current implementation differs from the target specification.

### C. Target Architecture

Compare the existing architecture with the target architecture.

Include the following:

- Recommended AI execution approach and selection rationale
- Responsibilities of each class
- Dependencies between Components
- Data ownership
- Command dispatch flow
- Action decision flow
- State transition structure
- Action restrictions and command arbitration
- Asynchronous task lifetimes
- Separation of responsibilities between C++ and editor assets
- Future extension points

Use Mermaid diagrams or clear text-based architecture diagrams when necessary.

### D. Migration Plan

Divide the entire task into independent implementation phases P00–PN, ordered by dependencies.

Do not predetermine the number of phases.

Each phase should be independently implementable, buildable, and verifiable wherever possible.

Minimize disruption to existing functionality and divide high-risk changes into smaller phases.

### E. Validation Plan

Document the requirements, test cases, validation methods, expected failure cases, and acceptance criteria for each phase.

Investigate build and test commands that can be executed in the current environment.

Do not record tests that have not been executed or commands that have not been verified as successful.

## 11. Deliverables

Prioritize the repository's existing planning document conventions and paths.

If no separate convention exists, create the following document:

`Docs/Plans/PetAIRework.md`

Avoid unnecessarily splitting planning documents. Clearly separate the overall design and phased execution plan within a single document.

Use the following document structure.

### Part I. Overall Architecture Plan

1. Executive Summary
2. Repository and Environment Baseline
3. Current Implementation Analysis
4. Requirement Gap Matrix
5. Architecture Alternatives
6. Selected Target Architecture
7. Data Ownership and Dependencies
8. Command and State Transition Rules
9. Migration and Compatibility Strategy
10. Performance Strategy
11. Future Extension Points
12. Risks and Open Decisions

### Part II. Phase-by-Phase Implementation Plan

Document each development phase using the following format.

#### PXX — Phase Name

**Status:** PLANNED

**Objective**

The problem to resolve and the implementation objective for this phase.

**Requirements**

Requirement IDs satisfied by this phase.

**Prerequisites**

Preceding phases and required implementation states.

**Current Implementation**

Current code and asset states and supporting evidence.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
|---|---|---|---|---|

Use one of Keep, Add, Modify, Move, Replace, or Remove for Action.

Use verified paths for existing files and assets. Explicitly mark new files and assets as Proposed.

**Implementation Details**

- Classes, functions, member variables, and Delegates to change
- Data structures and ownership
- Main algorithms and state transitions
- Call order and data flow
- Object lifetime and asynchronous task handling
- Failure cases and exceptions
- Integration with existing functionality
- Required Blueprint and editor settings

Do not write the complete implementation code. Provide sufficient detail so that subsequent implementers do not need to infer the intended meaning.

**Editor and Asset Tasks**

Specify the following when necessary:

- Asset paths
- Modification targets and parent classes
- StateTree or Behavior Tree hierarchy
- Tasks and Conditions
- Transitions and events
- Data bindings
- Actual required configuration values
- Tasks verified as supported by ue-mcp
- Items requiring manual work or alternative approaches

Mark exact APIs and setting names as Unverified if they cannot be confirmed.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|

**Acceptance Criteria**

Completion conditions that are measurable or verifiable through actual execution.

**Build and Validation**

Builds, automated tests, asset validation, and any necessary manual verification to perform.

**Compatibility and Risks**

Impact on existing functionality and major failure risks.

**Rollback Boundary**

The affected scope and data if changes from this phase must be rolled back.

**Non-Goals**

Features not to be implemented during this phase.

**Progress Record**

- Implementation status
- Changed files and assets
- Validation evidence
- Outstanding issues
- Decisions made
- Next phase readiness

When creating the initial plan, record implementation and test results as NOT RUN.

### Part III. Integration and Traceability

- Mapping between all requirements and implementation phases
- Mapping between all requirements and tests
- Phase dependencies
- Final integration tests
- List of legacy structures to remove
- Final acceptance criteria
- Future extension items

## 12. Final Plan Quality Criteria

The plan must satisfy the following conditions:

- It must be grounded in actual code and assets.
- Every core requirement must map to a specific implementation phase and test.
- The scope and acceptance criteria of each phase must be clear.
- Existing functionality preservation and migration approaches must be concrete.
- An implementer must be able to start a phase without reanalyzing the entire project from the beginning.
- The dependency order between asset changes and C++ changes must be explicit.
- Command conflicts and state transitions must not contain undefined behavior.
- Current feature requirements must be distinguished from architectural provisions for future extensions.
- Unnecessary additions of classes, Components, Enums, Tags, and frameworks must be minimized.
- A successful build alone must not be treated as proof of feature completion.
- Unverified APIs, assets, and test results must not be recorded as facts.

Do not conceal unresolved conflicts between requirements and the design. Record them as Open Decisions with recommended resolutions.

## 13. Final Response

After completing the planning document, report the following concisely:

1. Path of the generated document
2. Core problems in the current Pet AI implementation
3. Recommended target architecture and selection rationale
4. All implementation phases and their objectives
5. Major modification, addition, and removal targets
6. Design decisions requiring user confirmation
7. ue-mcp and engine verification limitations
8. First implementable phase

Do not modify existing C++ code, editor assets, or project settings.

Terminate after completing and reporting the planning document. Do not automatically proceed to the implementation phase.
