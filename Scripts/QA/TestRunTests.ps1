<#
.SYNOPSIS
    Deterministic contract and negative-path verification harness for Scripts/QA/RunTests.ps1 and CompareResults.ps1 (Q02/Q03).
.DESCRIPTION
    Creates an isolated temporary workspace, mock UnrealEditor-Cmd.exe, and fixture copies under Saved/QA/SelfTests/
    without modifying any production assets or original Saved/QA/Runs/ evidence. Verifies Q02 runner contracts plus
    all Q03 Summary v1, Finalize, Import presets/UI-limited, 1-depth Discover, CompareResults, and immutable
    Baseline Promotion contracts.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = (Resolve-Path -LiteralPath (Join-Path $scriptDir '..\..')).Path
$runTestsPath = (Resolve-Path -LiteralPath (Join-Path $scriptDir 'RunTests.ps1')).Path
$compareResultsPath = (Resolve-Path -LiteralPath (Join-Path $scriptDir 'CompareResults.ps1')).Path
$manifestPath = (Resolve-Path -LiteralPath (Join-Path $scriptDir 'ExpectedTests.json')).Path
$iniPath = (Resolve-Path -LiteralPath (Join-Path $repoRoot 'Config\DefaultEngine.ini')).Path
$gameIniPath = (Resolve-Path -LiteralPath (Join-Path $repoRoot 'Config\DefaultGame.ini')).Path

$selfTestRoot = Join-Path $repoRoot ("Saved\QA\SelfTests\" + (Get-Date).ToUniversalTime().ToString('yyyyMMddTHHmmssfffZ') + '-' + [guid]::NewGuid().ToString('N').Substring(0, 6))
[void][System.IO.Directory]::CreateDirectory($selfTestRoot)

$mockEngineRoot = Join-Path $selfTestRoot 'Mock Engine Root'
$mockBuildDir = Join-Path $mockEngineRoot 'Engine\Build'
$mockBinDir = Join-Path $mockEngineRoot 'Engine\Binaries\Win64'
[void][System.IO.Directory]::CreateDirectory($mockBuildDir)
[void][System.IO.Directory]::CreateDirectory($mockBinDir)

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$buildVer = '{"MajorVersion":5,"MinorVersion":8,"PatchVersion":4,"Changelist":58902052,"BranchName":"++UE5+Release-5.8"}'
[System.IO.File]::WriteAllText((Join-Path $mockBuildDir 'Build.version'), $buildVer, $utf8NoBom)

# Build tiny native mock UnrealEditor-Cmd.exe using PowerShell 5.1 Add-Type
$stubExePath = Join-Path $mockBinDir 'UnrealEditor-Cmd.exe'
$csharpSource = @'
using System;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Threading;

public static class MockUnrealEditorCmd {
    public static int Main(string[] args) {
        Console.WriteLine("Child SDK probe output");
        string joined = string.Join(" ", args);
        string absLog = ExtractArgValue(args, "-ABSLOG=");
        string exportPath = ExtractArgValue(args, "-ReportExportPath=");
        string scenario = Environment.GetEnvironmentVariable("BTE_MOCK_SCENARIO") ?? "PASS";
        string manifestFile = Environment.GetEnvironmentVariable("BTE_MOCK_MANIFEST");

        if (!string.IsNullOrEmpty(absLog)) {
            Directory.CreateDirectory(Path.GetDirectoryName(absLog));
        }

        if (joined.Contains("Automation List")) {
            if (scenario == "DISCOVERY_ZERO") {
                WriteLines(absLog, new string[] {
                    "LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111",
                    "LogAutomationController: Received RequestTestsReplyCompleteMessage from 11111111111111111111111111111111",
                    "LogAutomationCommandLine: Display: Found 0 Automation Tests",
                    "LogAutomationCommandLine: Display: ...Automation Test Queue Empty 0 tests performed."
                });
                return 0;
            }
            var lines = new System.Collections.Generic.List<string>();
            lines.Add("LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111");
            lines.Add("LogAutomationController: Received RequestTestsReplyCompleteMessage from 11111111111111111111111111111111");
            var ids = ExtractAllNativeIds(manifestFile);
            lines.Add("LogAutomationCommandLine: Display: Found " + ids.Count + " Automation Tests");
            foreach (string id in ids) {
                lines.Add("LogAutomationCommandLine: Display: \t'" + id + "'");
            }
            lines.Add("LogAutomationCommandLine: Display: ...Automation Test Queue Empty 0 tests performed.");
            WriteLines(absLog, lines.ToArray());
            return scenario == "DISCOVERY_NONZERO" ? 7 : 0;
        }

        if (scenario == "TIMEOUT_WITH_CHILD") {
            WriteLines(absLog, new string[] {
                "LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111",
                "LogAutomationCommandLine: Display: Found 6 automation tests based on 'Group:BTEQuick'"
            });
            var psi = new ProcessStartInfo("cmd.exe", "/c ping -n 30 127.0.0.1 >nul");
            psi.CreateNoWindow = true;
            psi.UseShellExecute = false;
            var child = Process.Start(psi);
            string marker = Environment.GetEnvironmentVariable("BTE_MOCK_CHILD_PID_FILE");
            if (!string.IsNullOrEmpty(marker)) {
                File.WriteAllText(marker, child.Id.ToString());
            }
            Thread.Sleep(30000);
            return 0;
        }

        if (scenario == "ABORT_WAIT") {
            WriteLines(absLog, new string[] {
                "LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111"
            });
            Thread.Sleep(20000);
            return 0;
        }

        if (scenario == "WORKER_LOSS") {
            WriteLines(absLog, new string[] {
                "LogAutomationController: Error: Lost connection to automation worker 11111111111111111111111111111111"
            });
            return 1;
        }

        if (scenario == "MISSING_REPORT") {
            WriteLines(absLog, new string[] {
                "LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111",
                "LogAutomationCommandLine: Display: Found 6 automation tests based on 'Group:BTEQuick'",
                "LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: 0 ****",
                "LogCore: Engine exit requested (reason: Win RequestExit)"
            });
            return 0;
        }

        if (scenario == "INTENTIONAL_FAIL") {
            WriteLines(absLog, new string[] {
                "LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111",
                "LogAutomationCommandLine: Display: Found 6 automation tests based on 'Group:BTEQuick'",
                "LogAutomationController: Display: Test Started. Name={T01a} Path={BornToEndure.Pet.CommandPolicy.T01a}",
                "LogAutomationController: Display: Test Completed. Result={Fail} Name={T01a} Path={BornToEndure.Pet.CommandPolicy.T01a}",
                "LogAutomationController: Display: Test Started. Name={T01b} Path={BornToEndure.Pet.CommandPolicy.T01b}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01b} Path={BornToEndure.Pet.CommandPolicy.T01b}",
                "LogAutomationController: Display: Test Started. Name={T01c} Path={BornToEndure.Pet.CommandPolicy.T01c}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01c} Path={BornToEndure.Pet.CommandPolicy.T01c}",
                "LogAutomationController: Display: Test Started. Name={T01d} Path={BornToEndure.Pet.CommandPolicy.T01d}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01d} Path={BornToEndure.Pet.CommandPolicy.T01d}",
                "LogAutomationController: Display: Test Started. Name={T01e} Path={BornToEndure.Pet.CommandPolicy.T01e}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01e} Path={BornToEndure.Pet.CommandPolicy.T01e}",
                "LogAutomationController: Display: Test Started. Name={T01m} Path={BornToEndure.Pet.CommandPolicy.T01m}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01m} Path={BornToEndure.Pet.CommandPolicy.T01m}",
                "LogAutomationController: Display: Successfully wrote json results file!",
                "LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: -1 ****",
                "LogCore: Engine exit requested (reason: Win RequestExit)"
            });
            string json = "{\"succeeded\":5,\"succeededWithWarnings\":0,\"failed\":1,\"notRun\":0,\"inProcess\":0,\"tests\":["
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01a\",\"state\":\"Fail\",\"warnings\":0,\"errors\":1,\"entries\":[{\"event\":{\"type\":\"Error\",\"message\":\"Intentional failure probe\"}}]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01b\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01c\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01d\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01e\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01m\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]}"
                + "]}";
            Directory.CreateDirectory(exportPath);
            File.WriteAllText(Path.Combine(exportPath, "index.json"), json, new UTF8Encoding(false));
            return -1;
        }

        if (scenario == "NONZERO_EXIT_CLEAN_TESTS") {
            WriteLines(absLog, new string[] {
                "LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111",
                "LogAutomationCommandLine: Display: Found 6 automation tests based on 'Group:BTEQuick'",
                "LogAutomationController: Display: Test Started. Name={T01a} Path={BornToEndure.Pet.CommandPolicy.T01a}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01a} Path={BornToEndure.Pet.CommandPolicy.T01a}",
                "LogAutomationController: Display: Test Started. Name={T01b} Path={BornToEndure.Pet.CommandPolicy.T01b}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01b} Path={BornToEndure.Pet.CommandPolicy.T01b}",
                "LogAutomationController: Display: Test Started. Name={T01c} Path={BornToEndure.Pet.CommandPolicy.T01c}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01c} Path={BornToEndure.Pet.CommandPolicy.T01c}",
                "LogAutomationController: Display: Test Started. Name={T01d} Path={BornToEndure.Pet.CommandPolicy.T01d}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01d} Path={BornToEndure.Pet.CommandPolicy.T01d}",
                "LogAutomationController: Display: Test Started. Name={T01e} Path={BornToEndure.Pet.CommandPolicy.T01e}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01e} Path={BornToEndure.Pet.CommandPolicy.T01e}",
                "LogAutomationController: Display: Test Started. Name={T01m} Path={BornToEndure.Pet.CommandPolicy.T01m}",
                "LogAutomationController: Display: Test Completed. Result={Success} Name={T01m} Path={BornToEndure.Pet.CommandPolicy.T01m}",
                "LogAutomationController: Display: Successfully wrote json results file!",
                "LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: 0 ****",
                "LogCore: Engine exit requested (reason: Win RequestExit)"
            });
            string okJson = "{\"succeeded\":6,\"succeededWithWarnings\":0,\"failed\":0,\"notRun\":0,\"inProcess\":0,\"tests\":["
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01a\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01b\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01c\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01d\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01e\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
                + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01m\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]}"
                + "]}";
            Directory.CreateDirectory(exportPath);
            File.WriteAllText(Path.Combine(exportPath, "index.json"), okJson, new UTF8Encoding(false));
            return 7;
        }

        // Default PASS for BTEQuick
        WriteLines(absLog, new string[] {
            "LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111",
            "LogAutomationCommandLine: Display: Found 6 automation tests based on 'Group:BTEQuick'",
            "LogAutomationController: Display: Test Started. Name={T01a} Path={BornToEndure.Pet.CommandPolicy.T01a}",
            "LogAutomationController: Display: Test Completed. Result={Success} Name={T01a} Path={BornToEndure.Pet.CommandPolicy.T01a}",
            "LogAutomationController: Display: Test Started. Name={T01b} Path={BornToEndure.Pet.CommandPolicy.T01b}",
            "LogAutomationController: Display: Test Completed. Result={Success} Name={T01b} Path={BornToEndure.Pet.CommandPolicy.T01b}",
            "LogAutomationController: Display: Test Started. Name={T01c} Path={BornToEndure.Pet.CommandPolicy.T01c}",
            "LogAutomationController: Display: Test Completed. Result={Success} Name={T01c} Path={BornToEndure.Pet.CommandPolicy.T01c}",
            "LogAutomationController: Display: Test Started. Name={T01d} Path={BornToEndure.Pet.CommandPolicy.T01d}",
            "LogAutomationController: Display: Test Completed. Result={Success} Name={T01d} Path={BornToEndure.Pet.CommandPolicy.T01d}",
            "LogAutomationController: Display: Test Started. Name={T01e} Path={BornToEndure.Pet.CommandPolicy.T01e}",
            "LogAutomationController: Display: Test Completed. Result={Success} Name={T01e} Path={BornToEndure.Pet.CommandPolicy.T01e}",
            "LogAutomationController: Display: Test Started. Name={T01m} Path={BornToEndure.Pet.CommandPolicy.T01m}",
            "LogAutomationController: Display: Test Completed. Result={Success} Name={T01m} Path={BornToEndure.Pet.CommandPolicy.T01m}",
            "LogAutomationController: Display: Successfully wrote json results file!",
            "LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: 0 ****",
            "LogCore: Engine exit requested (reason: Win RequestExit)"
        });
        string passJson = "{\"succeeded\":6,\"succeededWithWarnings\":0,\"failed\":0,\"notRun\":0,\"inProcess\":0,\"tests\":["
            + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01a\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
            + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01b\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
            + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01c\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
            + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01d\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
            + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01e\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]},"
            + "{\"fullTestPath\":\"BornToEndure.Pet.CommandPolicy.T01m\",\"state\":\"Success\",\"warnings\":0,\"errors\":0,\"entries\":[]}"
            + "]}";
        Directory.CreateDirectory(exportPath);
        File.WriteAllText(Path.Combine(exportPath, "index.json"), passJson, new UTF8Encoding(false));
        return 0;
    }

    private static string ExtractArgValue(string[] args, string prefix) {
        foreach (string a in args) {
            if (a.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)) {
                return a.Substring(prefix.Length).Trim('"');
            }
        }
        return "";
    }

    private static void WriteLines(string path, string[] lines) {
        if (!string.IsNullOrEmpty(path)) {
            File.WriteAllLines(path, lines, new UTF8Encoding(false));
        }
    }

    private static System.Collections.Generic.List<string> ExtractAllNativeIds(string manifestPath) {
        var result = new System.Collections.Generic.List<string>();
        if (string.IsNullOrEmpty(manifestPath) || !File.Exists(manifestPath)) { return result; }
        string txt = File.ReadAllText(manifestPath, Encoding.UTF8);
        var rx = new System.Text.RegularExpressions.Regex("\"nativeId\"\\s*:\\s*\"([^\"]+)\"");
        foreach (System.Text.RegularExpressions.Match m in rx.Matches(txt)) {
            result.Add(m.Groups[1].Value);
        }
        return result;
    }
}
'@

Add-Type -TypeDefinition $csharpSource -OutputType ConsoleApplication -OutputAssembly $stubExePath

# Create spaced project workspace mirror (lightweight, zero production asset edits)
$spacedProjectRoot = Join-Path $selfTestRoot 'Space Project Dir'
$spacedRunsRoot = Join-Path $selfTestRoot 'Space Runs Root'
[void][System.IO.Directory]::CreateDirectory((Join-Path $spacedProjectRoot 'Config'))
[void][System.IO.Directory]::CreateDirectory((Join-Path $spacedProjectRoot 'Binaries\Win64'))
[void][System.IO.Directory]::CreateDirectory((Join-Path $spacedProjectRoot 'Source'))
Copy-Item -LiteralPath (Join-Path $repoRoot 'BornToEndure.uproject') -Destination (Join-Path $spacedProjectRoot 'BornToEndure.uproject')
Copy-Item -LiteralPath $iniPath -Destination (Join-Path $spacedProjectRoot 'Config\DefaultEngine.ini')
if (Test-Path -LiteralPath $gameIniPath -PathType Leaf) {
    Copy-Item -LiteralPath $gameIniPath -Destination (Join-Path $spacedProjectRoot 'Config\DefaultGame.ini')
}
Copy-Item -LiteralPath (Join-Path $repoRoot 'Binaries\Win64\BornToEndureEditor.target') -Destination (Join-Path $spacedProjectRoot 'Binaries\Win64\BornToEndureEditor.target')
$dummySrc = Join-Path $spacedProjectRoot 'Source\Dummy.cpp'
[System.IO.File]::WriteAllText($dummySrc, "// dummy`n", $utf8NoBom)
Start-Sleep -Milliseconds 100
$dll1 = Join-Path $spacedProjectRoot 'Binaries\Win64\UnrealEditor-BornToEndure.dll'
$dll2 = Join-Path $spacedProjectRoot 'Binaries\Win64\UnrealEditor-BornToEndurePetAITests.dll'
[System.IO.File]::WriteAllText($dll1, 'MZ-MOCK', $utf8NoBom)
[System.IO.File]::WriteAllText($dll2, 'MZ-MOCK', $utf8NoBom)
[System.IO.File]::SetLastWriteTimeUtc((Join-Path $spacedProjectRoot 'Binaries\Win64\BornToEndureEditor.target'), [datetime]::UtcNow)
[System.IO.File]::SetLastWriteTimeUtc($dll1, [datetime]::UtcNow)
[System.IO.File]::SetLastWriteTimeUtc($dll2, [datetime]::UtcNow)
$spacedUproject = Join-Path $spacedProjectRoot 'BornToEndure.uproject'

$env:BTE_ENGINE_ROOT = $mockEngineRoot
$env:BTE_MOCK_MANIFEST = $manifestPath

$failures = New-Object System.Collections.Generic.List[string]
$results = New-Object System.Collections.Generic.List[object]

function Invoke-RunTestsCase {
    param(
        [string]$Name,
        [string[]]$ArgList,
        [string]$MockScenario = 'PASS',
        [int[]]$ExpectedExitCodes = @(0),
        [string]$ExpectedStatus = 'passed'
    )
    $env:BTE_MOCK_SCENARIO = $MockScenario
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = 'powershell.exe'
    $quotedArgs = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ('"' + $runTestsPath + '"')) + $ArgList
    $psi.Arguments = $quotedArgs -join ' '
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    $stdout = $p.StandardOutput.ReadToEnd()
    $stderr = $p.StandardError.ReadToEnd()
    $p.WaitForExit()
    $ec = $p.ExitCode
    $lines = @($stdout -split "`r?`n" | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    $lastJson = $null
    if ($lines.Count -gt 0) {
        try { $lastJson = $lines[-1] | ConvertFrom-Json } catch {}
    }

    $ok = ($ExpectedExitCodes -contains $ec -and $lines.Count -eq 1)
    if ($null -eq $lastJson -or [string]$lastJson.status -ne $ExpectedStatus) {
        $ok = $false
    }
    $rec = [pscustomobject]@{
        Case           = $Name
        Passed         = $ok
        ExitCode       = $ec
        Status         = if ($null -ne $lastJson) { $lastJson.status } else { 'NO_JSON' }
        ExpectedStatus = $ExpectedStatus
        Reason         = if ($null -ne $lastJson) { $lastJson.reason } else { $stderr }
        SummaryPath    = if ($null -ne $lastJson) { $lastJson.summaryPath } else { $null }
    }
    [void]$results.Add($rec)
    if (-not $ok) {
        [void]$failures.Add("$Name failed: exit=$ec status=$($rec.Status) expected=$ExpectedStatus reason=$($rec.Reason)")
    }
    return $lastJson
}

# 1. Spaced project + spaced report root PASS
$r1 = Invoke-RunTestsCase -Name 'SpacedPaths_Pass' -ArgList @('-Profile', 'Quick', '-RunId', 'Case1-SpacedPass', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'PASS' -ExpectedExitCodes @(0) -ExpectedStatus 'passed'

if ($r1.buildStatus -ne 'notRun' -or $r1.freshness -ne 'timestampCheck' -or
    $r1.counts.completed -ne 6 -or $r1.counts.executed -ne 6 -or $r1.counts.failed -ne 0 -or
    $r1.missing -ne 0 -or $r1.extra -ne 0 -or $r1.assertionsOutcome -ne 'Passed' -or
    $r1.cleanupOutcome -ne 'NotApplicable') {
    [void]$failures.Add('Unexpected compact pass envelope')
}

# 2. Concurrent directory collision
$null = Invoke-RunTestsCase -Name 'DirectoryCollision' -ArgList @('-Profile', 'Quick', '-RunId', 'Case1-SpacedPass', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'PASS' -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'

# 3. Unknown group
$null = Invoke-RunTestsCase -Name 'UnknownGroup' -ArgList @('-Group', 'BTEDoesNotExist', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'PASS' -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'

# 4. SetupAssets rejected in -Tests
$null = Invoke-RunTestsCase -Name 'SetupAssetsRejected' -ArgList @('-Tests', 'BornToEndure.PetAI.P08.SetupAssets', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'PASS' -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'

# 5. Discovery-only does not pass
$null = Invoke-RunTestsCase -Name 'DiscoveryOnlyNonPassing' -ArgList @('-Profile', 'Quick', '-PreflightOnly', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'PASS' -ExpectedExitCodes @(2) -ExpectedStatus 'discoveryOnly'

# 6. Zero discovery matches rejected
$null = Invoke-RunTestsCase -Name 'DiscoveryZeroBlocked' -ArgList @('-Profile', 'Quick', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'DISCOVERY_ZERO' -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'

# 7. Intentionally failing test + clean Quit handshake
$r7 = Invoke-RunTestsCase -Name 'IntentionalFail_CleanQuit' -ArgList @('-Profile', 'Quick', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'INTENTIONAL_FAIL' -ExpectedExitCodes @(1) -ExpectedStatus 'failed'
if ($null -ne $r7 -and (Test-Path -LiteralPath $r7.summaryPath)) {
    $sum7 = Get-Content -LiteralPath $r7.summaryPath -Raw | ConvertFrom-Json
    if ($r7.counts.failed -ne 1 -or $r7.failureIds.Count -ne 1 -or -not $sum7.terminalSignals.testCompleteFound -or -not $sum7.terminalSignals.quitClean -or $sum7.counts.failed -ne 1) {
        [void]$failures.Add('IntentionalFail_CleanQuit missing testCompleteFound/quitClean/failed=1')
    }
}

# 8. Worker loss -> incomplete
$r8 = Invoke-RunTestsCase -Name 'WorkerLoss_Incomplete' -ArgList @('-Profile', 'Quick', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'WORKER_LOSS' -ExpectedExitCodes @(1) -ExpectedStatus 'incomplete'
if ($null -ne $r8 -and (Test-Path -LiteralPath $r8.summaryPath)) {
    $sum8 = Get-Content -LiteralPath $r8.summaryPath -Raw | ConvertFrom-Json
    if (-not $sum8.terminalSignals.workerLost) {
        [void]$failures.Add('WorkerLoss_Incomplete did not flag workerLost=true')
    }
}

# 9. Missing report despite exit 0 -> incomplete
$r9 = Invoke-RunTestsCase -Name 'MissingReport_Incomplete' -ArgList @('-Profile', 'Quick', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'MISSING_REPORT' -ExpectedExitCodes @(1) -ExpectedStatus 'incomplete'
if ($null -ne $r9 -and (Test-Path -LiteralPath $r9.summaryPath)) {
    $sum9 = Get-Content -LiteralPath $r9.summaryPath -Raw | ConvertFrom-Json
    if ($sum9.reportValid) {
        [void]$failures.Add('MissingReport_Incomplete incorrectly marked reportValid=true')
    }
}

# 10. Timeout + owned process tree kill
$childPidMarker = Join-Path $selfTestRoot 'child_pid.txt'
$env:BTE_MOCK_CHILD_PID_FILE = $childPidMarker
$r10 = Invoke-RunTestsCase -Name 'Timeout_KillsOwnedTree' -ArgList @('-Profile', 'Quick', '-ExecutionTimeoutSeconds', '2', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'TIMEOUT_WITH_CHILD' -ExpectedExitCodes @(1) -ExpectedStatus 'timedOut'
if (Test-Path -LiteralPath $childPidMarker) {
    $childPid = [int](Get-Content -LiteralPath $childPidMarker -Raw).Trim()
    Start-Sleep -Milliseconds 300
    $stillAlive = Get-Process -Id $childPid -ErrorAction SilentlyContinue
    if ($null -ne $stillAlive) {
        Stop-Process -Id $childPid -Force -ErrorAction SilentlyContinue
        [void]$failures.Add("Timeout_KillsOwnedTree left child PID $childPid alive")
    }
}
else {
    [void]$failures.Add('Timeout_KillsOwnedTree did not spawn child PID marker')
}

# 11. Abort via PowerShell runspace Stop()
$env:BTE_MOCK_SCENARIO = 'ABORT_WAIT'
$ps = [powershell]::Create()
[void]$ps.AddScript("& '$runTestsPath' -Profile Quick -RunId 'Case11-Abort' -ProjectPath '$spacedUproject' -RunsRoot '$spacedRunsRoot'")
$async = $ps.BeginInvoke()
Start-Sleep -Seconds 3
$ps.Stop()
$ps.Dispose()
Start-Sleep -Milliseconds 300
$abortLog = Join-Path $spacedRunsRoot 'Case11-Abort\Execution.log'
$abortSumPath = Join-Path $spacedRunsRoot 'Case11-Abort\Summary.json'
$abortSum = if (Test-Path -LiteralPath $abortSumPath) { Get-Content -LiteralPath $abortSumPath -Raw | ConvertFrom-Json } else { $null }
$abortOk = (Test-Path -LiteralPath $abortLog) -and ($null -ne $abortSum) -and ($abortSum.status -eq 'aborted')
[void]$results.Add([pscustomobject]@{
    Case           = 'Abort_PreservesLog'
    Passed         = $abortOk
    ExitCode       = $null
    Status         = if ($null -ne $abortSum) { $abortSum.status } else { 'missing_summary' }
    ExpectedStatus = 'aborted'
    Reason         = if ($abortOk) { 'Runspace Stop() terminated child, preserved Execution.log, finalized Summary=aborted' } else { "abortLog=$(Test-Path -LiteralPath $abortLog) summary=$abortSumPath" }
    SummaryPath    = $abortSumPath
})
if (-not $abortOk) {
    [void]$failures.Add('Abort_PreservesLog failed: Execution.log or aborted Summary.json missing after Stop()')
}

# The unchanged module and receipt can predate a changed implementation file.
$quickArgs = @('-Profile','Quick','-ProjectPath',('"' + $spacedUproject + '"'),'-RunsRoot',('"' + $spacedRunsRoot + '"'))
$badDiscovery = Invoke-RunTestsCase -Name 'DiscoveryNonzeroBlocked' -ArgList $quickArgs -MockScenario 'DISCOVERY_NONZERO' -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'
if ($badDiscovery.reason -notlike '*Discovery*exit=7*' -or (Test-Path -LiteralPath (Join-Path $spacedRunsRoot "$($badDiscovery.runId)\Execution.log"))) {
    [void]$failures.Add('Invalid discovery exit must stop execution')
}
# Reuse the six-leaf mock in two isolated children to verify aggregate accounting.
$pairManifest = Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
$second = $pairManifest.profiles.Quick.children[0].PSObject.Copy()
$second.childId = 'SecondQuick'
$pairManifest.profiles.Quick.children += $second
$pairPath = Join-Path $selfTestRoot 'QuickPair.json'
[IO.File]::WriteAllText($pairPath, ($pairManifest | ConvertTo-Json -Depth 32), $utf8NoBom)
$pair = Invoke-RunTestsCase -Name 'AggregateEnvelope' -ArgList ($quickArgs + @('-ManifestPath',('"' + $pairPath + '"'))) -ExpectedStatus 'passed'
if ($null -ne $pair -and ($pair.counts.completed -ne 12 -or $pair.counts.expected -ne 12 -or
    $pair.missing -ne 0 -or $pair.assertionsOutcome -ne 'Passed' -or $pair.cleanupOutcome -ne 'NotApplicable')) {
    [void]$failures.Add('Incorrect aggregate counts or outcomes')
}
$finalizePair = @('-Mode','Finalize','-RunId',$pair.runId,'-ProjectPath',('"' + $spacedUproject + '"'),'-RunsRoot',('"' + $spacedRunsRoot + '"'))
$null = Invoke-RunTestsCase -Name 'FinalizeRepeatedIds' -ArgList $finalizePair
$pairMeta = Get-Content -LiteralPath $pair.metadataPath -Raw -Encoding UTF8 | ConvertFrom-Json
$originalIds = @($pairMeta.manifest.expectedIds)
foreach ($case in 'ChangedMultiplicity','Interrupted') {
    $pairMeta.lifecycleState = 'Aborted'
    if ($case -eq 'ChangedMultiplicity') {
        # Preserve both total count and unique IDs while moving one occurrence.
        $pairMeta.manifest.expectedIds[0] = $originalIds[1]
    } else {
        $pairMeta.manifest.expectedIds = $originalIds
        $pairMeta.childRunIds = @($pairMeta.childRunIds[0])
    }
    [IO.File]::WriteAllText($pair.metadataPath, ($pairMeta | ConvertTo-Json -Depth 32), $utf8NoBom)
    $partial = Invoke-RunTestsCase -Name "Finalize_$case" -ArgList $finalizePair -ExpectedExitCodes @(1) -ExpectedStatus 'incomplete'
    $partialSummary = Get-Content -LiteralPath $partial.summaryPath -Raw | ConvertFrom-Json
    if ($partial.reason -notlike '*scope mismatch*' -or $partialSummary.counts.expected -ne 12 -or $partialSummary.reportValid) {
        [void]$failures.Add("Lost original scope in $case")
    }
}
$receipt = Join-Path $spacedProjectRoot 'Binaries\Win64\BornToEndureEditor.target'
$now = [datetime]::UtcNow
[IO.File]::SetLastWriteTimeUtc($receipt, $now.AddDays(-2))
[IO.File]::SetLastWriteTimeUtc($dummySrc, $now.AddDays(-1))
[IO.File]::SetLastWriteTimeUtc($spacedUproject, $now.AddDays(-1))
foreach ($module in 'BornToEndure','BornToEndurePetAITests') {
    $dir = Join-Path $spacedProjectRoot "Source\$module"
    [void][IO.Directory]::CreateDirectory($dir)
    $cpp = Join-Path $dir 'Increment.cpp'
    [IO.File]::WriteAllText($cpp, '// changed', $utf8NoBom)
    [IO.File]::SetLastWriteTimeUtc($cpp, $now.AddMinutes(-1))
    $owner, $other = if ($module -eq 'BornToEndure') { $dll1,$dll2 } else { $dll2,$dll1 }
    [IO.File]::SetLastWriteTimeUtc($owner, $now)
    [IO.File]::SetLastWriteTimeUtc($other, $now.AddHours(-1))
    $null = Invoke-RunTestsCase -Name "Increment_$module" -ArgList $quickArgs -ExpectedStatus 'passed'
    [IO.File]::SetLastWriteTimeUtc($owner, $now.AddHours(-1))
    [IO.File]::SetLastWriteTimeUtc($other, $now)
    $stale = Invoke-RunTestsCase -Name "Stale_$module" -ArgList $quickArgs -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'
    if ($stale.freshness -ne 'blocked' -or $stale.reason -notlike '*Increment.cpp*') { throw 'Wrong stale module verdict' }
    [IO.File]::SetLastWriteTimeUtc($cpp, $now.AddDays(-1))
}
$header = Join-Path $dir 'Shared.h'
[IO.File]::WriteAllText($header, '// shared', $utf8NoBom)
$null = Invoke-RunTestsCase -Name 'SharedHeader_RequiresBuild' -ArgList $quickArgs -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'
$batchDir = Join-Path $mockBuildDir 'BatchFiles'
[void][IO.Directory]::CreateDirectory($batchDir)
$batch = Join-Path $batchDir 'Build.bat'
[IO.File]::WriteAllText($batch, '@exit /b 1', $utf8NoBom)
$failedBuild = Invoke-RunTestsCase -Name 'BuildFailure_Blocked' -ArgList ($quickArgs + '-Build') -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'
[IO.File]::WriteAllText($batch, '@exit /b 0', $utf8NoBom)
$built = Invoke-RunTestsCase -Name 'BuildSuccess_UnchangedModule' -ArgList ($quickArgs + '-Build') -ExpectedStatus 'passed'
if ($failedBuild.buildStatus -ne 'failed' -or $built.buildStatus -ne 'succeeded' -or $built.freshness -ne 'UBT') { throw 'Wrong build verdict' }
[IO.File]::SetLastWriteTimeUtc($header, $now.AddDays(-1))
[IO.File]::WriteAllText($dll2, '', $utf8NoBom)
$null = Invoke-RunTestsCase -Name 'EmptyDll_AfterBuild' -ArgList ($quickArgs + '-Build') -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'
[IO.File]::WriteAllText($dll2, 'MZ-MOCK', $utf8NoBom)

# 12. Source/build mismatch detection
[System.IO.File]::SetLastWriteTimeUtc($dummySrc, [datetime]::UtcNow.AddMinutes(5))
$null = Invoke-RunTestsCase -Name 'SourceBuildMismatch_Blocked' -ArgList @('-Profile', 'Quick', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $spacedRunsRoot + '"')) -MockScenario 'PASS' -ExpectedExitCodes @(2) -ExpectedStatus 'blocked'

# Restore dummy source timestamp older than binaries for Q03 live/script tests
[System.IO.File]::SetLastWriteTimeUtc($dummySrc, [datetime]::UtcNow.AddMinutes(-10))
[System.IO.File]::SetLastWriteTimeUtc((Join-Path $spacedProjectRoot 'Binaries\Win64\BornToEndureEditor.target'), [datetime]::UtcNow)
[System.IO.File]::SetLastWriteTimeUtc($dll1, [datetime]::UtcNow)
[System.IO.File]::SetLastWriteTimeUtc($dll2, [datetime]::UtcNow)

# ==============================================================================
# Q03 Verification Cases (isolated fixtures under $selfTestRoot)
# ==============================================================================
$q03RunsRoot = Join-Path $selfTestRoot 'Q03Runs'
$q03BaselinesRoot = Join-Path $selfTestRoot 'Q03Baselines'
$q03FixturesRoot = Join-Path $selfTestRoot 'Q03Fixtures'
[void][System.IO.Directory]::CreateDirectory($q03RunsRoot)
[void][System.IO.Directory]::CreateDirectory($q03BaselinesRoot)
[void][System.IO.Directory]::CreateDirectory($q03FixturesRoot)

function Invoke-PsJsonScript {
    param(
        [string]$ScriptPath,
        [string[]]$ArgList
    )
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = 'powershell.exe'
    $quotedArgs = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ('"' + $ScriptPath + '"')) + $ArgList
    $psi.Arguments = $quotedArgs -join ' '
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    $stdout = $p.StandardOutput.ReadToEnd()
    $stderr = $p.StandardError.ReadToEnd()
    $p.WaitForExit()
    $lines = @($stdout -split "`r?`n" | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    $obj = $null
    if ($lines.Count -gt 0) {
        try { $obj = $lines[-1] | ConvertFrom-Json } catch {}
    }
    return [pscustomobject]@{
        ExitCode = $p.ExitCode
        Json     = $obj
        Stdout   = $stdout
        Stderr   = $stderr
    }
}

function Add-Q03CheckResult {
    param([string]$Name, [bool]$Passed, [string]$Status, [string]$Expected, [string]$Reason)
    [void]$results.Add([pscustomobject]@{
        Case           = $Name
        Passed         = $Passed
        ExitCode       = $null
        Status         = $Status
        ExpectedStatus = $Expected
        Reason         = $Reason
        SummaryPath    = $null
    })
    if (-not $Passed) {
        [void]$failures.Add("$Name failed: status=$Status expected=$Expected reason=$Reason")
    }
}

function New-MockRunFixture {
    param(
        [string]$RunId,
        [string]$ProfileName = 'Quick',
        [string]$GroupName = 'BTEQuick',
        [string]$RhiName = 'NullRHI',
        [string]$UtcStarted = '2026-12-08T01:00:00.000Z',
        [string[]]$ExpectedIds = @(
            'BornToEndure.Pet.CommandPolicy.T01a',
            'BornToEndure.Pet.CommandPolicy.T01b',
            'BornToEndure.Pet.CommandPolicy.T01c',
            'BornToEndure.Pet.CommandPolicy.T01d',
            'BornToEndure.Pet.CommandPolicy.T01e',
            'BornToEndure.Pet.CommandPolicy.T01m'
        ),
        [string]$GitCommit = '1111111111111111111111111111111111111111',
        [bool]$GitDirty = $false,
        [string]$TrackedDigest = 'aaaa',
        [string]$DllSha = 'bbbb',
        [string]$World = 'worldless/isolated',
        [string]$Map = $null,
        [string]$NetMode = 'None',
        [string]$LifecycleState = 'Completed',
        $RunnerProcess = $null,
        [Nullable[int]]$ExitCode = 0,
        [string]$LogText = '',
        [string]$IndexJsonText = '',
        [string]$RetryOfId = $null,
        [string]$RootDir = $q03RunsRoot
    )
    $dir = Join-Path $RootDir $RunId
    [void][System.IO.Directory]::CreateDirectory($dir)
    $logP = Join-Path $dir 'Execution.log'
    $repP = Join-Path $dir 'index.json'
    $metaP = Join-Path $dir 'RunMetadata.json'
    if ($null -ne $LogText -and $LogText -ne '__OMIT__') {
        [System.IO.File]::WriteAllText($logP, $LogText, $utf8NoBom)
    }
    if ($null -ne $IndexJsonText -and $IndexJsonText -ne '__OMIT__') {
        [System.IO.File]::WriteAllText($repP, $IndexJsonText, $utf8NoBom)
    }
    $expSha = ([System.BitConverter]::ToString(([System.Security.Cryptography.SHA256]::Create()).ComputeHash($utf8NoBom.GetBytes((($ExpectedIds | Sort-Object) -join "`n")))) -replace '-', '').ToLowerInvariant()
    $meta = [pscustomobject]@{
        schemaVersion    = 1
        runId            = $RunId
        parentRunId      = $null
        childRunIds      = @()
        retryOf          = $RetryOfId
        origin           = 'CLI'
        timestamps       = [pscustomobject]@{ utcCreated = $UtcStarted; utcStarted = $UtcStarted; utcFinished = $null; durationSeconds = $null }
        engine           = [pscustomobject]@{ engineRoot = $mockEngineRoot; buildVersion = [pscustomobject]@{ MajorVersion = 5; MinorVersion = 8; PatchVersion = 4; Changelist = 58902052 } }
        host             = [pscustomobject]@{ os = 'Win11'; platform = 'Win64'; machineName = $env:COMPUTERNAME; psVersion = '5.1' }
        target           = [pscustomobject]@{ name = 'BornToEndureEditor'; configuration = 'Development'; platform = 'Win64'; receiptPath = (Join-Path $spacedProjectRoot 'Binaries\Win64\BornToEndureEditor.target') }
        git              = [pscustomobject]@{ branch = 'feat/pet-ai-system'; commit = $GitCommit; dirty = $GitDirty; statusDigest = $TrackedDigest; trackedChangesDigest = $TrackedDigest }
        fingerprints     = [pscustomobject]@{
            uprojectSha256         = 'up1'
            defaultEngineIniSha256 = 'ini1'
            defaultGameIniSha256   = 'gini1'
            expectedTestsSha256    = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash.ToLowerInvariant()
            receiptSha256          = (Get-FileHash -LiteralPath (Join-Path $spacedProjectRoot 'Binaries\Win64\BornToEndureEditor.target') -Algorithm SHA256).Hash.ToLowerInvariant()
            moduleDllSha256        = [pscustomobject]@{ 'Binaries/Win64/UnrealEditor-BornToEndure.dll' = $DllSha }
            fixtureContractSha256  = 'fixcontract1'
        }
        compatibilityKey = "$ProfileName-$RhiName-testcompat01"
        manifest         = [pscustomobject]@{
            inventoryRevision      = 'Q02-P08-2026-12-07'
            contractRevision       = 1
            contractRevisionDigest = 'crev1'
            profile                = $ProfileName
            group                  = $GroupName
            expectedIds            = $ExpectedIds
            expectedIdsSha256      = $expSha
        }
        environment      = [pscustomobject]@{ worker = 'EditorContext'; world = $World; map = $Map; netMode = $NetMode; rhi = $RhiName; deviceClass = 'WindowsEditor|SM6' }
        exitCode         = $ExitCode
        lifecycleState   = $LifecycleState
        runnerProcess    = $RunnerProcess
        artifacts        = [pscustomobject]@{
            metadataPath = $metaP
            summaryPath  = (Join-Path $dir 'Summary.json')
            reportPath   = if ($IndexJsonText -ne '__OMIT__') { $repP } else { $null }
            logPath      = if ($LogText -ne '__OMIT__') { $logP } else { $null }
        }
    }
    [System.IO.File]::WriteAllText($metaP, ($meta | ConvertTo-Json -Depth 12) + "`n", $utf8NoBom)
    return $dir
}

# 13. Nonzero exit code despite clean tests in index.json -> incomplete
$r13 = Invoke-RunTestsCase -Name 'Q03_NonzeroExit_Incomplete' -ArgList @('-Profile', 'Quick', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"')) -MockScenario 'NONZERO_EXIT_CLEAN_TESTS' -ExpectedExitCodes @(1) -ExpectedStatus 'incomplete'

# 14. Import mode with Feature preset group (BTEFeatureCombat) - Q02 R2 fix verification
$combatIds = @(
    'BornToEndure.Pet.P03.DamageLifecycle','BornToEndure.Pet.P03.ProjectilePool','BornToEndure.Pet.P07.HitResult',
    'BornToEndure.Pet.P07.WeaponAreaDamage','BornToEndure.Pet.P07.WeaponAttackLease','BornToEndure.Pet.P07.WeaponEffectDispatch',
    'BornToEndure.Combat.Receiver','BornToEndure.Combat.Periodic','BornToEndure.Combat.DerivedLimits','BornToEndure.Combat.Extension'
)
$combatLog = @(
    'LogAutomationController: Received FindWorkersResponseMessage from 11111111111111111111111111111111'
    'LogAutomationController: 9415 tests available on 11111111111111111111111111111111'
    foreach ($id in $combatIds) {
        $shortName = $id.Split('.')[-1]
        "LogAutomationController: Display: Test Started. Name={$shortName} Path={$id}"
        "LogAutomationController: Display: Test Completed. Result={Success} Name={$shortName} Path={$id}"
    }
    'LogAutomationController: Display: Successfully wrote json results file!'
    'LogAutomationController: Sending StopTestSession'
) -join "`n"
$combatRep = @{
    succeeded = $combatIds.Count; succeededWithWarnings = 0; failed = 0; notRun = 0; inProcess = 0
    tests = @(foreach ($id in $combatIds) {
        @{ fullTestPath = $id; state = 'Success'; warnings = 0; errors = 0; entries = @() }
    })
} | ConvertTo-Json -Depth 5 -Compress
$combatLogPath = Join-Path $q03FixturesRoot 'CombatImport.log'
$combatRepPath = Join-Path $q03FixturesRoot 'CombatImport_index.json'
[System.IO.File]::WriteAllText($combatLogPath, $combatLog, $utf8NoBom)
[System.IO.File]::WriteAllText($combatRepPath, $combatRep, $utf8NoBom)
$r14 = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Import', '-Group', 'BTEFeatureCombat', '-ImportReportPath', ('"' + $combatRepPath + '"'), '-ImportLogPath', ('"' + $combatLogPath + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$m14 = if ($null -ne $r14.Json -and (Test-Path -LiteralPath $r14.Json.metadataPath)) { Get-Content -LiteralPath $r14.Json.metadataPath -Raw | ConvertFrom-Json } else { $null }
$ok14 = ($r14.ExitCode -eq 0) -and ($null -ne $r14.Json) -and ($r14.Json.status -eq 'passed') -and ($null -ne $m14) -and ($m14.manifest.featurePreset -eq 'Combat') -and (@(Compare-Object $combatIds $m14.manifest.expectedIds).Count -eq 0) -and ($m14.environment.rhi -eq 'NullRHI')
Add-Q03CheckResult -Name 'Q03_Import_FeaturePresetCombat' -Passed $ok14 -Status $(if ($null -ne $r14.Json) { $r14.Json.status } else { 'NO_JSON' }) -Expected 'passed' -Reason 'Verify Import resolves profiles.Feature.presets.Combat and NullRHI'

$r14b = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Import', '-Profile', 'Feature', '-FeaturePreset', 'Combat', '-ImportReportPath', ('"' + $combatRepPath + '"'), '-ImportLogPath', ('"' + $combatLogPath + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$m14b = if ($null -ne $r14b.Json -and (Test-Path -LiteralPath $r14b.Json.metadataPath)) { Get-Content -LiteralPath $r14b.Json.metadataPath -Raw | ConvertFrom-Json } else { $null }
$ok14b = ($r14b.ExitCode -eq 0) -and ($null -ne $r14b.Json) -and ($r14b.Json.status -eq 'passed') -and ($null -ne $m14b) -and ($m14b.manifest.featurePreset -eq 'Combat') -and (@(Compare-Object $combatIds $m14b.manifest.expectedIds).Count -eq 0)
Add-Q03CheckResult -Name 'Q03_Import_ProfileFeaturePresetCombat' -Passed $ok14b -Status $(if ($null -ne $r14b.Json) { $r14b.Json.status } else { 'NO_JSON' }) -Expected 'passed' -Reason 'Verify Import with -Profile Feature -FeaturePreset Combat resolves preset expectedIds'

# 15. Import mode without -ReportExportPath (default Editor session limited UI-only evidence)
$r15 = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Import', '-Group', 'BTEFeatureCombat', '-ImportLogPath', ('"' + $combatLogPath + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s15 = if ($null -ne $r15.Json -and (Test-Path -LiteralPath $r15.Json.summaryPath)) { Get-Content -LiteralPath $r15.Json.summaryPath -Raw | ConvertFrom-Json } else { $null }
$ok15 = ($r15.ExitCode -eq 1) -and ($null -ne $s15) -and ($s15.status -eq 'incomplete') -and ($s15.uiLimited -eq $true) -and ($null -eq $s15.counts.executed) -and ($null -eq $r15.Json.reportPath) -and (-not [string]::IsNullOrWhiteSpace([string]$r15.Json.missingArtifactReasons.reportPath))
Add-Q03CheckResult -Name 'Q03_Import_UILimited_NoExport' -Passed $ok15 -Status $(if ($null -ne $s15) { $s15.status } else { 'NO_JSON' }) -Expected 'incomplete' -Reason 'Verify UI session lacking -ReportExportPath is explicitly limited with null executed/reportPath'

# 16. Warning-only required skip on FT_PetCommands_T04_Terrain (coarse Success in index.json -> blocked=1)
$warnSkipLog = @(
    'LogAutomationController: Received FindWorkersResponseMessage from 1111',
    'LogAutomationController: Display: Test Started. Name={FT_PetCommands_T04_Terrain} Path={Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T04_Terrain}',
    '[PetAIQ01] Phase=Terminal Route=Native TestId="Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T04_Terrain" ExecutionId=1234 ScenarioId=T04cd_DisconnectedAndOffset Actor=A Label=FT_PetCommands_T04_Terrain Package=/Game/Tests/PetAI/L_PetCommands World=W WorldType=3 PIEInstance=0 Outcome=Skipped Assertions=NotRun Cleanup=NotRequired',
    'LogAutomationController: Display: Test Completed. Result={Success} Name={FT_PetCommands_T04_Terrain} Path={Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T04_Terrain}',
    'LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: 0 ****'
) -join "`n"
$warnSkipJson = '{"succeeded":0,"succeededWithWarnings":1,"failed":0,"notRun":0,"inProcess":0,"tests":[{"fullTestPath":"Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T04_Terrain","state":"Success","warnings":1,"errors":0,"entries":[{"event":{"type":"Warning","message":"Required label PetAI_P04Fixture_IslandB absent; scenario skipped"},"filename":"PetAIWorldScenario.cpp","lineNumber":180}]}]}'
$d16 = New-MockRunFixture -RunId 'Q03-WarnSkip' -ProfileName 'Functional' -GroupName 'BTEFunctional' -RhiName 'NormalRHI' -ExpectedIds @('Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T04_Terrain') -World 'single PIE' -Map '/Game/Maps/PetTest' -NetMode 'Standalone' -LogText $warnSkipLog -IndexJsonText $warnSkipJson
$r16 = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d16 + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s16 = Get-Content -LiteralPath (Join-Path $d16 'Summary.json') -Raw | ConvertFrom-Json
$ok16 = ($r16.ExitCode -eq 1) -and ($s16.status -eq 'blocked') -and ($s16.counts.blocked -eq 1) -and ($s16.counts.passed -eq 0) -and ($s16.counts.passedWithWarnings -eq 0) -and ($s16.assertionsOutcome -eq 'NotRun') -and (@($s16.failures).Count -eq 1) -and ($null -ne $s16.failures[0].eventLocation) -and ($null -ne $s16.failures[0].logLocation)
Add-Q03CheckResult -Name 'Q03_WarningOnlyRequiredSkip_Blocked' -Passed $ok16 -Status $s16.status -Expected 'blocked' -Reason 'Coarse Success with missing PetAI_P04Fixture_IslandB warning must classify blocked=1'

# 17. Cleanup failure despite Success native state -> failed with Assertions=Passed Cleanup=Failed
$cleanFailLog = @(
    'LogAutomationController: Received FindWorkersResponseMessage from 1111',
    'LogAutomationController: Display: Test Started. Name={FT_PetCommands_T03b} Path={Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b}',
    '[PetAIQ01] Phase=Terminal Route=Native TestId="Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b" ExecutionId=5678 ScenarioId=T03b_IdleDowned Actor=A Label=FT_PetCommands_T03b Package=/Game/Tests/PetAI/L_PetCommands World=W WorldType=3 PIEInstance=0 Outcome=Failed Assertions=Passed Cleanup=Failed',
    'LogAutomationController: Display: Test Completed. Result={Success} Name={FT_PetCommands_T03b} Path={Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b}',
    'LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: 0 ****'
) -join "`n"
$cleanFailJson = '{"succeeded":1,"succeededWithWarnings":0,"failed":0,"notRun":0,"inProcess":0,"tests":[{"fullTestPath":"Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b","state":"Success","warnings":0,"errors":0,"entries":[]}]}'
$d17 = New-MockRunFixture -RunId 'Q03-CleanFail' -ProfileName 'Functional' -GroupName 'BTEFunctional' -RhiName 'NormalRHI' -ExpectedIds @('Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b') -World 'single PIE' -Map '/Game/Maps/PetTest' -NetMode 'Standalone' -LogText $cleanFailLog -IndexJsonText $cleanFailJson
$r17 = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d17 + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s17 = Get-Content -LiteralPath (Join-Path $d17 'Summary.json') -Raw | ConvertFrom-Json
$ok17 = ($r17.ExitCode -eq 1) -and ($s17.status -eq 'failed') -and ($s17.cleanupOutcome -eq 'Failed') -and ($s17.counts.failed -eq 1) -and ($s17.assertionsOutcome -eq 'Passed')
Add-Q03CheckResult -Name 'Q03_CleanupFailure_Failed' -Passed $ok17 -Status $s17.status -Expected 'failed' -Reason 'Cleanup=Failed must fail acceptance'

foreach ($assertion in 'Failed','Unknown') {
    $name = "Q03-CleanupFailed-Assertions$assertion"
    $logText = $cleanFailLog.Replace('Assertions=Passed', "Assertions=$assertion")
    $dir = New-MockRunFixture -RunId $name -ProfileName 'Functional' -GroupName 'BTEFunctional' -RhiName 'NormalRHI' -ExpectedIds @('Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b') -LogText $logText -IndexJsonText $cleanFailJson
    $check = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode','Finalize','-RunDir',('"' + $dir + '"'),'-ProjectPath',('"' + $spacedUproject + '"'),'-RunsRoot',('"' + $q03RunsRoot + '"'))
    $summary = Get-Content -LiteralPath $check.Json.summaryPath -Raw | ConvertFrom-Json
    $expectedAssertion = if ($assertion -eq 'Failed') { 'Failed' } else { 'Incomplete' }
    $ok = $check.ExitCode -eq 1 -and $summary.status -eq 'failed' -and $summary.counts.failed -eq 1 -and
        $summary.cleanupOutcome -eq 'Failed' -and $summary.assertionsOutcome -eq $expectedAssertion
    Add-Q03CheckResult -Name $name -Passed $ok -Status $summary.status -Expected 'failed' -Reason $summary.assertionsOutcome
}

foreach ($terminal in 'Assertions=Unknown Cleanup=Passed','Assertions=Passed Cleanup=Unknown') {
    $name = 'Q03-Missing-' + $terminal.Split('=')[0] + '-' + $terminal.Split('=')[-1]
    $logText = $cleanFailLog.Replace('Outcome=Failed Assertions=Passed Cleanup=Failed', "Outcome=Passed $terminal")
    $dir = New-MockRunFixture -RunId $name -ProfileName 'Functional' -GroupName 'BTEFunctional' -RhiName 'NormalRHI' -ExpectedIds @('Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b') -World 'single PIE' -Map '/Game/Maps/PetTest' -NetMode 'Standalone' -LogText $logText -IndexJsonText $cleanFailJson
    $check = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode','Finalize','-RunDir',('"' + $dir + '"'),'-ProjectPath',('"' + $spacedUproject + '"'),'-RunsRoot',('"' + $q03RunsRoot + '"'))
    Add-Q03CheckResult -Name $name -Passed ($check.ExitCode -eq 1 -and $check.Json.status -eq 'incomplete') -Status $check.Json.status -Expected 'incomplete' -Reason $terminal
}

# 18. Crash before export & Orphan dead PID -> incomplete, null counts, index.json NOT synthesized, raw log untouched
$crashLog = @(
    'LogAutomationController: Received FindWorkersResponseMessage from 1111',
    'LogAutomationController: Display: Test Started. Name={T01a} Path={BornToEndure.Pet.CommandPolicy.T01a}',
    'LogWindows: Error: === Critical error: ===',
    'Fatal error: [File:Test.cpp] Crash probe'
) -join "`n"
$deadProc = [pscustomobject]@{ pid = 999999; processName = 'powershell'; startedUtc = '2026-12-08T00:00:00.000Z' }
$d18 = New-MockRunFixture -RunId 'Q03-CrashOrphan' -LogText $crashLog -IndexJsonText '__OMIT__' -LifecycleState 'Running' -RunnerProcess $deadProc -ExitCode $null
$origLogSha18 = (Get-FileHash -LiteralPath (Join-Path $d18 'Execution.log') -Algorithm SHA256).Hash
$r18 = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d18 + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s18 = Get-Content -LiteralPath (Join-Path $d18 'Summary.json') -Raw | ConvertFrom-Json
$afterLogSha18 = (Get-FileHash -LiteralPath (Join-Path $d18 'Execution.log') -Algorithm SHA256).Hash
$ok18 = ($r18.ExitCode -eq 1) -and ($s18.status -eq 'incomplete') -and ($s18.orphaned -eq $true) -and ($s18.terminalSignals.crashDetected -eq $true) -and ($null -eq $s18.counts.executed) -and ($null -eq $s18.counts.passed) -and (-not (Test-Path -LiteralPath (Join-Path $d18 'index.json'))) -and ($origLogSha18 -eq $afterLogSha18)
Add-Q03CheckResult -Name 'Q03_CrashOrphan_NullCounts_NoIndexSynth' -Passed $ok18 -Status $s18.status -Expected 'incomplete' -Reason 'Orphan crash sets incomplete, null counts, keeps raw log, never synthesizes index.json'

# 19. Live process Running protection -> Finalize refuses
$liveProc = [pscustomobject]@{ pid = $PID; processName = (Get-Process -Id $PID).ProcessName; startedUtc = (Get-Process -Id $PID).StartTime.ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ss.fffZ') }
$d19 = New-MockRunFixture -RunId 'Q03-LiveRunning' -LogText 'LogAutomationController: Received FindWorkersResponseMessage from 1111' -IndexJsonText '__OMIT__' -LifecycleState 'Running' -RunnerProcess $liveProc -ExitCode $null
$r19 = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d19 + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$ok19 = ($r19.ExitCode -eq 2) -and ($null -ne $r19.Json) -and ($r19.Json.status -eq 'running')
Add-Q03CheckResult -Name 'Q03_LiveProcess_RefuseOrphan' -Passed $ok19 -Status $(if ($null -ne $r19.Json) { $r19.Json.status } else { 'NO_JSON' }) -Expected 'running' -Reason 'Finalize must not treat a live runner process as orphaned'

# 20. Truncated JSON -> reportValid=false, null counts
$clean6Log = @(
    'LogAutomationController: Received FindWorkersResponseMessage from 1111',
    'LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: 0 ****'
) -join "`n"
$d20 = New-MockRunFixture -RunId 'Q03-TruncatedJson' -LogText $clean6Log -IndexJsonText '{"succeeded":6,"failed":0,"notRun":0,"inProcess":0,"tests":[{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01a"'
$r20 = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d20 + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s20 = Get-Content -LiteralPath (Join-Path $d20 'Summary.json') -Raw | ConvertFrom-Json
$ok20 = ($r20.ExitCode -eq 1) -and ($s20.status -eq 'incomplete') -and (-not $s20.reportValid) -and ($null -eq $s20.counts.executed) -and ($null -eq $s20.counts.passed)
Add-Q03CheckResult -Name 'Q03_TruncatedJson_NullCounts' -Passed $ok20 -Status $s20.status -Expected 'incomplete' -Reason 'Truncated index.json must yield reportValid=false and null report counts'

# 21. Zero leaves + Duplicate/Missing/Extra + CountMismatch
$d21a = New-MockRunFixture -RunId 'Q03-ZeroLeaves' -LogText $clean6Log -IndexJsonText '{"succeeded":0,"succeededWithWarnings":0,"failed":0,"notRun":0,"inProcess":0,"tests":[]}'
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d21a + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s21a = Get-Content -LiteralPath (Join-Path $d21a 'Summary.json') -Raw | ConvertFrom-Json
$ok21a = ($s21a.status -eq 'incomplete') -and ($s21a.assertionsOutcome -eq 'NotRun') -and ($s21a.counts.executed -eq 0)
Add-Q03CheckResult -Name 'Q03_ZeroLeaves_Incomplete' -Passed $ok21a -Status $s21a.status -Expected 'incomplete' -Reason 'Zero leaves in index.json must fail acceptance'

$dupMissExtraJson = '{"succeeded":6,"succeededWithWarnings":0,"failed":0,"notRun":0,"inProcess":0,"tests":[' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01a","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01a","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01b","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01c","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01d","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.ExtraUnexpected","state":"Success","warnings":0,"errors":0,"entries":[]}' +
    ']}'
$d21b = New-MockRunFixture -RunId 'Q03-DupMissExtra' -LogText $clean6Log -IndexJsonText $dupMissExtraJson
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d21b + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s21b = Get-Content -LiteralPath (Join-Path $d21b 'Summary.json') -Raw | ConvertFrom-Json
$ok21b = ($s21b.status -eq 'incomplete') -and ($s21b.ids.duplicate -contains 'BornToEndure.Pet.CommandPolicy.T01a') -and ($s21b.ids.extra -contains 'BornToEndure.Pet.ExtraUnexpected') -and ($s21b.ids.missing -contains 'BornToEndure.Pet.CommandPolicy.T01m')
Add-Q03CheckResult -Name 'Q03_DupMissingExtra_Incomplete' -Passed $ok21b -Status $s21b.status -Expected 'incomplete' -Reason 'Duplicate, missing, and extra leaves detected accurately'

$mismatchJson = '{"succeeded":6,"succeededWithWarnings":0,"failed":0,"notRun":0,"inProcess":0,"tests":[' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01a","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01b","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01c","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01d","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01e","state":"Success","warnings":0,"errors":0,"entries":[]}' +
    ']}'
$d21c = New-MockRunFixture -RunId 'Q03-CountMismatch' -LogText $clean6Log -IndexJsonText $mismatchJson
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $d21c + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $q03RunsRoot + '"'))
$s21c = Get-Content -LiteralPath (Join-Path $d21c 'Summary.json') -Raw | ConvertFrom-Json
$ok21c = ($s21c.status -eq 'incomplete') -and ($s21c.nativeTotalMismatch -eq $true)
Add-Q03CheckResult -Name 'Q03_NativeTotalMismatch_Incomplete' -Passed $ok21c -Status $s21c.status -Expected 'incomplete' -Reason 'Top-level succeeded=6 vs 5 tests[] triggers nativeTotalMismatch'

# 22. RetryOf linkage + Discover 1-depth metadata resolution + CompareResults + Baseline Promotion
$pass6Json = '{"succeeded":6,"succeededWithWarnings":0,"failed":0,"notRun":0,"inProcess":0,"tests":[' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01a","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01b","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01c","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01d","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01e","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01m","state":"Success","warnings":0,"errors":0,"entries":[]}]}'
$failAJson = '{"succeeded":4,"succeededWithWarnings":0,"failed":2,"notRun":0,"inProcess":0,"tests":[' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01a","state":"Fail","warnings":0,"errors":1,"entries":[{"event":{"type":"Error","message":"Error Alpha"}}]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01b","state":"Fail","warnings":0,"errors":1,"entries":[{"event":{"type":"Error","message":"Error Beta"}}]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01c","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01d","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01e","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01m","state":"Success","warnings":0,"errors":0,"entries":[]}]}'
$failBJson = '{"succeeded":2,"succeededWithWarnings":0,"failed":3,"notRun":0,"inProcess":0,"tests":[' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01a","state":"Fail","warnings":0,"errors":1,"entries":[{"event":{"type":"Error","message":"Error Alpha"}}]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01b","state":"Fail","warnings":0,"errors":1,"entries":[{"event":{"type":"Error","message":"Error Beta CHANGED"}}]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01c","state":"Fail","warnings":0,"errors":1,"entries":[{"event":{"type":"Error","message":"New Regression"}}]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01d","state":"Success","warnings":0,"errors":0,"entries":[]},' +
    '{"fullTestPath":"BornToEndure.Pet.CommandPolicy.T01x","state":"Success","warnings":0,"errors":0,"entries":[]}]}'

$cmpRunsRoot = Join-Path $selfTestRoot 'CmpRuns'
$cmpBaseRoot = Join-Path $selfTestRoot 'CmpBaselines'
[void][System.IO.Directory]::CreateDirectory($cmpRunsRoot)
[void][System.IO.Directory]::CreateDirectory($cmpBaseRoot)

$basePassDir = New-MockRunFixture -RunId 'Cmp-BasePass' -UtcStarted '2026-12-08T01:00:00.000Z' -GitCommit 'commitA' -GitDirty $false -TrackedDigest 'digA' -DllSha 'dllA' -LogText $clean6Log -IndexJsonText $pass6Json -RootDir $cmpRunsRoot
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $basePassDir + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $cmpRunsRoot + '"'))

$candPassChangedDir = New-MockRunFixture -RunId 'Cmp-CandPassDirty' -UtcStarted '2026-12-08T01:05:00.000Z' -GitCommit 'commitB' -GitDirty $true -TrackedDigest 'digB' -DllSha 'dllB' -LogText $clean6Log -IndexJsonText $pass6Json -RootDir $cmpRunsRoot
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $candPassChangedDir + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $cmpRunsRoot + '"'))

$histFailADir = New-MockRunFixture -RunId 'Cmp-FailA' -UtcStarted '2026-12-08T01:10:00.000Z' -GitCommit 'commitB' -GitDirty $true -TrackedDigest 'digB' -DllSha 'dllB' -LogText $clean6Log -IndexJsonText $failAJson -ExitCode 1 -RootDir $cmpRunsRoot
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $histFailADir + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $cmpRunsRoot + '"'))

$histFailBDir = New-MockRunFixture -RunId 'Cmp-FailB' -UtcStarted '2026-12-08T01:12:00.000Z' -ExpectedIds @('BornToEndure.Pet.CommandPolicy.T01a','BornToEndure.Pet.CommandPolicy.T01b','BornToEndure.Pet.CommandPolicy.T01c','BornToEndure.Pet.CommandPolicy.T01d','BornToEndure.Pet.CommandPolicy.T01e','BornToEndure.Pet.CommandPolicy.T01x') -GitCommit 'commitC' -GitDirty $true -TrackedDigest 'digC' -DllSha 'dllC' -LogText $clean6Log -IndexJsonText $failBJson -ExitCode 1 -RootDir $cmpRunsRoot
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $histFailBDir + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $cmpRunsRoot + '"'))

$retryFixedDir = New-MockRunFixture -RunId 'Cmp-RetryFixed' -UtcStarted '2026-12-08T01:15:00.000Z' -GitCommit 'commitC' -GitDirty $true -TrackedDigest 'digC' -DllSha 'dllC' -LogText $clean6Log -IndexJsonText $pass6Json -RetryOfId 'Cmp-FailA' -RootDir $cmpRunsRoot
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $retryFixedDir + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $cmpRunsRoot + '"'))

$newerUnrelatedDir = New-MockRunFixture -RunId 'Cmp-NewerUnrelated' -ProfileName 'Functional' -GroupName 'BTEFunctional' -RhiName 'NormalRHI' -UtcStarted '2026-12-08T01:20:00.000Z' -ExpectedIds @('Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b') -World 'single PIE' -Map '/Game/Maps/PetTest' -NetMode 'Standalone' -LogText $clean6Log -IndexJsonText $pass6Json -RootDir $cmpRunsRoot
$null = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Finalize', '-RunDir', ('"' + $newerUnrelatedDir + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $cmpRunsRoot + '"'))

$newerIncompleteDir = New-MockRunFixture -RunId 'Cmp-NewerIncomplete' -UtcStarted '2026-12-08T01:25:00.000Z' -LifecycleState 'Running' -RunnerProcess $deadProc -ExitCode $null -LogText $crashLog -IndexJsonText '__OMIT__' -RootDir $cmpRunsRoot

# Promotion rejection checks: partial/incomplete, failed, and unapproved pass
$pRejectFail = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Promote', '-CandidateRunId', 'Cmp-FailA', '-ApprovePromotion', '-ApprovedBy', 'QAOp', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$pRejectIncomp = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Promote', '-CandidateRunId', 'Cmp-NewerIncomplete', '-ApprovePromotion', '-ApprovedBy', 'QAOp', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$pRejectNoAppr = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Promote', '-CandidateRunId', 'Cmp-BasePass', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$okPromReject = ($pRejectFail.ExitCode -ne 0) -and ($pRejectIncomp.ExitCode -ne 0) -and ($pRejectNoAppr.ExitCode -eq 2)
Add-Q03CheckResult -Name 'Q03_Promote_RejectsInvalidAndUnapproved' -Passed $okPromReject -Status 'rejected' -Expected 'rejected' -Reason 'Promotion rejects failed, incomplete, and unapproved runs'

# Valid approved promotions (immutable history + pointer update)
$pValid1 = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Promote', '-CandidateRunId', 'Cmp-BasePass', '-ApprovePromotion', '-ApprovedBy', 'QAOp', '-ApprovalReason', '"Initial Q03 baseline"', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$pValid2 = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Promote', '-CandidateRunId', 'Cmp-CandPassDirty', '-ApprovePromotion', '-ApprovedBy', 'QAOp', '-ApprovalReason', '"Compatible dirty pass"', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$resBase = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'ResolveBaseline', '-CompatibilityKey', 'Quick-NullRHI-testcompat01', '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$okPromValid = ($pValid1.ExitCode -eq 0) -and ($pValid2.ExitCode -eq 0) -and ($resBase.ExitCode -eq 0) -and
    ($null -ne $pValid1.Json) -and ($null -ne $pValid2.Json) -and ($null -ne $resBase.Json) -and
    ($pValid2.Json.PSObject.Properties.Name -contains 'previousPromotionId') -and ($pValid2.Json.previousPromotionId -eq $pValid1.Json.promotionId) -and
    ($resBase.Json.PSObject.Properties.Name -contains 'baselineId') -and ($resBase.Json.baselineId -eq $pValid2.Json.promotionId) -and
    (Test-Path -LiteralPath $pValid1.Json.promotionDir) -and $resBase.Json.integrityValid
Add-Q03CheckResult -Name 'Q03_Promote_ImmutableAndResolve' -Passed $okPromValid -Status $(if ($null -ne $resBase.Json) { $resBase.Json.status } else { 'NO_JSON' }) -Expected 'resolved' -Reason 'Immutable promotion preserves prior history and resolves approved-current'

# Discover 1-depth metadata resolution (despite newer unrelated & newer incomplete)
$discRes = Invoke-PsJsonScript -ScriptPath $runTestsPath -ArgList @('-Mode', 'Discover', '-Profile', 'Quick', '-IncludeIncomplete', '-ProjectPath', ('"' + $spacedUproject + '"'), '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'))
$expectedProm2Id = if ($null -ne $pValid2.Json -and ($pValid2.Json.PSObject.Properties.Name -contains 'promotionId')) { [string]$pValid2.Json.promotionId } else { '__MISSING__' }
$okDisc = ($discRes.ExitCode -eq 0) -and ($null -ne $discRes.Json) -and
    ($null -ne $discRes.Json.resolvedLatestAttempt) -and ($discRes.Json.resolvedLatestAttempt.runId -eq 'Cmp-NewerIncomplete') -and
    ($discRes.Json.resolvedLatestAttempt.isOrphan -eq $true) -and
    ($null -ne $discRes.Json.resolvedRelevantHistorical) -and ($discRes.Json.resolvedRelevantHistorical.runId -eq 'Cmp-RetryFixed') -and
    ($null -ne $discRes.Json.resolvedFirstFailure) -and ($discRes.Json.resolvedFirstFailure.runId -eq 'Cmp-FailA') -and
    ($null -ne $discRes.Json.resolvedBaseline) -and ($discRes.Json.resolvedBaseline.promotionId -eq $expectedProm2Id) -and
    ($null -eq $discRes.Json.resolvedLatestAttempt.reportPath) -and
    (-not [string]::IsNullOrWhiteSpace([string]$discRes.Json.resolvedLatestAttempt.missingArtifactReasons.reportPath))
Add-Q03CheckResult -Name 'Q03_Discover_MetadataOnlyResolution' -Passed $okDisc -Status $(if ($null -ne $discRes.Json) { $discRes.Json.status } else { 'NO_JSON' }) -Expected 'ok' -Reason 'Discover resolves current/historical, orphan, firstFailure, baseline, and missing path reasons'

# Compare: compatible changed source & dirty build -> stable + both identities recorded
$cmpDirty = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Compare', '-CandidateRunId', 'Cmp-CandPassDirty', '-BaselineRunId', 'Cmp-BasePass', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$okCmpDirty = ($cmpDirty.ExitCode -eq 0) -and ($cmpDirty.Json.status -eq 'stable') -and ($cmpDirty.Json.sourceOrBinaryChanged -eq $true) -and ($cmpDirty.Json.candidateSourceIdentity.git.dirty -eq $true) -and ($cmpDirty.Json.baselineSourceIdentity.git.commit -eq 'commitA')
Add-Q03CheckResult -Name 'Q03_Compare_ChangedSourceDirtyStable' -Passed $okCmpDirty -Status $cmpDirty.Json.status -Expected 'stable' -Reason 'Compatible changed source and dirty build remain comparable and record both identities'

# Compare: persistentFailure, differentFailure, regression, new, missing (diagnostic comparison to failed historical run)
$cmpDiff = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Compare', '-CandidateRunId', 'Cmp-FailB', '-BaselineRunId', 'Cmp-FailA', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$okCmpDiff = ($cmpDiff.ExitCode -eq 1) -and ($cmpDiff.Json.diagnosticComparisonToFailedBaseline -eq $true) -and
    ($cmpDiff.Json.counts.persistentFailure -eq 1) -and ($cmpDiff.Json.counts.differentFailure -eq 1) -and
    ($cmpDiff.Json.counts.regression -eq 1) -and ($cmpDiff.Json.counts.new -eq 1) -and ($cmpDiff.Json.counts.missing -eq 1) -and ($cmpDiff.Json.counts.notRun -eq 1)
Add-Q03CheckResult -Name 'Q03_Compare_PersistentDifferentRegNewMiss' -Passed $okCmpDiff -Status $cmpDiff.Json.status -Expected 'regression' -Reason 'Classifies persistentFailure, differentFailure, regression, new, missing, and notRun accurately'

# Compare: fixed (Cmp-FailA -> Cmp-RetryFixed)
$cmpFixed = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Compare', '-CandidateRunId', 'Cmp-RetryFixed', '-BaselineRunId', 'Cmp-FailA', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$okCmpFixed = ($cmpFixed.ExitCode -eq 0) -and ($cmpFixed.Json.status -eq 'fixed') -and ($cmpFixed.Json.counts.fixed -eq 2) -and ($cmpFixed.Json.canEstablishFixedOrStable -eq $true)
Add-Q03CheckResult -Name 'Q03_Compare_Fixed' -Passed $okCmpFixed -Status $cmpFixed.Json.status -Expected 'fixed' -Reason 'Failed->Pass on complete comparable run yields fixed'

# Compare: incomplete candidate cannot establish fixed/stable
$cmpInc = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Compare', '-CandidateRunId', 'Cmp-NewerIncomplete', '-BaselineRunId', 'Cmp-FailA', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$okCmpInc = ($cmpInc.ExitCode -eq 1) -and ($cmpInc.Json.status -eq 'incomplete') -and (-not $cmpInc.Json.canEstablishFixedOrStable) -and (-not $cmpInc.Json.promotionEligible)
Add-Q03CheckResult -Name 'Q03_Compare_IncompleteBlocksFixedOrPromote' -Passed $okCmpInc -Status $cmpInc.Json.status -Expected 'incomplete' -Reason 'Incomplete run cannot establish fixed/stable or promote'

# Compare: non-comparable environment -> nonComparable + mismatchedKeys
$cmpNonComp = Invoke-PsJsonScript -ScriptPath $compareResultsPath -ArgList @('-Action', 'Compare', '-CandidateRunId', 'Cmp-NewerUnrelated', '-BaselineRunId', 'Cmp-BasePass', '-RunsRoot', ('"' + $cmpRunsRoot + '"'), '-BaselinesRoot', ('"' + $cmpBaseRoot + '"'), '-ProjectPath', ('"' + $spacedUproject + '"'))
$okCmpNonComp = ($cmpNonComp.ExitCode -eq 2) -and ($cmpNonComp.Json.status -eq 'nonComparable') -and (-not $cmpNonComp.Json.comparable) -and ($cmpNonComp.Json.mismatchedKeys -contains 'environment.rhi') -and ($cmpNonComp.Json.mismatchedKeys -contains 'manifest.profile')
Add-Q03CheckResult -Name 'Q03_Compare_NonComparableKeys' -Passed $okCmpNonComp -Status $cmpNonComp.Json.status -Expected 'nonComparable' -Reason 'Incompatible environment/profile returns nonComparable with mismatchedKeys'

# Output summary
$results | Format-Table -AutoSize
if ($failures.Count -gt 0) {
    Write-Error ("Negative harness failures:`n" + ($failures -join "`n"))
    exit 1
}
Write-Output "ALL $($results.Count) NEGATIVE/BOUNDARY CASES PASSED. SelfTestRoot=$selfTestRoot"
exit 0
