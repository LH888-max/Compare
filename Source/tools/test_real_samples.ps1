#Requires -Version 7.0
<#
.SYNOPSIS
    One-command _real_samples/ regression runner (malformed zero-crash + real workflow pairs + JSON report).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Full -CompareExe Final_Releases\v7.6.0_20261223_113000\Compare\Compare.exe -CleanPath
#>
[CmdletBinding()]
param(
    [string]$CompareExe = '',
    [switch]$Quick,
    [switch]$Full,
    [switch]$CleanPath,
    [string]$ReportJson = ''
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$samplesRoot = Join-Path $repoRoot '_real_samples'

if (-not $Quick -and -not $Full) { $Quick = $true }
if (-not (Test-Path -LiteralPath $samplesRoot -PathType Container)) {
    throw "未找到真实样本库目录：$samplesRoot"
}

if ([string]::IsNullOrWhiteSpace($CompareExe)) {
    $candidates = @(
        (Join-Path $repoRoot '_build\gate-check\bin\Compare.exe'),
        (Join-Path $repoRoot '_build\v3-msvc2022-release\bin\Compare.exe')
    )
    $latestFile = Join-Path $repoRoot 'Final_Releases\LATEST.txt'
    if (Test-Path -LiteralPath $latestFile -PathType Leaf) {
        $latestName = (Get-Content -LiteralPath $latestFile -Raw).Trim()
        if ($latestName) {
            $candidates += (Join-Path $repoRoot "Final_Releases\$latestName\Compare\Compare.exe")
        }
    }
    $CompareExe = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
}
if (-not $CompareExe -or -not (Test-Path -LiteralPath $CompareExe -PathType Leaf)) {
    throw "未找到 Compare.exe，请通过 -CompareExe 指定或先构建 Compare 目标。"
}
$CompareExe = (Resolve-Path -LiteralPath $CompareExe).Path
$exeDir = Split-Path $CompareExe -Parent

$qtBin = @('C:\Qt\6.8.3\msvc2022_64\bin', 'D:\Qt\6.8.3\msvc2022_64\bin') |
    Where-Object { Test-Path -LiteralPath (Join-Path $_ 'Qt6Core.dll') } | Select-Object -First 1
$runPath = if ($CleanPath) {
    "$($env:SystemRoot)\System32;$($env:SystemRoot);$($env:SystemRoot)\System32\Wbem"
} elseif ($qtBin) {
    "$qtBin;$($env:PATH)"
} else {
    $env:PATH
}

function Invoke-CompareCli([string[]]$CliArgs, [int]$TimeoutMs = 20000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $psi = [System.Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = $CompareExe
    $psi.WorkingDirectory = $exeDir
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    foreach ($a in $CliArgs) { [void]$psi.ArgumentList.Add($a) }
    $psi.Environment['PATH'] = $runPath
    $psi.Environment['QT_QPA_PLATFORM'] = 'offscreen'

    $proc = [System.Diagnostics.Process]::new()
    $proc.StartInfo = $psi
    [void]$proc.Start()
    $outTask = $proc.StandardOutput.ReadToEndAsync()
    $errTask = $proc.StandardError.ReadToEndAsync()
    $exited = $proc.WaitForExit($TimeoutMs)
    if (-not $exited) {
        $proc.Kill($true)
        return [pscustomobject]@{ ExitCode = -999; ElapsedMs = $sw.ElapsedMilliseconds; Stdout = ''; Stderr = 'TIMEOUT' }
    }
    return [pscustomobject]@{
        ExitCode  = $proc.ExitCode
        ElapsedMs = $sw.ElapsedMilliseconds
        Stdout    = $outTask.GetAwaiter().GetResult()
        Stderr    = $errTask.GetAwaiter().GetResult()
    }
}

$totalSw = [System.Diagnostics.Stopwatch]::StartNew()
$failures = [System.Collections.Generic.List[object]]::new()
$results = [System.Collections.Generic.List[object]]::new()

# 1. CLI Version check
$verRes = Invoke-CompareCli @('--cli-version') 15000
if ($verRes.ExitCode -ne 0 -or [string]::IsNullOrWhiteSpace($verRes.Stdout.Trim())) {
    $failures.Add([pscustomobject]@{ Group = 'cli_version'; Case = '--cli-version'; ExitCode = $verRes.ExitCode; Detail = $verRes.Stderr })
}
$results.Add([pscustomobject]@{ Group = 'cli_version'; Case = '--cli-version'; ExitCode = $verRes.ExitCode; ElapsedMs = $verRes.ElapsedMs; Output = $verRes.Stdout.Trim() })

# 2. Malformed edge samples (all 27 files must never crash: exit in 0..3)
$malDir = Join-Path $samplesRoot '00_malformed_edge'
$malFiles = @(Get-ChildItem -LiteralPath $malDir -File | Sort-Object Name)
$malPassed = 0
foreach ($f in $malFiles) {
    $r = Invoke-CompareCli @('--auto-compare', $f.FullName, $f.FullName) 20000
    if ($r.ExitCode -ge 0 -and $r.ExitCode -le 3) {
        $malPassed++
    } else {
        $failures.Add([pscustomobject]@{ Group = 'malformed_edge'; Case = $f.Name; ExitCode = $r.ExitCode; Detail = $r.Stderr.Trim() })
    }
    $results.Add([pscustomobject]@{ Group = 'malformed_edge'; Case = $f.Name; ExitCode = $r.ExitCode; ElapsedMs = $r.ElapsedMs })
}

# 3. Real workflow pairs (Quick: first 2 files per category; Full: up to 8 pairs per category)
$workflowDirs = @(
    '01_table', '02_text', '06_binary_hex', '07_image', '08_archive', '09_pe_executable', '10_media', '11_registry'
)
$pairPassed = 0
$pairTotal = 0
$maxPairsPerCat = if ($Full) { 8 } else { 1 }
foreach ($cat in $workflowDirs) {
    $catPath = Join-Path $samplesRoot $cat
    if (-not (Test-Path -LiteralPath $catPath -PathType Container)) { continue }
    $files = @(Get-ChildItem -LiteralPath $catPath -Recurse -File | Where-Object { $_.Length -lt 25MB } | Sort-Object FullName)
    if ($files.Count -lt 2) { continue }
    $pairs = [Math]::Min($maxPairsPerCat, [int][Math]::Floor($files.Count / 2))
    for ($i = 0; $i -lt $pairs; $i++) {
        $a = $files[2 * $i]
        $b = $files[2 * $i + 1]
        $pairTotal++
        $r = Invoke-CompareCli @('--auto-compare', $a.FullName, $b.FullName) 30000
        if ($r.ExitCode -ge 0 -and $r.ExitCode -le 3) {
            $pairPassed++
        } else {
            $failures.Add([pscustomobject]@{ Group = $cat; Case = "$($a.Name) vs $($b.Name)"; ExitCode = $r.ExitCode; Detail = $r.Stderr.Trim() })
        }
        $results.Add([pscustomobject]@{ Group = $cat; Case = "$($a.Name) vs $($b.Name)"; ExitCode = $r.ExitCode; ElapsedMs = $r.ElapsedMs })
    }
}

$summary = [ordered]@{
    mode            = if ($Full) { 'Full' } else { 'Quick' }
    compareExe      = $CompareExe
    cleanPath       = $CleanPath.IsPresent
    cliVersion      = $verRes.Stdout.Trim()
    malformedPassed = $malPassed
    malformedTotal  = $malFiles.Count
    pairsPassed     = $pairPassed
    pairsTotal      = $pairTotal
    failuresCount   = $failures.Count
    elapsedMs       = $totalSw.ElapsedMilliseconds
    failures        = $failures
}

if (-not [string]::IsNullOrWhiteSpace($ReportJson)) {
    $parentDir = Split-Path $ReportJson -Parent
    if ($parentDir) { New-Item -ItemType Directory -Path $parentDir -Force | Out-Null }
    $summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $ReportJson -Encoding utf8
}

Write-Output ("RESULT=REAL_SAMPLES_{0}; mode={1}; malformed={2}/{3}; workflowPairs={4}/{5}; failures={6}; elapsedMs={7}" -f
    $(if ($failures.Count -eq 0) { 'PASS' } else { 'FAIL' }),
    $summary.mode, $malPassed, $malFiles.Count, $pairPassed, $pairTotal, $failures.Count, $totalSw.ElapsedMilliseconds)

if ($failures.Count -gt 0) {
    foreach ($fail in $failures) {
        Write-Error "FAIL [$($fail.Group)] $($fail.Case) exit=$($fail.ExitCode) $($fail.Detail)"
    }
    exit 1
}
exit 0
