# Q04 — Prove parity before retirement

## Objective and limits

Use every working L_PetCommands scenario as a parity requirement. Verify that the proposed native routes preserve its assertions and operational diagnostics on the same build. This phase authorizes no deletion and no policy switch.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q03 output](Q03_Evidence.md), Q00 coverage ledger, P08 T08c–h and P09 final acceptance. Requires accepted evidence tooling, final Pet revision and working legacy UI.

## Change targets

Edit Scripts/QA/ExpectedTests.json with reviewed old-to-new IDs, eligibility and assertion revision; record comparisons and discrepancies here and in Docs/Reference/TestingAndDebugging.md. Keep Source/BornToEndurePetAITests/QA, module adapter, runner, raw actors, wrappers and existing instructions. Preserve historical results in Docs/Plans/PetAIRework/.

Use one worker/world at a time and fresh fixture states. Compare each native actor to its wrapper and dashboard on scenario data and individual checks, not just totals. T03b compares raw and dashboard. Preserve legacy-specific test evidence until Q05. Explicitly map scenario selection, purpose, prerequisite/checklist, stage/live details, expected/actual, result lookup, individual, sequential, retry, abort, reset and retention to native selector, events/log, fixture lifecycle or manual gameplay inspection. Never substitute manual UI input for an assertion. Distinguish historic display-only checks from retained execution guarantees.

## Acceptance and verification TODO

- [ ] All manifest-required cases reached intended assertions and cleaned up. Compare individual, batch and repeat in normal RHI; compare qualified CLI children including NullRHI. Record raw ID, alias, attempt, original evidence and discrepancies per case.
- [ ] Observe prerequisite rejection, assertion fail, timeout, cancellation, stale result and cleanup failure. Verify reason/identity, no unsafe continuation, no duplicate start; preserve first failed evidence. Failures intentionally induced in controlled negative checks have explicit expected outcomes and separate runs.
- [ ] Prove dashboard-independent scenario execution with input/render callbacks unused; verify no test relies on a panel command. List pending dashboard-only assertions and their replacement before deletion.

**Manual / coordinated:** In PetTest confirm T08e/f/h behavior (safe routing, batch, abort and unsafe cleanup), T08c/g input isolation and HUD, T08d fixture reuse. Record how each user action transfers to the native window or manual tools. Compare ability to find stage/expected/actual/logs. Require explicit approval for the change of access surface.

## Output contracts

Reviewed parity ledger: all original behaviors accounted for, no unresolved required case, separate manual-debug inventory, exact retirement/relocation targets, review decision and cutover authorization request.

## Review and rollback

R3 integrated review before Q05, including failure reproduction and user-visible changes. Green test totals alone cannot clear this gate. Retain legacy infrastructure and current policy until parity and replacement obligations are approved. Fix only the failing phase under appropriate authority.

## Progress record

Planned. Implementation approval, execution evidence and review pending. On handoff record revision, changed targets, run IDs, failed or missing checks, reviewer decision and next owner here and in [the index](INDEX.md).
