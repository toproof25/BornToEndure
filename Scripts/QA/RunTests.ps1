<#
.SYNOPSIS
    BornToEndure native QA preflight, isolated execution, finalization, import, and discovery wrapper (Q02/Q03).
.DESCRIPTION
    Resolves UE 5.8 and project build state, validates native AutomationControllerSettings.Groups
    against ExpectedTests.json and live Automation List discovery, blocks asset-authoring writers
    (SetupAssets) and stale binaries, executes compatible children serially in isolated
    create-new directories under Saved/QA/Runs/, enforces deadlines with owned-process-tree
    cleanup, finalizes/enriches atomic RunMetadata.json and Summary.json sidecars (including
    orphan detection without reconstructing missing index.json), imports coordinated UI runs,
    and performs 1-depth metadata-only discovery.
#>
[CmdletBinding()]
param(
    [ValidateSet('Run', 'Import', 'Finalize', 'Discover')]
    [string]$Mode = 'Run',

    [string]$Profile = '',

    [string]$FeaturePreset = 'Pet',

    [string]$Group = '',

    [string[]]$Tests = @(),

    [ValidateSet('Auto', 'NullRHI', 'NormalRHI')]
    [string]$RHI = 'Auto',

    [string]$RunId = '',

    [string]$RunDir = '',

    [string]$RunsRoot = '',

    [string]$BaselinesRoot = '',

    [string]$ProjectPath = '',

    [string]$ManifestPath = '',

    [string]$EngineIniPath = '',

    [int]$DiscoveryTimeoutSeconds = 0,

    [int]$ExecutionTimeoutSeconds = 0,

    [int]$DrainTimeoutSeconds = 0,

    [string]$ImportReportPath = '',

    [string]$ImportLogPath = '',

    [string]$RetryOf = '',

    [ValidateSet('', 'CLI', 'UIImport')]
    [string]$Origin = '',

    [string]$StatusFilter = '',

    [string]$CompatibilityKey = '',

    [switch]$IncludeIncomplete,

    [switch]$IncludeHistorical,

    [int]$Limit = 0,

    [switch]$PreflightOnly,
    [switch]$Build
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)

function Get-UtcIsoString {
    return (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ss.fffZ')
}

function New-RunIdentifier {
    param([string]$Label)
    $cleanLabel = ($Label -replace '[^A-Za-z0-9_-]', '')
    if ([string]::IsNullOrWhiteSpace($cleanLabel)) {
        $cleanLabel = 'Run'
    }
    $stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMddTHHmmssfffZ')
    $guidPart = [guid]::NewGuid().ToString('N').Substring(0, 8)
    return "$stamp-$cleanLabel-$guidPart"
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

# Reuse overlapping Git and fixture inputs only during this invocation's fingerprint snapshot.
$snapshotHashes = @{}
function Get-FileSha256OrNull {
    param([string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path) -or -not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $null
    }
    try {
        $key = [IO.Path]::GetFullPath($Path)
        if (-not $snapshotHashes.ContainsKey($key)) {
            $snapshotHashes[$key] = (Get-FileHash -LiteralPath $key -Algorithm SHA256).Hash.ToLowerInvariant()
        }
        return $snapshotHashes[$key]
    }
    catch {
        return $null
    }
}

function Format-CliArgQuote {
    param([string]$Value)
    return '"' + ($Value -replace '"', '\"') + '"'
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

function Protect-SensitiveText {
    param([AllowNull()][string]$Text)
    if ([string]::IsNullOrWhiteSpace($Text)) {
        return $Text
    }
    $masked = $Text
    $masked = [System.Text.RegularExpressions.Regex]::Replace(
        $masked,
        '(?i)(-(?:AuthToken|Password|Secret|ApiKey|AccessToken|Token)=)("(?:[^"\\]|\\.)*"|\S+)',
        '$1[REDACTED]'
    )
    $masked = [System.Text.RegularExpressions.Regex]::Replace(
        $masked,
        '(?i)\b(Bearer\s+)[A-Za-z0-9\-._~+/]+=*',
        '$1[REDACTED]'
    )
    return $masked
}

function Get-PathVerificationRecord {
    param(
        [AllowNull()][string]$Path,
        [string]$DefaultAbsentReason = 'Artifact not produced'
    )
    if ([string]::IsNullOrWhiteSpace($Path)) {
        return [pscustomobject]@{
            Path         = $null
            Exists       = $false
            AbsentReason = $DefaultAbsentReason
        }
    }
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        return [pscustomobject]@{
            Path         = (Resolve-Path -LiteralPath $Path).Path
            Exists       = $true
            AbsentReason = $null
        }
    }
    return [pscustomobject]@{
        Path         = $null
        Exists       = $false
        AbsentReason = "$DefaultAbsentReason (missing on disk: $Path)"
    }
}

function Build-ManifestTestLookup {
    param($ManifestObj)
    $map = @{}
    if ($null -eq $ManifestObj) { return $map }
    foreach ($entry in @($ManifestObj.automation)) {
        if ($null -ne $entry -and -not [string]::IsNullOrWhiteSpace([string]$entry.nativeId)) {
            $map[[string]$entry.nativeId] = [pscustomobject]@{
                nativeId            = [string]$entry.nativeId
                kind                = 'automation'
                scenarioId          = if ($null -ne $entry.scenarioId) { [string]$entry.scenarioId } else { $null }
                contractRevision    = if ($null -ne $entry.contractRevision) { [int]$entry.contractRevision } else { 1 }
                requiredEnvironment = if ($null -ne $entry.requiredEnvironment) { [string]$entry.requiredEnvironment } else { '' }
                requiredActorLabels = @()
                migrationRole       = if ($null -ne $entry.migrationRole) { [string]$entry.migrationRole } else { $null }
            }
        }
    }
    foreach ($entry in @($ManifestObj.functional)) {
        if ($null -ne $entry -and -not [string]::IsNullOrWhiteSpace([string]$entry.nativeId)) {
            $labels = @()
            if ($entry.PSObject.Properties.Name -contains 'requiredActorLabels' -and $null -ne $entry.requiredActorLabels) {
                $labels = @($entry.requiredActorLabels | ForEach-Object { [string]$_ } | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
            }
            $map[[string]$entry.nativeId] = [pscustomobject]@{
                nativeId            = [string]$entry.nativeId
                kind                = 'functional'
                scenarioId          = if ($null -ne $entry.scenarioId) { [string]$entry.scenarioId } else { $null }
                contractRevision    = if ($null -ne $entry.contractRevision) { [int]$entry.contractRevision } else { 1 }
                requiredEnvironment = if ($null -ne $entry.requiredEnvironment) { [string]$entry.requiredEnvironment } else { 'single PIE with GameInstance and navigation' }
                requiredActorLabels = $labels
                migrationRole       = if ($null -ne $entry.migrationRole) { [string]$entry.migrationRole } else { $null }
            }
        }
    }
    return $map
}

function Resolve-ManifestGroupEntry {
    param(
        [Parameter(Mandatory = $true)]$ManifestObj,
        [Parameter(Mandatory = $true)][string]$GroupName
    )
    foreach ($pname in $ManifestObj.profiles.PSObject.Properties.Name) {
        $pobj = $ManifestObj.profiles.$pname
        foreach ($ch in @($pobj.children)) {
            if ($null -ne $ch -and $ch.group -eq $GroupName) {
                return [pscustomobject]@{
                    ProfileName   = $pname
                    FeaturePreset = $null
                    Child         = $ch
                }
            }
        }
        if ($pobj.PSObject.Properties.Name -contains 'presets' -and $null -ne $pobj.presets) {
            foreach ($prName in $pobj.presets.PSObject.Properties.Name) {
                foreach ($ch in @($pobj.presets.$prName)) {
                    if ($null -ne $ch -and $ch.group -eq $GroupName) {
                        return [pscustomobject]@{
                            ProfileName   = $pname
                            FeaturePreset = $prName
                            Child         = $ch
                        }
                    }
                }
            }
        }
    }
    return $null
}

function Resolve-ManifestProfileChildren {
    param(
        [Parameter(Mandatory = $true)]$ManifestObj,
        [Parameter(Mandatory = $true)][string]$ProfileName,
        [string]$PresetName = 'Pet'
    )
    if (-not ($ManifestObj.profiles.PSObject.Properties.Name -contains $ProfileName)) {
        return $null
    }
    $profObj = $ManifestObj.profiles.$ProfileName
    if ($ProfileName -eq 'Feature' -and ($profObj.PSObject.Properties.Name -contains 'presets') -and $null -ne $profObj.presets) {
        if (-not ($profObj.presets.PSObject.Properties.Name -contains $PresetName)) {
            return [pscustomobject]@{
                Valid         = $false
                Reason        = "Unknown FeaturePreset: $PresetName"
                SelectionName = "Feature-$PresetName"
                Children      = @()
            }
        }
        return [pscustomobject]@{
            Valid         = $true
            Reason        = $null
            SelectionName = "Feature-$PresetName"
            Children      = @($profObj.presets.$PresetName)
        }
    }
    return [pscustomobject]@{
        Valid         = $true
        Reason        = $null
        SelectionName = $ProfileName
        Children      = @($profObj.children)
    }
}

function Get-ExpectedIdsFingerprint {
    param([string[]]$Ids)
    $sorted = @($Ids | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | Sort-Object -Unique)
    return Get-StringSha256 -Text ($sorted -join "`n")
}

function Get-ContractRevisionSummary {
    param(
        [string[]]$Ids,
        [hashtable]$TestLookup
    )
    $pairs = New-Object System.Collections.Generic.List[string]
    $revs = New-Object System.Collections.Generic.List[int]
    foreach ($id in @($Ids | Sort-Object -Unique)) {
        $rev = 1
        if ($null -ne $TestLookup -and $TestLookup.ContainsKey($id)) {
            $rev = [int]$TestLookup[$id].contractRevision
        }
        [void]$pairs.Add("${id}:$rev")
        [void]$revs.Add($rev)
    }
    $maxRev = if ($revs.Count -gt 0) { ($revs | Measure-Object -Maximum).Maximum } else { 1 }
    return [pscustomobject]@{
        maxRevision = $maxRev
        digest      = (Get-StringSha256 -Text ($pairs -join "`n"))
    }
}

function Get-CompatibilityKey {
    param(
        [string]$ScopeLabel,
        [string]$InventoryRevision,
        [string]$ExpectedIdsSha256,
        [string]$ContractRevisionDigest,
        [string]$FixtureContractSha256,
        [string]$TargetName,
        [string]$TargetConfig,
        [string]$TargetPlatform,
        $BuildVersion,
        [string]$World,
        [string]$Map,
        [string]$NetMode,
        [string]$Rhi,
        [string]$DeviceClass = ''
    )
    $engVer = if ($null -ne $BuildVersion) {
        "$($BuildVersion.MajorVersion).$($BuildVersion.MinorVersion).$($BuildVersion.PatchVersion).$($BuildVersion.Changelist)"
    } else {
        'unknown'
    }
    $canonical = @(
        "scope=$ScopeLabel",
        "inv=$InventoryRevision",
        "ids=$ExpectedIdsSha256",
        "crev=$ContractRevisionDigest",
        "fix=$FixtureContractSha256",
        "tgt=$TargetName|$TargetConfig|$TargetPlatform",
        "eng=$engVer",
        "env=$World|$Map|$NetMode|$Rhi|$DeviceClass"
    ) -join ';'
    $hash12 = (Get-StringSha256 -Text $canonical).Substring(0, 12)
    $cleanScope = ($ScopeLabel -replace '[^A-Za-z0-9_-]', '')
    if ([string]::IsNullOrWhiteSpace($cleanScope)) { $cleanScope = 'Scope' }
    $cleanRhi = ($Rhi -replace '[^A-Za-z0-9_-]', '')
    if ([string]::IsNullOrWhiteSpace($cleanRhi)) { $cleanRhi = 'UnknownRHI' }
    return "$cleanScope-$cleanRhi-$hash12"
}

$procTreeCode = @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;

public static class BteProcTree {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Auto)]
    private struct PROCESSENTRY32 {
        public uint dwSize;
        public uint cntUsage;
        public uint th32ProcessID;
        public IntPtr th32DefaultHeapID;
        public uint th32ModuleID;
        public uint cntThreads;
        public uint th32ParentProcessID;
        public int pcPriClassBase;
        public uint dwFlags;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string szExeFile;
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr CreateToolhelp32Snapshot(uint dwFlags, uint th32ProcessID);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Auto)]
    private static extern bool Process32First(IntPtr hSnapshot, ref PROCESSENTRY32 lppe);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Auto)]
    private static extern bool Process32Next(IntPtr hSnapshot, ref PROCESSENTRY32 lppe);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr hObject);

    public static void KillTree(int rootPid) {
        var map = new Dictionary<int, List<int>>();
        IntPtr snap = CreateToolhelp32Snapshot(2, 0);
        if (snap != IntPtr.Zero && snap.ToInt64() != -1) {
            try {
                var pe = new PROCESSENTRY32();
                pe.dwSize = (uint)Marshal.SizeOf(typeof(PROCESSENTRY32));
                if (Process32First(snap, ref pe)) {
                    do {
                        int pid = (int)pe.th32ProcessID;
                        int ppid = (int)pe.th32ParentProcessID;
                        if (!map.ContainsKey(ppid)) map[ppid] = new List<int>();
                        map[ppid].Add(pid);
                    } while (Process32Next(snap, ref pe));
                }
            } finally {
                CloseHandle(snap);
            }
        }
        var toKill = new List<int>();
        Collect(rootPid, map, toKill, new HashSet<int>());
        foreach (int pid in toKill) {
            try {
                using (var p = Process.GetProcessById(pid)) {
                    if (!p.HasExited) { p.Kill(); }
                }
            } catch {}
        }
    }

    private static void Collect(int pid, Dictionary<int, List<int>> map, List<int> outList, HashSet<int> vis) {
        if (!vis.Add(pid)) return;
        List<int> ch;
        if (map.TryGetValue(pid, out ch)) {
            foreach (int c in ch) Collect(c, map, outList, vis);
        }
        outList.Add(pid);
    }
}
'@
if (-not ('BteProcTree' -as [type])) {
    Add-Type -TypeDefinition $procTreeCode
}

function Kill-OwnedProcessTree {
    param([int]$ProcessId)
    if ($ProcessId -le 0) {
        return
    }
    try {
        [BteProcTree]::KillTree($ProcessId)
    }
    catch {
        try {
            Stop-Process -Id $ProcessId -Force -ErrorAction SilentlyContinue
        }
        catch {
        }
    }
}

function Resolve-Ue58EngineRoot {
    param([string]$EngineAssociation)

    if (-not [string]::IsNullOrWhiteSpace($env:BTE_ENGINE_ROOT)) {
        $candidate = $env:BTE_ENGINE_ROOT.Trim()
        if (Test-Path -LiteralPath $candidate -PathType Container) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
        throw "BTE_ENGINE_ROOT does not exist: $candidate"
    }

    if (-not [string]::IsNullOrWhiteSpace($EngineAssociation)) {
        $regPaths = @(
            'HKCU:\Software\Epic Games\Unreal Engine\Builds',
            'HKLM:\SOFTWARE\EpicGames\Unreal Engine\Builds'
        )
        foreach ($rp in $regPaths) {
            if (Test-Path -LiteralPath $rp) {
                $props = Get-ItemProperty -LiteralPath $rp -ErrorAction SilentlyContinue
                if ($null -ne $props -and $props.PSObject.Properties.Name -contains $EngineAssociation) {
                    $val = [string]$props.$EngineAssociation
                    if (-not [string]::IsNullOrWhiteSpace($val) -and (Test-Path -LiteralPath $val -PathType Container)) {
                        return (Resolve-Path -LiteralPath $val).Path
                    }
                }
            }
        }
        $installedKey = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$EngineAssociation"
        if (Test-Path -LiteralPath $installedKey) {
            $props = Get-ItemProperty -LiteralPath $installedKey -ErrorAction SilentlyContinue
            if ($null -ne $props -and $props.PSObject.Properties.Name -contains 'InstalledDirectory') {
                $val = [string]$props.InstalledDirectory
                if (-not [string]::IsNullOrWhiteSpace($val) -and (Test-Path -LiteralPath $val -PathType Container)) {
                    return (Resolve-Path -LiteralPath $val).Path
                }
            }
        }
    }

    $fallback = 'D:\EpicGames\UE_5.8'
    if (Test-Path -LiteralPath $fallback -PathType Container) {
        return (Resolve-Path -LiteralPath $fallback).Path
    }

    throw "Unable to resolve Unreal Engine root for EngineAssociation='$EngineAssociation'. Set BTE_ENGINE_ROOT."
}

function Parse-AutomationControllerGroups {
    param([string]$IniPath)

    if (-not (Test-Path -LiteralPath $IniPath -PathType Leaf)) {
        throw "DefaultEngine.ini not found: $IniPath"
    }

    $lines = [System.IO.File]::ReadAllLines($IniPath)
    $inSection = $false
    $groups = @{}

    foreach ($rawLine in $lines) {
        $line = $rawLine.Trim()
        if ([string]::IsNullOrWhiteSpace($line) -or $line.StartsWith(';') -or $line.StartsWith('#')) {
            continue
        }
        if ($line.StartsWith('[') -and $line.EndsWith(']')) {
            $inSection = ($line -eq '[/Script/AutomationController.AutomationControllerSettings]')
            continue
        }
        if (-not $inSection) {
            continue
        }
        if ($line -match '^\+?Groups=\(Name="([^"]+)",Filters=\((.*)\)\)$') {
            $groupName = $Matches[1]
            $filtersBody = $Matches[2]
            $filterMatches = [System.Text.RegularExpressions.Regex]::Matches(
                $filtersBody,
                '\(Contains="([^"]+)"(?:,MatchFromStart=(true|false))?(?:,MatchFromEnd=(true|false))?\)'
            )
            $filters = @()
            foreach ($fm in $filterMatches) {
                $matchStart = $false
                $matchEnd = $false
                if ($fm.Groups[2].Success) {
                    $matchStart = ($fm.Groups[2].Value -eq 'true')
                }
                if ($fm.Groups[3].Success) {
                    $matchEnd = ($fm.Groups[3].Value -eq 'true')
                }
                $filters += [pscustomobject]@{
                    Contains       = $fm.Groups[1].Value
                    MatchFromStart = $matchStart
                    MatchFromEnd   = $matchEnd
                }
            }
            $groups[$groupName] = $filters
        }
    }

    return $groups
}

function Expand-GroupFiltersAgainstDiscovered {
    param(
        [array]$Filters,
        [string[]]$DiscoveredTests
    )
    $matched = New-Object System.Collections.Generic.List[string]
    $seen = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)

    foreach ($testPath in $DiscoveredTests) {
        foreach ($flt in $Filters) {
            $c = [string]$flt.Contains
            $isMatch = $false
            if ($flt.MatchFromStart -and $flt.MatchFromEnd) {
                $isMatch = ($testPath.StartsWith($c, [System.StringComparison]::OrdinalIgnoreCase) -and $testPath.EndsWith($c, [System.StringComparison]::OrdinalIgnoreCase))
            }
            elseif ($flt.MatchFromStart) {
                $isMatch = $testPath.StartsWith($c, [System.StringComparison]::OrdinalIgnoreCase)
            }
            elseif ($flt.MatchFromEnd) {
                $isMatch = $testPath.EndsWith($c, [System.StringComparison]::OrdinalIgnoreCase)
            }
            else {
                $isMatch = ($testPath.IndexOf($c, [System.StringComparison]::OrdinalIgnoreCase) -ge 0)
            }
            if ($isMatch) {
                if ($seen.Add($testPath)) {
                    [void]$matched.Add($testPath)
                }
                break
            }
        }
    }

    return @($matched | Sort-Object)
}

function Get-GitInfo {
    param([string]$RepoRoot)
    $branch = $null
    $commit = $null
    $dirty = $null
    $statusDigest = $null
    $trackedChangesDigest = $null
    try {
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = 'git.exe'
        $psi.WorkingDirectory = $RepoRoot
        $psi.UseShellExecute = $false
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.CreateNoWindow = $true

        $psi.Arguments = 'rev-parse --abbrev-ref HEAD'
        $p1 = [System.Diagnostics.Process]::Start($psi)
        $branch = ConvertTo-NullIfEmpty ($p1.StandardOutput.ReadToEnd().Trim())
        [void]$p1.WaitForExit(5000)

        $psi.Arguments = 'rev-parse HEAD'
        $p2 = [System.Diagnostics.Process]::Start($psi)
        $commit = ConvertTo-NullIfEmpty ($p2.StandardOutput.ReadToEnd().Trim())
        [void]$p2.WaitForExit(5000)

        $psi.Arguments = 'status --porcelain -uall'
        $p3 = [System.Diagnostics.Process]::Start($psi)
        $st = $p3.StandardOutput.ReadToEnd()
        [void]$p3.WaitForExit(5000)
        $dirty = -not [string]::IsNullOrWhiteSpace($st)
        $statusDigest = Get-StringSha256 -Text $st

        $changeLines = New-Object System.Collections.Generic.List[string]
        if (-not [string]::IsNullOrWhiteSpace($st)) {
            $parsedEntries = New-Object System.Collections.Generic.List[string]
            foreach ($rawEntry in ($st -split "`r?`n")) {
                if ([string]::IsNullOrWhiteSpace($rawEntry) -or $rawEntry.Length -lt 4) { continue }
                $code = $rawEntry.Substring(0, 2)
                $relPath = $rawEntry.Substring(3).Trim()
                if ($relPath -match '^"(.+)"$') { $relPath = $Matches[1] }
                if ($relPath -match ' -> (.+)$') { $relPath = $Matches[1].Trim('"') }
                if ($relPath -like 'Saved/*') { continue }
                $full = Join-Path $RepoRoot ($relPath -replace '/', '\')
                if (Test-Path -LiteralPath $full -PathType Leaf) {
                    $fh = Get-FileSha256OrNull -Path $full
                    [void]$parsedEntries.Add("${code}:${relPath}:$fh")
                }
                else {
                    [void]$parsedEntries.Add("${code}:${relPath}:ABSENT")
                }
            }
            $trackedChangesDigest = Get-StringSha256 -Text ((@($parsedEntries | Sort-Object)) -join "`n")
        }
        else {
            $trackedChangesDigest = Get-StringSha256 -Text 'CLEAN'
        }
    }
    catch {
    }
    return [pscustomobject]@{
        branch               = $branch
        commit               = $commit
        dirty                = $dirty
        statusDigest         = $statusDigest
        trackedChangesDigest = $trackedChangesDigest
    }
}

function Get-ProjectFingerprints {
    param(
        [string]$ProjectRoot,
        [string]$ProjectPath,
        [string]$EngineIniPath,
        [string]$ManifestPath,
        $ManifestObj,
        $FreshnessObj
    )
    $defaultGameIniPath = Join-Path $ProjectRoot 'Config\DefaultGame.ini'
    $fallbackReceiptPath = Join-Path $ProjectRoot 'Binaries\Win64\BornToEndureEditor.target'
    $effectiveReceiptPath = if ($null -ne $FreshnessObj -and -not [string]::IsNullOrWhiteSpace([string]$FreshnessObj.ReceiptPath)) {
        [string]$FreshnessObj.ReceiptPath
    } elseif (Test-Path -LiteralPath $fallbackReceiptPath -PathType Leaf) {
        $fallbackReceiptPath
    } else { $null }
    $uprojectSha = Get-FileSha256OrNull -Path $ProjectPath
    $engineIniSha = Get-FileSha256OrNull -Path $EngineIniPath
    $gameIniSha = Get-FileSha256OrNull -Path $defaultGameIniPath
    $manifestSha = Get-FileSha256OrNull -Path $ManifestPath
    $receiptSha = Get-FileSha256OrNull -Path $effectiveReceiptPath
    $moduleSha = if ($null -ne $FreshnessObj -and $null -ne $FreshnessObj.ModuleSha256 -and $FreshnessObj.ModuleSha256.Count -gt 0) {
        $FreshnessObj.ModuleSha256
    } else {
        $fallbackMods = @{}
        foreach ($relDll in @('Binaries/Win64/UnrealEditor-BornToEndure.dll', 'Binaries/Win64/UnrealEditor-BornToEndurePetAITests.dll')) {
            $fullDll = Join-Path $ProjectRoot ($relDll -replace '/', '\')
            if (Test-Path -LiteralPath $fullDll -PathType Leaf) {
                $fallbackMods[$relDll] = Get-FileSha256OrNull -Path $fullDll
            }
        }
        $fallbackMods
    }

    $fixtureScopeJson = if ($null -ne $ManifestObj -and ($ManifestObj.PSObject.Properties.Name -contains 'fixtureScope')) {
        $ManifestObj.fixtureScope | ConvertTo-Json -Depth 12 -Compress
    } else { '' }
    $fixtureContractSha = Get-StringSha256 -Text (@($engineIniSha, $gameIniSha, $fixtureScopeJson) -join '|')

    $fixtureInputEntries = New-Object System.Collections.Generic.List[string]
    if ($null -ne $ManifestObj -and $null -ne $ManifestObj.sourceSnapshot -and $null -ne $ManifestObj.sourceSnapshot.inputSha256) {
        foreach ($prop in ($ManifestObj.sourceSnapshot.inputSha256.PSObject.Properties | Sort-Object Name)) {
            $rel = [string]$prop.Name
            $full = Join-Path $ProjectRoot ($rel -replace '/', '\')
            $liveSha = Get-FileSha256OrNull -Path $full
            [void]$fixtureInputEntries.Add("${rel}:$liveSha")
        }
    }
    $fixtureInputsSha = if ($fixtureInputEntries.Count -gt 0) {
        Get-StringSha256 -Text ($fixtureInputEntries -join "`n")
    } else { $null }

    return [pscustomobject]@{
        uprojectSha256         = $uprojectSha
        defaultEngineIniSha256 = $engineIniSha
        defaultGameIniSha256   = $gameIniSha
        expectedTestsSha256    = $manifestSha
        receiptSha256          = $receiptSha
        moduleDllSha256        = $moduleSha
        fixtureContractSha256  = $fixtureContractSha
        fixtureInputsSha256    = $fixtureInputsSha
    }
}

function Test-RunnerProcessAlive {
    param($MetaObj)
    if ($null -eq $MetaObj -or -not ($MetaObj.PSObject.Properties.Name -contains 'runnerProcess') -or $null -eq $MetaObj.runnerProcess) {
        return [pscustomobject]@{ Alive = $null; State = 'NoProcessRecord' }
    }
    $rp = $MetaObj.runnerProcess
    if ($null -eq $rp.pid) {
        return [pscustomobject]@{ Alive = $null; State = 'NoPid' }
    }
    $metaMachine = if ($null -ne $MetaObj.host) { [string]$MetaObj.host.machineName } else { '' }
    if (-not [string]::IsNullOrWhiteSpace($metaMachine) -and $metaMachine -ne $env:COMPUTERNAME) {
        return [pscustomobject]@{ Alive = $null; State = 'RemoteHost' }
    }
    try {
        $proc = Get-Process -Id ([int]$rp.pid) -ErrorAction SilentlyContinue
        if ($null -eq $proc) {
            return [pscustomobject]@{ Alive = $false; State = 'Exited' }
        }
        if (-not [string]::IsNullOrWhiteSpace([string]$rp.startedUtc)) {
            $metaStart = [datetime]::Parse([string]$rp.startedUtc, $null, [System.Globalization.DateTimeStyles]::RoundtripKind).ToUniversalTime()
            $procStart = $proc.StartTime.ToUniversalTime()
            if (($procStart - $metaStart).TotalSeconds -gt 60) {
                return [pscustomobject]@{ Alive = $false; State = 'PidRecycled' }
            }
        }
        return [pscustomobject]@{ Alive = $true; State = 'Running' }
    }
    catch {
        return [pscustomobject]@{ Alive = $null; State = 'ProbeError' }
    }
}

function Resolve-RetryFirstFailure {
    param(
        [AllowNull()][string]$RetryOfId,
        [string]$RunsRootPath
    )
    if ([string]::IsNullOrWhiteSpace($RetryOfId) -or [string]::IsNullOrWhiteSpace($RunsRootPath)) {
        return $null
    }
    $chain = New-Object System.Collections.Generic.List[string]
    $visited = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    $cur = $RetryOfId
    $firstFailureCandidate = $null
    while (-not [string]::IsNullOrWhiteSpace($cur) -and $visited.Add($cur) -and $chain.Count -lt 25) {
        [void]$chain.Add($cur)
        $cDir = Join-Path $RunsRootPath $cur
        $cMetaPath = Join-Path $cDir 'RunMetadata.json'
        $cSumPath = Join-Path $cDir 'Summary.json'
        $cMeta = $null
        $cSum = $null
        if (Test-Path -LiteralPath $cMetaPath -PathType Leaf) {
            try { $cMeta = ([System.IO.File]::ReadAllText($cMetaPath, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json } catch {}
        }
        if (Test-Path -LiteralPath $cSumPath -PathType Leaf) {
            try { $cSum = ([System.IO.File]::ReadAllText($cSumPath, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json } catch {}
        }
        $st = if ($null -ne $cSum) { [string]$cSum.status } else { 'unknown' }
        if ($st -in @('failed', 'blocked', 'incomplete', 'timedOut', 'aborted')) {
            $firstFailureCandidate = [pscustomobject]@{
                runId       = $cur
                status      = $st
                reason      = if ($null -ne $cSum) { [string]$cSum.reason } else { $null }
                summaryPath = if (Test-Path -LiteralPath $cSumPath -PathType Leaf) { $cSumPath } else { $null }
                reportPath  = if ($null -ne $cSum -and $null -ne $cSum.paths) { $cSum.paths.reportPath } else { $null }
                logPath     = if ($null -ne $cSum -and $null -ne $cSum.paths) { $cSum.paths.logPath } else { $null }
                failures    = if ($null -ne $cSum -and ($cSum.PSObject.Properties.Name -contains 'failures')) { @($cSum.failures) } else { @() }
            }
        }
        $next = if ($null -ne $cMeta -and ($cMeta.PSObject.Properties.Name -contains 'retryOf')) { [string]$cMeta.retryOf } else { $null }
        $cur = $next
    }
    $orderedChain = @($chain.ToArray())
    [Array]::Reverse($orderedChain)
    return [pscustomobject]@{
        immediateRetryOf = $RetryOfId
        retryChain       = $orderedChain
        firstFailure     = $firstFailureCandidate
    }
}

function Test-BuildFreshness {
    param(
        [string]$ProjectRoot,
        [string]$UprojectPath,
        [string]$EngineRoot,
        [switch]$BuiltByUbt
    )
    $result = [pscustomobject]@{
        IsFresh          = $false
        Reason           = ''
        BuildVersion     = $null
        ReceiptPath      = $null
        ReceiptTimestamp = $null
        ModuleSha256     = @{}
    }

    $buildVerPath = Join-Path $EngineRoot 'Engine\Build\Build.version'
    $cmdExePath = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    if (-not (Test-Path -LiteralPath $buildVerPath -PathType Leaf)) {
        $result.Reason = "Missing Engine Build.version: $buildVerPath"
        return $result
    }
    if (-not (Test-Path -LiteralPath $cmdExePath -PathType Leaf)) {
        $result.Reason = "Missing UnrealEditor-Cmd.exe: $cmdExePath"
        return $result
    }
    $result.BuildVersion = Get-Content -LiteralPath $buildVerPath -Raw -Encoding UTF8 | ConvertFrom-Json

    $receiptPath = Join-Path $ProjectRoot 'Binaries\Win64\BornToEndureEditor.target'
    if (-not (Test-Path -LiteralPath $receiptPath -PathType Leaf)) {
        $result.Reason = "Missing editor target receipt: $receiptPath"
        return $result
    }
    $result.ReceiptPath = $receiptPath
    $receipt = Get-Content -LiteralPath $receiptPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($receipt.TargetName -ne 'BornToEndureEditor' -or $receipt.Platform -ne 'Win64' -or
        $receipt.Configuration -ne 'Development' -or $null -eq $receipt.Version) {
        $result.Reason = "Invalid Development Editor receipt: $receiptPath"
        return $result
    }

    $dlls = @(
        (Join-Path $ProjectRoot 'Binaries\Win64\UnrealEditor-BornToEndure.dll'),
        (Join-Path $ProjectRoot 'Binaries\Win64\UnrealEditor-BornToEndurePetAITests.dll')
    )
    $oldestBinaryUtc = [datetime]::MaxValue
    $moduleTimes = @{}
    foreach ($dll in $dlls) {
        if (-not (Test-Path -LiteralPath $dll -PathType Leaf)) {
            $result.Reason = "Missing compiled module DLL: $dll"
            return $result
        }
        $fi = Get-Item -LiteralPath $dll
        $moduleTimes[$fi.BaseName.Substring('UnrealEditor-'.Length)] = $fi.LastWriteTimeUtc
        if ($fi.Length -le 0) {
            $result.Reason = "Empty compiled module DLL: $dll"
            return $result
        }
        if ($fi.LastWriteTimeUtc -lt $oldestBinaryUtc) {
            $oldestBinaryUtc = $fi.LastWriteTimeUtc
        }
        $rel = $dll.Substring($ProjectRoot.Length + 1).Replace('\', '/')
        $result.ModuleSha256[$rel] = Get-FileSha256OrNull -Path $dll
    }
    $receiptUtc = (Get-Item -LiteralPath $receiptPath).LastWriteTimeUtc
    $result.ReceiptTimestamp = $receiptUtc.ToString('yyyy-MM-ddTHH:mm:ss.fffZ')

    if ($null -ne $receipt.Version -and $null -ne $result.BuildVersion) {
        if ([int]$receipt.Version.MajorVersion -ne [int]$result.BuildVersion.MajorVersion -or
            [int]$receipt.Version.MinorVersion -ne [int]$result.BuildVersion.MinorVersion) {
            $result.Reason = "Engine version mismatch between Build.version and BornToEndureEditor.target"
            return $result
        }
    }

    # Only UBT knows the dependency graph. Without a build, screen shared inputs conservatively.
    if (-not $BuiltByUbt) {
        $sourceDir = Join-Path $ProjectRoot 'Source'
        $inputs = @(Get-Item -LiteralPath $UprojectPath)
        $inputs += Get-ChildItem -LiteralPath $sourceDir -Recurse -File -Include *.h, *.cpp, *.cs, *.inl
        foreach ($inputFile in $inputs) {
            $limit = $oldestBinaryUtc
            if ($inputFile.Extension -eq '.cpp') {
                $module = $inputFile.FullName.Substring($sourceDir.Length + 1).Split('\')[0]
                if ($moduleTimes.ContainsKey($module)) { $limit = $moduleTimes[$module] }
            }
            if ($inputFile.LastWriteTimeUtc -gt $limit) {
                $result.Reason = "Source/build mismatch: '$($inputFile.FullName)' is newer than the applicable module output. Coordinate one incremental -Build run."
                return $result
            }
        }
    }

    $result.IsFresh = $true
    return $result
}

function Write-RunResult {
    param($Envelope, $Summary, [object[]]$Leaves = @())
    if (!$Leaves.Count) { $Leaves = @($Summary) }
    $details = [ordered]@{
        buildStatus = $buildStatus
        freshness = if (!$freshness.IsFresh) { 'blocked' } elseif ($Build) { 'UBT' } else { 'timestampCheck' }
        counts = $Summary.counts
    }
    foreach ($field in 'assertionsOutcome','cleanupOutcome') {
        $details[$field] = (@($Leaves.$field | Select-Object -Unique) -join ',')
    }
    foreach ($field in 'warningsCount','errorsCount') {
        $details[$field] = if ($Leaves[0].PSObject.Properties[$field]) {
            ($Leaves | Measure-Object -Property $field -Sum).Sum
        } else { $null }
    }
    foreach ($field in 'missing','extra','duplicate','uncompletedStarts','logReconcileErrors') {
        $total = 0
        foreach ($leaf in $Leaves) {
            if (!$leaf.reportValid) { $total = $null; break }
            $total += @($leaf.ids.$field).Count
        }
        $details[$field] = $total
    }
    $details['failureIds'] = @($Leaves | ForEach-Object {
        if ($_.PSObject.Properties['failures']) { $_.failures | ForEach-Object { $_.testId } }
    } | Select-Object -Unique -First 5)
    $Envelope | Add-Member -NotePropertyMembers $details
    $Envelope | ConvertTo-Json -Depth 5 -Compress
}

function Invoke-ProcessWithWatchdog {
    param(
        [Parameter(Mandatory = $true)][string]$Executable,
        [Parameter(Mandatory = $true)][string]$Arguments,
        [Parameter(Mandatory = $true)][string]$WorkingDirectory,
        [string]$LogPathToMonitor = '',
        [int]$RunTimeoutSeconds = 180,
        [int]$DrainTimeoutSeconds = 30,
        [bool]$IsDiscovery = $false
    )
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $Executable
    $psi.Arguments = $Arguments
    $psi.WorkingDirectory = $WorkingDirectory
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    # UE can spawn SDK probes that inherit stdout. Keep the runner's JSON stream isolated.
    $psi.RedirectStandardOutput = $true

    $proc = $null
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $drainSw = $null
    $timedOut = $false
    $timeoutStage = $null
    $aborted = $false
    $exitCode = $null
    $drainPattern = if ($IsDiscovery) { 'TEST COMPLETE\. EXIT CODE:|Automation Test Queue Empty' } else { 'TEST COMPLETE\. EXIT CODE:|Engine exit requested' }

    try {
        $proc = [System.Diagnostics.Process]::Start($psi)
        $proc.BeginOutputReadLine()
        while (-not $proc.WaitForExit(500)) {
            if ($null -eq $drainSw -and -not [string]::IsNullOrWhiteSpace($LogPathToMonitor) -and (Test-Path -LiteralPath $LogPathToMonitor -PathType Leaf)) {
                try {
                    $fs = New-Object System.IO.FileStream($LogPathToMonitor, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
                    $sr = New-Object System.IO.StreamReader($fs)
                    $tailLen = [Math]::Min($fs.Length, 16384)
                    if ($tailLen -gt 0) {
                        [void]$fs.Seek(-$tailLen, [System.IO.SeekOrigin]::End)
                        $tailText = $sr.ReadToEnd()
                        if ($tailText -match $drainPattern) {
                            $drainSw = [System.Diagnostics.Stopwatch]::StartNew()
                        }
                    }
                    $sr.Dispose()
                    $fs.Dispose()
                }
                catch {
                }
            }

            if ($null -ne $drainSw) {
                if ($drainSw.Elapsed.TotalSeconds -ge $DrainTimeoutSeconds) {
                    $timedOut = $true
                    $timeoutStage = 'Drain'
                    Kill-OwnedProcessTree -ProcessId $proc.Id
                    [void]$proc.WaitForExit(3000)
                    break
                }
            }
            elseif ($sw.Elapsed.TotalSeconds -ge $RunTimeoutSeconds) {
                $timedOut = $true
                $timeoutStage = 'Execution'
                Kill-OwnedProcessTree -ProcessId $proc.Id
                [void]$proc.WaitForExit(3000)
                break
            }
        }
        if (-not $timedOut -and $proc.HasExited) {
            $exitCode = $proc.ExitCode
        }
    }
    catch [System.Management.Automation.PipelineStoppedException] {
        $aborted = $true
        if ($null -ne $proc -and -not $proc.HasExited) {
            Kill-OwnedProcessTree -ProcessId $proc.Id
            [void]$proc.WaitForExit(3000)
        }
    }
    finally {
        if ($null -ne $proc -and -not $timedOut -and -not $proc.HasExited) {
            $aborted = $true
            Kill-OwnedProcessTree -ProcessId $proc.Id
            [void]$proc.WaitForExit(3000)
        }
        $sw.Stop()
        if ($null -ne $proc) {
            $proc.Dispose()
        }
    }

    return [pscustomobject]@{
        ExitCode        = $exitCode
        TimedOut        = $timedOut
        TimeoutStage    = $timeoutStage
        Aborted         = $aborted
        DurationSeconds = [Math]::Round($sw.Elapsed.TotalSeconds, 3)
    }
}

function Parse-DiscoveryLog {
    param([string]$LogPath)
    $res = [pscustomobject]@{
        Valid           = $false
        WorkerResponded = $false
        ListCompleted   = $false
        FoundCount      = 0
        Tests           = @()
        Reason          = ''
    }
    if (-not (Test-Path -LiteralPath $LogPath -PathType Leaf)) {
        $res.Reason = "Discovery log missing: $LogPath"
        return $res
    }

    $lines = [System.IO.File]::ReadAllLines($LogPath)
    $collecting = $false
    $list = New-Object System.Collections.Generic.List[string]

    foreach ($line in $lines) {
        if ($line -match 'LogAutomationController:\s+Received FindWorkersResponseMessage') {
            $res.WorkerResponded = $true
        }
        if ($line -match 'LogAutomationController:\s+Received RequestTestsReplyCompleteMessage') {
            $res.ListCompleted = $true
        }
        if ($line -match 'LogAutomationCommandLine:\s+Display:\s+Found\s+(\d+)\s+Automation Tests') {
            $res.FoundCount = [int]$Matches[1]
            $collecting = $true
            continue
        }
        if ($collecting) {
            if ($line -match "LogAutomationCommandLine:\s+Display:\s+\t'([^']+)'") {
                [void]$list.Add($Matches[1])
            }
            elseif ($line -match 'LogAutomationCommandLine:\s+Display:\s+\.\.\.Automation Test Queue Empty') {
                $collecting = $false
            }
        }
    }

    $res.Tests = @($list.ToArray())
    if (-not $res.WorkerResponded) {
        $res.Reason = 'Worker did not respond during discovery (FindWorkersResponseMessage absent)'
        return $res
    }
    if (-not $res.ListCompleted -or $res.Tests.Count -le 0) {
        $res.Reason = 'Discovery returned zero tests or incomplete test list'
        return $res
    }

    $res.Valid = $true
    return $res
}

function Parse-ExecutionAndReport {
    param(
        [string]$RunId,
        [AllowNull()][string]$LogPath,
        [AllowNull()][string]$ReportPath,
        [string[]]$ExpectedIds,
        [bool]$TimedOut,
        [AllowNull()][string]$TimeoutStage,
        [bool]$Aborted,
        [Nullable[int]]$ExitCode,
        [bool]$RequiresPIE,
        [Nullable[int]]$DiscoveredCount,
        [Nullable[int]]$SelectedPreflightCount,
        [bool]$IsUIImport = $false,
        [hashtable]$ManifestTestLookup = $null,
        [AllowNull()][string]$RetryOfId = $null,
        [AllowNull()]$RetryResolution = $null,
        [bool]$IsOrphaned = $false
    )

    $logCheck = Get-PathVerificationRecord -Path $LogPath -DefaultAbsentReason 'Execution.log not produced'
    $reportCheck = Get-PathVerificationRecord -Path $ReportPath -DefaultAbsentReason $(if ($IsUIImport) { 'Default Editor session lacked -ReportExportPath export; UI-only incomplete evidence' } else { 'index.json not produced' })
    $logExists = $logCheck.Exists
    $reportExists = $reportCheck.Exists
    $resolvedLogPath = $logCheck.Path
    $resolvedReportPath = $reportCheck.Path

    $testCompleteFound = $false
    $reportExportLogged = $false
    $stopSessionLogged = $false
    $quitExitCode = $null
    $quitClean = $false
    $crashDetected = $false
    $crashLogLine = $null
    $workerLost = $false
    $workerResponded = $false
    $pieFallbackDetected = $false
    $logSelectedCount = $null
    $logDiscoveredCount = $null
    $sendRunTestCount = 0
    $startedIds = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    $completedIds = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    $startedLines = @{}
    $completedEvents = @{}
    $q01TerminalStates = @{}
    $firstErrorLines = @{}
    $globalFirstErrorLine = $null

    if ($logExists) {
        $lines = [System.IO.File]::ReadAllLines($resolvedLogPath)
        for ($i = 0; $i -lt $lines.Count; $i++) {
            $lineNo = $i + 1
            $line = $lines[$i]
            if ($line -match 'LogAutomationController:\s+Received FindWorkersResponseMessage') {
                $workerResponded = $true
            }
            if ($line -match 'LogAutomationController:\s+(\d+)\s+tests available') {
                $workerResponded = $true
                $logDiscoveredCount = [int]$Matches[1]
            }
            if ($line -match 'LogAutomationController:.*(?:Lost connection|Worker.*lost|No automation workers|GameInstanceLostTimer|Stopping automation tests due to lost worker)') {
                $workerLost = $true
            }
            if ($line -match 'LogAutomationCommandLine:\s+Display:\s+Found\s+(\d+)\s+automation tests based on') {
                $logSelectedCount = [int]$Matches[1]
            }
            if ($line -match 'LogAutomationController:\s+Sending RunTest\s+') {
                $sendRunTestCount++
            }
            if ($line -match 'LogAutomationController:\s+Display:\s+Test Started\.\s+Name=\{[^}]*\}\s+Path=\{([^}]+)\}') {
                [void]$startedIds.Add($Matches[1])
                if (-not $startedLines.ContainsKey($Matches[1])) {
                    $startedLines[$Matches[1]] = $lineNo
                }
            }
            if ($line -match 'LogAutomationController:\s+Display:\s+Test Completed\.\s+Result=\{([^}]*)\}\s+Name=\{[^}]*\}\s+Path=\{([^}]+)\}') {
                [void]$completedIds.Add($Matches[2])
                $completedEvents[$Matches[2]] = [pscustomobject]@{
                    result     = $Matches[1]
                    lineNumber = $lineNo
                }
            }
            if ($line -match '\[PetAIQ01\]\s+Phase=Terminal\b.*TestId="([^"]+)".*Outcome=([A-Za-z]+)\s+Assertions=([A-Za-z]+)\s+Cleanup=([A-Za-z]+)') {
                $q01TerminalStates[$Matches[1]] = [pscustomobject]@{
                    Outcome    = $Matches[2]
                    Assertions = $Matches[3]
                    Cleanup    = $Matches[4]
                    LineNumber = $lineNo
                }
            }
            if ($line -match 'Running\s+\S+\s+in Editor World|WorldType=2\s+PIEInstance=-1') {
                if ($RequiresPIE) {
                    $pieFallbackDetected = $true
                }
            }
            if ($line -match 'LogAutomationCommandLine:\s+Display:\s+\*\*\*\* TEST COMPLETE\. EXIT CODE:\s*(-?\d+)\s+\*\*\*\*') {
                $testCompleteFound = $true
                $quitExitCode = [int]$Matches[1]
            }
            if ($line -match 'LogAutomationController:\s+(?:Display:\s+Successfully wrote json results file!|Exported report to)') {
                $reportExportLogged = $true
            }
            if ($line -match 'LogAutomationController:\s+Sending StopTestSession|LogAutomationWorker:\s+Received StopTestSession') {
                $stopSessionLogged = $true
            }
            if ($line -match 'Engine exit requested|FPlatformMisc::RequestExitWithStatus|LogExit:\s+Exiting\.|Log file closed') {
                $quitClean = $true
            }
            if ($line -match '=== Critical error: ===|LogWindows:\s+Error:\s+=== Critical error|Fatal error:|Assertion failed:') {
                $crashDetected = $true
                if ($null -eq $crashLogLine) { $crashLogLine = $lineNo }
            }
            if ($line -match ':\s*Error:\s|LogAutomationController:\s+Error:|LogFunctionalTest:\s+Error:') {
                if ($null -eq $globalFirstErrorLine) { $globalFirstErrorLine = $lineNo }
                foreach ($activeId in $startedIds) {
                    if (-not $completedIds.Contains($activeId) -and -not $firstErrorLines.ContainsKey($activeId)) {
                        $firstErrorLines[$activeId] = $lineNo
                    }
                }
            }
        }
        if (-not $workerResponded -and $logExists) {
            $workerLost = $true
        }
        if ($null -eq $logSelectedCount -and $IsUIImport -and $sendRunTestCount -gt 0) {
            $logSelectedCount = $sendRunTestCount
        }
    }

    $reportObj = $null
    $reportValid = $false
    $schemaValid = $false
    $reportError = $null
    $nativeTotalMismatch = $false
    $nativeTotalMismatchReasons = New-Object System.Collections.Generic.List[string]
    $deviceClass = $null
    $distinctDevices = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)

    if ($reportExists) {
        try {
            $raw = [System.IO.File]::ReadAllText($resolvedReportPath, [System.Text.Encoding]::UTF8)
            $reportObj = $raw | ConvertFrom-Json
            $reqTop = @('tests', 'succeeded', 'failed', 'notRun', 'inProcess')
            $missingTop = @($reqTop | Where-Object { -not ($reportObj.PSObject.Properties.Name -contains $_) })
            if ($null -eq $reportObj -or $missingTop.Count -gt 0 -or -not ($reportObj.tests -is [System.Array] -or $reportObj.tests -is [System.Collections.IList])) {
                $reportError = if ($missingTop.Count -gt 0) {
                    "Unknown or incomplete index.json schema (missing: $($missingTop -join ', '))"
                } else {
                    'index.json missing tests[] array'
                }
            }
            else {
                $schemaValid = $true
                $reportValid = $true
                if ($reportObj.PSObject.Properties.Name -contains 'devices' -and $null -ne $reportObj.devices) {
                    foreach ($dev in @($reportObj.devices)) {
                        $devInstId = Get-PropOrDefault $dev 'instance' $null
                        if ($null -ne $devInstId) { [void]$distinctDevices.Add([string]$devInstId) }
                        if ($null -eq $deviceClass) {
                            $deviceClass = (@(
                                [string](Get-PropOrDefault $dev 'platform' ''),
                                [string](Get-PropOrDefault $dev 'renderMode' ''),
                                [string](Get-PropOrDefault $dev 'rHI' ''),
                                [string](Get-PropOrDefault $dev 'gPU' '')
                            ) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }) -join '|'
                            if ([string]::IsNullOrWhiteSpace($deviceClass)) { $deviceClass = $null }
                        }
                    }
                }
            }
        }
        catch {
            $reportError = "Malformed or truncated index.json: $($_.Exception.Message)"
        }
    }
    else {
        $reportError = $reportCheck.AbsentReason
    }

    $passed = if ($reportValid) { 0 } else { $null }
    $passedWithWarnings = if ($reportValid) { 0 } else { $null }
    $failed = if ($reportValid) { 0 } else { $null }
    $blocked = if ($reportValid) { 0 } else { $null }
    $skipped = if ($reportValid) { 0 } else { $null }
    $notRun = if ($reportValid) { 0 } else { $null }
    $unknown = if ($reportValid) { 0 } else { $null }

    $rawSuccessClean = 0
    $rawSuccessWarn = 0
    $rawFailed = 0
    $rawSkipped = 0
    $rawNotRun = 0
    $rawInProcess = 0
    $rawOther = 0

    $executedIds = New-Object System.Collections.Generic.List[string]
    $seenReportKeys = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    $seenReportIds = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    $duplicateIds = New-Object System.Collections.Generic.List[string]
    $failures = New-Object System.Collections.Generic.List[object]
    $leafOutcomes = @{}
    $warningsTotal = if ($reportValid) { 0 } else { $null }
    $errorsTotal = if ($reportValid) { 0 } else { $null }
    $cleanupFailedLeaves = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    $cleanupPassedCount = 0
    $cleanupFailedCount = 0
    $cleanupUnknownCount = 0
    $anyRequiresLifecycle = $false

    if ($reportValid) {
        $testsArr = @($reportObj.tests)
        for ($ti = 0; $ti -lt @($testsArr).Count; $ti++) {
            $t = $testsArr[$ti]
            $tp = [string](Get-PropOrDefault $t 'fullTestPath' '')
            $state = [string](Get-PropOrDefault $t 'state' 'Unknown')
            $wRaw = Get-PropOrDefault $t 'warnings' $null
            $eRaw = Get-PropOrDefault $t 'errors' $null
            $w = if ($null -ne $wRaw) { [int]$wRaw } else { 0 }
            $e = if ($null -ne $eRaw) { [int]$eRaw } else { 0 }

            # Raw native tally before deduplication for mismatch checks against top-level totals
            if ($state -eq 'Success') {
                if ($w -gt 0) { $rawSuccessWarn++ } else { $rawSuccessClean++ }
            }
            elseif ($state -eq 'Fail' -or $state -eq 'Error') { $rawFailed++ }
            elseif ($state -eq 'Skipped') { $rawSkipped++ }
            elseif ($state -eq 'NotRun') { $rawNotRun++ }
            elseif ($state -eq 'InProcess') { $rawInProcess++ }
            else { $rawOther++ }

            $devInst = if (($t.PSObject.Properties.Name -contains 'deviceInstance') -and $null -ne $t.deviceInstance -and @($t.deviceInstance).Count -gt 0) {
                (@($t.deviceInstance) | Sort-Object) -join ','
            } else { 'default' }
            $dedupKey = "$tp|$devInst"
            if ([string]::IsNullOrWhiteSpace($tp)) {
                $unknown++
                [void]$failures.Add([pscustomobject]@{
                    testId           = '<missing-fullTestPath>'
                    state            = 'Unknown'
                    outcomeBucket    = 'unknown'
                    assertionOutcome = 'Unknown'
                    cleanupOutcome   = 'Unknown'
                    attempt          = $RunId
                    expected         = 'non-empty fullTestPath'
                    actual           = 'empty'
                    firstError       = "Test entry [$ti] missing fullTestPath"
                    eventLocation    = [pscustomobject]@{ reportPath = $resolvedReportPath; testIndex = $ti; entryIndex = $null; filename = $null; lineNumber = $null }
                    logLocation      = $null
                })
                continue
            }
            if (-not $seenReportKeys.Add($dedupKey)) {
                [void]$duplicateIds.Add($tp)
                continue
            }
            [void]$seenReportIds.Add($tp)
            [void]$executedIds.Add($tp)

            $warningsTotal += $w
            $errorsTotal += $e

            $metaInfo = if ($null -ne $ManifestTestLookup -and $ManifestTestLookup.ContainsKey($tp)) { $ManifestTestLookup[$tp] } else { $null }
            $requiredLabels = if ($null -ne $metaInfo) { @($metaInfo.requiredActorLabels) } else { @() }
            $requiresLifecycle = ($tp -match '^Project\.Functional Tests\.' -or ($null -ne $metaInfo -and $metaInfo.kind -eq 'functional'))
            if ($requiresLifecycle) { $anyRequiresLifecycle = $true }

            # Inspect entries[] for errors, warnings, required-fixture skips, and structured tokens
            $firstErrMsg = $null
            $firstErrLoc = $null
            $firstWarnMsg = $null
            $firstWarnLoc = $null
            $requiredFixtureMissingReason = $null
            $requiredFixtureEventLoc = $null
            $tokenAssertions = $null
            $tokenCleanup = $null
            $tokenOutcome = $null

            $entriesArr = if (($t.PSObject.Properties.Name -contains 'entries') -and $null -ne $t.entries) { @($t.entries) } else { @() }
            for ($ei = 0; $ei -lt @($entriesArr).Count; $ei++) {
                $entry = $entriesArr[$ei]
                $evObj = Get-PropOrDefault $entry 'event' $null
                if ($null -eq $evObj) { continue }
                $evType = [string](Get-PropOrDefault $evObj 'type' '')
                $evMsg = [string](Get-PropOrDefault $evObj 'message' '')
                $rawLineNo = Get-PropOrDefault $entry 'lineNumber' $null
                $loc = [pscustomobject]@{
                    reportPath = $resolvedReportPath
                    testIndex  = $ti
                    entryIndex = $ei
                    filename   = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $entry 'filename' ''))
                    lineNumber = if ($null -ne $rawLineNo -and [int]$rawLineNo -ge 0) { [int]$rawLineNo } else { $null }
                }

                if ($evType -eq 'Error' -and $null -eq $firstErrMsg) {
                    $firstErrMsg = $evMsg
                    $firstErrLoc = $loc
                }
                elseif ($evType -eq 'Warning' -and $null -eq $firstWarnMsg) {
                    $firstWarnMsg = $evMsg
                    $firstWarnLoc = $loc
                }

                if ($evMsg -match 'Assertions=([A-Za-z]+)') { $tokenAssertions = $Matches[1] }
                if ($evMsg -match 'Cleanup=([A-Za-z]+)') { $tokenCleanup = $Matches[1] }
                if ($evMsg -match 'Outcome=([A-Za-z]+)') { $tokenOutcome = $Matches[1] }

                $isSkipToken = ($evMsg -match '(?i)(?:RequiredFixtureMissing|MissingFixture|Stage=Skipped|Outcome=Skipped|Assertions=NotRun|required label .* absent|필수 .* 누락|부재)')
                $mentionsMissingLabel = $false
                foreach ($lbl in $requiredLabels) {
                    if ($evMsg -match [System.Text.RegularExpressions.Regex]::Escape($lbl) -and
                        $evMsg -match '(?i)(?:absent|missing|not found|skipped|누락|부재|없음)') {
                        $mentionsMissingLabel = $true
                        break
                    }
                }
                if (($isSkipToken -or $mentionsMissingLabel) -and $null -eq $requiredFixtureMissingReason) {
                    $requiredFixtureMissingReason = $evMsg
                    $requiredFixtureEventLoc = $loc
                }
            }

            $q01Rec = if ($q01TerminalStates.ContainsKey($tp)) { $q01TerminalStates[$tp] } else { $null }
            $logLineMatch = if ($null -ne $q01Rec) {
                $q01Rec.LineNumber
            } elseif ($firstErrorLines.ContainsKey($tp)) {
                $firstErrorLines[$tp]
            } elseif ($completedEvents.ContainsKey($tp)) {
                $completedEvents[$tp].lineNumber
            } elseif ($startedLines.ContainsKey($tp)) {
                $startedLines[$tp]
            } else {
                $globalFirstErrorLine
            }
            $logLoc = if ($logExists) {
                [pscustomobject]@{
                    logPath    = $resolvedLogPath
                    lineNumber = $logLineMatch
                }
            } else { $null }

            $leafAssertion = 'Unknown'
            $leafCleanup = if ($requiresLifecycle) { 'Unknown' } else { 'NotApplicable' }
            if ($null -ne $q01Rec) {
                $leafAssertion = $q01Rec.Assertions
                $leafCleanup = $q01Rec.Cleanup
            }
            else {
                if ($null -ne $tokenAssertions) { $leafAssertion = $tokenAssertions }
                if ($null -ne $tokenCleanup) { $leafCleanup = $tokenCleanup }
            }

            $bucket = 'unknown'
            if ($state -eq 'Fail' -or $state -eq 'Error' -or
                ($null -ne $q01Rec -and ($q01Rec.Outcome -eq 'Failed' -or $q01Rec.Assertions -eq 'Failed' -or $q01Rec.Cleanup -eq 'Failed')) -or
                $tokenCleanup -eq 'Failed' -or $tokenAssertions -eq 'Failed') {
                $bucket = 'failed'
                $failed++
                if ($leafAssertion -eq 'Unknown' -and $leafCleanup -ne 'Failed' -and $state -in @('Fail','Error')) {
                    $leafAssertion = 'Failed'
                }
                if ($leafCleanup -eq 'Failed') {
                    [void]$cleanupFailedLeaves.Add($tp)
                    $cleanupFailedCount++
                }
                elseif ($leafCleanup -eq 'Passed') { $cleanupPassedCount++ }
                elseif ($requiresLifecycle -and $leafCleanup -eq 'Unknown') { $cleanupUnknownCount++ }
                $errDetail = if ($null -ne $firstErrMsg) { $firstErrMsg } elseif ($null -ne $firstWarnMsg) { $firstWarnMsg } elseif ($null -ne $q01Rec) { "Terminal outcome=$($q01Rec.Outcome) Assertions=$($q01Rec.Assertions) Cleanup=$($q01Rec.Cleanup)" } else { "Native state=$state" }
                [void]$failures.Add([pscustomobject]@{
                    testId           = $tp
                    state            = $state
                    outcomeBucket    = 'failed'
                    assertionOutcome = $leafAssertion
                    cleanupOutcome   = $leafCleanup
                    attempt          = $RunId
                    expected         = 'Pass'
                    actual           = $state
                    firstError       = $errDetail
                    eventLocation    = if ($null -ne $firstErrLoc) { $firstErrLoc } else { $firstWarnLoc }
                    logLocation      = $logLoc
                })
            }
            elseif ($null -ne $requiredFixtureMissingReason) {
                $bucket = 'blocked'
                $blocked++
                $leafAssertion = 'NotRun'
                if ($leafCleanup -eq 'Unknown') { $leafCleanup = 'NotRequired' }
                [void]$failures.Add([pscustomobject]@{
                    testId           = $tp
                    state            = 'Blocked'
                    outcomeBucket    = 'blocked'
                    assertionOutcome = $leafAssertion
                    cleanupOutcome   = $leafCleanup
                    attempt          = $RunId
                    expected         = 'Required fixtures present and test executed'
                    actual           = "Blocked despite native state=$state"
                    firstError       = $requiredFixtureMissingReason
                    eventLocation    = $requiredFixtureEventLoc
                    logLocation      = $logLoc
                })
            }
            elseif ($state -eq 'Skipped' -or $tokenOutcome -eq 'Skipped') {
                $bucket = 'skipped'
                $skipped++
                if ($leafAssertion -eq 'Unknown') { $leafAssertion = 'NotRun' }
                if ($leafCleanup -eq 'Unknown') { $leafCleanup = 'NotRequired' }
                [void]$failures.Add([pscustomobject]@{
                    testId           = $tp
                    state            = 'Skipped'
                    outcomeBucket    = 'skipped'
                    assertionOutcome = $leafAssertion
                    cleanupOutcome   = $leafCleanup
                    attempt          = $RunId
                    expected         = 'Pass'
                    actual           = 'Skipped'
                    firstError       = if ($null -ne $firstWarnMsg) { $firstWarnMsg } else { 'Test skipped' }
                    eventLocation    = $firstWarnLoc
                    logLocation      = $logLoc
                })
            }
            elseif ($state -eq 'NotRun' -or $state -eq 'InProcess') {
                $bucket = 'notRun'
                $notRun++
                $leafAssertion = 'NotRun'
            }
            elseif ($state -eq 'Success') {
                if ($requiresLifecycle -and ($leafCleanup -ne 'Passed' -or $leafAssertion -notin @('Passed','PassedWithWarnings')) -and
                    -not ($TimedOut -or $Aborted -or $crashDetected -or $workerLost)) {
                    $bucket = 'unknown'
                    $unknown++
                    if ($leafCleanup -eq 'Passed') { $cleanupPassedCount++ } else { $cleanupUnknownCount++ }
                    [void]$failures.Add([pscustomobject]@{
                        testId           = $tp
                        state            = if ($leafCleanup -eq 'Passed') { 'AssertionsUnknown' } else { 'CleanupUnknown' }
                        outcomeBucket    = 'unknown'
                        assertionOutcome = $leafAssertion
                        cleanupOutcome   = $leafCleanup
                        attempt          = $RunId
                        expected         = 'Successful assertions and Cleanup=Passed'
                        actual           = "Assertions=$leafAssertion Cleanup=$leafCleanup"
                        firstError       = 'Required functional terminal evidence missing or incomplete'
                        eventLocation    = $firstWarnLoc
                        logLocation      = $logLoc
                    })
                }
                else {
                    if ($leafAssertion -eq 'Unknown') { $leafAssertion = if ($w -gt 0) { 'PassedWithWarnings' } else { 'Passed' } }
                    if ($leafCleanup -eq 'Passed') { $cleanupPassedCount++ }
                    if ($w -gt 0) {
                        $bucket = 'passedWithWarnings'
                        $passedWithWarnings++
                    }
                    else {
                        $bucket = 'passed'
                        $passed++
                    }
                }
            }
            else {
                $bucket = 'unknown'
                $unknown++
                [void]$failures.Add([pscustomobject]@{
                    testId           = $tp
                    state            = $state
                    outcomeBucket    = 'unknown'
                    assertionOutcome = 'Unknown'
                    cleanupOutcome   = $leafCleanup
                    attempt          = $RunId
                    expected         = 'Known UE test state'
                    actual           = $state
                    firstError       = "Unrecognized native test state '$state'"
                    eventLocation    = $firstErrLoc
                    logLocation      = $logLoc
                })
            }

            $leafOutcomes[$tp] = [pscustomobject]@{
                bucket           = $bucket
                nativeState      = $state
                assertionOutcome = $leafAssertion
                cleanupOutcome   = $leafCleanup
                firstError       = if ($null -ne $firstErrMsg) { $firstErrMsg } elseif ($null -ne $requiredFixtureMissingReason) { $requiredFixtureMissingReason } else { $firstWarnMsg }
            }
        }

        # Validate native top-level totals against tests[]
        if ($null -ne $reportObj.succeeded -and [int]$reportObj.succeeded -ne $rawSuccessClean) {
            $nativeTotalMismatch = $true
            [void]$nativeTotalMismatchReasons.Add("succeeded=$($reportObj.succeeded) vs tests[]=$rawSuccessClean")
        }
        if ($reportObj.PSObject.Properties.Name -contains 'succeededWithWarnings' -and $null -ne $reportObj.succeededWithWarnings -and [int]$reportObj.succeededWithWarnings -ne $rawSuccessWarn) {
            $nativeTotalMismatch = $true
            [void]$nativeTotalMismatchReasons.Add("succeededWithWarnings=$($reportObj.succeededWithWarnings) vs tests[]=$rawSuccessWarn")
        }
        if ($null -ne $reportObj.failed -and [int]$reportObj.failed -ne $rawFailed) {
            $nativeTotalMismatch = $true
            [void]$nativeTotalMismatchReasons.Add("failed=$($reportObj.failed) vs tests[]=$rawFailed")
        }
        if ($null -ne $reportObj.notRun -and [int]$reportObj.notRun -ne $rawNotRun) {
            $nativeTotalMismatch = $true
            [void]$nativeTotalMismatchReasons.Add("notRun=$($reportObj.notRun) vs tests[]=$rawNotRun")
        }
        if ($null -ne $reportObj.inProcess -and [int]$reportObj.inProcess -ne $rawInProcess) {
            $nativeTotalMismatch = $true
            [void]$nativeTotalMismatchReasons.Add("inProcess=$($reportObj.inProcess) vs tests[]=$rawInProcess")
        }
    }

    # Check q01TerminalStates not yet represented in index.json (e.g. cleanup failed when report missing)
    foreach ($kv in $q01TerminalStates.GetEnumerator()) {
        if (-not $seenReportIds.Contains($kv.Key)) {
            if ($kv.Value.Cleanup -eq 'Passed') { $cleanupPassedCount++ }
            elseif ($kv.Value.Cleanup -eq 'Failed') {
                if ($cleanupFailedLeaves.Add($kv.Key)) {
                    $cleanupFailedCount++
                    [void]$failures.Add([pscustomobject]@{
                        testId           = $kv.Key
                        state            = "Cleanup:$($kv.Value.Cleanup)"
                        outcomeBucket    = 'failed'
                        assertionOutcome = $kv.Value.Assertions
                        cleanupOutcome   = $kv.Value.Cleanup
                        attempt          = $RunId
                        expected         = 'Cleanup=Passed'
                        actual           = "Cleanup=$($kv.Value.Cleanup)"
                        firstError       = "Terminal outcome=$($kv.Value.Outcome) Assertions=$($kv.Value.Assertions) Cleanup=$($kv.Value.Cleanup)"
                        eventLocation    = $null
                        logLocation      = if ($logExists) { [pscustomobject]@{ logPath = $resolvedLogPath; lineNumber = $kv.Value.LineNumber } } else { $null }
                    })
                }
            }
            else {
                $cleanupUnknownCount++
            }
        }
    }

    $expectedSet = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($eid in @($ExpectedIds)) {
        if (-not [string]::IsNullOrWhiteSpace($eid)) { [void]$expectedSet.Add($eid) }
    }

    $missingIds = @()
    $extraIds = @()
    $unexecutedIds = @()
    if ($reportValid) {
        foreach ($eid in @($ExpectedIds)) {
            if (-not $seenReportIds.Contains($eid)) {
                $missingIds += $eid
                $unexecutedIds += $eid
            }
            elseif ($leafOutcomes.ContainsKey($eid) -and $leafOutcomes[$eid].bucket -in @('notRun', 'blocked')) {
                $unexecutedIds += $eid
            }
        }
        if ($expectedSet.Count -gt 0) {
            foreach ($rid in $executedIds) {
                if (-not $expectedSet.Contains($rid)) {
                    $extraIds += $rid
                }
            }
        }
    }

    # Reconcile log Test Started / Test Completed against executed leaves
    $uncompletedStarts = New-Object System.Collections.Generic.List[string]
    $logReconciliationMismatches = New-Object System.Collections.Generic.List[string]
    if ($logExists) {
        foreach ($sid in $startedIds) {
            if (-not $completedIds.Contains($sid)) {
                [void]$uncompletedStarts.Add($sid)
            }
        }
        if ($reportValid -and ($startedIds.Count -gt 0 -or $completedIds.Count -gt 0)) {
            foreach ($eid in $executedIds) {
                $bucket = if ($leafOutcomes.ContainsKey($eid)) { $leafOutcomes[$eid].bucket } else { 'unknown' }
                if ($bucket -in @('passed', 'passedWithWarnings', 'failed', 'blocked', 'skipped')) {
                    if (-not $startedIds.Contains($eid) -or -not $completedIds.Contains($eid)) {
                        [void]$logReconciliationMismatches.Add($eid)
                    }
                }
            }
        }
    }

    $cleanupOutcome = 'NotApplicable'
    if ($TimedOut -or $Aborted -or $crashDetected -or $workerLost -or $IsOrphaned -or $cleanupUnknownCount -gt 0) {
        $cleanupOutcome = if ($cleanupFailedCount -gt 0) { 'Failed' } else { 'Unknown' }
    }
    elseif ($cleanupFailedCount -gt 0) {
        $cleanupOutcome = 'Failed'
    }
    elseif ($cleanupPassedCount -gt 0) {
        $cleanupOutcome = 'Passed'
    }

    $uiLimited = ($IsUIImport -and -not $reportExists)
    $assertionsOutcome = 'Unknown'
    $status = 'incomplete'
    $reason = ''

    if ($Aborted) {
        $status = 'aborted'
        $assertionsOutcome = 'Incomplete'
        $reason = 'Run aborted before normal completion'
    }
    elseif ($TimedOut) {
        $status = 'timedOut'
        $assertionsOutcome = 'Incomplete'
        $reason = "Timed out during $TimeoutStage stage"
    }
    elseif ($crashDetected) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = 'Engine crash or fatal assertion detected in log'
    }
    elseif ($workerLost) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = 'Automation worker disconnected or failed to respond'
    }
    elseif ($uiLimited) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = 'Default Editor session lacked -ReportExportPath export; UI-only incomplete evidence'
    }
    elseif (-not $reportValid) {
        $status = 'incomplete'
        $assertionsOutcome = 'Unknown'
        $reason = "Missing or invalid native index.json: $reportError"
    }
    elseif ($nativeTotalMismatch) {
        $status = 'incomplete'
        $assertionsOutcome = 'Unknown'
        $reason = "Native index.json total count mismatch: $($nativeTotalMismatchReasons -join '; ')"
    }
    elseif ($pieFallbackDetected) {
        $status = 'failed'
        $assertionsOutcome = 'Failed'
        $reason = 'PIE-required run fell back to Editor World'
    }
    elseif ($executedIds.Count -eq 0) {
        $status = 'incomplete'
        $assertionsOutcome = 'NotRun'
        $reason = 'Zero tests recorded in native index.json'
    }
    elseif ($distinctDevices.Count -gt 1) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = "Multiple devices ($($distinctDevices.Count)) mixed in single child report"
    }
    elseif (-not $IsUIImport -and -not $testCompleteFound) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = 'TEST COMPLETE marker missing from Execution.log'
    }
    elseif ($IsUIImport -and (-not $reportExportLogged -or -not ($stopSessionLogged -or $quitClean))) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = 'UI export or session-stop terminal evidence missing from Execution.log'
    }
    elseif ($cleanupFailedCount -gt 0) {
        $status = 'failed'
        # A native failure can be caused solely by teardown.
        $assertions = @($leafOutcomes.Values | ForEach-Object { $_.assertionOutcome })
        $assertionsOutcome = if ($assertions -contains 'Failed') { 'Failed' }
        elseif (!$assertions.Count -or $missingIds.Count -or $extraIds.Count -or $duplicateIds.Count -or
                $uncompletedStarts.Count -or $logReconciliationMismatches.Count -or $unknown -or
                ($assertions | Where-Object { $_ -notin @('Passed','PassedWithWarnings') })) { 'Incomplete' }
        elseif ($assertions -contains 'PassedWithWarnings') { 'PassedWithWarnings' }
        else { 'Passed' }
        $reason = 'Cleanup failure recorded in terminal diagnostics'
    }
    elseif ($failed -gt 0) {
        $status = 'failed'
        $assertionsOutcome = 'Failed'
        $reason = "$failed test(s) failed"
    }
    elseif ($blocked -gt 0) {
        $status = 'blocked'
        $assertionsOutcome = 'NotRun'
        $reason = "$blocked test(s) blocked by missing required fixture or skip warning"
    }
    elseif ($missingIds.Count -gt 0 -or $extraIds.Count -gt 0 -or $duplicateIds.Count -gt 0 -or $notRun -gt 0 -or $unknown -gt 0 -or $skipped -gt 0 -or $uncompletedStarts.Count -gt 0 -or $logReconciliationMismatches.Count -gt 0) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = "Selection/completion mismatch (missing=$($missingIds.Count), extra=$($extraIds.Count), dup=$($duplicateIds.Count), notRun=$notRun, skipped=$skipped, unknown=$unknown, uncompletedStarts=$($uncompletedStarts.Count), logMismatch=$($logReconciliationMismatches.Count))"
    }
    elseif ($cleanupOutcome -eq 'Unknown' -and $anyRequiresLifecycle) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = 'Required lifecycle cleanup outcome is Unknown'
    }
    elseif ($null -ne $ExitCode -and $ExitCode -ne 0) {
        $status = 'incomplete'
        $assertionsOutcome = 'Incomplete'
        $reason = "Nonzero UnrealEditor-Cmd exit code ($ExitCode) despite zero reported test failures"
    }
    elseif ($passedWithWarnings -gt 0) {
        $status = 'passedWithWarnings'
        $assertionsOutcome = 'PassedWithWarnings'
        $reason = "$passedWithWarnings test(s) succeeded with warnings"
    }
    else {
        $status = 'passed'
        $assertionsOutcome = 'Passed'
        $reason = 'All expected tests passed with clean Quit handshake'
    }

    $expectedCount = if (@($ExpectedIds).Count -gt 0) { @($ExpectedIds).Count } else { $null }
    $resolvedDiscoveredCount = if ($null -ne $DiscoveredCount) { $DiscoveredCount } elseif ($null -ne $logDiscoveredCount) { $logDiscoveredCount } else { $null }
    $resolvedSelectedCount = if ($null -ne $logSelectedCount) { $logSelectedCount } elseif ($null -ne $SelectedPreflightCount) { $SelectedPreflightCount } else { $null }
    $resolvedStartedCount = if ($logExists) { $startedIds.Count } else { $null }
    $resolvedCompletedCount = if ($logExists) { $completedIds.Count } else { $null }

    $pathReasons = [pscustomobject]@{}
    if (-not $reportExists) { $pathReasons | Add-Member -NotePropertyName 'reportPath' -NotePropertyValue $reportCheck.AbsentReason -Force }
    if (-not $logExists) { $pathReasons | Add-Member -NotePropertyName 'logPath' -NotePropertyValue $logCheck.AbsentReason -Force }

    $firstFailureObj = if ($null -ne $RetryResolution -and $null -ne $RetryResolution.firstFailure) {
        $RetryResolution.firstFailure
    } else { $null }

    return [pscustomobject]@{
        schemaVersion       = 1
        runId               = $RunId
        retryOf             = ConvertTo-NullIfEmpty $RetryOfId
        firstFailure        = $firstFailureObj
        status              = $status
        reason              = $reason
        schemaValid         = $schemaValid
        reportValid         = $reportValid
        nativeTotalMismatch = $nativeTotalMismatch
        uiLimited           = $uiLimited
        orphaned            = $IsOrphaned
        deviceClass         = $deviceClass
        terminalSignals     = [pscustomobject]@{
            testCompleteFound  = $testCompleteFound
            reportExportLogged = $reportExportLogged
            stopSessionLogged  = $stopSessionLogged
            quitExitCode       = $quitExitCode
            quitClean          = $quitClean
            crashDetected      = $crashDetected
            crashLogLine       = $crashLogLine
            workerLost         = $workerLost
            reportExported     = $reportValid
            timeoutStage       = ConvertTo-NullIfEmpty $TimeoutStage
        }
        counts              = [pscustomobject]@{
            expected           = $expectedCount
            discovered         = $resolvedDiscoveredCount
            selected           = $resolvedSelectedCount
            started            = $resolvedStartedCount
            executed           = if ($reportValid) { $executedIds.Count } else { $null }
            completed          = $resolvedCompletedCount
            passed             = $passed
            passedWithWarnings = $passedWithWarnings
            failed             = $failed
            blocked            = $blocked
            skipped            = $skipped
            timedOut           = if ($TimedOut) { 1 } elseif ($logExists) { 0 } else { $null }
            aborted            = if ($Aborted) { 1 } elseif ($logExists) { 0 } else { $null }
            notRun             = $notRun
            unknown            = $unknown
        }
        ids                 = [pscustomobject]@{
            duplicate          = @($duplicateIds.ToArray())
            extra              = @($extraIds)
            missing            = @($missingIds)
            unexecuted         = @($unexecutedIds)
            uncompletedStarts  = @($uncompletedStarts.ToArray())
            logReconcileErrors = @($logReconciliationMismatches.ToArray())
        }
        assertionsOutcome   = $assertionsOutcome
        cleanupOutcome      = $cleanupOutcome
        warningsCount       = $warningsTotal
        errorsCount         = $errorsTotal
        failures            = @($failures.ToArray())
        baseline            = $null
        paths               = [pscustomobject]@{
            reportPath = $resolvedReportPath
            logPath    = $resolvedLogPath
        }
        pathReasons         = $pathReasons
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
if (-not (Test-Path -LiteralPath $ProjectPath -PathType Leaf)) {
    $errOut = [pscustomobject]@{
        runId                  = $null
        status                 = 'blocked'
        metadataPath           = $null
        summaryPath            = $null
        reportPath             = $null
        logPath                = $null
        missingArtifactReasons = [pscustomobject]@{ projectPath = "Project file not found: $ProjectPath" }
        reason                 = "Project file not found: $ProjectPath"
    }
    Write-Output ($errOut | ConvertTo-Json -Compress)
    exit 2
}
$ProjectPath = (Resolve-Path -LiteralPath $ProjectPath).Path
$projectRoot = Split-Path -Parent $ProjectPath

if ([string]::IsNullOrWhiteSpace($ManifestPath)) {
    $ManifestPath = Join-Path $scriptDir 'ExpectedTests.json'
}
$ManifestPath = (Resolve-Path -LiteralPath $ManifestPath).Path

if ([string]::IsNullOrWhiteSpace($EngineIniPath)) {
    $EngineIniPath = Join-Path $projectRoot 'Config\DefaultEngine.ini'
}
$EngineIniPath = (Resolve-Path -LiteralPath $EngineIniPath).Path

if ([string]::IsNullOrWhiteSpace($RunsRoot)) {
    $RunsRoot = Join-Path $projectRoot 'Saved\QA\Runs'
}
if ([string]::IsNullOrWhiteSpace($BaselinesRoot)) {
    $BaselinesRoot = Join-Path $projectRoot 'Saved\QA\Baselines'
}

$manifest = [System.IO.File]::ReadAllText($ManifestPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$uproject = [System.IO.File]::ReadAllText($ProjectPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$iniGroups = Parse-AutomationControllerGroups -IniPath $EngineIniPath
$testLookup = Build-ManifestTestLookup -ManifestObj $manifest
$retryResolution = Resolve-RetryFirstFailure -RetryOfId $RetryOf -RunsRootPath $RunsRoot

# Run mode takes this snapshot once after validating selection and reserving its run directory.
$resolveInputs = {
    $engineRoot = $null
    $buildStatus = 'notRun'
    try {
        $engineRoot = Resolve-Ue58EngineRoot -EngineAssociation ([string]$uproject.EngineAssociation)
        if ($Build) {
            $buildStatus = 'failed'
            $batch = Join-Path $engineRoot 'Engine\Build\BatchFiles\Build.bat'
            $tail = & $batch BornToEndureEditor Win64 Development "-Project=$ProjectPath" -WaitMutex -NoHotReloadFromIDE 2>&1 | Select-Object -Last 6
            if ($LASTEXITCODE -ne 0) { throw "UBT failed ($LASTEXITCODE): $($tail -join ' ')" }
            $buildStatus = 'succeeded'
        }
        $freshness = Test-BuildFreshness -ProjectRoot $projectRoot -UprojectPath $ProjectPath -EngineRoot $engineRoot -BuiltByUbt:$Build
    }
    catch {
        $freshness = [pscustomobject]@{
            IsFresh = $false
            Reason = $_.Exception.Message
            BuildVersion = $null
            ReceiptPath = $null
            ModuleSha256 = @{}
        }
    }
    $gitInfo = Get-GitInfo -RepoRoot $defaultRepoRoot
    $projectFingerprints = Get-ProjectFingerprints -ProjectRoot $projectRoot -ProjectPath $ProjectPath `
        -EngineIniPath $EngineIniPath -ManifestPath $ManifestPath -ManifestObj $manifest -FreshnessObj $freshness
    $snapshotHashes.Clear()
}
if ($Mode -ne 'Run') {
    if ($Build) { throw '-Build requires -Mode Run' }
    . $resolveInputs
}

# Build excluded authoring set
$excludedSet = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
foreach ($ex in @($manifest.excludedAssetAuthoringIds)) {
    [void]$excludedSet.Add([string]$ex)
}

function Finalize-RunDirectory {
    param(
        [Parameter(Mandatory = $true)][string]$TargetDir,
        [string]$OverrideRunId = ''
    )
    if (-not (Test-Path -LiteralPath $TargetDir -PathType Container)) {
        return [pscustomobject]@{
            Envelope = [pscustomobject]@{
                runId                  = ConvertTo-NullIfEmpty $OverrideRunId
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{ runDir = "Run directory does not exist: $TargetDir" }
                reason                 = "Run directory does not exist: $TargetDir"
            }
            ExitCode = 2
        }
    }
    $resolvedDir = (Resolve-Path -LiteralPath $TargetDir).Path
    $dirName = Split-Path -Leaf $resolvedDir
    $metaPath = Join-Path $resolvedDir 'RunMetadata.json'
    $sumPath = Join-Path $resolvedDir 'Summary.json'
    $logPath = Join-Path $resolvedDir 'Execution.log'
    $repPath = Join-Path $resolvedDir 'index.json'
    $discPath = Join-Path $resolvedDir 'Discovery.log'

    $existingMeta = $null
    if (Test-Path -LiteralPath $metaPath -PathType Leaf) {
        try { $existingMeta = ([System.IO.File]::ReadAllText($metaPath, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json } catch {}
    }
    $targetRunId = if ($null -ne $existingMeta -and -not [string]::IsNullOrWhiteSpace([string]$existingMeta.runId)) {
        [string]$existingMeta.runId
    } elseif (-not [string]::IsNullOrWhiteSpace($OverrideRunId)) {
        $OverrideRunId
    } else {
        $dirName
    }

    $isOrphaned = $false
    if ($null -ne $existingMeta -and [string]$existingMeta.lifecycleState -eq 'Running') {
        $procProbe = Test-RunnerProcessAlive -MetaObj $existingMeta
        if ($procProbe.Alive -eq $true) {
            return [pscustomobject]@{
                Envelope = [pscustomobject]@{
                    runId                  = $targetRunId
                    status                 = 'running'
                    metadataPath           = $metaPath
                    summaryPath            = if (Test-Path -LiteralPath $sumPath) { $sumPath } else { $null }
                    reportPath             = if (Test-Path -LiteralPath $repPath) { $repPath } else { $null }
                    logPath                = if (Test-Path -LiteralPath $logPath) { $logPath } else { $null }
                    missingArtifactReasons = [pscustomobject]@{}
                    reason                 = 'Runner process is still active; refusing to finalize a live run'
                }
                ExitCode = 2
            }
        }
        $isOrphaned = $true
    }

    # Handle multi-child parent directory finalization
    if ($null -ne $existingMeta -and ($existingMeta.PSObject.Properties.Name -contains 'childRunIds') -and @($existingMeta.childRunIds).Count -gt 0) {
        $parentRoot = Split-Path -Parent $resolvedDir
        $requestedIds = @($existingMeta.manifest.expectedIds)
        $registeredIds = @()
        $childSummaries = @()
        $totExpected = 0; $totSelected = 0; $totExecuted = 0; $totPassed = 0; $totWarnPassed = 0
        $totFailed = 0; $totBlocked = 0; $totSkipped = 0; $totNotRun = 0; $totTimedOut = 0; $totAborted = 0
        $anyIncomplete = $false; $anyFailed = $false; $anyBlocked = $false; $anyWarn = $false
        $unknownExecuted = $false; $unknownPassed = $false; $unknownFailed = $false

        foreach ($cid in @($existingMeta.childRunIds)) {
            $cDir = Join-Path $parentRoot $cid
            $cFin = Finalize-RunDirectory -TargetDir $cDir -OverrideRunId $cid
            $cSumPath = Join-Path $cDir 'Summary.json'
            $cMetaPath = Join-Path $cDir 'RunMetadata.json'
            if (Test-Path -LiteralPath $cSumPath -PathType Leaf) {
                $cs = ([System.IO.File]::ReadAllText($cSumPath, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json
                $cm = if (Test-Path -LiteralPath $cMetaPath -PathType Leaf) { ([System.IO.File]::ReadAllText($cMetaPath, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json } else { $null }
                if ($null -ne $cm) { $registeredIds += @($cm.manifest.expectedIds) }
                if ($null -ne $cs.counts.selected) { $totSelected += [int]$cs.counts.selected }
                if ($null -ne $cs.counts.executed) { $totExecuted += [int]$cs.counts.executed } else { $unknownExecuted = $true }
                if ($null -ne $cs.counts.passed) { $totPassed += [int]$cs.counts.passed } else { $unknownPassed = $true }
                if ($null -ne $cs.counts.passedWithWarnings) { $totWarnPassed += [int]$cs.counts.passedWithWarnings }
                if ($null -ne $cs.counts.failed) { $totFailed += [int]$cs.counts.failed } else { $unknownFailed = $true }
                if ($null -ne $cs.counts.blocked) { $totBlocked += [int]$cs.counts.blocked }
                if ($null -ne $cs.counts.skipped) { $totSkipped += [int]$cs.counts.skipped }
                if ($null -ne $cs.counts.notRun) { $totNotRun += [int]$cs.counts.notRun }
                if ($null -ne $cs.counts.timedOut) { $totTimedOut += [int]$cs.counts.timedOut }
                if ($null -ne $cs.counts.aborted) { $totAborted += [int]$cs.counts.aborted }
                if ($cs.status -in @('incomplete', 'timedOut', 'aborted')) { $anyIncomplete = $true }
                elseif ($cs.status -eq 'blocked') { $anyBlocked = $true }
                elseif ($cs.status -eq 'failed') { $anyFailed = $true }
                elseif ($cs.status -eq 'passedWithWarnings') { $anyWarn = $true }
                $childSummaries += [pscustomobject]@{
                    runId        = $cs.runId
                    status       = $cs.status
                    reason       = $cs.reason
                    rhi          = if ($null -ne $cm -and $null -ne $cm.environment) { $cm.environment.rhi } else { $null }
                    counts       = $cs.counts
                    metadataPath = $cMetaPath
                    summaryPath  = $cSumPath
                    reportPath   = $cs.paths.reportPath
                    logPath      = $cs.paths.logPath
                }
            }
            else {
                $anyIncomplete = $true
            }
        }
        # Repeated IDs in different children each represent requested work.
        $totExpected = $requestedIds.Count
        $scopeMismatch = !$totExpected -or $totExpected -ne $registeredIds.Count -or
            [bool](Compare-Object -ReferenceObject $requestedIds -DifferenceObject $registeredIds)
        if ($scopeMismatch) { $anyIncomplete = $true }
        $pStatus = if ($totAborted -gt 0) { 'aborted' }
        elseif ($totTimedOut -gt 0) { 'timedOut' }
        elseif ($anyIncomplete) { 'incomplete' }
        elseif ($anyFailed -or $totFailed -gt 0) { 'failed' }
        elseif ($anyBlocked -or $totBlocked -gt 0) { 'blocked' }
        elseif ($anyWarn -or $totWarnPassed -gt 0) { 'passedWithWarnings' }
        else { 'passed' }
        $pReason = ($childSummaries | ForEach-Object { "$($_.runId)=$($_.status)" }) -join '; '
        if ($scopeMismatch) { $pReason = "Parent scope mismatch (expected=$totExpected, registered=$($registeredIds.Count)). $pReason" }
        if ([string]::IsNullOrWhiteSpace($pReason)) { $pReason = 'Orphaned parent run with no finalized children' }

        $existingMeta.lifecycleState = if ($pStatus -in @('passed', 'passedWithWarnings', 'failed', 'blocked')) { 'Completed' } elseif ($isOrphaned) { 'OrphanedIncomplete' } else { 'Incomplete' }
        if ($null -eq $existingMeta.timestamps.utcFinished) { $existingMeta.timestamps.utcFinished = Get-UtcIsoString }
        Write-AtomicJsonFile -Path $metaPath -Data $existingMeta

        $pSummary = [pscustomobject]@{
            schemaVersion = 1
            runId         = $targetRunId
            retryOf       = if ($null -ne $existingMeta.retryOf) { $existingMeta.retryOf } else { $null }
            status        = $pStatus
            reason        = $pReason
            reportValid   = (-not $anyIncomplete)
            orphaned      = $isOrphaned
            counts        = [pscustomobject]@{
                expected           = $totExpected
                discovered         = $null
                selected           = $totSelected
                executed           = if ($unknownExecuted) { $null } else { $totExecuted }
                passed             = if ($unknownPassed) { $null } else { $totPassed }
                passedWithWarnings = if ($unknownPassed) { $null } else { $totWarnPassed }
                failed             = if ($unknownFailed) { $null } else { $totFailed }
                blocked            = if ($unknownFailed) { $null } else { $totBlocked }
                skipped            = if ($unknownPassed) { $null } else { $totSkipped }
                timedOut           = $totTimedOut
                aborted            = $totAborted
                notRun             = if ($unknownPassed) { $null } else { $totNotRun }
            }
            children      = $childSummaries
            paths         = [pscustomobject]@{
                metadataPath     = $metaPath
                summaryPath      = $sumPath
                reportPath       = $null
                logPath          = $null
                discoveryLogPath = if (Test-Path -LiteralPath $discPath) { $discPath } else { $null }
            }
            pathReasons   = [pscustomobject]@{
                reportPath = 'Multi-child parent aggregates child reports'
                logPath    = 'Multi-child parent aggregates child logs'
            }
        }
        Write-AtomicJsonFile -Path $sumPath -Data $pSummary
        $envOut = [pscustomobject]@{
            runId                  = $targetRunId
            status                 = $pStatus
            metadataPath           = $metaPath
            summaryPath            = $sumPath
            reportPath             = $null
            logPath                = $null
            missingArtifactReasons = $pSummary.pathReasons
            reason                 = $pReason
        }
        $ec = if ($pStatus -in @('passed', 'passedWithWarnings')) { 0 } else { 1 }
        return [pscustomobject]@{ Envelope = $envOut; ExitCode = $ec }
    }

    # Single-run / child sidecar enrichment & finalization (never edits raw logs or index.json, never creates missing index.json)
    $metaOrigin = if ($null -ne $existingMeta -and -not [string]::IsNullOrWhiteSpace([string]$existingMeta.origin)) { [string]$existingMeta.origin } else { 'CLI' }
    $isUi = ($metaOrigin -eq 'UIImport')
    [string[]]$expIds = @(if ($null -ne $existingMeta -and ($existingMeta.PSObject.Properties.Name -contains 'manifest') -and $null -ne $existingMeta.manifest -and ($existingMeta.manifest.PSObject.Properties.Name -contains 'expectedIds') -and $null -ne $existingMeta.manifest.expectedIds) {
        @($existingMeta.manifest.expectedIds | ForEach-Object { [string]$_ })
    })
    $reqPie = if ($null -ne $existingMeta -and ($existingMeta.PSObject.Properties.Name -contains 'environment') -and $null -ne $existingMeta.environment) {
        ([string]$existingMeta.environment.world -match 'PIE') -or ([string]$existingMeta.environment.netMode -eq 'Standalone')
    } else { $false }
    $discCount = $null
    if (Test-Path -LiteralPath $discPath -PathType Leaf) {
        $dParsed = Parse-DiscoveryLog -LogPath $discPath
        if ($dParsed.Valid) { $discCount = @($dParsed.Tests).Count }
    }
    if ($null -ne $existingMeta -and ($existingMeta.PSObject.Properties.Name -contains 'artifacts') -and $null -ne $existingMeta.artifacts) {
        if (($existingMeta.artifacts.PSObject.Properties.Name -contains 'reportPath') -and -not [string]::IsNullOrWhiteSpace([string]$existingMeta.artifacts.reportPath)) { $repPath = [string]$existingMeta.artifacts.reportPath }
        if (($existingMeta.artifacts.PSObject.Properties.Name -contains 'logPath') -and -not [string]::IsNullOrWhiteSpace([string]$existingMeta.artifacts.logPath)) { $logPath = [string]$existingMeta.artifacts.logPath }
    }
    $metaRetryOf = if ($null -ne $existingMeta -and ($existingMeta.PSObject.Properties.Name -contains 'retryOf') -and -not [string]::IsNullOrWhiteSpace([string]$existingMeta.retryOf)) { [string]$existingMeta.retryOf } else { $null }
    $metaRetryRes = Resolve-RetryFirstFailure -RetryOfId $metaRetryOf -RunsRootPath (Split-Path -Parent $resolvedDir)
    $exitCodeVal = if ($null -ne $existingMeta -and ($existingMeta.PSObject.Properties.Name -contains 'exitCode')) { $existingMeta.exitCode } else { $null }

    $parsed = Parse-ExecutionAndReport -RunId $targetRunId -LogPath $logPath -ReportPath $repPath `
        -ExpectedIds $expIds -TimedOut ($null -ne $existingMeta -and [string]$existingMeta.lifecycleState -eq 'TimedOut') `
        -TimeoutStage $null -Aborted ($null -ne $existingMeta -and [string]$existingMeta.lifecycleState -eq 'Aborted') `
        -ExitCode $exitCodeVal -RequiresPIE $reqPie -DiscoveredCount $discCount `
        -SelectedPreflightCount $(if (@($expIds).Count -gt 0) { @($expIds).Count } else { $null }) `
        -IsUIImport $isUi -ManifestTestLookup $testLookup `
        -RetryOfId $metaRetryOf -RetryResolution $metaRetryRes -IsOrphaned $isOrphaned

    $parsed.paths | Add-Member -NotePropertyName 'metadataPath' -NotePropertyValue $metaPath -Force
    $parsed.paths | Add-Member -NotePropertyName 'summaryPath' -NotePropertyValue $sumPath -Force
    $parsed.paths | Add-Member -NotePropertyName 'discoveryLogPath' -NotePropertyValue $(if (Test-Path -LiteralPath $discPath) { $discPath } else { $null }) -Force

    $lifecycleFinal = switch ($parsed.status) {
        'timedOut' { 'TimedOut' }
        'aborted' { 'Aborted' }
        'incomplete' {
            if ($parsed.terminalSignals.crashDetected) { 'Crashed' }
            elseif ($parsed.uiLimited) { 'UILimitedIncomplete' }
            elseif ($isOrphaned) { 'OrphanedIncomplete' }
            else { 'Incomplete' }
        }
        default { 'Completed' }
    }

    if ($null -eq $existingMeta) {
        $nowUtc = Get-UtcIsoString
        $existingMeta = [pscustomobject]@{
            schemaVersion  = 1
            runId          = $targetRunId
            parentRunId    = $null
            childRunIds    = @()
            retryOf        = $metaRetryOf
            origin         = $metaOrigin
            timestamps     = [pscustomobject]@{ utcCreated = $nowUtc; utcStarted = $nowUtc; utcFinished = $nowUtc; durationSeconds = $null }
            engine         = [pscustomobject]@{ engineRoot = $engineRoot; buildVersion = $freshness.BuildVersion }
            host           = [pscustomobject]@{ os = [System.Environment]::OSVersion.VersionString; platform = 'Win64'; machineName = $env:COMPUTERNAME; psVersion = $PSVersionTable.PSVersion.ToString() }
            target         = [pscustomobject]@{ name = 'BornToEndureEditor'; configuration = 'Development'; platform = 'Win64'; receiptPath = $freshness.ReceiptPath }
            git            = $gitInfo
            fingerprints   = $projectFingerprints
            manifest       = [pscustomobject]@{ inventoryRevision = [string]$manifest.inventoryRevision; expectedIds = $expIds }
            environment    = [pscustomobject]@{ worker = 'EditorContext'; world = 'unknown'; map = $null; netMode = 'None'; rhi = 'Unknown'; deviceClass = $parsed.deviceClass }
            lifecycleState = $lifecycleFinal
            artifacts      = [pscustomobject]@{
                metadataPath     = $metaPath
                summaryPath      = $sumPath
                reportPath       = $parsed.paths.reportPath
                logPath          = $parsed.paths.logPath
                discoveryLogPath = $parsed.paths.discoveryLogPath
            }
        }
    }
    else {
        $existingMeta.parentRunId = ConvertTo-NullIfEmpty ([string]$existingMeta.parentRunId)
        $existingMeta.lifecycleState = $lifecycleFinal
        if ($null -eq $existingMeta.timestamps.utcFinished) { $existingMeta.timestamps.utcFinished = Get-UtcIsoString }
        if ($null -ne $existingMeta.environment -and -not ($existingMeta.environment.PSObject.Properties.Name -contains 'deviceClass')) {
            $existingMeta.environment | Add-Member -NotePropertyName 'deviceClass' -NotePropertyValue $parsed.deviceClass -Force
        }
        $existingMeta | Add-Member -NotePropertyName 'runnerProcess' -NotePropertyValue $null -Force
        $existingMeta | Add-Member -NotePropertyName 'orphaned' -NotePropertyValue $isOrphaned -Force
        $existingMeta | Add-Member -NotePropertyName 'missingArtifactReasons' -NotePropertyValue $parsed.pathReasons -Force
        $existingMeta.artifacts.metadataPath = $metaPath
        $existingMeta.artifacts.summaryPath = $sumPath
        $existingMeta.artifacts.reportPath = $parsed.paths.reportPath
        $existingMeta.artifacts.logPath = $parsed.paths.logPath
    }

    Write-AtomicJsonFile -Path $metaPath -Data $existingMeta
    Write-AtomicJsonFile -Path $sumPath -Data $parsed

    $envOut = [pscustomobject]@{
        runId                  = $targetRunId
        status                 = $parsed.status
        metadataPath           = $metaPath
        summaryPath            = $sumPath
        reportPath             = $parsed.paths.reportPath
        logPath                = $parsed.paths.logPath
        missingArtifactReasons = $parsed.pathReasons
        reason                 = $parsed.reason
    }
    $ec = if ($parsed.status -in @('passed', 'passedWithWarnings')) { 0 } else { 1 }
    return [pscustomobject]@{ Envelope = $envOut; ExitCode = $ec }
}

if ($Mode -eq 'Finalize') {
    $targetDir = if (-not [string]::IsNullOrWhiteSpace($RunDir)) {
        $RunDir
    }
    elseif (-not [string]::IsNullOrWhiteSpace($RunId)) {
        Join-Path $RunsRoot $RunId
    }
    else {
        ''
    }
    if ([string]::IsNullOrWhiteSpace($targetDir)) {
        $errOut = [pscustomobject]@{
            runId                  = $null
            status                 = 'blocked'
            metadataPath           = $null
            summaryPath            = $null
            reportPath             = $null
            logPath                = $null
            missingArtifactReasons = [pscustomobject]@{ runDir = 'Finalize mode requires -RunId or -RunDir' }
            reason                 = 'Finalize mode requires -RunId or -RunDir'
        }
        Write-Output ($errOut | ConvertTo-Json -Compress)
        exit 2
    }
    $finRes = Finalize-RunDirectory -TargetDir $targetDir -OverrideRunId $RunId
    Write-Output ($finRes.Envelope | ConvertTo-Json -Compress)
    exit $finRes.ExitCode
}

if ($Mode -eq 'Discover') {
    $candidates = New-Object System.Collections.Generic.List[object]
    $statusFilterSet = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    if (-not [string]::IsNullOrWhiteSpace($StatusFilter)) {
        foreach ($sf in ($StatusFilter -split ',')) {
            if (-not [string]::IsNullOrWhiteSpace($sf)) { [void]$statusFilterSet.Add($sf.Trim()) }
        }
    }

    $targetScopeIds = $null
    $targetExpectedSha = $null
    $targetProfileName = $Profile
    $targetGroupName = $Group
    if (-not [string]::IsNullOrWhiteSpace($Profile)) {
        $profRes = Resolve-ManifestProfileChildren -ManifestObj $manifest -ProfileName $Profile -PresetName $FeaturePreset
        if ($null -ne $profRes -and $profRes.Valid) {
            $targetScopeIds = @($profRes.Children | ForEach-Object { $_.expectedIds })
            $targetExpectedSha = Get-ExpectedIdsFingerprint -Ids $targetScopeIds
        }
    }
    elseif (-not [string]::IsNullOrWhiteSpace($Group)) {
        $grpRes = Resolve-ManifestGroupEntry -ManifestObj $manifest -GroupName $Group
        if ($null -ne $grpRes) {
            $targetScopeIds = @($grpRes.Child.expectedIds)
            $targetExpectedSha = Get-ExpectedIdsFingerprint -Ids $targetScopeIds
        }
    }

    $totalScanned = 0
    if (Test-Path -LiteralPath $RunsRoot -PathType Container) {
        # 1-depth enumeration of Runs/*/RunMetadata.json ONLY (no recursive index.json/log scan)
        foreach ($dir in (Get-ChildItem -LiteralPath $RunsRoot -Directory)) {
            $metaFile = Join-Path $dir.FullName 'RunMetadata.json'
            if (-not (Test-Path -LiteralPath $metaFile -PathType Leaf)) { continue }
            $totalScanned++
            $m = $null
            try { $m = ([System.IO.File]::ReadAllText($metaFile, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json } catch { continue }
            if ($null -eq $m -or [string]::IsNullOrWhiteSpace([string]$m.runId)) { continue }

            $sumFile = Join-Path $dir.FullName 'Summary.json'
            $s = $null
            if (Test-Path -LiteralPath $sumFile -PathType Leaf) {
                try { $s = ([System.IO.File]::ReadAllText($sumFile, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json } catch {}
            }

            $isOrphan = $false
            $isRunning = ([string]$m.lifecycleState -eq 'Running')
            $procAlive = $null
            if ($isRunning) {
                $probe = Test-RunnerProcessAlive -MetaObj $m
                $procAlive = $probe.Alive
                if ($probe.Alive -eq $false) {
                    $isOrphan = $true
                }
            }

            $effStatus = if ($null -ne $s -and -not [string]::IsNullOrWhiteSpace([string]$s.status)) {
                [string]$s.status
            }
            elseif ($isOrphan) {
                'incomplete'
            }
            elseif ($isRunning) {
                'running'
            }
            else {
                'incomplete'
            }

            $mMan = Get-PropOrDefault $m 'manifest' $null
            $mEnv = Get-PropOrDefault $m 'environment' $null
            $mGit = Get-PropOrDefault $m 'git' $null
            $mFp = Get-PropOrDefault $m 'fingerprints' $null
            $mArt = Get-PropOrDefault $m 'artifacts' $null
            $mTs = Get-PropOrDefault $m 'timestamps' $null

            $mProfile = [string](Get-PropOrDefault $mMan 'profile' '')
            $mPreset = [string](Get-PropOrDefault $mMan 'featurePreset' '')
            $mGroup = [string](Get-PropOrDefault $mMan 'group' '')
            $mRhi = [string](Get-PropOrDefault $mEnv 'rhi' '')
            $mCompat = [string](Get-PropOrDefault $m 'compatibilityKey' '')
            $mExpIdsRaw = Get-PropOrDefault $mMan 'expectedIds' $null
            $mExpSha = if ($null -ne $mMan -and ($mMan.PSObject.Properties.Name -contains 'expectedIdsSha256')) {
                [string]$mMan.expectedIdsSha256
            } elseif ($null -ne $mExpIdsRaw) {
                Get-ExpectedIdsFingerprint -Ids @($mExpIdsRaw | ForEach-Object { [string]$_ })
            } else { '' }

            # Filter matching
            if (-not [string]::IsNullOrWhiteSpace($RunId) -and [string]$m.runId -ne $RunId) { continue }
            if (-not [string]::IsNullOrWhiteSpace($targetProfileName)) {
                if ($mProfile -ne $targetProfileName -and ($null -eq $targetExpectedSha -or $mExpSha -ne $targetExpectedSha)) { continue }
                if ($targetProfileName -eq 'Feature' -and -not [string]::IsNullOrWhiteSpace($mPreset) -and $mPreset -ne $FeaturePreset) { continue }
            }
            if (-not [string]::IsNullOrWhiteSpace($targetGroupName) -and $mGroup -ne $targetGroupName) { continue }
            if (-not [string]::IsNullOrWhiteSpace($CompatibilityKey) -and $mCompat -ne $CompatibilityKey) { continue }
            if ($RHI -ne 'Auto' -and $mRhi -ne $RHI) { continue }
            if (-not [string]::IsNullOrWhiteSpace($Origin) -and [string](Get-PropOrDefault $m 'origin' '') -ne $Origin) { continue }
            if ($statusFilterSet.Count -gt 0 -and -not $statusFilterSet.Contains($effStatus)) { continue }
            $isIncompleteStatus = $effStatus -in @('incomplete', 'timedOut', 'aborted', 'blocked', 'running')

            # Check staleness vs current source/binary/manifest
            $staleReasons = New-Object System.Collections.Generic.List[string]
            $mTracked = [string](Get-PropOrDefault $mGit 'trackedChangesDigest' '')
            $mCommit = [string](Get-PropOrDefault $mGit 'commit' '')
            if ($null -ne $mGit -and -not [string]::IsNullOrWhiteSpace($mTracked) -and $mTracked -ne $gitInfo.trackedChangesDigest) {
                [void]$staleReasons.Add('git.trackedChangesDigest changed')
            }
            elseif ($null -ne $mGit -and $mCommit -ne [string]$gitInfo.commit) {
                [void]$staleReasons.Add('git.commit changed')
            }
            if ($null -ne $mFp) {
                $mExpTestsSha = [string](Get-PropOrDefault $mFp 'expectedTestsSha256' '')
                $mRecSha = [string](Get-PropOrDefault $mFp 'receiptSha256' '')
                if (-not [string]::IsNullOrWhiteSpace($mExpTestsSha) -and -not [string]::IsNullOrWhiteSpace([string]$projectFingerprints.expectedTestsSha256) -and $mExpTestsSha -ne [string]$projectFingerprints.expectedTestsSha256) {
                    [void]$staleReasons.Add('ExpectedTests.json changed')
                }
                if (-not [string]::IsNullOrWhiteSpace($mRecSha) -and -not [string]::IsNullOrWhiteSpace([string]$projectFingerprints.receiptSha256) -and $mRecSha -ne [string]$projectFingerprints.receiptSha256) {
                    [void]$staleReasons.Add('BornToEndureEditor.target receipt changed')
                }
            }
            $isStale = ($staleReasons.Count -gt 0)

            # Verify artifact paths exist or return null + reason
            $rawRep = [string](Get-PropOrDefault $mArt 'reportPath' '')
            $rawLog = [string](Get-PropOrDefault $mArt 'logPath' '')
            $rawSumCand = [string](Get-PropOrDefault $mArt 'summaryPath' '')
            $rawSum = if (-not [string]::IsNullOrWhiteSpace($rawSumCand)) { $rawSumCand } else { $sumFile }
            $repVer = Get-PathVerificationRecord -Path $rawRep -DefaultAbsentReason 'index.json absent'
            $logVer = Get-PathVerificationRecord -Path $rawLog -DefaultAbsentReason 'Execution.log absent'
            $sumVer = Get-PathVerificationRecord -Path $rawSum -DefaultAbsentReason 'Summary.json absent'

            $missingReasons = [pscustomobject]@{}
            if (-not $sumVer.Exists) { $missingReasons | Add-Member -NotePropertyName 'summaryPath' -NotePropertyValue $sumVer.AbsentReason -Force }
            if (-not $repVer.Exists) { $missingReasons | Add-Member -NotePropertyName 'reportPath' -NotePropertyValue $repVer.AbsentReason -Force }
            if (-not $logVer.Exists) { $missingReasons | Add-Member -NotePropertyName 'logPath' -NotePropertyValue $logVer.AbsentReason -Force }

            $utcStart = if ($null -ne $mTs -and -not [string]::IsNullOrWhiteSpace([string](Get-PropOrDefault $mTs 'utcStarted' ''))) {
                [string]$mTs.utcStarted
            } elseif ($null -ne $mTs) {
                [string](Get-PropOrDefault $mTs 'utcCreated' '')
            } else { '' }

            $rawChildIds = Get-PropOrDefault $m 'childRunIds' @()
            $cand = [pscustomobject]@{
                runId                  = [string]$m.runId
                parentRunId            = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $m 'parentRunId' ''))
                childRunIds            = @($rawChildIds | ForEach-Object { [string]$_ })
                retryOf                = ConvertTo-NullIfEmpty ([string](Get-PropOrDefault $m 'retryOf' ''))
                firstFailureRunId      = if ($null -ne $s -and ($s.PSObject.Properties.Name -contains 'firstFailure') -and $null -ne $s.firstFailure) { [string]$s.firstFailure.runId } else { $null }
                origin                 = [string]$m.origin
                utcStarted             = $utcStart
                status                 = $effStatus
                lifecycleState         = [string]$m.lifecycleState
                isIncomplete           = $isIncompleteStatus
                isOrphan               = $isOrphan
                processAlive           = $procAlive
                isStale                = $isStale
                staleReasons           = @($staleReasons.ToArray())
                isHistorical           = $false
                compatibilityKey       = ConvertTo-NullIfEmpty $mCompat
                profile                = ConvertTo-NullIfEmpty $mProfile
                featurePreset          = ConvertTo-NullIfEmpty $mPreset
                group                  = ConvertTo-NullIfEmpty $mGroup
                rhi                    = ConvertTo-NullIfEmpty $mRhi
                inventoryRevision      = if ($null -ne $m.manifest) { [string]$m.manifest.inventoryRevision } else { $null }
                expectedIdsSha256      = ConvertTo-NullIfEmpty $mExpSha
                metadataPath           = $metaFile
                summaryPath            = $sumVer.Path
                reportPath             = $repVer.Path
                logPath                = $logVer.Path
                missingArtifactReasons = $missingReasons
                counts                 = if ($null -ne $s) { $s.counts } else { $null }
                reason                 = if ($null -ne $s) { [string]$s.reason } elseif ($isOrphan) { 'Orphaned Running metadata with dead runner process' } else { $null }
            }
            [void]$candidates.Add($cand)
        }
    }

    # Sort strictly by recorded utcStarted descending, then runId descending (never file timestamps)
    $sortedAll = @($candidates.ToArray() | Sort-Object -Property @{ Expression = { $_.utcStarted }; Descending = $true }, @{ Expression = { $_.runId }; Descending = $true })

    $resolvedLatestAttempt = if (@($sortedAll).Count -gt 0) { $sortedAll[0] } else { $null }
    $candsCurrent = @($sortedAll | Where-Object { -not $_.isIncomplete -and -not $_.isStale })
    $resolvedCurrent = if ($candsCurrent.Count -gt 0) { $candsCurrent[0] } else { $null }
    $candsHist = @($sortedAll | Where-Object { -not $_.isIncomplete })
    $resolvedRelevantHistorical = if ($candsHist.Count -gt 0) { $candsHist[0] } else { $null }
    $resolvedFirstFailure = $null
    if ($null -ne $resolvedLatestAttempt -and -not [string]::IsNullOrWhiteSpace([string]$resolvedLatestAttempt.firstFailureRunId)) {
        $ffMatch = @($sortedAll | Where-Object { $_.runId -eq $resolvedLatestAttempt.firstFailureRunId })
        $resolvedFirstFailure = if ($ffMatch.Count -gt 0) { $ffMatch[0] } else { $null }
    }
    elseif ($null -ne $resolvedLatestAttempt -and $resolvedLatestAttempt.status -in @('failed', 'blocked')) {
        $resolvedFirstFailure = $resolvedLatestAttempt
    }
    elseif ($null -ne $resolvedRelevantHistorical -and -not [string]::IsNullOrWhiteSpace([string]$resolvedRelevantHistorical.firstFailureRunId)) {
        $ffMatch2 = @($sortedAll | Where-Object { $_.runId -eq $resolvedRelevantHistorical.firstFailureRunId })
        $resolvedFirstFailure = if ($ffMatch2.Count -gt 0) { $ffMatch2[0] } else { $null }
    }

    for ($idx = 0; $idx -lt @($sortedAll).Count; $idx++) {
        $isHist = ($idx -gt 0) -or $sortedAll[$idx].isStale
        $sortedAll[$idx].isHistorical = $isHist
    }

    $filteredOut = @($sortedAll)
    if (-not $IncludeIncomplete -and $statusFilterSet.Count -eq 0 -and [string]::IsNullOrWhiteSpace($RunId)) {
        $filteredOut = @($filteredOut | Where-Object { -not $_.isIncomplete })
    }
    if ($Limit -gt 0 -and @($filteredOut).Count -gt $Limit) {
        $filteredOut = @($filteredOut | Select-Object -First $Limit)
    }

    # Resolve approved baseline using metadata alone (1-depth under Baselines/<compatibilityKey>/approved-current.json)
    $resolvedBaseline = $null
    $compatToLookup = if (-not [string]::IsNullOrWhiteSpace($CompatibilityKey)) {
        $CompatibilityKey
    }
    elseif ($null -ne $resolvedCurrent -and -not [string]::IsNullOrWhiteSpace([string]$resolvedCurrent.compatibilityKey)) {
        [string]$resolvedCurrent.compatibilityKey
    }
    elseif ($null -ne $resolvedRelevantHistorical -and -not [string]::IsNullOrWhiteSpace([string]$resolvedRelevantHistorical.compatibilityKey)) {
        [string]$resolvedRelevantHistorical.compatibilityKey
    }
    elseif ($null -ne $resolvedLatestAttempt -and -not [string]::IsNullOrWhiteSpace([string]$resolvedLatestAttempt.compatibilityKey)) {
        [string]$resolvedLatestAttempt.compatibilityKey
    } else { $null }

    if (-not [string]::IsNullOrWhiteSpace($compatToLookup)) {
        $ptrPath = Join-Path (Join-Path $BaselinesRoot $compatToLookup) 'approved-current.json'
        if (Test-Path -LiteralPath $ptrPath -PathType Leaf) {
            try { $resolvedBaseline = ([System.IO.File]::ReadAllText($ptrPath, [System.Text.Encoding]::UTF8)) | ConvertFrom-Json } catch {}
        }
    }

    $discOut = [pscustomobject]@{
        schemaVersion              = 1
        mode                       = 'Discover'
        status                     = 'ok'
        runsRoot                   = $RunsRoot
        baselinesRoot              = $BaselinesRoot
        totalScanned               = $totalScanned
        matchedCount               = @($filteredOut).Count
        resolvedCurrent            = $resolvedCurrent
        resolvedRelevantHistorical = $resolvedRelevantHistorical
        resolvedLatestAttempt      = $resolvedLatestAttempt
        resolvedFirstFailure       = $resolvedFirstFailure
        resolvedBaseline           = $resolvedBaseline
        candidates                 = $filteredOut
    }
    Write-Output ($discOut | ConvertTo-Json -Depth 12 -Compress)
    exit 0
}

# Validate mode and selection specification for Run / Import
$selectionLabel = 'Run'
$childrenPlan = @()
$resolvedProfileName = ConvertTo-NullIfEmpty $Profile
$resolvedFeaturePreset = $null
$resolvedGroupName = ConvertTo-NullIfEmpty $Group

if ($Mode -eq 'Import') {
    if ([string]::IsNullOrWhiteSpace($ImportReportPath) -and [string]::IsNullOrWhiteSpace($ImportLogPath)) {
        $errOut = [pscustomobject]@{
            runId                  = $null
            status                 = 'blocked'
            metadataPath           = $null
            summaryPath            = $null
            reportPath             = $null
            logPath                = $null
            missingArtifactReasons = [pscustomobject]@{ importInputs = 'Import mode requires -ImportLogPath (and -ImportReportPath unless inspecting a limited default Editor session)' }
            reason                 = 'Import mode requires at least -ImportLogPath or -ImportReportPath'
        }
        Write-Output ($errOut | ConvertTo-Json -Compress)
        exit 2
    }
    if (-not [string]::IsNullOrWhiteSpace($Group)) {
        $grpEntry = Resolve-ManifestGroupEntry -ManifestObj $manifest -GroupName $Group
        if ($null -eq $grpEntry) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = "Group '$Group' is not authorized in ExpectedTests.json profiles"
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        $childrenPlan = @($grpEntry.Child)
        $resolvedProfileName = $grpEntry.ProfileName
        $resolvedFeaturePreset = $grpEntry.FeaturePreset
        $selectionLabel = "Import-$Group"
    }
    elseif (-not [string]::IsNullOrWhiteSpace($Profile)) {
        $profRes = Resolve-ManifestProfileChildren -ManifestObj $manifest -ProfileName $Profile -PresetName $FeaturePreset
        if ($null -eq $profRes) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = "Unknown profile: $Profile"
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        if (-not $profRes.Valid) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = $profRes.Reason
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        $childrenPlan = @($profRes.Children)
        if ($Profile -eq 'Feature') { $resolvedFeaturePreset = $FeaturePreset }
        $selectionLabel = "Import-$($profRes.SelectionName)"
    }
    elseif ($Tests.Count -gt 0) {
        $selectionLabel = 'Import-ExplicitTests'
    }
    else {
        $selectionLabel = 'Import'
    }
}
else {
    $modeCount = 0
    if (-not [string]::IsNullOrWhiteSpace($Profile)) { $modeCount++ }
    if (-not [string]::IsNullOrWhiteSpace($Group)) { $modeCount++ }
    if ($Tests.Count -gt 0) { $modeCount++ }

    if ($modeCount -ne 1) {
        $errOut = [pscustomobject]@{
            runId                  = $null
            status                 = 'blocked'
            metadataPath           = $null
            summaryPath            = $null
            reportPath             = $null
            logPath                = $null
            missingArtifactReasons = [pscustomobject]@{}
            reason                 = 'Specify exactly one of -Profile, -Group, or -Tests'
        }
        Write-Output ($errOut | ConvertTo-Json -Compress)
        exit 2
    }

    if (-not [string]::IsNullOrWhiteSpace($Profile)) {
        $profRes = Resolve-ManifestProfileChildren -ManifestObj $manifest -ProfileName $Profile -PresetName $FeaturePreset
        if ($null -eq $profRes) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = "Unknown profile: $Profile"
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        if (-not $profRes.Valid) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = $profRes.Reason
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        $childrenPlan = @($profRes.Children)
        if ($Profile -eq 'Feature') { $resolvedFeaturePreset = $FeaturePreset }
        $selectionLabel = $profRes.SelectionName
    }
    elseif (-not [string]::IsNullOrWhiteSpace($Group)) {
        if (-not $iniGroups.ContainsKey($Group)) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = "Unknown native group in DefaultEngine.ini: $Group"
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        $grpEntry = Resolve-ManifestGroupEntry -ManifestObj $manifest -GroupName $Group
        if ($null -eq $grpEntry) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = "Group '$Group' is not authorized in ExpectedTests.json profiles"
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        $childrenPlan = @($grpEntry.Child)
        $resolvedProfileName = $grpEntry.ProfileName
        $resolvedFeaturePreset = $grpEntry.FeaturePreset
        $selectionLabel = $Group
    }
    else {
        # Explicit -Tests validation
        $hasPie = $false
        $hasNonPie = $false
        foreach ($tid in $Tests) {
            if ($excludedSet.Contains($tid) -or $tid -match 'SetupAssets') {
                $errOut = [pscustomobject]@{
                    runId                  = $null
                    status                 = 'blocked'
                    metadataPath           = $null
                    summaryPath            = $null
                    reportPath             = $null
                    logPath                = $null
                    missingArtifactReasons = [pscustomobject]@{}
                    reason                 = "Asset-authoring test rejected by ordinary runner interface: $tid"
                }
                Write-Output ($errOut | ConvertTo-Json -Compress)
                exit 2
            }
            if ($testLookup.ContainsKey($tid) -and $testLookup[$tid].kind -eq 'functional' -or $tid -match '\.PIE\.') {
                $hasPie = $true
            }
            elseif ($testLookup.ContainsKey($tid)) {
                $hasNonPie = $true
            }
            else {
                $errOut = [pscustomobject]@{
                    runId                  = $null
                    status                 = 'blocked'
                    metadataPath           = $null
                    summaryPath            = $null
                    reportPath             = $null
                    logPath                = $null
                    missingArtifactReasons = [pscustomobject]@{}
                    reason                 = "Test ID not found in ExpectedTests.json: $tid"
                }
                Write-Output ($errOut | ConvertTo-Json -Compress)
                exit 2
            }
        }
        if ($hasPie -and $hasNonPie) {
            $errOut = [pscustomobject]@{
                runId                  = $null
                status                 = 'blocked'
                metadataPath           = $null
                summaryPath            = $null
                reportPath             = $null
                logPath                = $null
                missingArtifactReasons = [pscustomobject]@{}
                reason                 = 'Incompatible test environments: cannot mix PIE and non-PIE tests in one -Tests run'
            }
            Write-Output ($errOut | ConvertTo-Json -Compress)
            exit 2
        }
        $selectionLabel = 'ExplicitTests'
        $childrenPlan = @(
            [pscustomobject]@{
                childId                 = 'ExplicitTests'
                group                   = $null
                defaultRhi              = if ($hasPie) { 'NormalRHI' } else { 'NullRHI' }
                allowedRhis             = @('NormalRHI', 'NullRHI')
                requiredEnvironment     = if ($hasPie) { 'single PIE' } else { 'worldless/isolated' }
                map                     = if ($hasPie) { '/Game/Maps/PetTest' } else { $null }
                discoveryTimeoutSeconds = 120
                executionTimeoutSeconds = 240
                drainTimeoutSeconds     = 30
                expectedIds             = @($Tests)
            }
        )
    }
}

# Resolve create-new RunId and directory
if ([string]::IsNullOrWhiteSpace($RunId)) {
    $RunId = New-RunIdentifier -Label $selectionLabel
}
if (-not (Test-Path -LiteralPath $RunsRoot)) {
    [void][System.IO.Directory]::CreateDirectory($RunsRoot)
}
$runDir = Join-Path $RunsRoot $RunId
if (Test-Path -LiteralPath $runDir) {
    $errOut = [pscustomobject]@{
        runId                  = $RunId
        status                 = 'blocked'
        metadataPath           = $null
        summaryPath            = $null
        reportPath             = $null
        logPath                = $null
        missingArtifactReasons = [pscustomobject]@{ runDir = "Concurrent directory collision: run directory already exists at $runDir" }
        reason                 = "Concurrent directory collision: run directory already exists at $runDir"
    }
    Write-Output ($errOut | ConvertTo-Json -Compress)
    exit 2
}
[void][System.IO.Directory]::CreateDirectory($runDir)

$metadataPath = Join-Path $runDir 'RunMetadata.json'
$summaryPath = Join-Path $runDir 'Summary.json'
$utcCreated = Get-UtcIsoString
$runnerProcInfo = [pscustomobject]@{
    pid         = $PID
    processName = (Get-Process -Id $PID).ProcessName
    startedUtc  = (Get-Process -Id $PID).StartTime.ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ss.fffZ')
}

if ($Mode -eq 'Run') { . $resolveInputs }
if ($Mode -eq 'Run' -and -not $freshness.IsFresh) {
    $blockedReason = $freshness.Reason
    $blockedMissingReasons = [pscustomobject]@{
        reportPath = $blockedReason
        logPath    = $blockedReason
    }
    $blockedMeta = [pscustomobject]@{
        schemaVersion          = 1
        runId                  = $RunId
        parentRunId            = $null
        childRunIds            = @()
        retryOf                = ConvertTo-NullIfEmpty $RetryOf
        firstFailureRunId      = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure.runId } else { $null }
        origin                 = 'CLI'
        timestamps             = [pscustomobject]@{
            utcCreated      = $utcCreated
            utcStarted      = $utcCreated
            utcFinished     = (Get-UtcIsoString)
            durationSeconds = 0
        }
        engine                 = [pscustomobject]@{
            engineRoot   = $engineRoot
            buildVersion = $freshness.BuildVersion
        }
        host                   = [pscustomobject]@{
            os          = [System.Environment]::OSVersion.VersionString
            platform    = 'Win64'
            machineName = $env:COMPUTERNAME
            psVersion   = $PSVersionTable.PSVersion.ToString()
        }
        target                 = [pscustomobject]@{
            name          = 'BornToEndureEditor'
            configuration = 'Development'
            platform      = 'Win64'
            receiptPath   = $freshness.ReceiptPath
        }
        git                    = $gitInfo
        fingerprints           = $projectFingerprints
        compatibilityKey       = $null
        manifest               = [pscustomobject]@{
            inventoryRevision = [string]$manifest.inventoryRevision
            contractRevision  = $null
            profile           = $resolvedProfileName
            featurePreset     = $resolvedFeaturePreset
            group             = $resolvedGroupName
            expectedIds       = @()
        }
        environment            = $null
        command                = $null
        exitCode               = 2
        lifecycleState         = 'Blocked'
        runnerProcess          = $null
        missingArtifactReasons = $blockedMissingReasons
        artifacts              = [pscustomobject]@{
            metadataPath     = $metadataPath
            summaryPath      = $summaryPath
            reportPath       = $null
            logPath          = $null
            discoveryLogPath = $null
        }
    }
    $blockedSummary = [pscustomobject]@{
        schemaVersion     = 1
        runId             = $RunId
        retryOf           = ConvertTo-NullIfEmpty $RetryOf
        firstFailure      = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure } else { $null }
        status            = 'blocked'
        reason            = $freshness.Reason
        schemaValid       = $false
        reportValid       = $false
        counts            = [pscustomobject]@{
            expected           = $null
            discovered         = $null
            selected           = 0
            started            = $null
            executed           = $null
            completed          = $null
            passed             = $null
            passedWithWarnings = $null
            failed             = $null
            blocked            = 1
            skipped            = $null
            timedOut           = 0
            aborted            = 0
            notRun             = $null
            unknown            = $null
        }
        assertionsOutcome = 'NotRun'
        cleanupOutcome    = 'NotApplicable'
        paths             = [pscustomobject]@{ metadataPath = $metadataPath; summaryPath = $summaryPath; reportPath = $null; logPath = $null }
        pathReasons       = $blockedMissingReasons
    }
    Write-AtomicJsonFile -Path $metadataPath -Data $blockedMeta
    Write-AtomicJsonFile -Path $summaryPath -Data $blockedSummary
    $envelope = [pscustomobject]@{
        runId                  = $RunId
        status                 = 'blocked'
        metadataPath           = $metadataPath
        summaryPath            = $summaryPath
        reportPath             = $null
        logPath                = $null
        missingArtifactReasons = $blockedMissingReasons
        reason                 = $freshness.Reason
    }
    Write-RunResult $envelope $blockedSummary
    exit 2
}

# Handle Import Mode (ingesting coordinated UI Editor outputs without mutating raw files)
if ($Mode -eq 'Import') {
    $impExpected = @()
    $impChildId = $null
    $impRequiresPie = $false
    $impWorld = 'single PIE with GameInstance and navigation'
    $impMap = '/Game/Maps/PetTest'
    $impRhi = if ($RHI -ne 'Auto') { $RHI } else { 'NormalRHI' }

    if (@($childrenPlan).Count -gt 0) {
        $impExpected = @($childrenPlan | ForEach-Object { $_.expectedIds })
        if (@($childrenPlan).Count -eq 1) {
            $ch0 = $childrenPlan[0]
            $impChildId = [string]$ch0.childId
            $impRequiresPie = ([string]$ch0.requiredEnvironment -match 'PIE')
            $impWorld = [string]$ch0.requiredEnvironment
            $impMap = $ch0.map
            if ($RHI -eq 'Auto' -and -not [string]::IsNullOrWhiteSpace([string]$ch0.defaultRhi)) {
                $impRhi = [string]$ch0.defaultRhi
            }
        }
        else {
            $impRequiresPie = (@($childrenPlan | Where-Object { [string]$_.requiredEnvironment -match 'PIE' }).Count -gt 0)
            $impWorld = 'multi-environment'
            $impMap = $null
        }
    }
    elseif ($Tests.Count -gt 0) {
        $impExpected = @($Tests)
        $impRequiresPie = (@($Tests | Where-Object { ($_ -match '\.PIE\.') -or ($testLookup.ContainsKey($_) -and $testLookup[$_].kind -eq 'functional') }).Count -gt 0)
        $impWorld = if ($impRequiresPie) { 'single PIE' } else { 'worldless/isolated' }
        $impMap = if ($impRequiresPie) { '/Game/Maps/PetTest' } else { $null }
    }
    else {
        $impRequiresPie = $true
    }

    $impSelectedPreflight = if (@($impExpected).Count -gt 0) { @($impExpected).Count } else { $null }
    $impParsed = Parse-ExecutionAndReport -RunId $RunId -LogPath $ImportLogPath -ReportPath $ImportReportPath `
        -ExpectedIds $impExpected -TimedOut $false -TimeoutStage $null -Aborted $false -ExitCode $null `
        -RequiresPIE $impRequiresPie -DiscoveredCount $null -SelectedPreflightCount $impSelectedPreflight -IsUIImport $true `
        -ManifestTestLookup $testLookup -RetryOfId $RetryOf -RetryResolution $retryResolution

    $impParsed.paths | Add-Member -NotePropertyName 'metadataPath' -NotePropertyValue $metadataPath -Force
    $impParsed.paths | Add-Member -NotePropertyName 'summaryPath' -NotePropertyValue $summaryPath -Force
    $impParsed.paths | Add-Member -NotePropertyName 'discoveryLogPath' -NotePropertyValue $null -Force

    if ($null -ne $impParsed.deviceClass -and $impParsed.deviceClass -match 'NullRHI' -and $RHI -eq 'Auto') {
        $impRhi = 'NullRHI'
    }
    $impNetMode = if ($impRequiresPie) { 'Standalone' } else { 'None' }
    $impExpSha = Get-ExpectedIdsFingerprint -Ids $impExpected
    $impContract = Get-ContractRevisionSummary -Ids $impExpected -TestLookup $testLookup
    $impScopeLbl = if (-not [string]::IsNullOrWhiteSpace($resolvedGroupName)) { $resolvedGroupName } elseif (-not [string]::IsNullOrWhiteSpace($resolvedProfileName)) { $resolvedProfileName } else { 'UIImport' }
    $impCompatKey = Get-CompatibilityKey -ScopeLabel $impScopeLbl -InventoryRevision ([string]$manifest.inventoryRevision) `
        -ExpectedIdsSha256 $impExpSha -ContractRevisionDigest $impContract.digest `
        -FixtureContractSha256 $projectFingerprints.fixtureContractSha256 `
        -TargetName 'BornToEndureEditor' -TargetConfig 'Development' -TargetPlatform 'Win64' `
        -BuildVersion $freshness.BuildVersion -World $impWorld -Map ([string]$impMap) -NetMode $impNetMode -Rhi $impRhi

    $impLifecycle = switch ($impParsed.status) {
        'passed' { 'Completed' }
        'passedWithWarnings' { 'Completed' }
        'failed' { 'Completed' }
        'blocked' { 'Completed' }
        default { if ($impParsed.uiLimited) { 'UILimitedIncomplete' } else { 'ImportIncomplete' } }
    }

    $impMeta = [pscustomobject]@{
        schemaVersion          = 1
        runId                  = $RunId
        parentRunId            = $null
        childRunIds            = @()
        retryOf                = ConvertTo-NullIfEmpty $RetryOf
        firstFailureRunId      = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure.runId } else { $null }
        origin                 = 'UIImport'
        timestamps             = [pscustomobject]@{ utcCreated = $utcCreated; utcStarted = $utcCreated; utcFinished = (Get-UtcIsoString); durationSeconds = 0 }
        engine                 = [pscustomobject]@{ engineRoot = $engineRoot; buildVersion = $freshness.BuildVersion }
        host                   = [pscustomobject]@{ os = [System.Environment]::OSVersion.VersionString; platform = 'Win64'; machineName = $env:COMPUTERNAME; psVersion = $PSVersionTable.PSVersion.ToString() }
        target                 = [pscustomobject]@{ name = 'BornToEndureEditor'; configuration = 'Development'; platform = 'Win64'; receiptPath = $freshness.ReceiptPath }
        git                    = $gitInfo
        fingerprints           = $projectFingerprints
        compatibilityKey       = $impCompatKey
        manifest               = [pscustomobject]@{
            inventoryRevision      = [string]$manifest.inventoryRevision
            contractRevision       = $impContract.maxRevision
            contractRevisionDigest = $impContract.digest
            profile                = $resolvedProfileName
            featurePreset          = $resolvedFeaturePreset
            childId                = $impChildId
            group                  = $resolvedGroupName
            expectedIds            = $impExpected
            expectedIdsSha256      = $impExpSha
        }
        environment            = [pscustomobject]@{
            worker      = 'EditorContext'
            world       = $impWorld
            map         = $impMap
            netMode     = $impNetMode
            rhi         = $impRhi
            deviceClass = $impParsed.deviceClass
        }
        command                = $null
        exitCode               = $null
        lifecycleState         = $impLifecycle
        runnerProcess          = $null
        missingArtifactReasons = $impParsed.pathReasons
        artifacts              = [pscustomobject]@{
            metadataPath     = $metadataPath
            summaryPath      = $summaryPath
            reportPath       = $impParsed.paths.reportPath
            logPath          = $impParsed.paths.logPath
            discoveryLogPath = $null
        }
    }
    Write-AtomicJsonFile -Path $metadataPath -Data $impMeta
    Write-AtomicJsonFile -Path $summaryPath -Data $impParsed
    $envelope = [pscustomobject]@{
        runId                  = $RunId
        status                 = $impParsed.status
        metadataPath           = $metadataPath
        summaryPath            = $summaryPath
        reportPath             = $impMeta.artifacts.reportPath
        logPath                = $impMeta.artifacts.logPath
        missingArtifactReasons = $impParsed.pathReasons
        reason                 = $impParsed.reason
    }
    Write-Output ($envelope | ConvertTo-Json -Compress)
    if ($impParsed.status -in @('passed', 'passedWithWarnings')) { exit 0 } else { exit 1 }
}

# ==============================================================================
# Discovery Preflight (Automation List;Quit)
# ==============================================================================
$editorCmdExe = (Resolve-Path -LiteralPath (Join-Path $engineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe')).Path
$discoveryLogPath = Join-Path $runDir 'Discovery.log'
$discTimeout = if ($DiscoveryTimeoutSeconds -gt 0) { $DiscoveryTimeoutSeconds } else { 120 }
$discDrain = if ($DrainTimeoutSeconds -gt 0) { $DrainTimeoutSeconds } else { 30 }

$discArgs = '{0} -unattended -nop4 -nosplash -NullRHI -NoSound -ExecCmds="Automation List;Quit" -ABSLOG={1}' -f (Format-CliArgQuote $ProjectPath), (Format-CliArgQuote $discoveryLogPath)
$discRun = Invoke-ProcessWithWatchdog -Executable $editorCmdExe -Arguments $discArgs -WorkingDirectory $projectRoot -LogPathToMonitor $discoveryLogPath -RunTimeoutSeconds $discTimeout -DrainTimeoutSeconds $discDrain -IsDiscovery $true

$discParsed = Parse-DiscoveryLog -LogPath $discoveryLogPath
$preflightErrors = New-Object System.Collections.Generic.List[string]
$resolvedChildren = @()

if ($discRun.TimedOut) {
    [void]$preflightErrors.Add("Discovery timed out during $($discRun.TimeoutStage) stage (${discTimeout}s)")
}
elseif ($discRun.Aborted) {
    [void]$preflightErrors.Add('Discovery aborted')
}
elseif ($discRun.ExitCode -ne 0) {
    [void]$preflightErrors.Add("Discovery process did not exit successfully (exit=$($discRun.ExitCode))")
}
elseif (-not $discParsed.Valid) {
    [void]$preflightErrors.Add($discParsed.Reason)
}
else {
    $discoveredSet = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($dt in $discParsed.Tests) { [void]$discoveredSet.Add($dt) }

    foreach ($ch in $childrenPlan) {
        [string[]]$expandedIds = @()
        if (-not [string]::IsNullOrWhiteSpace($ch.group)) {
            if (-not $iniGroups.ContainsKey([string]$ch.group)) {
                [void]$preflightErrors.Add("Group '$($ch.group)' missing from $EngineIniPath")
                continue
            }
            $expandedIds = @(Expand-GroupFiltersAgainstDiscovered -Filters $iniGroups[[string]$ch.group] -DiscoveredTests $discParsed.Tests)
        }
        else {
            $expandedIds = @($ch.expectedIds | Where-Object { $discoveredSet.Contains($_) } | Sort-Object)
        }

        if (@($expandedIds).Count -eq 0) {
            [void]$preflightErrors.Add("Preflight zero-match selection for child '$($ch.childId)'")
            continue
        }

        $badSetup = @($expandedIds | Where-Object { $excludedSet.Contains($_) -or $_ -match 'SetupAssets' })
        if (@($badSetup).Count -gt 0) {
            [void]$preflightErrors.Add("Preflight detected SetupAssets in child '$($ch.childId)': $($badSetup -join ', ')")
            continue
        }

        $expectedSet = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
        foreach ($eid in @($ch.expectedIds)) { [void]$expectedSet.Add([string]$eid) }
        $expandedSet = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
        foreach ($xid in $expandedIds) { [void]$expandedSet.Add([string]$xid) }

        $missingExp = @($ch.expectedIds | Where-Object { -not $expandedSet.Contains($_) })
        $extraExp = @($expandedIds | Where-Object { -not $expectedSet.Contains($_) })
        if (@($missingExp).Count -gt 0 -or @($extraExp).Count -gt 0) {
            [void]$preflightErrors.Add("Preflight group/manifest mismatch for child '$($ch.childId)': missing=[$($missingExp -join ', ')], extra=[$($extraExp -join ', ')]")
            continue
        }

        $childRhi = if ($RHI -eq 'Auto') { [string]$ch.defaultRhi } else { $RHI }
        $resolvedChildren += [pscustomobject]@{
            plan        = $ch
            rhi         = $childRhi
            expandedIds = @($expandedIds)
        }
    }
}

if ($preflightErrors.Count -gt 0 -or $PreflightOnly) {
    $pfStatus = if ($preflightErrors.Count -gt 0) {
        if ($discRun.TimedOut) { 'timedOut' } elseif ($discRun.Aborted) { 'aborted' } else { 'blocked' }
    }
    else {
        'discoveryOnly'
    }
    $pfReason = if ($preflightErrors.Count -gt 0) { $preflightErrors -join '; ' } else { 'Discovery-only preflight completed; no tests executed (discovery-only does not pass)' }
    $pfMissingReasons = [pscustomobject]@{
        reportPath = $pfReason
        logPath    = $pfReason
    }

    $pfMeta = [pscustomobject]@{
        schemaVersion          = 1
        runId                  = $RunId
        parentRunId            = $null
        childRunIds            = @()
        retryOf                = ConvertTo-NullIfEmpty $RetryOf
        firstFailureRunId      = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure.runId } else { $null }
        origin                 = 'CLI'
        timestamps             = [pscustomobject]@{ utcCreated = $utcCreated; utcStarted = $utcCreated; utcFinished = (Get-UtcIsoString); durationSeconds = $discRun.DurationSeconds }
        engine                 = [pscustomobject]@{ engineRoot = $engineRoot; buildVersion = $freshness.BuildVersion }
        host                   = [pscustomobject]@{ os = [System.Environment]::OSVersion.VersionString; platform = 'Win64'; machineName = $env:COMPUTERNAME; psVersion = $PSVersionTable.PSVersion.ToString() }
        target                 = [pscustomobject]@{ name = 'BornToEndureEditor'; configuration = 'Development'; platform = 'Win64'; receiptPath = $freshness.ReceiptPath }
        git                    = $gitInfo
        fingerprints           = $projectFingerprints
        compatibilityKey       = $null
        manifest               = [pscustomobject]@{
            inventoryRevision = [string]$manifest.inventoryRevision
            profile           = $resolvedProfileName
            featurePreset     = $resolvedFeaturePreset
            group             = $resolvedGroupName
            expectedIds       = @($childrenPlan | ForEach-Object { $_.expectedIds })
        }
        lifecycleState         = if ($pfStatus -eq 'discoveryOnly') { 'DiscoveryOnly' } else { 'Blocked' }
        runnerProcess          = $null
        missingArtifactReasons = $pfMissingReasons
        artifacts              = [pscustomobject]@{
            metadataPath     = $metadataPath
            summaryPath      = $summaryPath
            reportPath       = $null
            logPath          = $null
            discoveryLogPath = if (Test-Path -LiteralPath $discoveryLogPath) { $discoveryLogPath } else { $null }
        }
    }
    $pfSummary = [pscustomobject]@{
        schemaVersion     = 1
        runId             = $RunId
        retryOf           = ConvertTo-NullIfEmpty $RetryOf
        firstFailure      = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure } else { $null }
        status            = $pfStatus
        reason            = $pfReason
        schemaValid       = $false
        reportValid       = $false
        counts            = [pscustomobject]@{
            expected           = (@($childrenPlan | ForEach-Object { @($_.expectedIds).Count }) | Measure-Object -Sum).Sum
            discovered         = $discParsed.Tests.Count
            selected           = 0
            started            = $null
            executed           = $null
            completed          = $null
            passed             = $null
            passedWithWarnings = $null
            failed             = $null
            blocked            = if ($pfStatus -eq 'blocked') { 1 } else { 0 }
            skipped            = $null
            timedOut           = if ($pfStatus -eq 'timedOut') { 1 } else { 0 }
            aborted            = if ($pfStatus -eq 'aborted') { 1 } else { 0 }
            notRun             = $null
            unknown            = $null
        }
        assertionsOutcome = 'NotRun'
        cleanupOutcome    = 'NotApplicable'
        paths             = [pscustomobject]@{ metadataPath = $metadataPath; summaryPath = $summaryPath; reportPath = $null; logPath = $null; discoveryLogPath = $discoveryLogPath }
        pathReasons       = $pfMissingReasons
    }
    Write-AtomicJsonFile -Path $metadataPath -Data $pfMeta
    Write-AtomicJsonFile -Path $summaryPath -Data $pfSummary
    $envelope = [pscustomobject]@{
        runId                  = $RunId
        status                 = $pfStatus
        metadataPath           = $metadataPath
        summaryPath            = $summaryPath
        reportPath             = $null
        logPath                = $null
        missingArtifactReasons = $pfMissingReasons
        reason                 = $pfReason
    }
    Write-RunResult $envelope $pfSummary
    exit 2
}

# ==============================================================================
# Execute Child Runs Serially
# ==============================================================================
function Invoke-SingleChild {
    param(
        [pscustomobject]$ResolvedChild,
        [string]$ChildRunId,
        [string]$ChildDir,
        [AllowNull()][string]$ParentRunId,
        [string]$SharedDiscoveryLogPath
    )
    $ch = $ResolvedChild.plan
    $childRhi = $ResolvedChild.rhi
    $childMetaPath = Join-Path $ChildDir 'RunMetadata.json'
    $childSummaryPath = Join-Path $ChildDir 'Summary.json'
    $childLogPath = Join-Path $ChildDir 'Execution.log'
    $childReportPath = Join-Path $ChildDir 'index.json'

    $execTimeout = if ($ExecutionTimeoutSeconds -gt 0) { $ExecutionTimeoutSeconds } elseif ($null -ne $ch.executionTimeoutSeconds) { [int]$ch.executionTimeoutSeconds } else { 240 }
    $drainTimeout = if ($DrainTimeoutSeconds -gt 0) { $DrainTimeoutSeconds } elseif ($null -ne $ch.drainTimeoutSeconds) { [int]$ch.drainTimeoutSeconds } else { 30 }

    $filterExpr = if (-not [string]::IsNullOrWhiteSpace($ch.group)) {
        "Group:$($ch.group)"
    }
    else {
        (@($ResolvedChild.expandedIds | ForEach-Object { "^$_`$" }) -join '+')
    }

    $argParts = New-Object System.Collections.Generic.List[string]
    [void]$argParts.Add((Format-CliArgQuote $ProjectPath))
    if (-not [string]::IsNullOrWhiteSpace($ch.map)) {
        [void]$argParts.Add([string]$ch.map)
    }
    [void]$argParts.Add('-unattended')
    [void]$argParts.Add('-nop4')
    [void]$argParts.Add('-nosplash')
    if ($childRhi -eq 'NullRHI') {
        [void]$argParts.Add('-NullRHI')
    }
    [void]$argParts.Add('-NoSound')
    [void]$argParts.Add("-ExecCmds=""Automation RunTests $filterExpr;Quit""")
    [void]$argParts.Add("-ReportExportPath=$(Format-CliArgQuote $ChildDir)")
    [void]$argParts.Add("-ABSLOG=$(Format-CliArgQuote $childLogPath)")
    $cmdArgs = ($argParts -join ' ')
    $safeCmdArgs = Protect-SensitiveText -Text $cmdArgs

    $requiresPie = ($ch.requiredEnvironment -match 'PIE')
    $childStartUtc = Get-UtcIsoString
    $childNetMode = if ($requiresPie) { 'Standalone' } else { 'None' }
    $childExpSha = Get-ExpectedIdsFingerprint -Ids $ResolvedChild.expandedIds
    $childContract = Get-ContractRevisionSummary -Ids $ResolvedChild.expandedIds -TestLookup $testLookup
    $childScopeLbl = if (-not [string]::IsNullOrWhiteSpace([string]$ch.group)) { [string]$ch.group } elseif (-not [string]::IsNullOrWhiteSpace($resolvedProfileName)) { $resolvedProfileName } else { [string]$ch.childId }
    $childCompatKey = Get-CompatibilityKey -ScopeLabel $childScopeLbl -InventoryRevision ([string]$manifest.inventoryRevision) `
        -ExpectedIdsSha256 $childExpSha -ContractRevisionDigest $childContract.digest `
        -FixtureContractSha256 $projectFingerprints.fixtureContractSha256 `
        -TargetName 'BornToEndureEditor' -TargetConfig 'Development' -TargetPlatform 'Win64' `
        -BuildVersion $freshness.BuildVersion -World ([string]$ch.requiredEnvironment) -Map ([string]$ch.map) -NetMode $childNetMode -Rhi $childRhi

    $runningMeta = [pscustomobject]@{
        schemaVersion          = 1
        runId                  = $ChildRunId
        parentRunId            = ConvertTo-NullIfEmpty $ParentRunId
        childRunIds            = @()
        retryOf                = ConvertTo-NullIfEmpty $RetryOf
        firstFailureRunId      = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure.runId } else { $null }
        origin                 = 'CLI'
        timestamps             = [pscustomobject]@{ utcCreated = $childStartUtc; utcStarted = $childStartUtc; utcFinished = $null; durationSeconds = $null }
        engine                 = [pscustomobject]@{ engineRoot = $engineRoot; buildVersion = $freshness.BuildVersion }
        host                   = [pscustomobject]@{ os = [System.Environment]::OSVersion.VersionString; platform = 'Win64'; machineName = $env:COMPUTERNAME; psVersion = $PSVersionTable.PSVersion.ToString() }
        target                 = [pscustomobject]@{ name = 'BornToEndureEditor'; configuration = 'Development'; platform = 'Win64'; receiptPath = $freshness.ReceiptPath }
        git                    = $gitInfo
        fingerprints           = $projectFingerprints
        compatibilityKey       = $childCompatKey
        manifest               = [pscustomobject]@{
            inventoryRevision      = [string]$manifest.inventoryRevision
            contractRevision       = $childContract.maxRevision
            contractRevisionDigest = $childContract.digest
            profile                = $resolvedProfileName
            featurePreset          = $resolvedFeaturePreset
            childId                = [string]$ch.childId
            group                  = $ch.group
            filter                 = $filterExpr
            expectedIds            = @($ResolvedChild.expandedIds)
            expectedIdsSha256      = $childExpSha
        }
        environment            = [pscustomobject]@{
            worker      = 'EditorContext'
            world       = [string]$ch.requiredEnvironment
            map         = $ch.map
            netMode     = $childNetMode
            rhi         = $childRhi
            deviceClass = $null
        }
        command                = [pscustomobject]@{
            executable       = $editorCmdExe
            arguments        = $safeCmdArgs
            workingDirectory = $projectRoot
        }
        exitCode               = $null
        lifecycleState         = 'Running'
        runnerProcess          = $runnerProcInfo
        missingArtifactReasons = [pscustomobject]@{}
        artifacts              = [pscustomobject]@{
            metadataPath     = $childMetaPath
            summaryPath      = $childSummaryPath
            reportPath       = $childReportPath
            logPath          = $childLogPath
            discoveryLogPath = $SharedDiscoveryLogPath
        }
    }
    Write-AtomicJsonFile -Path $childMetaPath -Data $runningMeta

    $finalized = $false
    try {
        $execRes = Invoke-ProcessWithWatchdog -Executable $editorCmdExe -Arguments $cmdArgs -WorkingDirectory $projectRoot `
            -LogPathToMonitor $childLogPath -RunTimeoutSeconds $execTimeout -DrainTimeoutSeconds $drainTimeout

        $parsed = Parse-ExecutionAndReport -RunId $ChildRunId -LogPath $childLogPath -ReportPath $childReportPath `
            -ExpectedIds $ResolvedChild.expandedIds -TimedOut $execRes.TimedOut -TimeoutStage $execRes.TimeoutStage `
            -Aborted $execRes.Aborted -ExitCode $execRes.ExitCode -RequiresPIE $requiresPie `
            -DiscoveredCount @($discParsed.Tests).Count -SelectedPreflightCount @($ResolvedChild.expandedIds).Count `
            -ManifestTestLookup $testLookup -RetryOfId $RetryOf -RetryResolution $retryResolution

        $parsed.paths | Add-Member -NotePropertyName 'metadataPath' -NotePropertyValue $childMetaPath -Force
        $parsed.paths | Add-Member -NotePropertyName 'summaryPath' -NotePropertyValue $childSummaryPath -Force
        $parsed.paths | Add-Member -NotePropertyName 'discoveryLogPath' -NotePropertyValue $SharedDiscoveryLogPath -Force

        $lifecycleFinal = switch ($parsed.status) {
            'timedOut' { 'TimedOut' }
            'aborted' { 'Aborted' }
            'incomplete' { if ($parsed.terminalSignals.crashDetected) { 'Crashed' } else { 'Incomplete' } }
            default { 'Completed' }
        }

        $runningMeta.timestamps.utcFinished = Get-UtcIsoString
        $runningMeta.timestamps.durationSeconds = $execRes.DurationSeconds
        $runningMeta.exitCode = $execRes.ExitCode
        $runningMeta.lifecycleState = $lifecycleFinal
        $runningMeta.runnerProcess = $null
        $runningMeta.environment.deviceClass = $parsed.deviceClass
        $runningMeta.missingArtifactReasons = $parsed.pathReasons
        $runningMeta.artifacts.reportPath = $parsed.paths.reportPath
        $runningMeta.artifacts.logPath = $parsed.paths.logPath

        Write-AtomicJsonFile -Path $childMetaPath -Data $runningMeta
        Write-AtomicJsonFile -Path $childSummaryPath -Data $parsed
        $finalized = $true

        return [pscustomobject]@{
            Metadata = $runningMeta
            Summary  = $parsed
        }
    }
    finally {
        if (-not $finalized) {
            $abortTime = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ss.fffZ')
            $logExistsAbort = [System.IO.File]::Exists($childLogPath)
            $repExistsAbort = [System.IO.File]::Exists($childReportPath)
            $escLog = $childLogPath.Replace('\', '\\').Replace('"', '\"')
            $escRep = $childReportPath.Replace('\', '\\').Replace('"', '\"')
            $escMeta = $childMetaPath.Replace('\', '\\').Replace('"', '\"')
            $escSum = $childSummaryPath.Replace('\', '\\').Replace('"', '\"')
            $logJsonVal = if ($logExistsAbort) { "`"$escLog`"" } else { 'null' }
            $repJsonVal = if ($repExistsAbort) { "`"$escRep`"" } else { 'null' }
            $abortMetaJson = "{`"schemaVersion`":1,`"runId`":`"$ChildRunId`",`"lifecycleState`":`"Aborted`",`"runnerProcess`":null,`"timestamps`":{`"utcCreated`":`"$childStartUtc`",`"utcStarted`":`"$childStartUtc`",`"utcFinished`":`"$abortTime`"},`"artifacts`":{`"metadataPath`":`"$escMeta`",`"summaryPath`":`"$escSum`",`"reportPath`":$repJsonVal,`"logPath`":$logJsonVal}}"
            $abortSumJson = "{`"schemaVersion`":1,`"runId`":`"$ChildRunId`",`"status`":`"aborted`",`"reason`":`"Run aborted before normal completion`",`"reportValid`":false,`"assertionsOutcome`":`"Incomplete`",`"cleanupOutcome`":`"Unknown`",`"paths`":{`"metadataPath`":`"$escMeta`",`"summaryPath`":`"$escSum`",`"reportPath`":$repJsonVal,`"logPath`":$logJsonVal}}"
            $tmpM = "$childMetaPath.tmp." + [guid]::NewGuid().ToString('N')
            [System.IO.File]::WriteAllText($tmpM, $abortMetaJson + "`n", $script:Utf8NoBom)
            if ([System.IO.File]::Exists($childMetaPath)) { [System.IO.File]::Delete($childMetaPath) }
            [System.IO.File]::Move($tmpM, $childMetaPath)
            $tmpS = "$childSummaryPath.tmp." + [guid]::NewGuid().ToString('N')
            [System.IO.File]::WriteAllText($tmpS, $abortSumJson + "`n", $script:Utf8NoBom)
            if ([System.IO.File]::Exists($childSummaryPath)) { [System.IO.File]::Delete($childSummaryPath) }
            [System.IO.File]::Move($tmpS, $childSummaryPath)
        }
    }
}

if (@($resolvedChildren).Count -eq 1) {
    $singleRes = Invoke-SingleChild -ResolvedChild $resolvedChildren[0] -ChildRunId $RunId -ChildDir $runDir -ParentRunId $null -SharedDiscoveryLogPath $discoveryLogPath
    $st = $singleRes.Summary.status
    $envelope = [pscustomobject]@{
        runId                  = $RunId
        status                 = $st
        metadataPath           = $metadataPath
        summaryPath            = $summaryPath
        reportPath             = $singleRes.Summary.paths.reportPath
        logPath                = $singleRes.Summary.paths.logPath
        missingArtifactReasons = $singleRes.Summary.pathReasons
        reason                 = $singleRes.Summary.reason
    }
    Write-RunResult $envelope $singleRes.Summary
    if ($st -in @('passed', 'passedWithWarnings')) { exit 0 } else { exit 1 }
}
else {
    # Multi-child serial execution (Parent RunMetadata/Summary in $runDir + each child in its own create-new Saved/QA/Runs/<ChildRunId>/)
    $parentStartUtc = Get-UtcIsoString
    $childRunIds = @()
    $childResults = @()
    $allParentExpected = @($resolvedChildren | ForEach-Object { $_.expandedIds })
    $parentExpSha = Get-ExpectedIdsFingerprint -Ids $allParentExpected
    $parentContract = Get-ContractRevisionSummary -Ids $allParentExpected -TestLookup $testLookup
    $parentScopeLbl = if (-not [string]::IsNullOrWhiteSpace($resolvedFeaturePreset)) { "$resolvedProfileName-$resolvedFeaturePreset" } else { $resolvedProfileName }
    $parentRhiKey = (@($resolvedChildren | ForEach-Object { $_.rhi } | Sort-Object -Unique) -join '+')
    $parentCompatKey = Get-CompatibilityKey -ScopeLabel $parentScopeLbl -InventoryRevision ([string]$manifest.inventoryRevision) `
        -ExpectedIdsSha256 $parentExpSha -ContractRevisionDigest $parentContract.digest `
        -FixtureContractSha256 $projectFingerprints.fixtureContractSha256 `
        -TargetName 'BornToEndureEditor' -TargetConfig 'Development' -TargetPlatform 'Win64' `
        -BuildVersion $freshness.BuildVersion -World 'multi-child' -Map 'multi' -NetMode 'Mixed' -Rhi $parentRhiKey

    $parentPathReasons = [pscustomobject]@{
        reportPath = 'Multi-child parent aggregates child reports'
        logPath    = 'Multi-child parent aggregates child logs'
    }

    $parentMeta = [pscustomobject]@{
        schemaVersion          = 1
        runId                  = $RunId
        parentRunId            = $null
        childRunIds            = @()
        retryOf                = ConvertTo-NullIfEmpty $RetryOf
        firstFailureRunId      = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure.runId } else { $null }
        origin                 = 'CLI'
        timestamps             = [pscustomobject]@{ utcCreated = $utcCreated; utcStarted = $parentStartUtc; utcFinished = $null; durationSeconds = $null }
        engine                 = [pscustomobject]@{ engineRoot = $engineRoot; buildVersion = $freshness.BuildVersion }
        host                   = [pscustomobject]@{ os = [System.Environment]::OSVersion.VersionString; platform = 'Win64'; machineName = $env:COMPUTERNAME; psVersion = $PSVersionTable.PSVersion.ToString() }
        target                 = [pscustomobject]@{ name = 'BornToEndureEditor'; configuration = 'Development'; platform = 'Win64'; receiptPath = $freshness.ReceiptPath }
        git                    = $gitInfo
        fingerprints           = $projectFingerprints
        compatibilityKey       = $parentCompatKey
        manifest               = [pscustomobject]@{
            inventoryRevision      = [string]$manifest.inventoryRevision
            contractRevision       = $parentContract.maxRevision
            contractRevisionDigest = $parentContract.digest
            profile                = $resolvedProfileName
            featurePreset          = $resolvedFeaturePreset
            expectedIds            = $allParentExpected
            expectedIdsSha256      = $parentExpSha
        }
        environment            = [pscustomobject]@{
            worker      = 'EditorContext'
            world       = 'multi-child'
            map         = 'multi'
            netMode     = 'Mixed'
            rhi         = $parentRhiKey
            deviceClass = $null
        }
        lifecycleState         = 'Running'
        runnerProcess          = $runnerProcInfo
        missingArtifactReasons = $parentPathReasons
        artifacts              = [pscustomobject]@{
            metadataPath     = $metadataPath
            summaryPath      = $summaryPath
            reportPath       = $null
            logPath          = $null
            discoveryLogPath = $discoveryLogPath
        }
    }
    Write-AtomicJsonFile -Path $metadataPath -Data $parentMeta

    $parentFinalized = $false
    $swParent = [System.Diagnostics.Stopwatch]::StartNew()
    try {
        foreach ($rc in $resolvedChildren) {
            $cId = "$RunId-$($rc.plan.childId)"
            $cDir = Join-Path $RunsRoot $cId
            if (Test-Path -LiteralPath $cDir) {
                throw "Concurrent directory collision on child directory: $cDir"
            }
            [void][System.IO.Directory]::CreateDirectory($cDir)
            $childRunIds += $cId
            $parentMeta.childRunIds = $childRunIds
            Write-AtomicJsonFile -Path $metadataPath -Data $parentMeta
            $cRes = Invoke-SingleChild -ResolvedChild $rc -ChildRunId $cId -ChildDir $cDir -ParentRunId $RunId -SharedDiscoveryLogPath $discoveryLogPath
            $childResults += $cRes
        }
        $swParent.Stop()

        $totExpected = 0
        $totSelected = 0
        $totExecuted = 0
        $totPassed = 0
        $totWarnPassed = 0
        $totFailed = 0
        $totBlocked = 0
        $totSkipped = 0
        $totNotRun = 0
        $totTimedOut = 0
        $totAborted = 0
        $anyIncomplete = $false
        $anyFailed = $false
        $anyBlocked = $false
        $anyWarn = $false
        $unknownExecuted = $false
        $unknownOutcomes = $false
        $childSummaries = @()

        foreach ($cr in $childResults) {
            $s = $cr.Summary
            if ($null -ne $s.counts.expected) { $totExpected += [int]$s.counts.expected }
            if ($null -ne $s.counts.selected) { $totSelected += [int]$s.counts.selected }
            if ($null -ne $s.counts.executed) { $totExecuted += [int]$s.counts.executed } else { $unknownExecuted = $true }
            if ($null -ne $s.counts.passed) { $totPassed += [int]$s.counts.passed } else { $unknownOutcomes = $true }
            if ($null -ne $s.counts.passedWithWarnings) { $totWarnPassed += [int]$s.counts.passedWithWarnings }
            if ($null -ne $s.counts.failed) { $totFailed += [int]$s.counts.failed } else { $unknownOutcomes = $true }
            if ($null -ne $s.counts.blocked) { $totBlocked += [int]$s.counts.blocked }
            if ($null -ne $s.counts.skipped) { $totSkipped += [int]$s.counts.skipped }
            if ($null -ne $s.counts.notRun) { $totNotRun += [int]$s.counts.notRun }
            if ($null -ne $s.counts.timedOut) { $totTimedOut += [int]$s.counts.timedOut }
            if ($null -ne $s.counts.aborted) { $totAborted += [int]$s.counts.aborted }
            if ($s.status -in @('incomplete', 'timedOut', 'aborted')) { $anyIncomplete = $true }
            elseif ($s.status -eq 'blocked') { $anyBlocked = $true }
            elseif ($s.status -eq 'failed') { $anyFailed = $true }
            elseif ($s.status -eq 'passedWithWarnings') { $anyWarn = $true }
            $childSummaries += [pscustomobject]@{
                runId        = $s.runId
                status       = $s.status
                reason       = $s.reason
                rhi          = $cr.Metadata.environment.rhi
                counts       = $s.counts
                metadataPath = $s.paths.metadataPath
                summaryPath  = $s.paths.summaryPath
                reportPath   = $s.paths.reportPath
                logPath      = $s.paths.logPath
            }
        }

        $parentStatus = if ($totAborted -gt 0) { 'aborted' }
        elseif ($totTimedOut -gt 0) { 'timedOut' }
        elseif ($anyIncomplete) { 'incomplete' }
        elseif ($anyFailed -or $totFailed -gt 0) { 'failed' }
        elseif ($anyBlocked -or $totBlocked -gt 0) { 'blocked' }
        elseif ($anyWarn -or $totWarnPassed -gt 0) { 'passedWithWarnings' }
        else { 'passed' }

        $parentReason = ($childSummaries | ForEach-Object { "$($_.runId)=$($_.status)" }) -join '; '

        $parentMeta.childRunIds = $childRunIds
        $parentMeta.timestamps.utcFinished = Get-UtcIsoString
        $parentMeta.timestamps.durationSeconds = [Math]::Round($swParent.Elapsed.TotalSeconds, 3)
        $parentMeta.lifecycleState = if ($parentStatus -in @('passed', 'passedWithWarnings', 'failed', 'blocked')) { 'Completed' } else { 'Incomplete' }
        $parentMeta.runnerProcess = $null

        $parentSummary = [pscustomobject]@{
            schemaVersion = 1
            runId         = $RunId
            retryOf       = ConvertTo-NullIfEmpty $RetryOf
            firstFailure  = if ($null -ne $retryResolution -and $null -ne $retryResolution.firstFailure) { $retryResolution.firstFailure } else { $null }
            status        = $parentStatus
            reason        = $parentReason
            reportValid   = (-not $anyIncomplete)
            counts        = [pscustomobject]@{
                expected           = $totExpected
                discovered         = $discParsed.Tests.Count
                selected           = $totSelected
                executed           = if ($unknownExecuted) { $null } else { $totExecuted }
                completed          = if ($childSummaries.Where({ $null -eq $_.counts.completed }).Count -eq 0) {
                    ($childSummaries.counts | Measure-Object -Property completed -Sum).Sum
                } else { $null }
                passed             = if ($unknownOutcomes) { $null } else { $totPassed }
                passedWithWarnings = if ($unknownOutcomes) { $null } else { $totWarnPassed }
                failed             = if ($unknownOutcomes) { $null } else { $totFailed }
                blocked            = if ($unknownOutcomes) { $null } else { $totBlocked }
                skipped            = if ($unknownOutcomes) { $null } else { $totSkipped }
                timedOut           = $totTimedOut
                aborted            = $totAborted
                notRun             = if ($unknownOutcomes) { $null } else { $totNotRun }
            }
            children      = $childSummaries
            paths         = [pscustomobject]@{
                metadataPath     = $metadataPath
                summaryPath      = $summaryPath
                reportPath       = $null
                logPath          = $null
                discoveryLogPath = $discoveryLogPath
            }
            pathReasons   = $parentPathReasons
        }

        Write-AtomicJsonFile -Path $metadataPath -Data $parentMeta
        Write-AtomicJsonFile -Path $summaryPath -Data $parentSummary
        $parentFinalized = $true

        $envelope = [pscustomobject]@{
            runId                  = $RunId
            status                 = $parentStatus
            metadataPath           = $metadataPath
            summaryPath            = $summaryPath
            reportPath             = $null
            logPath                = $null
            missingArtifactReasons = $parentPathReasons
            reason                 = $parentReason
        }
        Write-RunResult $envelope $parentSummary $childResults.Summary
        if ($parentStatus -in @('passed', 'passedWithWarnings')) { exit 0 } else { exit 1 }
    }
    finally {
        if (-not $parentFinalized) {
            $parentMeta.lifecycleState = 'Aborted'
            $parentMeta.runnerProcess = $null
            $parentMeta.timestamps.utcFinished = Get-UtcIsoString
            Write-AtomicJsonFile -Path $metadataPath -Data $parentMeta
        }
    }
}
