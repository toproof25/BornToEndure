# Validation and evidence

[Plan index](INDEX.md) · [Coverage matrix](IntegrationAndTraceability.md) · [Native run procedure](../../Reference/TestingAndDebugging.md#reviewing-a-native-run)

Use [phase records](INDEX.md#phase-map) for outcomes. The table below governs timing across designs, master register and execution records. Dated attempts and completed reviews are historical.

## Commands and evidence key

Run from the repository in PowerShell after approval. Run the definitions once per shell, then the commands named by each phase. Close the coordinated Editor before UBT or unattended QA. Use a fresh Editor after UHT changes. Functions stop on nonzero exit. Also check the structured verdict. Newly proposed IDs become runnable after registration, live discovery and reconciliation.

```powershell
$engine = 'D:/EpicGames/UE_5.8/Engine'
$projectFile = (Resolve-Path './BornToEndure.uproject').Path
function Invoke-BteEnemyBuild([string]$Target, [string]$Configuration = 'Development') {
    & "$engine/Build/BatchFiles/Build.bat" $Target Win64 $Configuration "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE
    if ($LASTEXITCODE -ne 0) { throw "Build failed for $Target $Configuration" }
}
function Invoke-BteEnemyQA {
    & ./Scripts/QA/RunTests.ps1 @args
    if ($LASTEXITCODE -ne 0) { throw 'Check current QA summary and affected leaves' }
}
```

## Baseline and selection

The P01–P04 selectors and the P05 Density leaf are registered and have native discovery evidence. Build with `Invoke-BteEnemyBuild BornToEndureEditor`. Use `Invoke-BteEnemyQA -Group BTEFeatureCombat` only when that whole group is affected. For a single leaf use `Invoke-BteEnemyQA -Tests BornToEndure.Combat.Receiver` with the appropriate exact ID. The separate `BTEEnemyDensity` group is outside Regression and Full. See the [density procedure](../../Reference/TestingAndDebugging.md#enemy-density-scenario) for the CLI and rendered entry points.

| First phase | Proposed selectors | Lowest reliable layer |
|---|---|---|
| P01 | `BornToEndure.Combat.Receiver`, `BornToEndure.Combat.Periodic` | Value math, isolated world and timers |
| P02 | `BornToEndure.Combat.DerivedLimits`, `BornToEndure.Combat.Extension` | Deterministic graph and isolated actor double |
| P03 | `BornToEndure.Enemy.WavePolicy`, `BornToEndure.Enemy.Lifecycle`, `BornToEndure.Enemy.Settlement` | Seeded policy, isolated world, delegates and pool |
| P04 | `BornToEndure.Enemy.Content` and [four named actors](P04_AssetMigration.md#test-world) | Typed saved packages and native PIE |
| P05 | `BornToEndure.Enemy.Density` | Separate measured scenario, paired rendered run and Insights |

Add exact Automation IDs to compatible groups in `Config/DefaultEngine.ini` and the manifest together. Include ordinary logic and saved functional tests in their respective aggregate children. Select the density scenario separately with its own compatible environment and deadline. Confirm the CLI can resolve the selected ID through its registered group. Keep mutation-only setup outside all routine profiles. Do not reduce existing coverage to meet an expected count.

## Evidence and failure classification

Use [one progress entry](IntegrationAndTraceability.md#handoff-fields) and follow the native procedure above. `Scripts/QA/RunTests.ps1:1154,1336–1420` has a Pet-specific terminal parser and structured event fallback. Have the enemy actor emit native result events with TestId, fresh attempt, world, actor, scenario, Outcome, Assertions and Cleanup. Prove missing/failed cleanup cannot pass. Preserve native Stop/rerun behavior, no automated ImGui registration. No raw log inspection implied.

| Evidence | Pass condition | Insufficient evidence |
|---|---|---|
| Static and build | Intended diff, current UHT/UBT outputs, expected modules and exit status | Source inspection without compilation |
| Native Automation | Exact requested set, completed leaves, relevant assertions and cleanup | Discovery, a queued request, empty set, skipped required fixture or stale export |
| Editor | Typed values, successful compile where applicable, scoped save and cold readback | Property exposed, write response alone or dirty in-memory data |
| Functional | Matching saved actor and attempt in an actual test PIE world with successful teardown | Editor-world fallback, actor label alone or canceled attempt |
| Attended | Gameplay recording and audio, inputs, outcome and observed defects | NullRHI, silent CLI or a static screenshot for timing |
| Performance | Actual sustained loads, frame data and traces for each approved tier | Single average FPS or only configured spawn counts |

## Validation dispositions

Each row covers all checks in the named source range, including matching execution checklists and I-row producer evidence. Specific rows override the general contract row. A later integrated observation is separate from early producer proof.

| Source and check | Disposition | Required scope or replacement |
|---|---|---|
| P00 discovery, master D1–D7 design constraints, Architecture ownership and lifetime, CombatContract transactions, extensions and worked trace, DataAndAssetDesign validation and authoring, evidence rules above | Retain | Preserve invariants and thresholds. Check affected contracts before consumption. Reuse unchanged observations. |
| P01 C01–C07, UE adapters and caller compatibility, I01–I02 | Retain | Single HP commit before callbacks, death and reward before reuse, replay, mitigation, Downed, periodic attribution and expiry. |
| P01 baseline pair, repeated P02 freeze and P04 fixture comparison | Replace | Use [P01 baseline](ExecutionPlans/P01_ChangePlan.md#worktree-and-baseline) and [P02 production hashes](ExecutionPlans/P02_ChangePlan.md#final-production-freeze) for unchanged inputs. Reprove affected boundaries on drift. |
| P02 migration steps 1–6 and extension proof, I03–I04 | Retain | Independent receiver and effect, compatibility, identity, bounded chains, leases, retirement and cue independence. |
| P01–P03 blanket groups, P02 immediate Functional controls, existing controls and P03 target builds | Narrow | Affected selectors and dependencies only. Build Editor for native tests and Game for distinct target risks. |
| P03 entry, wave, activation, contact and settlement cases, I02 and I05–I07 | Retain | WavePolicy, Lifecycle and Settlement cover seeded rejection, async cancellation, reservations, reentry, stale lives, exact credit, fallback and bonus races. |
| P03 automatic R2 and P04 routine R1 reviews | Narrow | Check shared schemas, receiver compatibility, pool and payment ordering early. Review only concrete material risks before affected use. |
| P04 batches A–F, Content, variant diff, four actor rows, cancellation, rerun and runner negatives, I03–I08 | Retain | Typed legacy and migrated reads, scoped compile/save, cold load, table-only Runner, real PIE, correct identity, assertions and teardown. |
| P02/P04 unchanged Pet suite and broad stage reviews, I01–I09 gameplay, I11 cross-system controls and I12 maintainability | Move to Integration | P05 integrated acceptance, both starters, HUD, economy, audio, visual and cue-off gameplay, independent R3. |
| I08 cook reachability, I10, I11 aggregate and package isolation, I12 measured limits, P05 measurement sequence and deployment | Split by milestone | Keep functional regression coverage during integration. Defer D7 tiers, matched high-density cues and sustained load checks to post-rework optimization. Shipping, Cook and packaged routes remain deferred to release validation. See the [P05 progress record](P05_IntegrationAndPerformance.md#progress-record). |
| Repeated equal profile executions, phase plan creation, duplicate status and evidence copies | Remove | One equivalent run and one owning record. No new approval for settled scope. |
