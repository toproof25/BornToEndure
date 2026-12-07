<#
.SYNOPSIS
    BornToEndure QA evidence comparison, compatibility validation, and immutable baseline promotion (Q03).
.DESCRIPTION
    Compares candidate runs against an approved baseline or historical run using RunMetadata.json,
    Summary.json, ExpectedTests.json, and original index.json leaves without recursive historical scans.
    Enforces compatibility checks, distinguishes diagnostic comparisons to failed historical runs from
    immutable baselines, rejects promotion on partial/failed/blocked/unknown/unapproved runs, and
    serializes atomic approved-current pointer updates under Saved/QA/Baselines/.
#>
[CmdletBinding()]
param(
    [ValidateSet('Compare', 'Promote', 'ResolveBaseline')]
    [string]$Action = 'Compare',

    [string]$CandidateRunId = '',

    [string]$CandidatePath = '',

    [string]$BaselineRunId = '',

    [string]$BaselineId = '',

    [string]$BaselinePath = '',

    [string]$CompatibilityKey = '',

    [string]$RunsRoot = '',

    [string]$BaselinesRoot = '',

    [string]$ProjectPath = '',

    [string]$ManifestPath = '',

    [switch]$ApprovePromotion,

    [string]$ApprovedBy = '',

    [string]$ApprovalReason = '',

    [switch]$AllowWarnings
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)

function Get-UtcIsoString {
    return (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ss.fffZ')
}

function ConvertTo-NullIfEmpty {
    param([AllowNull()][string]$Value)
    if ([string]::IsNullOrWhiteSpace($Value)) {
        return $null
    }
    return $Value
}

function Get-PropOrDefault {
    param(
        [AllowNull()]$Obj,
        [Parameter(Mandatory = $true)][string]$Name,
        $Default = $null
    )
    if ($null -eq $Obj) { return $Default }
    if ($Obj.PSObject.Properties.Name -contains $Name) {
        return $Obj.$Name
    }
    return $Default
}

function Get-StringSha256 {
    param([AllowNull()][string]$Text)
    if ($null -eq $Text) { $Text = '' }
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $bytes = $script:Utf8NoBom.GetBytes($Text)
        return ([System.BitConverter]::ToString($sha.ComputeHash($bytes)) -replace '-', '').ToLowerInvariant()
    }
    finally {
        $sha.Dispose()
    }
}

function Get-FileSha256OrNull {
    param([AllowNull()][string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path) -or -not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $null
    }
    try {
        return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    catch {
        return $null
    }
}

function Write-AtomicJsonFile {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)]$Data
    )
    $parent = Split-Path -Parent $Path
    if (-not (Test-Path -LiteralPath $parent)) {
        [void][System.IO.Directory]::CreateDirectory($parent)
    }
    $json = $Data | ConvertTo-Json -Depth 16
    $tmp = "$Path.tmp.$([guid]::NewGuid().ToString('N'))"
    [System.IO.File]::WriteAllText($tmp, $json + "`n", $script:Utf8NoBom)
    if (Test-Path -LiteralPath $Path) {
        [System.IO.File]::Delete($Path)
    }
    [System.IO.File]::Move($tmp, $Path)
}

function Read-JsonFileOrNull {
    param([AllowNull()][string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path) -or -not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $null
    }
    try {
        $raw = [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8)
        return ($raw | ConvertFrom-Json)
    }
    catch {
        return $null
    }
}

function Test-RunnerProcessAlive {
    param($MetaObj)
    if ($null -eq $MetaObj -or -not ($MetaObj.PSObject.Properties.Name -contains 'runnerProcess') -or $null -eq $MetaObj.runnerProcess) {
        return $null
    }
    $rp = $MetaObj.runnerProcess
    if ($null -eq $rp.pid) { return $null }
    $metaMachine = if ($null -ne $MetaObj.host) { [string]$MetaObj.host.machineName } else { '' }
    if (-not [string]::IsNullOrWhiteSpace($metaMachine) -and $metaMachine -ne $env:COMPUTERNAME) {
        return $null
    }
    try {
        $proc = Get-Process -Id ([int]$rp.pid) -ErrorAction SilentlyContinue
        if ($null -eq $proc) { return $false }
        if (-not [string]::IsNullOrWhiteSpace([string]$rp.startedUtc)) {
            $metaStart = [datetime]::Parse([string]$rp.startedUtc, $null, [System.Globalization.DateTimeStyles]::RoundtripKind).ToUniversalTime()
            if (($proc.StartTime.ToUniversalTime() - $metaStart).TotalSeconds -gt 60) {
                return $false
            }
        }
        return $true
    }
    catch {
        return $null
    }
}

function Get-NormalizedFailureSignature {
    param(
        [AllowNull()][string]$AssertionOutcome,
        [AllowNull()][string]$CleanupOutcome,
        [AllowNull()][string]$NativeState,
        [AllowNull()][string]$ErrorText
    )
    $norm = if ([string]::IsNullOrWhiteSpace($ErrorText)) { '' } else { $ErrorText.Trim() }
    $norm = [System.Text.RegularExpressions.Regex]::Replace($norm, '\[\d{4}\.\d{2}\.\d{2}-\d{2}\.\d{2}\.\d{2}:\d{3}\]\[\s*\d+\]', '[TS]')
    $norm = [System.Text.RegularExpressions.Regex]::Replace($norm, '\b[0-9A-Fa-f]{32}\b', '<GUID>')
    $norm = [System.Text.RegularExpressions.Regex]::Replace($norm, '0x[0-9A-Fa-f]+', '<PTR>')
    $norm = [System.Text.RegularExpressions.Regex]::Replace($norm, '\s+', ' ')
    return "$NativeState|$AssertionOutcome|$CleanupOutcome|$norm"
}

function Build-ManifestLookup {
    param($ManifestObj)
    $map = @{}
    if ($null -eq $ManifestObj) { return $map }
    foreach ($a in @($ManifestObj.automation)) {
        if ($null -ne $a -and -not [string]::IsNullOrWhiteSpace([string]$a.nativeId)) {
            $map[[string]$a.nativeId] = [pscustomobject]@{
                kind                = 'automation'
                contractRevision    = if ($null -ne $a.contractRevision) { [int]$a.contractRevision } else { 1 }
                requiredActorLabels = @()
            }
        }
    }
    foreach ($f in @($ManifestObj.functional)) {
        if ($null -ne $f -and -not [string]::IsNullOrWhiteSpace([string]$f.nativeId)) {
            $labels = @()
            if ($f.PSObject.Properties.Name -contains 'requiredActorLabels' -and $null -ne $f.requiredActorLabels) {
                $labels = @($f.requiredActorLabels | ForEach-Object { [string]$_ })
            }
            $map[[string]$f.nativeId] = [pscustomobject]@{
                kind                = 'functional'
                contractRevision    = if ($null -ne $f.contractRevision) { [int]$f.contractRevision } else { 1 }
                requiredActorLabels = $labels
            }
        }
    }
    return $map
}

function Resolve-DirectoryFromInput {
    param(
        [AllowNull()][string]$RunIdInput,
        [AllowNull()][string]$PathInput,
        [Parameter(Mandatory = $true)][string]$RunsRootPath
    )
    if (-not [string]::IsNullOrWhiteSpace($PathInput)) {
        if (Test-Path -LiteralPath $PathInput -PathType Container) {
            return (Resolve-Path -LiteralPath $PathInput).Path
        }
        if (Test-Path -LiteralPath $PathInput -PathType Leaf) {
            return (Split-Path -Parent (Resolve-Path -LiteralPath $PathInput).Path)
        }
        return $null
    }
    if (-not [string]::IsNullOrWhiteSpace($RunIdInput)) {
        $cand = Join-Path $RunsRootPath $RunIdInput
        if (Test-Path -LiteralPath $cand -PathType Container) {
            return (Resolve-Path -LiteralPath $cand).Path
        }
    }
    return $null
}

function Extract-LeavesFromReportAndSummary {
    param(
        [AllowNull()]$SummaryObj,
        [AllowNull()][string]$ReportPath,
        [AllowNull()]$MetaObj,
        [hashtable]$TestLookup,
        [hashtable]$LeafMap,
        [string]$ChildLabel = ''
    )
    $failureByTest = @{}
    if ($null -ne $SummaryObj -and ($SummaryObj.PSObject.Properties.Name -contains 'failures') -and $null -ne $SummaryObj.failures) {
        foreach ($f in @($SummaryObj.failures)) {
            if ($null -ne $f -and -not [string]::IsNullOrWhiteSpace([string]$f.testId)) {
                $failureByTest[[string]$f.testId] = $f
            }
        }
    }

    $repObj = Read-JsonFileOrNull -Path $ReportPath
    $seenInReport = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)

    if ($null -ne $repObj -and ($repObj.PSObject.Properties.Name -contains 'tests') -and $null -ne $repObj.tests) {
        foreach ($t in @($repObj.tests)) {
            $tp = [string](Get-PropOrDefault $t 'fullTestPath' '')
            if ([string]::IsNullOrWhiteSpace($tp)) { continue }
            if (-not $seenInReport.Add($tp)) { continue }
            $state = [string](Get-PropOrDefault $t 'state' 'Unknown')
            $wRaw = Get-PropOrDefault $t 'warnings' $null
            $w = if ($null -ne $wRaw) { [int]$wRaw } else { 0 }

            $metaInfo = if ($null -ne $TestLookup -and $TestLookup.ContainsKey($tp)) { $TestLookup[$tp] } else { $null }
            $fRec = if ($failureByTest.ContainsKey($tp)) { $failureByTest[$tp] } else { $null }

            $firstErr = $null
            $firstWarn = $null
            $entriesVal = Get-PropOrDefault $t 'entries' $null
            if ($null -ne $entriesVal) {
                foreach ($entry in @($entriesVal)) {
                    $evObj = Get-PropOrDefault $entry 'event' $null
                    if ($null -eq $evObj) { continue }
                    $et = [string](Get-PropOrDefault $evObj 'type' '')
                    $em = [string](Get-PropOrDefault $evObj 'message' '')
                    if ($et -eq 'Error' -and $null -eq $firstErr) { $firstErr = $em }
                    elseif ($et -eq 'Warning' -and $null -eq $firstWarn) { $firstWarn = $em }
                }
            }

            $bucket = 'unknown'
            $assertOut = 'Unknown'
            $cleanOut = 'NotApplicable'
            $errText = $null

            if ($null -ne $fRec) {
                $bucket = if ($fRec.PSObject.Properties.Name -contains 'outcomeBucket' -and -not [string]::IsNullOrWhiteSpace([string]$fRec.outcomeBucket)) {
                    [string]$fRec.outcomeBucket
                } elseif ($fRec.state -eq 'Blocked') { 'blocked' }
                elseif ($fRec.state -eq 'Skipped') { 'skipped' }
                else { 'failed' }
                $assertOut = if ($fRec.PSObject.Properties.Name -contains 'assertionOutcome') { [string]$fRec.assertionOutcome } else { 'Failed' }
                $cleanOut = if ($fRec.PSObject.Properties.Name -contains 'cleanupOutcome') { [string]$fRec.cleanupOutcome } else { 'Unknown' }
                $errText = [string]$fRec.firstError
            }
            elseif ($state -eq 'Success') {
                $bucket = if ($w -gt 0) { 'passedWithWarnings' } else { 'passed' }
                $assertOut = if ($w -gt 0) { 'PassedWithWarnings' } else { 'Passed' }
                $cleanOut = if ($tp -match '^Project\.Functional Tests\.') { 'Passed' } else { 'NotApplicable' }
                $errText = $firstWarn
            }
            elseif ($state -eq 'Fail' -or $state -eq 'Error') {
                $bucket = 'failed'
                $assertOut = 'Failed'
                $errText = if ($null -ne $firstErr) { $firstErr } else { $firstWarn }
            }
            elseif ($state -eq 'Skipped') {
                $bucket = 'skipped'
                $assertOut = 'NotRun'
                $errText = $firstWarn
            }
            elseif ($state -eq 'NotRun' -or $state -eq 'InProcess') {
                $bucket = 'notRun'
                $assertOut = 'NotRun'
            }

            $LeafMap[$tp] = [pscustomobject]@{
                testId           = $tp
                childId          = ConvertTo-NullIfEmpty $ChildLabel
                bucket           = $bucket
                nativeState      = $state
                assertionOutcome = $assertOut
                cleanupOutcome   = $cleanOut
                firstError       = $errText
                failureSignature = Get-NormalizedFailureSignature -AssertionOutcome $assertOut -CleanupOutcome $cleanOut -NativeState $state -ErrorText $errText
                contractRevision = if ($null -ne $metaInfo) { $metaInfo.contractRevision } else { 1 }
            }
        }
    }

    # Include any Summary failure/blocked/unexecuted entries not present in index.json
    foreach ($kv in $failureByTest.GetEnumerator()) {
        if (-not $LeafMap.ContainsKey($kv.Key)) {
            $fRec = $kv.Value
            $b = if ($fRec.PSObject.Properties.Name -contains 'outcomeBucket') { [string]$fRec.outcomeBucket } else { 'failed' }
            $aOut = if ($fRec.PSObject.Properties.Name -contains 'assertionOutcome') { [string]$fRec.assertionOutcome } else { 'Failed' }
            $cOut = if ($fRec.PSObject.Properties.Name -contains 'cleanupOutcome') { [string]$fRec.cleanupOutcome } else { 'Unknown' }
            $LeafMap[$kv.Key] = [pscustomobject]@{
                testId           = $kv.Key
                childId          = ConvertTo-NullIfEmpty $ChildLabel
                bucket           = $b
                nativeState      = [string]$fRec.state
                assertionOutcome = $aOut
                cleanupOutcome   = $cOut
                firstError       = [string]$fRec.firstError
                failureSignature = Get-NormalizedFailureSignature -AssertionOutcome $aOut -CleanupOutcome $cOut -NativeState ([string]$fRec.state) -ErrorText ([string]$fRec.firstError)
                contractRevision = 1
            }
        }
    }

    if ($null -ne $SummaryObj -and ($SummaryObj.PSObject.Properties.Name -contains 'ids') -and $null -ne $SummaryObj.ids) {
        foreach ($uid in @($SummaryObj.ids.unexecuted)) {
            $uStr = [string]$uid
            if (-not [string]::IsNullOrWhiteSpace($uStr) -and -not $LeafMap.ContainsKey($uStr)) {
                $LeafMap[$uStr] = [pscustomobject]@{
                    testId           = $uStr
                    childId          = ConvertTo-NullIfEmpty $ChildLabel
                    bucket           = 'notRun'
                    nativeState      = 'NotRun'
                    assertionOutcome = 'NotRun'
                    cleanupOutcome   = 'Unknown'
                    firstError       = 'Expected test unexecuted'
                    failureSignature = Get-NormalizedFailureSignature -AssertionOutcome 'NotRun' -CleanupOutcome 'Unknown' -NativeState 'NotRun' -ErrorText 'Expected test unexecuted'
                    contractRevision = 1
                }
            }
        }
    }
}

function Load-RunBundle {
    param(
        [Parameter(Mandatory = $true)][string]$RunDirPath,
        [hashtable]$TestLookup,
        [string]$Kind = 'run',
        [AllowNull()]$PromotionRecord = $null
    )
    $resolvedDir = (Resolve-Path -LiteralPath $RunDirPath).Path
    $metaPath = Join-Path $resolvedDir 'RunMetadata.json'
    $sumPath = Join-Path $resolvedDir 'Summary.json'
    $meta = Read-JsonFileOrNull -Path $metaPath
    $sum = Read-JsonFileOrNull -Path $sumPath

    if ($null -eq $meta) {
        throw "Missing or invalid RunMetadata.json in $resolvedDir"
    }

    $isOrphan = $false
    if ([string]$meta.lifecycleState -eq 'Running') {
        $alive = Test-RunnerProcessAlive -MetaObj $meta
        if ($alive -eq $false -or $null -eq $sum) {
            $isOrphan = $true
        }
    }

    $status = if ($null -ne $sum -and -not [string]::IsNullOrWhiteSpace([string]$sum.status)) {
        [string]$sum.status
    }
    elseif ($isOrphan -or [string]$meta.lifecycleState -eq 'Running') {
        'incomplete'
    }
    else {
        'incomplete'
    }

    $reportValid = if ($null -ne $sum -and ($sum.PSObject.Properties.Name -contains 'reportValid')) { [bool]$sum.reportValid } else { $false }
    $isComplete = ($status -in @('passed', 'passedWithWarnings', 'failed', 'blocked')) -and $reportValid -and (-not $isOrphan)

    $leaves = @{}
    $childIds = @(if ($meta.PSObject.Properties.Name -contains 'childRunIds' -and $null -ne $meta.childRunIds) { @($meta.childRunIds) })
    $pinnedRoot = Split-Path -Parent $resolvedDir

    if (@($childIds).Count -gt 0) {
        $runsBase = if ($Kind -eq 'approvedBaseline') { Join-Path $resolvedDir 'children' } else { Split-Path -Parent $resolvedDir }
        foreach ($cid in $childIds) {
            $cDir = Join-Path $runsBase $cid
            $cMeta = Read-JsonFileOrNull -Path (Join-Path $cDir 'RunMetadata.json')
            $cSum = Read-JsonFileOrNull -Path (Join-Path $cDir 'Summary.json')
            $cRepPath = if ($null -ne $cSum -and $null -ne $cSum.paths -and -not [string]::IsNullOrWhiteSpace([string]$cSum.paths.reportPath)) {
                $candRep = [string]$cSum.paths.reportPath
                if (Test-Path -LiteralPath $candRep -PathType Leaf) { $candRep } else { Join-Path $cDir 'index.json' }
            } else {
                Join-Path $cDir 'index.json'
            }
            $cLabel = if ($null -ne $cMeta -and $null -ne $cMeta.manifest -and -not [string]::IsNullOrWhiteSpace([string]$cMeta.manifest.childId)) {
                [string]$cMeta.manifest.childId
            } else { [string]$cid }
            if ($null -eq $cSum -or -not [bool]$cSum.reportValid) {
                $isComplete = $false
            }
            Extract-LeavesFromReportAndSummary -SummaryObj $cSum -ReportPath $cRepPath -MetaObj $cMeta -TestLookup $TestLookup -LeafMap $leaves -ChildLabel $cLabel
        }
    }
    else {
        $repPath = if ($Kind -eq 'approvedBaseline' -and (Test-Path -LiteralPath (Join-Path $resolvedDir 'index.json') -PathType Leaf)) {
            Join-Path $resolvedDir 'index.json'
        } elseif ($null -ne $sum -and $null -ne $sum.paths -and -not [string]::IsNullOrWhiteSpace([string]$sum.paths.reportPath) -and (Test-Path -LiteralPath ([string]$sum.paths.reportPath) -PathType Leaf)) {
            [string]$sum.paths.reportPath
        } elseif ($null -ne $meta.artifacts -and -not [string]::IsNullOrWhiteSpace([string]$meta.artifacts.reportPath) -and (Test-Path -LiteralPath ([string]$meta.artifacts.reportPath) -PathType Leaf)) {
            [string]$meta.artifacts.reportPath
        } else {
            Join-Path $resolvedDir 'index.json'
        }
        Extract-LeavesFromReportAndSummary -SummaryObj $sum -ReportPath $repPath -MetaObj $meta -TestLookup $TestLookup -LeafMap $leaves
    }

    $engVer = if ($null -ne $meta.engine -and $null -ne $meta.engine.buildVersion) {
        "$($meta.engine.buildVersion.MajorVersion).$($meta.engine.buildVersion.MinorVersion).$($meta.engine.buildVersion.PatchVersion).$($meta.engine.buildVersion.Changelist)"
    } else { 'unknown' }

    $mMan = Get-PropOrDefault $meta 'manifest' $null
    $mFp = Get-PropOrDefault $meta 'fingerprints' $null
    $mEnv = Get-PropOrDefault $meta 'environment' $null
    $mTgt = Get-PropOrDefault $meta 'target' $null
    $mGit = Get-PropOrDefault $meta 'git' $null

    $profileVal = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mMan 'profile' ''))
    $presetVal = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mMan 'featurePreset' ''))
    $groupVal = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mMan 'group' ''))
    $invRev = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mMan 'inventoryRevision' ''))
    $contractRevDigest = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mMan 'contractRevisionDigest' ''))
    $contractRevNum = Get-PropOrDefault $mMan 'contractRevision' 1
    $fixtureContract = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mFp 'fixtureContractSha256' (Get-PropOrDefault $mFp 'defaultEngineIniSha256' '')))

    $envWorld = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mEnv 'world' ''))
    $envMap = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mEnv 'map' ''))
    $envNet = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mEnv 'netMode' ''))
    $envRhi = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mEnv 'rhi' ''))
    $envDevClass = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $mEnv 'deviceClass' (Get-PropOrDefault $sum 'deviceClass' '')))

    $compatKey = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $meta 'compatibilityKey' ''))

    return [pscustomobject]@{
        kind                   = $Kind
        promotionRecord        = $PromotionRecord
        runDir                 = $resolvedDir
        runId                  = [string]$meta.runId
        status                 = $status
        lifecycleState         = [string]$meta.lifecycleState
        reportValid            = $reportValid
        isComplete             = $isComplete
        isOrphan               = $isOrphan
        compatibilityKey       = $compatKey
        metadata               = $meta
        summary                = $sum
        leaves                 = $leaves
        sourceIdentity         = [pscustomobject]@{
            git                  = $mGit
            moduleDllSha256      = Get-PropOrDefault $mFp 'moduleDllSha256' $null
            fixtureInputsSha256  = Get-PropOrDefault $mFp 'fixtureInputsSha256' $null
            receiptSha256        = Get-PropOrDefault $mFp 'receiptSha256' $null
        }
        compatibilityVector    = [pscustomobject]@{
            profile                = $profileVal
            featurePreset          = $presetVal
            group                  = $groupVal
            inventoryRevision      = $invRev
            contractRevision       = $contractRevNum
            contractRevisionDigest = $contractRevDigest
            fixtureContractSha256  = $fixtureContract
            targetName             = Get-PropOrDefault $mTgt 'name' $null
            targetConfiguration    = Get-PropOrDefault $mTgt 'configuration' $null
            targetPlatform         = Get-PropOrDefault $mTgt 'platform' $null
            engineVersion          = $engVer
            world                  = $envWorld
            map                    = $envMap
            netMode                = $envNet
            rhi                    = $envRhi
            deviceClass            = $envDevClass
        }
    }
}

function Test-RunCompatibility {
    param(
        [Parameter(Mandatory = $true)]$BaselineBundle,
        [Parameter(Mandatory = $true)]$CandidateBundle
    )
    $b = $BaselineBundle.compatibilityVector
    $c = $CandidateBundle.compatibilityVector
    $mismatches = New-Object System.Collections.Generic.List[string]

    if ($b.inventoryRevision -ne $c.inventoryRevision) { [void]$mismatches.Add('manifest.inventoryRevision') }
    if ($b.profile -ne $c.profile) { [void]$mismatches.Add('manifest.profile') }
    if ($b.featurePreset -ne $c.featurePreset) { [void]$mismatches.Add('manifest.featurePreset') }
    if ([string]::IsNullOrWhiteSpace($b.profile) -and $b.group -ne $c.group) { [void]$mismatches.Add('manifest.group') }
    if ($b.targetName -ne $c.targetName) { [void]$mismatches.Add('target.name') }
    if ($b.targetConfiguration -ne $c.targetConfiguration) { [void]$mismatches.Add('target.configuration') }
    if ($b.targetPlatform -ne $c.targetPlatform) { [void]$mismatches.Add('target.platform') }
    if ($b.engineVersion -ne $c.engineVersion) { [void]$mismatches.Add('engine.buildVersion') }
    if ($b.contractRevision -ne $c.contractRevision) { [void]$mismatches.Add('manifest.contractRevision') }
    if (-not [string]::IsNullOrWhiteSpace($b.fixtureContractSha256) -and -not [string]::IsNullOrWhiteSpace($c.fixtureContractSha256) -and
        $b.fixtureContractSha256 -ne $c.fixtureContractSha256) {
        [void]$mismatches.Add('fingerprints.fixtureContractSha256')
    }
    if ($b.world -ne $c.world) { [void]$mismatches.Add('environment.world') }
    if ($b.map -ne $c.map) { [void]$mismatches.Add('environment.map') }
    if ($b.netMode -ne $c.netMode) { [void]$mismatches.Add('environment.netMode') }
    if ($b.rhi -ne $c.rhi) { [void]$mismatches.Add('environment.rhi') }
    if ($c.profile -eq 'Performance' -and $b.deviceClass -ne $c.deviceClass) {
        [void]$mismatches.Add('environment.deviceClass')
    }

    # Also check per-test contractRevision match for shared leaves
    foreach ($tid in $BaselineBundle.leaves.Keys) {
        if ($CandidateBundle.leaves.ContainsKey($tid)) {
            if ($BaselineBundle.leaves[$tid].contractRevision -ne $CandidateBundle.leaves[$tid].contractRevision) {
                if (-not $mismatches.Contains("testSemantics:$tid")) {
                    [void]$mismatches.Add("testSemantics:$tid")
                }
            }
        }
    }

    return [pscustomobject]@{
        comparable     = ($mismatches.Count -eq 0)
        mismatchedKeys = @($mismatches.ToArray())
    }
}

function Resolve-ApprovedBaselineInfo {
    param(
        [Parameter(Mandatory = $true)][string]$BaselinesRootPath,
        [AllowNull()][string]$CompatKey,
        [AllowNull()][string]$RequestedBaselineId
    )
    if ([string]::IsNullOrWhiteSpace($CompatKey)) {
        return $null
    }
    $compatDir = Join-Path $BaselinesRootPath $CompatKey
    if (-not (Test-Path -LiteralPath $compatDir -PathType Container)) {
        return $null
    }

    $ptrPath = Join-Path $compatDir 'approved-current.json'
    $targetPromId = $RequestedBaselineId
    $ptrObj = $null
    if ([string]::IsNullOrWhiteSpace($targetPromId) -or $targetPromId -eq 'approved-current') {
        if (-not (Test-Path -LiteralPath $ptrPath -PathType Leaf)) {
            return $null
        }
        $ptrObj = Read-JsonFileOrNull -Path $ptrPath
        if ($null -eq $ptrObj -or [string]::IsNullOrWhiteSpace([string]$ptrObj.promotionId)) {
            return $null
        }
        $targetPromId = [string]$ptrObj.promotionId
    }

    $promDir = Join-Path $compatDir $targetPromId
    $recPath = Join-Path $promDir 'PromotionRecord.json'
    $recObj = Read-JsonFileOrNull -Path $recPath
    if ($null -eq $recObj) {
        return $null
    }

    # Verify pinned integrity
    $integrityOk = $true
    $integrityErrors = New-Object System.Collections.Generic.List[string]
    foreach ($pf in @($recObj.pinnedFiles)) {
        $fullPinned = Join-Path $promDir ($pf.relativePath -replace '/', '\')
        $actualSha = Get-FileSha256OrNull -Path $fullPinned
        if ($null -eq $actualSha -or $actualSha -ne [string]$pf.sha256) {
            $integrityOk = $false
            [void]$integrityErrors.Add("Pinned file integrity mismatch: $($pf.relativePath)")
        }
    }

    return [pscustomobject]@{
        compatibilityKey    = $CompatKey
        promotionId         = $targetPromId
        promotionDir        = $promDir
        pinnedRoot          = (Join-Path $promDir 'pinned')
        approvedPointerPath = $ptrPath
        recordPath          = $recPath
        record              = $recObj
        pointer             = $ptrObj
        integrityValid      = $integrityOk
        integrityErrors     = @($integrityErrors.ToArray())
    }
}

# ==============================================================================
# Entrypoint
# ==============================================================================
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$defaultRepoRoot = (Resolve-Path -LiteralPath (Join-Path $scriptDir '..\..')).Path

if ([string]::IsNullOrWhiteSpace($ProjectPath)) {
    $ProjectPath = Join-Path $defaultRepoRoot 'BornToEndure.uproject'
}
$projectRoot = if (Test-Path -LiteralPath $ProjectPath -PathType Leaf) {
    Split-Path -Parent (Resolve-Path -LiteralPath $ProjectPath).Path
} else {
    $defaultRepoRoot
}

if ([string]::IsNullOrWhiteSpace($ManifestPath)) {
    $ManifestPath = Join-Path $scriptDir 'ExpectedTests.json'
}
$ManifestPath = (Resolve-Path -LiteralPath $ManifestPath).Path

if ([string]::IsNullOrWhiteSpace($RunsRoot)) {
    $RunsRoot = Join-Path $projectRoot 'Saved\QA\Runs'
}
if ([string]::IsNullOrWhiteSpace($BaselinesRoot)) {
    $BaselinesRoot = Join-Path $projectRoot 'Saved\QA\Baselines'
}

$manifest = Read-JsonFileOrNull -Path $ManifestPath
$testLookup = Build-ManifestLookup -ManifestObj $manifest

if ($Action -eq 'ResolveBaseline') {
    $resolvedCompat = ConvertTo-NullIfEmpty $CompatibilityKey
    if ($null -eq $resolvedCompat) {
        $candDir = Resolve-DirectoryFromInput -RunIdInput $CandidateRunId -PathInput $CandidatePath -RunsRootPath $RunsRoot
        if ($null -ne $candDir) {
            $cBundle = Load-RunBundle -RunDirPath $candDir -TestLookup $testLookup
            $resolvedCompat = $cBundle.compatibilityKey
        }
    }
    $bInfo = Resolve-ApprovedBaselineInfo -BaselinesRootPath $BaselinesRoot -CompatKey $resolvedCompat -RequestedBaselineId $BaselineId
    if ($null -eq $bInfo) {
        $out = [pscustomobject]@{
            schemaVersion    = 1
            action           = 'ResolveBaseline'
            status           = 'notFound'
            compatibilityKey = $resolvedCompat
            baselineId       = $null
            promotionDir     = $null
            pointerPath      = $null
            reason           = "No approved baseline found for compatibilityKey='$resolvedCompat'"
        }
        Write-Output ($out | ConvertTo-Json -Depth 10 -Compress)
        exit 1
    }
    $out = [pscustomobject]@{
        schemaVersion    = 1
        action           = 'ResolveBaseline'
        status           = if ($bInfo.integrityValid) { 'resolved' } else { 'corrupted' }
        compatibilityKey = $bInfo.compatibilityKey
        baselineId       = $bInfo.promotionId
        promotionDir     = $bInfo.promotionDir
        pointerPath      = $bInfo.approvedPointerPath
        recordPath       = $bInfo.recordPath
        integrityValid   = $bInfo.integrityValid
        integrityErrors  = $bInfo.integrityErrors
        record           = $bInfo.record
    }
    Write-Output ($out | ConvertTo-Json -Depth 10 -Compress)
    if ($bInfo.integrityValid) { exit 0 } else { exit 1 }
}

if ($Action -eq 'Promote') {
    $candDir = Resolve-DirectoryFromInput -RunIdInput $CandidateRunId -PathInput $CandidatePath -RunsRootPath $RunsRoot
    if ($null -eq $candDir) {
        $out = [pscustomobject]@{
            schemaVersion = 1
            action        = 'Promote'
            status        = 'rejected'
            reason        = 'Candidate run directory not found'
        }
        Write-Output ($out | ConvertTo-Json -Compress)
        exit 2
    }

    if (-not $ApprovePromotion -or [string]::IsNullOrWhiteSpace($ApprovedBy)) {
        $out = [pscustomobject]@{
            schemaVersion = 1
            action        = 'Promote'
            status        = 'rejected'
            candidateDir  = $candDir
            reason        = 'Explicit approval required for baseline promotion (-ApprovePromotion and non-empty -ApprovedBy)'
        }
        Write-Output ($out | ConvertTo-Json -Compress)
        exit 2
    }

    $cand = Load-RunBundle -RunDirPath $candDir -TestLookup $testLookup -Kind 'candidate'
    $rejectReasons = New-Object System.Collections.Generic.List[string]
    if (-not $cand.isComplete) { [void]$rejectReasons.Add("Candidate is not complete (status=$($cand.status), lifecycle=$($cand.lifecycleState), orphan=$($cand.isOrphan), reportValid=$($cand.reportValid))") }
    $allowedStatuses = if ($AllowWarnings) { @('passed', 'passedWithWarnings') } else { @('passed') }
    if ($cand.status -notin $allowedStatuses) {
        [void]$rejectReasons.Add("Candidate status '$($cand.status)' is not eligible for promotion (allowed: $($allowedStatuses -join ', '))")
    }
    if ([string]::IsNullOrWhiteSpace($cand.compatibilityKey)) {
        [void]$rejectReasons.Add('Candidate missing compatibilityKey')
    }
    if ($null -ne $cand.summary) {
        if ($cand.summary.PSObject.Properties.Name -contains 'nativeTotalMismatch' -and [bool]$cand.summary.nativeTotalMismatch) {
            [void]$rejectReasons.Add('Candidate has nativeTotalMismatch=true')
        }
        if ($cand.summary.PSObject.Properties.Name -contains 'cleanupOutcome' -and [string]$cand.summary.cleanupOutcome -in @('Failed', 'Unknown')) {
            [void]$rejectReasons.Add("Candidate cleanupOutcome='$($cand.summary.cleanupOutcome)' prevents promotion")
        }
        if ($null -ne $cand.summary.counts) {
            foreach ($badField in @('failed', 'blocked', 'skipped', 'notRun', 'unknown', 'timedOut', 'aborted')) {
                if ($cand.summary.counts.PSObject.Properties.Name -contains $badField) {
                    $v = $cand.summary.counts.$badField
                    if ($null -eq $v -or [int]$v -gt 0) {
                        [void]$rejectReasons.Add("Candidate counts.$badField=$v prevents promotion")
                    }
                }
            }
        }
    }

    if ($rejectReasons.Count -gt 0) {
        $out = [pscustomobject]@{
            schemaVersion = 1
            action        = 'Promote'
            status        = 'rejected'
            runId         = $cand.runId
            reason        = ($rejectReasons -join '; ')
        }
        Write-Output ($out | ConvertTo-Json -Compress)
        exit 1
    }

    $compatDir = Join-Path $BaselinesRoot $cand.compatibilityKey
    if (-not (Test-Path -LiteralPath $compatDir)) {
        [void][System.IO.Directory]::CreateDirectory($compatDir)
    }

    # Serialize promotion via named mutex
    $mutexName = 'Local\BTE_QA_Baseline_' + (Get-StringSha256 -Text $compatDir).Substring(0, 16)
    $mutex = New-Object System.Threading.Mutex($false, $mutexName)
    $acquired = $false
    try {
        $acquired = $mutex.WaitOne(15000)
        if (-not $acquired) {
            throw "Timed out waiting for baseline promotion lock on $($cand.compatibilityKey)"
        }

        $ptrPath = Join-Path $compatDir 'approved-current.json'
        $prevPromId = $null
        if (Test-Path -LiteralPath $ptrPath -PathType Leaf) {
            $prevPtr = Read-JsonFileOrNull -Path $ptrPath
            if ($null -ne $prevPtr) { $prevPromId = ConvertTo-NullIfEmpty ([string]$prevPtr.promotionId) }
        }

        $promStamp = (Get-Date).ToUniversalTime().ToString('yyyyMMddTHHmmssfffZ')
        $promGuid = [guid]::NewGuid().ToString('N').Substring(0, 8)
        $promotionId = "$promStamp-$($cand.runId)-$promGuid"
        $promDir = Join-Path $compatDir $promotionId
        if (Test-Path -LiteralPath $promDir) {
            throw "Promotion directory collision: $promDir"
        }
        $pinnedDir = Join-Path $promDir 'pinned'
        [void][System.IO.Directory]::CreateDirectory($pinnedDir)

        $pinnedFiles = New-Object System.Collections.Generic.List[object]

        # Copy candidate sidecars & raw files cleanly (never modifying original Runs/<RunId>/)
        $copyArtifact = {
            param([string]$SrcPath, [string]$DestRel)
            if (-not [string]::IsNullOrWhiteSpace($SrcPath) -and (Test-Path -LiteralPath $SrcPath -PathType Leaf)) {
                $dst = Join-Path $pinnedDir ($DestRel -replace '/', '\')
                $dstParent = Split-Path -Parent $dst
                if (-not (Test-Path -LiteralPath $dstParent)) { [void][System.IO.Directory]::CreateDirectory($dstParent) }
                Copy-Item -LiteralPath $SrcPath -Destination $dst -Force
                $sha = Get-FileSha256OrNull -Path $dst
                [void]$pinnedFiles.Add([pscustomobject]@{
                    relativePath = "pinned/$DestRel"
                    sourcePath   = $SrcPath
                    sha256       = $sha
                })
            }
        }

        & $copyArtifact (Join-Path $cand.runDir 'RunMetadata.json') 'RunMetadata.json'
        & $copyArtifact (Join-Path $cand.runDir 'Summary.json') 'Summary.json'
        & $copyArtifact (Join-Path $cand.runDir 'Discovery.log') 'Discovery.log'

        if ($cand.metadata.PSObject.Properties.Name -contains 'childRunIds' -and @($cand.metadata.childRunIds).Count -gt 0) {
            $runsParent = Split-Path -Parent $cand.runDir
            foreach ($cid in @($cand.metadata.childRunIds)) {
                $cDir = Join-Path $runsParent $cid
                $cSum = Read-JsonFileOrNull -Path (Join-Path $cDir 'Summary.json')
                & $copyArtifact (Join-Path $cDir 'RunMetadata.json') "children/$cid/RunMetadata.json"
                & $copyArtifact (Join-Path $cDir 'Summary.json') "children/$cid/Summary.json"
                $cRep = if ($null -ne $cSum -and $null -ne $cSum.paths -and -not [string]::IsNullOrWhiteSpace([string]$cSum.paths.reportPath)) { [string]$cSum.paths.reportPath } else { Join-Path $cDir 'index.json' }
                $cLog = if ($null -ne $cSum -and $null -ne $cSum.paths -and -not [string]::IsNullOrWhiteSpace([string]$cSum.paths.logPath)) { [string]$cSum.paths.logPath } else { Join-Path $cDir 'Execution.log' }
                & $copyArtifact $cRep "children/$cid/index.json"
                & $copyArtifact $cLog "children/$cid/Execution.log"
            }
        }
        else {
            $repSrc = if ($null -ne $cand.summary -and $null -ne $cand.summary.paths -and -not [string]::IsNullOrWhiteSpace([string]$cand.summary.paths.reportPath)) { [string]$cand.summary.paths.reportPath } else { Join-Path $cand.runDir 'index.json' }
            $logSrc = if ($null -ne $cand.summary -and $null -ne $cand.summary.paths -and -not [string]::IsNullOrWhiteSpace([string]$cand.summary.paths.logPath)) { [string]$cand.summary.paths.logPath } else { Join-Path $cand.runDir 'Execution.log' }
            & $copyArtifact $repSrc 'index.json'
            & $copyArtifact $logSrc 'Execution.log'
        }

        $utcPromoted = Get-UtcIsoString
        $promRecord = [pscustomobject]@{
            schemaVersion       = 1
            promotionId         = $promotionId
            compatibilityKey    = $cand.compatibilityKey
            promotedFromRunId   = $cand.runId
            previousPromotionId = $prevPromId
            approvedBy          = $ApprovedBy
            approvalReason      = ConvertTo-NullIfEmpty $ApprovalReason
            allowWarnings       = [bool]$AllowWarnings
            utcPromoted         = $utcPromoted
            sourceIdentity      = $cand.sourceIdentity
            compatibilityVector = $cand.compatibilityVector
            pinnedFiles         = @($pinnedFiles.ToArray())
        }
        $recPath = Join-Path $promDir 'PromotionRecord.json'
        Write-AtomicJsonFile -Path $recPath -Data $promRecord

        $ptrObj = [pscustomobject]@{
            schemaVersion       = 1
            compatibilityKey    = $cand.compatibilityKey
            promotionId         = $promotionId
            previousPromotionId = $prevPromId
            promotedFromRunId   = $cand.runId
            approvedBy          = $ApprovedBy
            approvalReason      = ConvertTo-NullIfEmpty $ApprovalReason
            utcPromoted         = $utcPromoted
            promotionDir        = $promDir
            pinnedRoot          = $pinnedDir
            recordPath          = $recPath
        }
        Write-AtomicJsonFile -Path $ptrPath -Data $ptrObj

        # Append-only history log (never overwrites prior history)
        $histPath = Join-Path $compatDir 'promotion-history.jsonl'
        $histLine = ($ptrObj | ConvertTo-Json -Depth 8 -Compress) + "`n"
        [System.IO.File]::AppendAllText($histPath, $histLine, $script:Utf8NoBom)

        $out = [pscustomobject]@{
            schemaVersion       = 1
            action              = 'Promote'
            status              = 'promoted'
            promotionId         = $promotionId
            previousPromotionId = $prevPromId
            compatibilityKey    = $cand.compatibilityKey
            promotedFromRunId   = $cand.runId
            approvedBy          = $ApprovedBy
            promotionDir        = $promDir
            pointerPath         = $ptrPath
            recordPath          = $recPath
            pinnedFileCount     = $pinnedFiles.Count
        }
        Write-Output ($out | ConvertTo-Json -Depth 10 -Compress)
        exit 0
    }
    finally {
        if ($acquired) {
            $mutex.ReleaseMutex()
        }
        $mutex.Dispose()
    }
}

# ==============================================================================
# Action = Compare
# ==============================================================================
$candDir = Resolve-DirectoryFromInput -RunIdInput $CandidateRunId -PathInput $CandidatePath -RunsRootPath $RunsRoot
if ($null -eq $candDir) {
    $out = [pscustomobject]@{
        schemaVersion = 1
        action        = 'Compare'
        status        = 'blocked'
        comparable    = $false
        reason        = 'Candidate run directory not found'
    }
    Write-Output ($out | ConvertTo-Json -Compress)
    exit 2
}

$candBundle = Load-RunBundle -RunDirPath $candDir -TestLookup $testLookup -Kind 'candidate'

# Resolve Baseline (explicit RunId/Path OR approved BaselineId / approved-current)
$baseBundle = $null
$baselineKind = 'approvedBaseline'
$baselineRefInfo = $null

$explicitBaseDir = Resolve-DirectoryFromInput -RunIdInput $BaselineRunId -PathInput $BaselinePath -RunsRootPath $RunsRoot
if ($null -ne $explicitBaseDir) {
    # Check if BaselinePath points directly to a promotion dir (contains PromotionRecord.json)
    $promRecCheck = Read-JsonFileOrNull -Path (Join-Path $explicitBaseDir 'PromotionRecord.json')
    if ($null -ne $promRecCheck) {
        $baselineKind = 'approvedBaseline'
        $baseBundle = Load-RunBundle -RunDirPath (Join-Path $explicitBaseDir 'pinned') -TestLookup $testLookup -Kind 'approvedBaseline' -PromotionRecord $promRecCheck
    }
    else {
        $baselineKind = 'historicalRun'
        $baseBundle = Load-RunBundle -RunDirPath $explicitBaseDir -TestLookup $testLookup -Kind 'historicalRun'
    }
}
else {
    $compatLookup = if (-not [string]::IsNullOrWhiteSpace($CompatibilityKey)) { $CompatibilityKey } else { $candBundle.compatibilityKey }
    $baselineRefInfo = Resolve-ApprovedBaselineInfo -BaselinesRootPath $BaselinesRoot -CompatKey $compatLookup -RequestedBaselineId $BaselineId
    if ($null -eq $baselineRefInfo) {
        $out = [pscustomobject]@{
            schemaVersion    = 1
            action           = 'Compare'
            status           = 'blocked'
            comparable       = $false
            candidateRunId   = $candBundle.runId
            compatibilityKey = $compatLookup
            reason           = "No baseline specified or approved baseline found for compatibilityKey='$compatLookup'"
        }
        Write-Output ($out | ConvertTo-Json -Compress)
        exit 2
    }
    if (-not $baselineRefInfo.integrityValid) {
        $out = [pscustomobject]@{
            schemaVersion    = 1
            action           = 'Compare'
            status           = 'blocked'
            comparable       = $false
            candidateRunId   = $candBundle.runId
            baselineId       = $baselineRefInfo.promotionId
            reason           = "Approved baseline pinned evidence integrity failure: $($baselineRefInfo.integrityErrors -join '; ')"
        }
        Write-Output ($out | ConvertTo-Json -Compress)
        exit 2
    }
    $baselineKind = 'approvedBaseline'
    $baseBundle = Load-RunBundle -RunDirPath $baselineRefInfo.pinnedRoot -TestLookup $testLookup -Kind 'approvedBaseline' -PromotionRecord $baselineRefInfo.record
}

$diagnosticComparisonToFailedBaseline = ($baselineKind -eq 'historicalRun' -and -not ($baseBundle.status -in @('passed', 'passedWithWarnings')))
$compatCheck = Test-RunCompatibility -BaselineBundle $baseBundle -CandidateBundle $candBundle

if (-not $compatCheck.comparable) {
    $out = [pscustomobject]@{
        schemaVersion                        = 1
        action                               = 'Compare'
        status                               = 'nonComparable'
        comparable                           = $false
        mismatchedKeys                       = $compatCheck.mismatchedKeys
        baselineKind                         = $baselineKind
        diagnosticComparisonToFailedBaseline = $diagnosticComparisonToFailedBaseline
        baselineRunId                        = $baseBundle.runId
        baselineId                           = if ($null -ne $baselineRefInfo) { $baselineRefInfo.promotionId } else { $null }
        candidateRunId                       = $candBundle.runId
        baselineSourceIdentity               = $baseBundle.sourceIdentity
        candidateSourceIdentity              = $candBundle.sourceIdentity
        canEstablishFixedOrStable            = $false
        promotionEligible                    = $false
        reason                               = "Runs are non-comparable due to mismatched keys: $($compatCheck.mismatchedKeys -join ', ')"
    }
    Write-Output ($out | ConvertTo-Json -Depth 12 -Compress)
    exit 2
}

$allIds = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
foreach ($k in $baseBundle.leaves.Keys) { [void]$allIds.Add($k) }
foreach ($k in $candBundle.leaves.Keys) { [void]$allIds.Add($k) }

$counts = [ordered]@{
    stable                = 0
    regression            = 0
    fixed                 = 0
    persistentFailure     = 0
    differentFailure      = 0
    new                   = 0
    missing               = 0
    notRun                = 0
    blocked               = 0
    skipped               = 0
    timedOut              = 0
    aborted               = 0
    unknown               = 0
    cleanupDefect         = 0
    incompleteUnconfirmed = 0
}

$leafDiffs = New-Object System.Collections.Generic.List[object]
$passBuckets = @('passed', 'passedWithWarnings')
$failBuckets = @('failed', 'blocked')
$newFailingLeaves = 0

foreach ($tid in (@($allIds) | Sort-Object)) {
    $hasB = $baseBundle.leaves.ContainsKey($tid)
    $hasC = $candBundle.leaves.ContainsKey($tid)
    $bLeaf = if ($hasB) { $baseBundle.leaves[$tid] } else { $null }
    $cLeaf = if ($hasC) { $candBundle.leaves[$tid] } else { $null }

    $classification = 'unknown'
    $failureChanged = $false

    if (-not $hasB -and $hasC) {
        $classification = 'new'
        if (-not ($cLeaf.bucket -in $passBuckets) -or $cLeaf.cleanupOutcome -eq 'Failed') {
            $newFailingLeaves++
        }
    }
    elseif ($hasB -and -not $hasC) {
        $classification = 'missing'
    }
    else {
        $bBkt = $bLeaf.bucket
        $cBkt = $cLeaf.bucket

        if ($cLeaf.cleanupOutcome -eq 'Failed' -or ($cLeaf.cleanupOutcome -eq 'Unknown' -and $tid -match '^Project\.Functional Tests\.' -and $candBundle.isComplete)) {
            $classification = 'cleanupDefect'
        }
        elseif ($cBkt -eq 'blocked') {
            $classification = 'blocked'
        }
        elseif ($cBkt -eq 'skipped') {
            $classification = 'skipped'
        }
        elseif ($cBkt -eq 'notRun') {
            $classification = 'notRun'
        }
        elseif ($cBkt -eq 'unknown') {
            $classification = 'unknown'
        }
        elseif ($bBkt -in $passBuckets -and $cBkt -in $passBuckets) {
            if ($candBundle.isComplete -and $baseBundle.isComplete) {
                $classification = 'stable'
            }
            else {
                $classification = 'incompleteUnconfirmed'
            }
        }
        elseif ($bBkt -in $passBuckets -and $cBkt -in $failBuckets) {
            $classification = 'regression'
        }
        elseif ($bBkt -in $failBuckets -and $cBkt -in $passBuckets) {
            if ($candBundle.isComplete) {
                $classification = 'fixed'
            }
            else {
                $classification = 'incompleteUnconfirmed'
            }
        }
        elseif ($bBkt -in $failBuckets -and $cBkt -in $failBuckets) {
            if ($bLeaf.failureSignature -eq $cLeaf.failureSignature) {
                $classification = 'persistentFailure'
            }
            else {
                $classification = 'differentFailure'
                $failureChanged = $true
            }
        }
        elseif ($cBkt -in $passBuckets) {
            $classification = if ($candBundle.isComplete) { 'stable' } else { 'incompleteUnconfirmed' }
        }
        else {
            $classification = 'unknown'
        }
    }

    $counts[$classification]++
    [void]$leafDiffs.Add([pscustomobject]@{
        testId         = $tid
        classification = $classification
        failureChanged = $failureChanged
        baseline       = $bLeaf
        candidate      = $cLeaf
    })
}

$canEstablishFixedOrStable = ($candBundle.isComplete -and $baseBundle.isComplete)
$promotionEligible = (
    $candBundle.isComplete -and
    ($candBundle.status -eq 'passed') -and
    $counts.regression -eq 0 -and
    $counts.persistentFailure -eq 0 -and
    $counts.differentFailure -eq 0 -and
    $counts.missing -eq 0 -and
    $counts.notRun -eq 0 -and
    $counts.blocked -eq 0 -and
    $counts.skipped -eq 0 -and
    $counts.unknown -eq 0 -and
    $counts.cleanupDefect -eq 0 -and
    $counts.incompleteUnconfirmed -eq 0 -and
    $newFailingLeaves -eq 0
)

$overallStatus = if (-not $candBundle.isComplete) {
    'incomplete'
}
elseif ($counts.regression -gt 0 -or $counts.cleanupDefect -gt 0 -or $counts.missing -gt 0) {
    'regression'
}
elseif ($counts.persistentFailure -gt 0 -or $counts.differentFailure -gt 0 -or $counts.blocked -gt 0 -or $counts.skipped -gt 0 -or $counts.notRun -gt 0 -or $counts.unknown -gt 0 -or $newFailingLeaves -gt 0) {
    'failed'
}
elseif ($counts.fixed -gt 0) {
    'fixed'
}
else {
    'stable'
}

$bGit = $baseBundle.sourceIdentity.git
$cGit = $candBundle.sourceIdentity.git
$bDigest = [string](Get-PropOrDefault $bGit 'trackedChangesDigest' (Get-PropOrDefault $bGit 'statusDigest' ''))
$cDigest = [string](Get-PropOrDefault $cGit 'trackedChangesDigest' (Get-PropOrDefault $cGit 'statusDigest' ''))
$sourceChanged = (
    ([string](Get-PropOrDefault $bGit 'commit' '') -ne [string](Get-PropOrDefault $cGit 'commit' '')) -or
    ($bDigest -ne $cDigest) -or
    (($baseBundle.sourceIdentity.moduleDllSha256 | ConvertTo-Json -Compress) -ne ($candBundle.sourceIdentity.moduleDllSha256 | ConvertTo-Json -Compress))
)

$resultObj = [pscustomobject]@{
    schemaVersion                        = 1
    action                               = 'Compare'
    status                               = $overallStatus
    comparable                           = $true
    mismatchedKeys                       = @()
    baselineKind                         = $baselineKind
    diagnosticComparisonToFailedBaseline = $diagnosticComparisonToFailedBaseline
    baselineId                           = if ($null -ne $baselineRefInfo) { $baselineRefInfo.promotionId } else { $null }
    baselineRunId                        = $baseBundle.runId
    baselineStatus                       = $baseBundle.status
    candidateRunId                       = $candBundle.runId
    candidateStatus                      = $candBundle.status
    compatibilityKey                     = $candBundle.compatibilityKey
    sourceOrBinaryChanged                = $sourceChanged
    baselineSourceIdentity               = $baseBundle.sourceIdentity
    candidateSourceIdentity              = $candBundle.sourceIdentity
    canEstablishFixedOrStable            = $canEstablishFixedOrStable
    promotionEligible                    = $promotionEligible
    counts                               = [pscustomobject]$counts
    leaves                               = @($leafDiffs.ToArray())
}

Write-Output ($resultObj | ConvertTo-Json -Depth 12 -Compress)
if ($overallStatus -in @('stable', 'fixed')) { exit 0 } else { exit 1 }
