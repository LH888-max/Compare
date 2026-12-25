#Requires -Version 7.0
<#
.SYNOPSIS
    One-command _real_samples/ regression runner (zero-crash malformed suites + strict-exit-code real workflow pairs + -Large peak memory stress + -CleanPath).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Full -CleanPath
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Large -ReportJson _build/p0-baseline/large_samples.json
#>
[CmdletBinding()]
param(
    [string]$CompareExe = '',
    [switch]$Quick,
    [switch]$Full,
    [switch]$Large,
    [switch]$CleanPath,
    [int]$QuickOfficialMalformedLimit = 40,
    [string]$ReportJson = ''
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$samplesRoot = Join-Path $repoRoot '_real_samples'

if (-not $Quick -and -not $Full -and -not $Large) { $Quick = $true }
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

$qtBin = Resolve-BfcQtBin
$runPath = if ($CleanPath) {
    "$($env:SystemRoot)\System32;$($env:SystemRoot);$($env:SystemRoot)\System32\Wbem"
} elseif ($qtBin) {
    "$qtBin;$($env:PATH)"
} else {
    $env:PATH
}

function Invoke-CompareCli {
    param(
        [string[]]$CliArgs,
        [int]$TimeoutMs = 60000,
        [switch]$TrackMemory
    )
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

    $peakWsBytes = [int64]0
    $peakPrivateBytes = [int64]0
    if ($TrackMemory) {
        while (-not $proc.WaitForExit(100)) {
            try {
                $proc.Refresh()
                if ($proc.PeakWorkingSet64 -gt $peakWsBytes) { $peakWsBytes = $proc.PeakWorkingSet64 }
                if ($proc.PrivateMemorySize64 -gt $peakPrivateBytes) { $peakPrivateBytes = $proc.PrivateMemorySize64 }
            } catch { }
            if ($sw.ElapsedMilliseconds -ge $TimeoutMs) {
                $proc.Kill($true)
                return [pscustomobject]@{
                    ExitCode      = -999
                    ElapsedMs     = $sw.ElapsedMilliseconds
                    PeakWsMiB     = [Math]::Round($peakWsBytes / 1MB, 2)
                    PeakPrivMiB   = [Math]::Round($peakPrivateBytes / 1MB, 2)
                    Stdout        = ''
                    Stderr        = 'TIMEOUT'
                }
            }
        }
    } else {
        $exited = $proc.WaitForExit($TimeoutMs)
        if (-not $exited) {
            $proc.Kill($true)
            return [pscustomobject]@{
                ExitCode    = -999
                ElapsedMs   = $sw.ElapsedMilliseconds
                PeakWsMiB   = 0
                PeakPrivMiB = 0
                Stdout      = ''
                Stderr      = 'TIMEOUT'
            }
        }
    }

    return [pscustomobject]@{
        ExitCode    = $proc.ExitCode
        ElapsedMs   = $sw.ElapsedMilliseconds
        PeakWsMiB   = [Math]::Round($peakWsBytes / 1MB, 2)
        PeakPrivMiB = [Math]::Round($peakPrivateBytes / 1MB, 2)
        Stdout      = $outTask.GetAwaiter().GetResult()
        Stderr      = $errTask.GetAwaiter().GetResult()
    }
}

$totalSw = [System.Diagnostics.Stopwatch]::StartNew()
$failures = [System.Collections.Generic.List[object]]::new()
$results = [System.Collections.Generic.List[object]]::new()

# 1. CLI Version check (must exit 0)
$verRes = Invoke-CompareCli -CliArgs @('--cli-version') -TimeoutMs 15000
if ($verRes.ExitCode -ne 0 -or [string]::IsNullOrWhiteSpace($verRes.Stdout.Trim())) {
    $failures.Add([pscustomobject]@{ Group = 'cli_version'; Case = '--cli-version'; ExitCode = $verRes.ExitCode; Detail = $verRes.Stderr })
}
$results.Add([pscustomobject]@{ Group = 'cli_version'; Case = '--cli-version'; ExitCode = $verRes.ExitCode; ElapsedMs = $verRes.ElapsedMs; Output = $verRes.Stdout.Trim() })

$malPassed = 0
$malTotal = 0
$pairPassed = 0
$pairTotal = 0
$largePassed = 0
$largeTotal = 0

if ($Quick -or $Full) {
    # 2. Malformed edge samples (zero crash: exit must be 0, 1, or 2; never crash/timeout)
    $malDir = Join-Path $samplesRoot '00_malformed_edge'
    $coreMalFiles = @(Get-ChildItem -LiteralPath $malDir -File -ErrorAction SilentlyContinue | Sort-Object Name)
    $officialSuiteDir = Join-Path $malDir 'official_suites'
    $officialMalFiles = @()
    if (Test-Path -LiteralPath $officialSuiteDir -PathType Container) {
        $allOfficial = @(Get-ChildItem -LiteralPath $officialSuiteDir -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -ne 'MANIFEST.json' } | Sort-Object FullName)
        if ($Full) {
            $officialMalFiles = $allOfficial
        } elseif ($allOfficial.Count -gt 0) {
            $step = [Math]::Max(1, [int][Math]::Floor($allOfficial.Count / [Math]::Max(1, $QuickOfficialMalformedLimit)))
            $sampled = [System.Collections.Generic.List[System.IO.FileInfo]]::new()
            for ($idx = 0; $idx -lt $allOfficial.Count -and $sampled.Count -lt $QuickOfficialMalformedLimit; $idx += $step) {
                $sampled.Add($allOfficial[$idx])
            }
            $officialMalFiles = @($sampled)
        }
    }

    $allMalFiles = @($coreMalFiles) + @($officialMalFiles)
    $malTotal = $allMalFiles.Count
    foreach ($f in $allMalFiles) {
        $relName = [System.IO.Path]::GetRelativePath($malDir, $f.FullName).Replace('\', '/')
        $r = Invoke-CompareCli -CliArgs @('--auto-compare', $f.FullName, $f.FullName) -TimeoutMs 20000
        if ($r.ExitCode -in @(0, 1, 2)) {
            $malPassed++
        } else {
            $failures.Add([pscustomobject]@{ Group = 'malformed_edge'; Case = $relName; ExitCode = $r.ExitCode; Detail = $r.Stderr.Trim() })
        }
        $results.Add([pscustomobject]@{ Group = 'malformed_edge'; Case = $relName; ExitCode = $r.ExitCode; ElapsedMs = $r.ElapsedMs })
    }

    # 3. Real workflow pairs (NEVER skip >=25MB files; strict valid exit code 0 or 1)
    $workflowDirs = @(
        '01_table', '02_text', '06_binary_hex', '07_image', '08_archive', '09_pe_executable', '10_media', '11_registry'
    )
    $maxPairsPerCat = if ($Full) { 8 } else { 1 }
    foreach ($cat in $workflowDirs) {
        $catPath = Join-Path $samplesRoot $cat
        if (-not (Test-Path -LiteralPath $catPath -PathType Container)) { continue }
        # Separate intentionally password-protected / corrupt / malformed fixtures into malformed checks so valid pairs stay strictly exit 0..1
        $allCatFiles = @(Get-ChildItem -LiteralPath $catPath -Recurse -File | Sort-Object FullName)
        $protectedFiles = @($allCatFiles | Where-Object { $_.Name -match 'password_protected|encrypted|corrupt_|malformed_' })
        $validFiles = @($allCatFiles | Where-Object { $_.Name -notmatch 'password_protected|encrypted|corrupt_|malformed_' })

        foreach ($pf in $protectedFiles) {
            $malTotal++
            $r = Invoke-CompareCli -CliArgs @('--auto-compare', $pf.FullName, $pf.FullName) -TimeoutMs 30000
            if ($r.ExitCode -in @(0, 1, 2)) {
                $malPassed++
            } else {
                $failures.Add([pscustomobject]@{ Group = "$cat/protected"; Case = $pf.Name; ExitCode = $r.ExitCode; Detail = $r.Stderr.Trim() })
            }
        }

        if ($validFiles.Count -lt 2) { continue }
        # Group by extension so --auto-compare pairs compatible formats
        $byExt = @($validFiles | Group-Object { $_.Extension.ToLowerInvariant() } | Where-Object { $_.Count -ge 2 } | Sort-Object Name)
        $pairsRun = 0
        foreach ($grp in $byExt) {
            if ($pairsRun -ge $maxPairsPerCat) { break }
            $grpFiles = @($grp.Group | Sort-Object FullName)
            $grpPairs = [Math]::Min($maxPairsPerCat - $pairsRun, [int][Math]::Floor($grpFiles.Count / 2))
            for ($i = 0; $i -lt $grpPairs; $i++) {
                $a = $grpFiles[2 * $i]
                $b = $grpFiles[2 * $i + 1]
                $pairTotal++
                $pairsRun++
                $timeout = if ([Math]::Max($a.Length, $b.Length) -ge 25MB) { 120000 } else { 45000 }
                $r = Invoke-CompareCli -CliArgs @('--auto-compare', $a.FullName, $b.FullName) -TimeoutMs $timeout
                if ($r.ExitCode -in @(0, 1)) {
                    $pairPassed++
                } else {
                    $failures.Add([pscustomobject]@{ Group = $cat; Case = "$($a.Name) vs $($b.Name)"; ExitCode = $r.ExitCode; Detail = $r.Stderr.Trim() })
                }
                $results.Add([pscustomobject]@{ Group = $cat; Case = "$($a.Name) vs $($b.Name)"; ExitCode = $r.ExitCode; ElapsedMs = $r.ElapsedMs; Bytes = ($a.Length + $b.Length) })
            }
        }
    }

    # 4. Real folder comparison pair (04_folder)
    $folderDir = Join-Path $samplesRoot '04_folder'
    if (Test-Path -LiteralPath $folderDir -PathType Container) {
        $subDirs = @(Get-ChildItem -LiteralPath $folderDir -Directory | Sort-Object Name)
        if ($subDirs.Count -ge 2) {
            $pairTotal++
            $r = Invoke-CompareCli -CliArgs @('--folder-compare', $subDirs[0].FullName, $subDirs[1].FullName) -TimeoutMs 60000
            if ($r.ExitCode -in @(0, 1)) {
                $pairPassed++
            } else {
                $failures.Add([pscustomobject]@{ Group = '04_folder'; Case = "$($subDirs[0].Name) vs $($subDirs[1].Name)"; ExitCode = $r.ExitCode; Detail = $r.Stderr.Trim() })
            }
            $results.Add([pscustomobject]@{ Group = '04_folder'; Case = "$($subDirs[0].Name) vs $($subDirs[1].Name)"; ExitCode = $r.ExitCode; ElapsedMs = $r.ElapsedMs })
        }
    }
}

if ($Large) {
    # 5. Large real sample stress with bounded memory verification (12_large_stress)
    $largeDir = Join-Path $samplesRoot '12_large_stress'
    if (-not (Test-Path -LiteralPath $largeDir -PathType Container)) {
        throw "未找到大样本目录：$largeDir（请先运行 Source/tools/fetch_real_samples.ps1 -Profile Large）"
    }
    $largeFiles = @(Get-ChildItem -LiteralPath $largeDir -Recurse -File | Where-Object { $_.Name -ne 'MANIFEST.json' -and $_.Length -ge 50MB } | Sort-Object Length -Descending)
    if ($largeFiles.Count -eq 0) {
        throw "12_large_stress 目录中无 >=50MB 真实大样本（请先运行 Source/tools/fetch_real_samples.ps1 -Profile Large）"
    }
    foreach ($lf in $largeFiles) {
        $largeTotal++
        $r = Invoke-CompareCli -CliArgs @('--binary-compare', $lf.FullName, $lf.FullName) -TimeoutMs 600000 -TrackMemory
        if ($r.ExitCode -eq 0) {
            $largePassed++
        } else {
            $failures.Add([pscustomobject]@{ Group = '12_large_stress'; Case = $lf.Name; ExitCode = $r.ExitCode; Detail = $r.Stderr.Trim() })
        }
        $results.Add([pscustomobject]@{
            Group       = '12_large_stress'
            Case        = $lf.Name
            SizeMiB     = [Math]::Round($lf.Length / 1MB, 2)
            ExitCode    = $r.ExitCode
            ElapsedMs   = $r.ElapsedMs
            PeakWsMiB   = $r.PeakWsMiB
            PeakPrivMiB = $r.PeakPrivMiB
        })
    }
}

$modeLabel = @($(if ($Quick) { 'Quick' }), $(if ($Full) { 'Full' }), $(if ($Large) { 'Large' })) | Where-Object { $_ } | Join-String -Separator '+'
$summary = [ordered]@{
    mode            = $modeLabel
    compareExe      = $CompareExe
    cleanPath       = $CleanPath.IsPresent
    cliVersion      = $verRes.Stdout.Trim()
    malformedPassed = $malPassed
    malformedTotal  = $malTotal
    pairsPassed     = $pairPassed
    pairsTotal      = $pairTotal
    largePassed     = $largePassed
    largeTotal      = $largeTotal
    failuresCount   = $failures.Count
    elapsedMs       = $totalSw.ElapsedMilliseconds
    failures        = $failures
    details         = $results
}

if (-not [string]::IsNullOrWhiteSpace($ReportJson)) {
    $parentDir = Split-Path $ReportJson -Parent
    if ($parentDir) { New-Item -ItemType Directory -Path $parentDir -Force | Out-Null }
    $summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $ReportJson -Encoding utf8
}

Write-Output ("RESULT=REAL_SAMPLES_{0}; mode={1}; malformed={2}/{3}; workflowPairs={4}/{5}; large={6}/{7}; failures={8}; elapsedMs={9}" -f
    $(if ($failures.Count -eq 0) { 'PASS' } else { 'FAIL' }),
    $modeLabel, $malPassed, $malTotal, $pairPassed, $pairTotal, $largePassed, $largeTotal, $failures.Count, $totalSw.ElapsedMilliseconds)

if ($failures.Count -gt 0) {
    foreach ($fail in $failures) {
        Write-Error "FAIL [$($fail.Group)] $($fail.Case) exit=$($fail.ExitCode) $($fail.Detail)"
    }
    exit 1
}
exit 0
