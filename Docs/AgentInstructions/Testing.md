# Risk-based testing and review

## B — Ordinary implementation

Follow the approved scope. Reuse valid analysis and evidence. Do not rewrite or reapprove settled plans, create a separate Change Plan, repeat project-wide analysis, run broad independent reviews or full regression, exhaust hypothetical cases, repeat benchmarks, run unrelated Cook/Shipping checks or duplicate reports. Avoid unrelated refactoring, speculative optimization, new infrastructure and fixed time or token ratios.

Cover changed behavior and direct dependencies. Batch compatible changes and selectors around one coordinated UE 5.8 incremental build. Reuse matching build evidence. Stop dependent launches on a shared preflight failure. Resolve it once without forcing relinks or changing Unity or UBT Makefiles. Rerun affected checks first and advance when criteria pass. Limit early review and holds to concrete risks and affected consumers.

## C — Focused validation

Derive expectations from approved requirements and contracts, never from current output. Never weaken requirements or assertions to get green results. Test-after is fine for routine work. Define expected failures or invariants up front where relevant for defects, critical math, lifetime, shared interfaces and data integrity.

Reuse sufficient tests. Fill gaps at the lowest reliable layer. Use Automation for math, rules, state, data, combat contracts and regressions, including isolated worlds for object interactions. Use named Functional Tests for representative Actors, AI, StateTree, movement, collision, creation, destruction, reuse, runtime assets and system interactions when a real world is needed. One sufficient layer is enough. Preserve required PIE, input, rendered and attended checks.

### Mandatory early checks

For each applicable risk run the smallest reliable check before dependent use. Combine checks where one covers multiple risks.

| Trigger | Example observable |
|---|---|
| UObject or Actor ownership and lifetime | Release during pending work leaves no stale reference or write |
| Pool release and reuse | Old generation cannot affect a new life |
| Delegate or callback reentrancy | Reentry cannot repeat mutation or leave a binding |
| Damage, HP, death and reward ordering | Committed state before callbacks, payment once, reuse last |
| Duplicate processing or data integrity | Replay and partial failure preserve totals |
| Multi-system interface | Producer and affected consumers agree on identity and result |
| Asset compatibility or migration | Old defaults load, changed references survive typed cold readback |
| Runner verdict reliability | Known failure, missing result and failed cleanup cannot pass |
| Hard or costly reversal | Protected preimage, scoped dry run or recovery proof before mutation |

For setup-only complex levels use approved structural, persistence and readback checks. No dedicated PIE scenario solely for setup unless requested and approved. For BP/DA/DT changes verify relevant values, types, rows, references, bindings, compile and save. Keep gameplay tests and pending visual/manual checks separate.

## Native execution and evidence

- Follow the [native procedure](../Reference/TestingAndDebugging.md#reviewing-a-native-run). Prefer `Scripts/QA/RunTests.ps1` with allowlisted `-Tests`, a narrow `-Group` or suitable existing `-Profile`. Quick, Feature, Functional, Regression and Full are runner names. Check actual membership. Do not create tiers or run equivalent sets twice.
- Verify registration against `Config/DefaultEngine.ini`, `Scripts/QA/ExpectedTests.json` and discovery. Separate incompatible environments. Use coordinated native UI or supported MCP per [Editor rules](EditorAutomation.md) if needed. Verify live schemas and readiness. Never retry unreliable reflection blindly or substitute Editor World for PIE.
- Exclude asset writers such as `SetupAssets` from routine selection. Require explicit approval, separate invocation and map/source-control checks. Only promote compatible complete baselines with explicit approval.
- Assess the current CLI result from the [native procedure](../Reference/TestingAndDebugging.md#reviewing-a-native-run). Open detailed evidence only for failures, ambiguity or explicit proof. Preserve warnings, immutable attempts and `-RetryOf` linkage.
- Never pass zero tests, discovery alone, stale or reused output, incomplete or abnormal termination, timeout, worker loss, missing required exports, blocked/skipped prerequisites, failed assertions or unknown/failed required cleanup. Keep blocked, failed and unrun distinct. Raw log excerpts require failure or ambiguity unresolved by JSON and the separate approval in the native procedure.
- When QA changes, check affected contracts, exact selection and execution identity, cancellation, diagnostics, rerun, retention and cleanup as applicable. Use stable IDs and bounded stage diagnostics. Mock or compile success proves no runtime behavior.

## D — Integration and review

At an independently functional feature group or major system, review the actual diff, ownership, architecture, UObject lifetime, threading, transitions, performance risks, cross-system contracts, maintainability and missing critical tests. Run relevant regressions and verify actual gameplay. Resolve defects and recheck affected behavior. Preserve explicit independent integration acceptance where agreed. Use a separate review session or explicitly authorized reviewer. Record unavailable required evidence as open.

Legacy R0 means self-check. R1 is conditional on concrete risk such as repeated failures or uncertain contracts. R2 is a targeted review of a critical shared boundary before downstream dependence when warranted. R3 is integrated review. Historical verdicts stand. No automatic phase reviews or retroactive verdicts.

## E — Stabilization

At system completion, major milestones or release preparation, select full regression, performance and scalability, high density, long-duration runs, comprehensive memory and lifetime checks, Cook, Shipping and packaged gameplay according to milestone risks and approved criteria. Reuse matching evidence. Close only when required checks pass.
