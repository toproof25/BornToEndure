# Q03 — Summaries, discovery and baselines

## Objective and limits

Make unattended and developer-initiated results discoverable and comparable without dashboard state, recursive log reads or duplicate C++ reports.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q02 output](Q02_Execution.md), Validation schemas and Saved/Automation/P06/index.json as a historical schema sample. Requires uniquely identified original reports/logs and expected selections.

## Change targets

Extend Scripts/QA/RunTests.ps1 with finalization, import and compact metadata discovery; create Scripts/QA/CompareResults.ps1 for compatibility, classification and explicitly approved promotion. Keep Scripts/QA/ExpectedTests.json for required identities. Edit Docs/AgentInstructions/Testing.md (current invocation first, freshness/eligibility/retry order), Reporting.md in the same folder (return run IDs, missing evidence and manual checks); Docs/Reference/TestingAndDebugging.md owns schemas, paths and operator procedure. AGENTS.md permission from Q02 applies only to generated evidence.

Implement Validation metadata, summary, lookup and retention contracts. Capture Running before launching; on process death preserve partial report and orphaned metadata. Reader checks process/terminal evidence before treating an orphan as incomplete. Enrich sidecars only; do not reconstruct a missing index.json. Reconcile fullTestPath with original start/end events and required per-scenario prerequisites and cleanup. Derive first failure before rerun, preserve both attempts. An approved baseline is immutable and distinct from diagnostic comparison to a failed historical run.

## Acceptance and verification TODO

- [ ] Use authorized fixture copies outside original report paths to test pass, warning-only required skip, native failure, failed cleanup, crash before export, truncated JSON, zero/duplicate/missing/unexpected leaves, nonzero exit and count mismatch. Verify missing data is null.
- [ ] Compare compatible changed source, dirty build, new/missing ID, persistent/different failure, fixed and non-comparable environment. Reject promotion after partial/failure/unknown and require explicit approval on valid promotion.
- [ ] With multiple runs including newer unrelated and incomplete attempts, resolve current/relevant historical run and baseline using metadata alone. Verify script envelope paths exist or carry a reason. Test UI import and rerun linkage.

**Manual / coordinated:** Inspect one real native UI failure event and identify the same original error from Summary without reading an entire log; confirm default Editor session lacking export remains explicitly limited.

## Output contracts

Stable evidence envelope and comparison contract; validated negative cases; reports from CLI and exported UI resolve to original events. Q04 uses these to assess parity.

## Review and rollback

R2 before parity: independent review of false-pass prevention, compatibility, orphaned runs and baseline promotion. Sidecars can be regenerated from preserved inputs. Never roll back by rewriting original logs/reports or changing the approved baseline pointer without authorization.

## Progress record

Planned. Implementation approval, execution evidence and review pending. On handoff record revision, changed targets, run IDs, failed or missing checks, reviewer decision and next owner here and in [the index](INDEX.md).
