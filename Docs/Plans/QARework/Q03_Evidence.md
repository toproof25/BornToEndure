# Q03 — Summaries, discovery and baselines

## Objective and limits

Make unattended and developer-initiated results discoverable and comparable without dashboard state, recursive log reads or duplicate C++ reports.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q02 output](Q02_Execution.md), Validation schemas and Saved/Automation/P06/index.json as a historical schema sample. Requires uniquely identified original reports/logs and expected selections.

## Change targets

Extend Scripts/QA/RunTests.ps1 with finalization, import and compact metadata discovery; create Scripts/QA/CompareResults.ps1 for compatibility, classification and explicitly approved promotion. Keep Scripts/QA/ExpectedTests.json for required identities. Edit Docs/AgentInstructions/Testing.md (current invocation first, freshness/eligibility/retry order), Reporting.md in the same folder (return run IDs, missing evidence and manual checks); Docs/Reference/TestingAndDebugging.md owns schemas, paths and operator procedure. AGENTS.md permission from Q02 applies only to generated evidence.

Implement Validation metadata, summary, lookup and retention contracts. Capture Running before launching; on process death preserve partial report and orphaned metadata. Reader checks process/terminal evidence before treating an orphan as incomplete. Enrich sidecars only; do not reconstruct a missing index.json. Reconcile fullTestPath with original start/end events and required per-scenario prerequisites and cleanup. Derive first failure before rerun, preserve both attempts. An approved baseline is immutable and distinct from diagnostic comparison to a failed historical run.

## Acceptance and verification TODO

- [x] Use authorized fixture copies outside original report paths to test pass, warning-only required skip, native failure, failed cleanup, crash before export, truncated JSON, zero/duplicate/missing/unexpected leaves, nonzero exit and count mismatch. Verify missing data is null.
- [x] Compare compatible changed source, dirty build, new/missing ID, persistent/different failure, fixed and non-comparable environment. Reject promotion after partial/failure/unknown and require explicit approval on valid promotion.
- [x] With multiple runs including newer unrelated and incomplete attempts, resolve current/relevant historical run and baseline using metadata alone. Verify script envelope paths exist or carry a reason. Test UI import and rerun linkage.

**Manual / coordinated:** Verified on real preserved UE 5.8.4 outputs without modifying raw logs: `20261207T150803204Z-Full-b63218e3-AutomationLogic/Summary.json` (`BornToEndure.Pet.P07.FireBurningMigration`: `Expected '화상 틱당 5 피해 한 번' to be 9.000000, but it was 100.000000 and outside tolerance 0.000100.`) matches `Saved/Logs/BornToEndure.log` L21603 (`Test Run 9` UI) and `Execution.log` L7225; importing `Saved/Logs/BornToEndure.log` without `-ReportExportPath` into an isolated `Saved/QA/SelfTests/RealUILimitedProbe/RealDefaultEditorNoExport` run confirmed `status=incomplete`, `uiLimited=true`, `reportPath=null`, and explicit `missingArtifactReasons.reportPath`. Independent **R2 review** remains pending before Q04.

## Output contracts

Stable evidence envelope and comparison contract; validated negative cases; reports from CLI and exported UI resolve to original events. Q04 uses these to assess parity.

## Review and rollback

R2 before parity: independent review of false-pass prevention, compatibility, orphaned runs and baseline promotion. Sidecars can be regenerated from preserved inputs. Never roll back by rewriting original logs/reports or changing the approved baseline pointer without authorization.

## Progress record

2026-12-08 KST · `feat/pet-ai-system` (implementation and verification complete; **R2 review pending**).

- **Changed targets:** `Scripts/QA/RunTests.ps1` (Q02 R2 `Import` `profiles.Feature.presets` fix, UI-limited `Import` without `-ReportExportPath`, `-Mode Finalize` sidecar enrichment and PID-checked orphan handling without synthesizing missing `index.json`, `-Mode Discover` 1-depth metadata resolution, `RunMetadata v1` `runnerProcess`/`compatibilityKey`/`git.trackedChangesDigest`/`fixtureContractSha256`/`missingArtifactReasons`/`parentRunId=$null`, `Summary v1` native total mismatch, `RequiredActorLabels`/skip `blocked` classification, log start/complete reconciliation, `null` unknowable counts, `-RetryOf` `firstFailure` linkage), `Scripts/QA/CompareResults.ps1` (`Compare`/`Promote`/`ResolveBaseline`, compatibility vector & `mismatchedKeys`, per-leaf classification including `persistentFailure`/`differentFailure`/`cleanupDefect`/`incompleteUnconfirmed`, mutex-serialized immutable `Saved/QA/Baselines/<compatibility-key>/<promotion-id>/` snapshots and atomic `approved-current.json`), `Scripts/QA/TestRunTests.ps1` (expanded to 32 deterministic Q02+Q03 cases), `Docs/AgentInstructions/Testing.md`, `Docs/AgentInstructions/Reporting.md`, `Docs/Reference/TestingAndDebugging.md`, `Docs/Plans/QARework/Q02_Execution.md` (Q02 R2 wording alignment), `Docs/Plans/QARework/Q03_Evidence.md`, `Docs/Plans/QARework/INDEX.md`.
- **Self-test harness (`Scripts/QA/TestRunTests.ps1`):** **32/32 passed** (`Saved/QA/SelfTests/20261207T160940181Z-6dfc8e`) covering all 12 Q02 cases plus nonzero exit with clean tests, `Import` `Feature.presets.Combat` (`-Group` & `-Profile Feature -FeaturePreset Combat`), UI-limited `Import` lacking `-ReportExportPath`, warning-only required fixture skip (`PetAI_P04Fixture_IslandB` -> `blocked=1`), `Cleanup=Failed` rejection, orphan dead-PID crash without `index.json` synthesis, live-PID orphan refusal, truncated JSON, zero leaves, duplicate/missing/extra leaves, native total mismatch, `-Mode Discover` 1-depth resolution (`resolvedCurrent`/`resolvedRelevantHistorical`/`resolvedLatestAttempt`/`resolvedFirstFailure`/`resolvedBaseline`), changed-source/dirty comparison, `persistentFailure`/`differentFailure`/`regression`/`new`/`missing`/`notRun`/`fixed`, incomplete run promotion/fixed block, non-comparable `mismatchedKeys`, invalid/unapproved promotion rejection, and immutable multi-promotion + `ResolveBaseline` SHA-256 verification.
- **Read-only real-evidence checks (`Saved/QA/Runs/` & `Saved/Logs/BornToEndure.log`):**
  - `RunTests.ps1 -Mode Discover -Profile Quick -IncludeIncomplete` (exit `0`, `totalScanned=14`, `matchedCount=1`, `20261207T150506152Z-Quick-425c262a`, `isStale=false`), `-Profile Functional -IncludeIncomplete` (exit `0`, `matchedCount=6`), and unfiltered `-IncludeIncomplete` (exit `0`, `matchedCount=14`).
  - `CompareResults.ps1 -Action Compare`: `20261207T151225971Z-Functional-c96986ef` (`NormalRHI`) vs `20261207T151018611Z-Functional-d682bddd` (`NullRHI`) -> `nonComparable` (`mismatchedKeys=["environment.rhi"]`).
  - `CompareResults.ps1 -Action Compare` on `20261207T151225971Z-Functional-c96986ef` vs self -> `stable` (`24/24`, exit `0`); on `20261207T150803204Z-Full-b63218e3-AutomationLogic` vs self -> `failed` (`diagnosticComparisonToFailedBaseline=true`, `stable=65`, `persistentFailure=2`).
  - UI-limited check (`RealDefaultEditorNoExport`): `RunTests.ps1 -Mode Import -Tests BornToEndure.Pet.P07.FireBurningMigration -ImportLogPath Saved/Logs/BornToEndure.log` -> `status=incomplete`, `uiLimited=true`, `reportPath=null` (exit `1`), and `Summary.json` error matched `Saved/Logs/BornToEndure.log` L21603 & `Execution.log` L7225.
- **Remaining gate:** Independent **R2 review** before Q04 parity.
