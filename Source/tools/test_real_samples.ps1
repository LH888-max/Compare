#Requires -Version 7.0
<#
.SYNOPSIS
    High-speed zero-degradation _real_samples/ regression runner:
    - Persistent --cli-batch-stdin multi-worker pool (12-14x CPU) with per-case crash/timeout isolation & auto-respawn
    - Cold-start isolated probes for --cli-version and representative core malformed cases
    - Strict-exit-code real workflow/merge pairs
    - Exclusive serial -Large GB-scale peak memory stress (uncontaminated PeakWorkingSet64) + -CleanPath
.EXAMPLE
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Full -CleanPath
    pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Large -ReportJson _build/p4_large_samples.json
#>
[CmdletBinding()]
param(
    [string]$CompareExe = '',
    [switch]$Quick,
    [switch]$Full,
    [switch]$Large,
    [switch]$IncludeExtreme,
    [switch]$CleanPath,
    [switch]$SingleProcess,
    [int]$WorkerCount = 0,
    [int]$LargeWorkers = 0,
    [int]$QuickOfficialMalformedLimit = 60,
    [int]$LargeMaxPeakWsMiB = 512,
    [string]$ReportJson = '',
    [switch]$Compact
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

if ($WorkerCount -le 0) {
    $WorkerCount = if ($SingleProcess) {
        1
    } else {
        [Math]::Max(4, [Math]::Min(14, [Environment]::ProcessorCount - 2))
    }
}
if ($LargeWorkers -le 0) {
    $LargeWorkers = if ($SingleProcess -or [Environment]::ProcessorCount -lt 8) {
        1
    } else {
        2
    }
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
    $psi.StandardOutputEncoding = [System.Text.UTF8Encoding]::new($false)
    $psi.StandardErrorEncoding = [System.Text.UTF8Encoding]::new($false)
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
    try {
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
                        ExitCode    = -999
                        ElapsedMs   = $sw.ElapsedMilliseconds
                        PeakWsMiB   = [Math]::Round($peakWsBytes / 1MB, 2)
                        PeakPrivMiB = [Math]::Round($peakPrivateBytes / 1MB, 2)
                        Stdout      = ''
                        Stderr      = 'TIMEOUT'
                    }
                }
            }
            try {
                $proc.Refresh()
                if ($proc.PeakWorkingSet64 -gt $peakWsBytes) { $peakWsBytes = $proc.PeakWorkingSet64 }
                if ($proc.PrivateMemorySize64 -gt $peakPrivateBytes) { $peakPrivateBytes = $proc.PrivateMemorySize64 }
            } catch { }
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
    } finally {
        $proc.Dispose()
    }
}

function Invoke-BatchWorkerPool {
    param(
        [object[]]$Tasks,
        [int]$Workers
    )
    if ($Tasks.Count -eq 0) { return @() }
    $effectiveWorkers = [Math]::Max(1, [Math]::Min($Workers, $Tasks.Count))
    $buckets = [System.Collections.Generic.List[object]]::new($effectiveWorkers)
    for ($i = 0; $i -lt $effectiveWorkers; $i++) {
        $buckets.Add([System.Collections.Generic.List[object]]::new())
    }
    for ($i = 0; $i -lt $Tasks.Count; $i++) {
        $buckets[$i % $effectiveWorkers].Add($Tasks[$i])
    }

    $exePath = $CompareExe
    $workDir = $exeDir
    $pathEnv = $runPath

    $allOut = @($buckets | ForEach-Object -Parallel {
        $bucket = $_
        $utf8NoBom = [System.Text.UTF8Encoding]::new($false)
        $resultsLocal = [System.Collections.Generic.List[object]]::new($bucket.Count)
        $proc = $null
        $stdinWriter = $null
        $stdoutReader = $null

        $startWorker = {
            $psi = [System.Diagnostics.ProcessStartInfo]::new()
            $psi.FileName = $using:exePath
            $psi.WorkingDirectory = $using:workDir
            $psi.UseShellExecute = $false
            $psi.CreateNoWindow = $true
            $psi.RedirectStandardInput = $true
            $psi.RedirectStandardOutput = $true
            $psi.RedirectStandardError = $true
            $psi.StandardInputEncoding = $utf8NoBom
            $psi.StandardOutputEncoding = $utf8NoBom
            $psi.StandardErrorEncoding = $utf8NoBom
            [void]$psi.ArgumentList.Add('--cli-batch-stdin')
            $psi.Environment['PATH'] = $using:pathEnv
            $psi.Environment['QT_QPA_PLATFORM'] = 'offscreen'
            $p = [System.Diagnostics.Process]::new()
            $p.StartInfo = $psi
            [void]$p.Start()
            return $p
        }

        $stopWorker = {
            param($p)
            if ($null -ne $p) {
                try { if (-not $p.HasExited) { $p.Kill($true) } } catch { }
                try { $p.Dispose() } catch { }
            }
        }

        try {
            foreach ($task in $bucket) {
                $sw = [System.Diagnostics.Stopwatch]::StartNew()
                if ($null -eq $proc -or $proc.HasExited) {
                    & $stopWorker $proc
                    $proc = & $startWorker
                    $stdinWriter = $proc.StandardInput
                    $stdoutReader = $proc.StandardOutput
                }

                $exitCode = -999
                $stdoutText = ''
                $stderrText = ''
                $needsRespawn = $false
                try {
                    $reqJson = ConvertTo-Json -InputObject @($task.CliArgs) -Compress -Depth 4
                    $stdinWriter.WriteLine($reqJson)
                    $stdinWriter.Flush()

                    $readTask = $stdoutReader.ReadLineAsync()
                    $timeoutMs = [int]$task.TimeoutMs
                    if ($readTask.Wait($timeoutMs)) {
                        $line = $readTask.GetAwaiter().GetResult()
                        if ($null -eq $line) {
                            $needsRespawn = $true
                            $exitCode = if ($proc.HasExited) { $proc.ExitCode } else { -998 }
                            $stderrText = 'WORKER_CRASHED_OR_EOF'
                        } else {
                            $resp = $line | ConvertFrom-Json -Depth 8
                            $exitCode = [int]$resp.exitCode
                            $stdoutText = [string]$resp.stdout
                            $stderrText = [string]$resp.stderr
                        }
                    } else {
                        $needsRespawn = $true
                        $exitCode = -999
                        $stderrText = 'TIMEOUT'
                    }
                } catch {
                    $needsRespawn = $true
                    $exitCode = -997
                    $stderrText = $_.Exception.Message
                }
                $sw.Stop()

                if ($needsRespawn) {
                    & $stopWorker $proc
                    $proc = $null
                    $stdinWriter = $null
                    $stdoutReader = $null
                }

                $resultsLocal.Add([pscustomobject]@{
                    Task      = $task
                    ExitCode  = $exitCode
                    ElapsedMs = $sw.ElapsedMilliseconds
                    Stdout    = $stdoutText
                    Stderr    = $stderrText
                })
            }
        } finally {
            if ($null -ne $proc) {
                try {
                    if ($null -ne $stdinWriter -and -not $proc.HasExited) {
                        $stdinWriter.Close()
                        [void]$proc.WaitForExit(3000)
                    }
                } catch { }
                & $stopWorker $proc
            }
        }
        $resultsLocal
    } -ThrottleLimit $effectiveWorkers)

    $flat = [System.Collections.Generic.List[object]]::new($Tasks.Count)
    foreach ($item in $allOut) {
        if ($item -is [System.Collections.IEnumerable] -and -not ($item -is [string]) -and -not ($item -is [pscustomobject])) {
            foreach ($sub in $item) { $flat.Add($sub) }
        } else {
            $flat.Add($item)
        }
    }
    return @($flat | Sort-Object { $_.Task.Order })
}

function Convert-Html5LibSuiteToHtml {
    param(
        [System.IO.FileInfo]$SuiteFile,
        [string]$OutHtmlPath
    )
    $snippets = [System.Collections.Generic.List[string]]::new()
    if ($SuiteFile.Extension.Equals('.dat', [System.StringComparison]::OrdinalIgnoreCase)) {
        $lines = [System.IO.File]::ReadAllLines($SuiteFile.FullName)
        $inData = $false
        $buf = [System.Collections.Generic.List[string]]::new()
        foreach ($line in $lines) {
            $trimmed = $line.Trim()
            if ($trimmed -eq '#data') {
                if ($inData -and $buf.Count -gt 0) { $snippets.Add(($buf -join "`n")) }
                $buf.Clear()
                $inData = $true
            } elseif ($trimmed.StartsWith('#')) {
                if ($inData -and $buf.Count -gt 0) { $snippets.Add(($buf -join "`n")) }
                $buf.Clear()
                $inData = $false
            } elseif ($inData) {
                $buf.Add($line)
            }
        }
        if ($inData -and $buf.Count -gt 0) { $snippets.Add(($buf -join "`n")) }
    } elseif ($SuiteFile.Extension.Equals('.test', [System.StringComparison]::OrdinalIgnoreCase)) {
        try {
            $raw = [System.IO.File]::ReadAllText($SuiteFile.FullName)
            $json = $raw | ConvertFrom-Json -Depth 32
            if ($null -ne $json.tests) {
                foreach ($t in $json.tests) {
                    if ($t.input -is [string]) {
                        $snippets.Add($t.input)
                    }
                }
            }
        } catch {
            return 0
        }
    }
    if ($snippets.Count -eq 0) { return 0 }

    $sb = [System.Text.StringBuilder]::new(4096)
    [void]$sb.Append("<!DOCTYPE html><html><body><table><tr><th>Case</th><th>Payload</th></tr>`n")
    for ($i = 0; $i -lt $snippets.Count; $i++) {
        [void]$sb.Append("<tr><td>$i</td><td>")
        [void]$sb.Append($snippets[$i])
        [void]$sb.Append("</td></tr>`n")
    }
    [void]$sb.Append("</table></body></html>")
    [System.IO.File]::WriteAllText($OutHtmlPath, $sb.ToString(), [System.Text.UTF8Encoding]::new($false))
    return $snippets.Count
}

function Convert-YamlTestSuiteSpecToPayload {
    param(
        [System.IO.FileInfo]$SpecFile,
        [string]$OutYamlPath
    )
    $lines = [System.IO.File]::ReadAllLines($SpecFile.FullName, [System.Text.UTF8Encoding]::new($false))
    $inYaml = $false
    $blockIndent = -1
    $payloadLines = [System.Collections.Generic.List[string]]::new()
    foreach ($line in $lines) {
        if (-not $inYaml) {
            if ($line -match '^(\s*)(?:-\s+)?yaml:\s*[|>][-+0-9]*\s*$') {
                $inYaml = $true
                $blockIndent = -1
            }
            continue
        }
        if ($line.Length -eq 0) {
            $payloadLines.Add('')
            continue
        }
        $leading = 0
        while ($leading -lt $line.Length -and $line[$leading] -eq ' ') { $leading++ }
        if ($blockIndent -lt 0) {
            if ($leading -ge 2) {
                $blockIndent = $leading
            } else {
                break
            }
        }
        if ($leading -lt $blockIndent) {
            break
        }
        $payloadLines.Add($line.Substring($blockIndent))
    }
    if ($payloadLines.Count -eq 0) { return $false }
    $text = ($payloadLines -join "`n")
    $text = $text.Replace("———»", "`t").Replace("——»", "`t").Replace("—»", "`t").Replace("»", "`t")
    $text = $text.Replace("␣", " ").Replace("↵", "`n").Replace("←", "`r").Replace("∎", "")
    [System.IO.File]::WriteAllText($OutYamlPath, $text, [System.Text.UTF8Encoding]::new($false))
    return $true
}

$totalSw = [System.Diagnostics.Stopwatch]::StartNew()
$failures = [System.Collections.Generic.List[object]]::new()
$results = [System.Collections.Generic.List[object]]::new()
$tempWorkDir = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_real_samples_{0}_{1}" -f $PID, [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds())
New-Item -ItemType Directory -Path $tempWorkDir -Force | Out-Null

try {
    # 1. CLI Version check (always isolated cold process, must exit 0)
    $verRes = Invoke-CompareCli -CliArgs @('--cli-version') -TimeoutMs 15000
    if ($verRes.ExitCode -ne 0 -or [string]::IsNullOrWhiteSpace($verRes.Stdout.Trim())) {
        $failures.Add([pscustomobject]@{ Group = 'cli_version'; Case = '--cli-version'; ExitCode = $verRes.ExitCode; Detail = $verRes.Stderr })
    }
    $results.Add([pscustomobject]@{ Group = 'cli_version'; Case = '--cli-version'; ExitCode = $verRes.ExitCode; ElapsedMs = $verRes.ElapsedMs; Output = $verRes.Stdout.Trim() })

    $malPassed = 0
    $malTotal = 0
    $parserFallbackTriggered = 0
    $parserErrorTriggered = 0
    $html5Exercised = 0
    $pairPassed = 0
    $pairTotal = 0
    $largePassed = 0
    $largeTotal = 0

    if ($Quick -or $Full) {
        # 2. Prepare Malformed edge samples & Workflow pair tasks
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
        $batchTasks = [System.Collections.Generic.List[object]]::new()
        $orderIdx = 0
        $convIdx = 0

        foreach ($f in $allMalFiles) {
            $relName = [System.IO.Path]::GetRelativePath($malDir, $f.FullName).Replace('\', '/')
            $lowerName = $f.Name.ToLowerInvariant()
            $ext = $f.Extension.ToLowerInvariant()
            $cliArgs = @('--auto-compare', $f.FullName, $f.FullName)
            $modeTag = 'auto-compare'
            $requireErrorExit = $false
            $requireNotice = $false

            if ($ext -in @('.json', '.toml', '.yaml', '.yml', '.xml')) {
                $structFmt = switch ($ext) {
                    '.json' { 'json' }
                    '.toml' { 'toml' }
                    '.yaml' { 'yaml' }
                    '.yml'  { 'yaml' }
                    '.xml'  { 'xml' }
                }
                $targetFile = $f.FullName
                if ($relName.StartsWith('official_suites/yaml_test_suite/', [System.StringComparison]::OrdinalIgnoreCase)) {
                    $yamlTempPath = Join-Path $tempWorkDir ("yaml_suite_{0}.yaml" -f ($convIdx++))
                    if (Convert-YamlTestSuiteSpecToPayload -SpecFile $f -OutYamlPath $yamlTempPath) {
                        $targetFile = $yamlTempPath
                    }
                }
                $cliArgs = @('--text-compare', '--structured', $structFmt, $targetFile, $targetFile)
                $modeTag = "text-structured:$structFmt"
                if ($lowerName -in @('broken_json.json', 'broken_xml.xml')) {
                    $requireNotice = $true
                }
            } elseif ($ext -in @('.sqlite', '.sqlite3', '.db')) {
                $cliArgs = @('--table-compare', $f.FullName, $f.FullName)
                $modeTag = 'table-sqlite'
                $requireErrorExit = $true
            } elseif ($lowerName.EndsWith('.tar.gz') -or $lowerName.EndsWith('.tar.bz2') -or $lowerName.EndsWith('.tar.xz') -or $ext -in @('.zip', '.tar', '.tgz', '.gz', '.7z', '.rar', '.jar', '.war')) {
                $cliArgs = @('--archive-compare', $f.FullName, $f.FullName)
                $modeTag = 'archive-compare'
                if (-not $relName.StartsWith('official_suites/snyk_zip_slip/', [System.StringComparison]::OrdinalIgnoreCase)) {
                    $requireErrorExit = $true
                }
            } elseif ($relName.StartsWith('official_suites/pngsuite/', [System.StringComparison]::OrdinalIgnoreCase) -or $ext -in @('.png', '.jpg', '.jpeg', '.webp', '.tif', '.tiff', '.gif', '.bmp')) {
                $cliArgs = @('--image-compare', $f.FullName, $f.FullName)
                $modeTag = 'image-compare'
            } elseif ($relName.StartsWith('official_suites/csv_spectrum/', [System.StringComparison]::OrdinalIgnoreCase) -or $relName.StartsWith('official_suites/calamine_office/', [System.StringComparison]::OrdinalIgnoreCase) -or $ext -in @('.csv', '.tsv', '.xls', '.xlsx', '.xlsm', '.xlsb', '.ods')) {
                $cliArgs = @('--table-compare', $f.FullName, $f.FullName)
                $modeTag = 'table-compare'
            } elseif ($relName.StartsWith('official_suites/qpdf_pdf/', [System.StringComparison]::OrdinalIgnoreCase) -or $ext -eq '.pdf') {
                $cliArgs = @('--text-compare', $f.FullName, $f.FullName)
                $modeTag = 'text-pdf'
            } elseif ($relName.StartsWith('official_suites/taglib_media/', [System.StringComparison]::OrdinalIgnoreCase) -or $ext -in @('.mp3', '.mp4', '.m4a', '.flac', '.ogg', '.wav', '.aiff', '.opus', '.mkv', '.mov')) {
                $cliArgs = @('--media-compare', $f.FullName, $f.FullName)
                $modeTag = 'media-compare'
            } elseif ($relName.StartsWith('official_suites/goblin_pe/', [System.StringComparison]::OrdinalIgnoreCase) -or $ext -in @('.exe', '.dll', '.sys', '.o', '.obj')) {
                $cliArgs = @('--executable-compare', $f.FullName, $f.FullName)
                $modeTag = 'executable-compare'
            } elseif ($relName.StartsWith('official_suites/html5lib_tests/', [System.StringComparison]::OrdinalIgnoreCase)) {
                $html5TempPath = Join-Path $tempWorkDir ("html5_suite_{0}.html" -f ($convIdx++))
                $snippetCount = Convert-Html5LibSuiteToHtml -SuiteFile $f -OutHtmlPath $html5TempPath
                if ($snippetCount -gt 0) {
                    $cliArgs = @('--table-compare', $html5TempPath, $html5TempPath)
                    $modeTag = "table-lexbor($snippetCount)"
                    $html5Exercised++
                } else {
                    $cliArgs = @('--text-compare', '--structured', 'json', $f.FullName, $f.FullName)
                    $modeTag = 'text-structured:json'
                }
            }

            $batchTasks.Add([pscustomobject]@{
                Order            = $orderIdx++
                Kind             = 'malformed_edge'
                Group            = 'malformed_edge'
                Case             = $relName
                Mode             = $modeTag
                CliArgs          = $cliArgs
                TimeoutMs        = 20000
                RequireErrorExit = $requireErrorExit
                RequireNotice    = $requireNotice
                Bytes            = $f.Length
                MergeOut         = ''
                ColdProbe        = ($orderIdx -le 6)
            })
        }

        # 3. Real workflow pairs (NEVER skip >=25MB files; strict valid exit code 0 or 1)
        $workflowDirs = @(
            '01_table', '02_text', '06_binary_hex', '07_image', '08_archive', '09_pe_executable', '10_media', '11_registry'
        )
        $maxPairsPerCat = if ($Full) { 16 } else { 1 }
        foreach ($cat in $workflowDirs) {
            $catPath = Join-Path $samplesRoot $cat
            if (-not (Test-Path -LiteralPath $catPath -PathType Container)) { continue }
            $allCatFiles = @(Get-ChildItem -LiteralPath $catPath -Recurse -File | Where-Object { $_.FullName -notmatch '\\_downloads\\|\\large_(table|text|pe|media|registry)\\' } | Sort-Object FullName)
            $edgePattern = 'password_protected|encrypted|corrupt_|malformed_|calamine_picture\.ods|libreoffice_document_with_two_images\.ods|libreoffice_images_with_special_IDs\.ods|libreoffice_many_charts\.ods|calamine_vba\.xlsm|calamine_vba_shift_jis\.xlsm|calamine_zip_local_header_mismatch_vba\.xlsm|book_effective_cpp_18mb\.pdf|guide_cpp_326kb\.pdf|pdfminer_cjk_175\.pdf'
            $protectedFiles = @($allCatFiles | Where-Object { $_.Name -match $edgePattern })
            $validFiles = @($allCatFiles | Where-Object { $_.Name -notmatch $edgePattern })

            foreach ($pf in $protectedFiles) {
                $malTotal++
                $batchTasks.Add([pscustomobject]@{
                    Order            = $orderIdx++
                    Kind             = 'protected'
                    Group            = "$cat/protected"
                    Case             = $pf.Name
                    Mode             = 'auto-compare'
                    CliArgs          = @('--auto-compare', $pf.FullName, $pf.FullName)
                    TimeoutMs        = 30000
                    RequireErrorExit = $false
                    RequireNotice    = $false
                    Bytes            = $pf.Length
                    MergeOut         = ''
                    ColdProbe        = $false
                })
            }

            if ($validFiles.Count -lt 2) { continue }
            # Round-robin across all extensions so every format (pptx/odt/zst/opus/aiff/bmp/ico/xlsx/ods/sqlite/fixed-width) is guaranteed coverage
            $byExt = @($validFiles | Group-Object { $_.Extension.ToLowerInvariant() } | Where-Object { $_.Count -ge 2 } | Sort-Object Name)
            $extBuckets = @($byExt | ForEach-Object {
                $gf = @($_.Group | Sort-Object FullName)
                [pscustomobject]@{ Files = $gf; MaxPairs = [int][Math]::Floor($gf.Count / 2); NextIdx = 0 }
            })
            $pairsRun = 0
            $addedInRound = $true
            while ($pairsRun -lt $maxPairsPerCat -and $addedInRound) {
                $addedInRound = $false
                foreach ($eb in $extBuckets) {
                    if ($pairsRun -ge $maxPairsPerCat) { break }
                    if ($eb.NextIdx -lt $eb.MaxPairs) {
                        $i = $eb.NextIdx
                        $eb.NextIdx++
                        $a = $eb.Files[2 * $i]
                        $b = $eb.Files[2 * $i + 1]
                        $pairTotal++
                        $pairsRun++
                        $addedInRound = $true
                        $timeout = if ([Math]::Max($a.Length, $b.Length) -ge 25MB) { 120000 } else { 45000 }
                        $pairMode = if ($cat -eq '01_table' -and $a.Extension.Equals('.txt', [System.StringComparison]::OrdinalIgnoreCase)) { 'table-compare' } else { 'auto-compare' }
                        $pairFlag = "--$pairMode"
                        $batchTasks.Add([pscustomobject]@{
                            Order            = $orderIdx++
                            Kind             = 'pair'
                            Group            = $cat
                            Case             = "$($a.Name) vs $($b.Name)"
                            Mode             = $pairMode
                            CliArgs          = @($pairFlag, $a.FullName, $b.FullName)
                            TimeoutMs        = $timeout
                            RequireErrorExit = $false
                            RequireNotice    = $false
                            Bytes            = ($a.Length + $b.Length)
                            MergeOut         = ''
                            ColdProbe        = $false
                        })
                    }
                }
            }
        }

        # 4. Real 3-way text merge triplets (03_text_merge)
        $textMergeDir = Join-Path $samplesRoot '03_text_merge'
        if (Test-Path -LiteralPath $textMergeDir -PathType Container) {
            $mergeFiles = @(Get-ChildItem -LiteralPath $textMergeDir -File | Sort-Object Name)
            $baseFiles = @($mergeFiles | Where-Object { $_.Name -match '^(.+?)_base' })
            $maxTextMerges = if ($Full) { $baseFiles.Count } else { 1 }
            $mergedCount = 0
            foreach ($bf in $baseFiles) {
                if ($mergedCount -ge $maxTextMerges) { break }
                if ($bf.Name -notmatch '^(.+?)_base') { continue }
                $prefix = $Matches[1]
                $lf = $mergeFiles | Where-Object { $_.Name -like "${prefix}_left*" } | Select-Object -First 1
                $rf = $mergeFiles | Where-Object { $_.Name -like "${prefix}_right*" } | Select-Object -First 1
                if (-not $lf -or -not $rf) { continue }
                $pairTotal++
                $mergedCount++
                $mergeOut = Join-Path $tempWorkDir "text_merge_${prefix}.out"
                $batchTasks.Add([pscustomobject]@{
                    Order            = $orderIdx++
                    Kind             = 'text_merge'
                    Group            = '03_text_merge'
                    Case             = $prefix
                    Mode             = 'text-merge'
                    CliArgs          = @('--text-merge', $bf.FullName, $lf.FullName, $rf.FullName, '--merge-output', $mergeOut)
                    TimeoutMs        = 90000
                    RequireErrorExit = $false
                    RequireNotice    = $false
                    Bytes            = ($bf.Length + $lf.Length + $rf.Length)
                    MergeOut         = $mergeOut
                    ColdProbe        = $false
                })
                if ($bf.Extension.ToLowerInvariant() -in @('.json', '.yaml', '.yml', '.toml', '.xml')) {
                    $pairTotal++
                    $structOut = Join-Path $tempWorkDir "text_merge_struct_${prefix}.out"
                    $batchTasks.Add([pscustomobject]@{
                        Order            = $orderIdx++
                        Kind             = 'text_merge'
                        Group            = '03_text_merge/structured'
                        Case             = "$prefix (structured)"
                        Mode             = 'text-merge:structured'
                        CliArgs          = @('--text-merge', '--structured', 'auto', $bf.FullName, $lf.FullName, $rf.FullName, '--merge-output', $structOut)
                        TimeoutMs        = 90000
                        RequireErrorExit = $false
                        RequireNotice    = $false
                        Bytes            = ($bf.Length + $lf.Length + $rf.Length)
                        MergeOut         = $structOut
                        ColdProbe        = $false
                    })
                }
            }
        }

        # 5. Real folder comparison pair (04_folder)
        $folderDir = Join-Path $samplesRoot '04_folder'
        if (Test-Path -LiteralPath $folderDir -PathType Container) {
            $subDirs = @(Get-ChildItem -LiteralPath $folderDir -Directory | Sort-Object Name)
            if ($subDirs.Count -ge 2) {
                $pairTotal++
                $batchTasks.Add([pscustomobject]@{
                    Order            = $orderIdx++
                    Kind             = 'folder'
                    Group            = '04_folder'
                    Case             = "$($subDirs[0].Name) vs $($subDirs[1].Name)"
                    Mode             = 'folder-compare'
                    CliArgs          = @('--folder-compare', $subDirs[0].FullName, $subDirs[1].FullName)
                    TimeoutMs        = 60000
                    RequireErrorExit = $false
                    RequireNotice    = $false
                    Bytes            = 0
                    MergeOut         = ''
                    ColdProbe        = $false
                })
            }
        }

        # 6. Real 3-way folder merge triplet (05_folder_merge)
        $folderMergeDir = Join-Path $samplesRoot '05_folder_merge'
        if (Test-Path -LiteralPath $folderMergeDir -PathType Container) {
            $fmDirs = @(Get-ChildItem -LiteralPath $folderMergeDir -Directory | Sort-Object Name)
            $fmBase = $fmDirs | Where-Object { $_.Name -like 'base*' } | Select-Object -First 1
            $fmLeft = $fmDirs | Where-Object { $_.Name -like 'left*' } | Select-Object -First 1
            $fmRight = $fmDirs | Where-Object { $_.Name -like 'right*' } | Select-Object -First 1
            if ($fmBase -and $fmLeft -and $fmRight) {
                $pairTotal++
                $batchTasks.Add([pscustomobject]@{
                    Order            = $orderIdx++
                    Kind             = 'folder_merge'
                    Group            = '05_folder_merge'
                    Case             = "$($fmLeft.Name)+$($fmRight.Name)/$($fmBase.Name)"
                    Mode             = 'folder-merge'
                    CliArgs          = @('--folder-merge', $fmLeft.FullName, $fmRight.FullName, $fmBase.FullName, '--dry-run', '--conflict-policy', 'fail')
                    TimeoutMs        = 60000
                    RequireErrorExit = $false
                    RequireNotice    = $false
                    Bytes            = 0
                    MergeOut         = ''
                    ColdProbe        = $false
                })
            }
        }

        # Execute tasks: cold probes via isolated processes + bulk via persistent worker pool
        $executed = [System.Collections.Generic.List[object]]::new($batchTasks.Count)
        if ($SingleProcess) {
            foreach ($t in $batchTasks) {
                $r = Invoke-CompareCli -CliArgs $t.CliArgs -TimeoutMs $t.TimeoutMs
                $executed.Add([pscustomobject]@{ Task = $t; ExitCode = $r.ExitCode; ElapsedMs = $r.ElapsedMs; Stdout = $r.Stdout; Stderr = $r.Stderr })
            }
        } else {
            $coldTasks = @($batchTasks | Where-Object { $_.ColdProbe })
            $poolTasks = @($batchTasks | Where-Object { -not $_.ColdProbe })
            foreach ($t in $coldTasks) {
                $r = Invoke-CompareCli -CliArgs $t.CliArgs -TimeoutMs $t.TimeoutMs
                $executed.Add([pscustomobject]@{ Task = $t; ExitCode = $r.ExitCode; ElapsedMs = $r.ElapsedMs; Stdout = $r.Stdout; Stderr = $r.Stderr })
            }
            if ($poolTasks.Count -gt 0) {
                foreach ($res in (Invoke-BatchWorkerPool -Tasks $poolTasks -Workers $WorkerCount)) {
                    $executed.Add($res)
                }
            }
        }

        foreach ($item in ($executed | Sort-Object { $_.Task.Order })) {
            $t = $item.Task
            switch ($t.Kind) {
                'malformed_edge' {
                    $hasNotice = $false
                    if ($t.Mode.StartsWith('text-structured:') -and -not [string]::IsNullOrWhiteSpace($item.Stdout)) {
                        try {
                            $parsedOut = $item.Stdout | ConvertFrom-Json -Depth 8
                            if (-not [string]::IsNullOrWhiteSpace($parsedOut.notice)) {
                                $hasNotice = $true
                                $parserFallbackTriggered++
                            }
                        } catch { }
                    }
                    if ($item.ExitCode -eq 2) { $parserErrorTriggered++ }

                    $caseOk = if ($t.RequireErrorExit) {
                        $item.ExitCode -eq 2
                    } elseif ($t.RequireNotice) {
                        ($item.ExitCode -in @(0, 1, 2)) -and $hasNotice
                    } else {
                        $item.ExitCode -in @(0, 1, 2)
                    }

                    if ($caseOk) {
                        $malPassed++
                    } else {
                        $detail = if ($t.RequireErrorExit) { "expected exit=2 (parser rejection), got $($item.ExitCode); $($item.Stderr.Trim())" }
                                  elseif ($t.RequireNotice -and -not $hasNotice) { "expected structured parser fallback notice, got empty notice" }
                                  else { $item.Stderr.Trim() }
                        $failures.Add([pscustomobject]@{ Group = 'malformed_edge'; Case = $t.Case; Mode = $t.Mode; ExitCode = $item.ExitCode; Detail = $detail })
                    }
                    $results.Add([pscustomobject]@{ Group = 'malformed_edge'; Case = $t.Case; Mode = $t.Mode; ExitCode = $item.ExitCode; Notice = $hasNotice; ElapsedMs = $item.ElapsedMs })
                }
                'protected' {
                    if ($item.ExitCode -in @(0, 1, 2)) {
                        $malPassed++
                    } else {
                        $failures.Add([pscustomobject]@{ Group = $t.Group; Case = $t.Case; ExitCode = $item.ExitCode; Detail = $item.Stderr.Trim() })
                    }
                }
                'pair' {
                    if ($item.ExitCode -in @(0, 1)) {
                        $pairPassed++
                    } else {
                        $failures.Add([pscustomobject]@{ Group = $t.Group; Case = $t.Case; ExitCode = $item.ExitCode; Detail = $item.Stderr.Trim() })
                    }
                    $results.Add([pscustomobject]@{ Group = $t.Group; Case = $t.Case; ExitCode = $item.ExitCode; ElapsedMs = $item.ElapsedMs; Bytes = $t.Bytes })
                }
                'text_merge' {
                    $outValid = (Test-Path -LiteralPath $t.MergeOut -PathType Leaf) -and ((Get-Item -LiteralPath $t.MergeOut).Length -gt 0)
                    if (($item.ExitCode -in @(0, 1)) -and $outValid) {
                        $pairPassed++
                    } else {
                        $failures.Add([pscustomobject]@{ Group = '03_text_merge'; Case = $t.Case; ExitCode = $item.ExitCode; Detail = "outValid=$outValid $($item.Stderr.Trim())" })
                    }
                    $results.Add([pscustomobject]@{ Group = '03_text_merge'; Case = $t.Case; Mode = 'text-merge'; ExitCode = $item.ExitCode; ElapsedMs = $item.ElapsedMs })
                }
                'folder' {
                    if ($item.ExitCode -in @(0, 1)) {
                        $pairPassed++
                    } else {
                        $failures.Add([pscustomobject]@{ Group = '04_folder'; Case = $t.Case; ExitCode = $item.ExitCode; Detail = $item.Stderr.Trim() })
                    }
                    $results.Add([pscustomobject]@{ Group = '04_folder'; Case = $t.Case; ExitCode = $item.ExitCode; ElapsedMs = $item.ElapsedMs })
                }
                'folder_merge' {
                    $fmOk = $false
                    if ($item.ExitCode -in @(0, 4)) {
                        try {
                            $fmJson = $item.Stdout | ConvertFrom-Json -Depth 8
                            $fmOk = ($fmJson.mode -eq 'folder-merge') -and ([int]$fmJson.totalCount -gt 0)
                        } catch { }
                    }
                    if ($fmOk) {
                        $pairPassed++
                    } else {
                        $failures.Add([pscustomobject]@{ Group = '05_folder_merge'; Case = $t.Case; ExitCode = $item.ExitCode; Detail = $item.Stderr.Trim() })
                    }
                    $results.Add([pscustomobject]@{ Group = '05_folder_merge'; Case = $t.Case; Mode = 'folder-merge'; ExitCode = $item.ExitCode; ElapsedMs = $item.ElapsedMs })
                }
            }
        }

        if ($Full -and $parserFallbackTriggered -lt 500) {
            $failures.Add([pscustomobject]@{
                Group    = 'malformed_edge'
                Case     = 'parser_engagement_assertion'
                ExitCode = -1
                Detail   = "Full malformed run only triggered $parserFallbackTriggered structured parser fallbacks (expected >= 500; prevents silent no-op)"
            })
        } elseif (($parserFallbackTriggered + $parserErrorTriggered) -lt 5) {
            $failures.Add([pscustomobject]@{
                Group    = 'malformed_edge'
                Case     = 'parser_engagement_assertion'
                ExitCode = -1
                Detail   = "Malformed run only triggered $($parserFallbackTriggered + $parserErrorTriggered) parser fallbacks/errors (expected >= 5)"
            })
        }
    }

    if ($Large) {
        # 7. Honest large real-sample stress with per-process isolated PeakWorkingSet64 assertions (bounded 1-2 workers)
        $largeDir = Join-Path $samplesRoot '12_large_stress'
        if (-not (Test-Path -LiteralPath $largeDir -PathType Container)) {
            throw "未找到大样本目录：$largeDir（请先运行 Source/tools/fetch_real_samples.ps1 -Profile Large）"
        }
        $allLargeFiles = @(Get-ChildItem -LiteralPath $largeDir -Recurse -File | Where-Object { $_.Name -notin @('MANIFEST.json', 'extreme_pool_path.txt') } | Sort-Object Length -Descending)
        $binaryLargeFiles = @($allLargeFiles | Where-Object {
            $n = $_.Name.ToLowerInvariant()
            ($_.Length -ge 50MB) -and -not ($n.EndsWith('.tar.xz') -or $n.EndsWith('.tar.bz2') -or $n.EndsWith('.tar.gz') -or $n.EndsWith('.tar.zst') -or $n.EndsWith('.tar.lz4') -or $n.EndsWith('.zip') -or $n.EndsWith('.7z') -or $n.EndsWith('.rar') -or $n.EndsWith('.wav'))
        })
        $archiveLargeFiles = @($allLargeFiles | Where-Object {
            $n = $_.Name.ToLowerInvariant()
            $n.EndsWith('.tar.xz') -or $n.EndsWith('.tar.bz2') -or $n.EndsWith('.tar.gz') -or $n.EndsWith('.tar.zst') -or $n.EndsWith('.tar.lz4') -or $n.EndsWith('.zip') -or $n.EndsWith('.7z') -or $n.EndsWith('.rar')
        })
        $rf64WavFiles = @($allLargeFiles | Where-Object { $_.Extension.Equals('.wav', [System.StringComparison]::OrdinalIgnoreCase) -and $_.Length -ge 4GB })
        if (($binaryLargeFiles.Count + $archiveLargeFiles.Count) -eq 0) {
            throw "12_large_stress 目录中无可用真实大样本（请先运行 Source/tools/fetch_real_samples.ps1 -Profile Large）"
        }

        $largeSpecs = [System.Collections.Generic.List[object]]::new()
        foreach ($lf in $binaryLargeFiles) {
            $largeSpecs.Add([pscustomobject]@{
                Group     = '12_large_stress/binary'
                Mode      = 'binary-compare'
                Case      = $lf.Name
                SizeMiB   = [Math]::Round($lf.Length / 1MB, 2)
                CliArgs   = @('--binary-compare', $lf.FullName, $lf.FullName)
                Expect    = @(0)
                MaxWs     = [double]$LargeMaxPeakWsMiB
                TimeoutMs = 600000
            })
        }

        $isoFiles = @($binaryLargeFiles | Where-Object { $_.Extension.Equals('.iso', [System.StringComparison]::OrdinalIgnoreCase) })
        if ($isoFiles.Count -ge 2) {
            $isoA = $isoFiles[0]
            $isoB = $isoFiles[1]
            $largeSpecs.Add([pscustomobject]@{
                Group     = '12_large_stress/binary_cross'
                Mode      = 'binary-compare'
                Case      = "$($isoA.Name) vs $($isoB.Name)"
                SizeMiB   = [Math]::Round(($isoA.Length + $isoB.Length) / 1MB, 2)
                CliArgs   = @('--binary-compare', $isoA.FullName, $isoB.FullName)
                Expect    = @(1)
                MaxWs     = [double]$LargeMaxPeakWsMiB
                TimeoutMs = 600000
            })
        }

        foreach ($af in $archiveLargeFiles) {
            $largeSpecs.Add([pscustomobject]@{
                Group     = '12_large_stress/archive'
                Mode      = 'archive-compare'
                Case      = $af.Name
                SizeMiB   = [Math]::Round($af.Length / 1MB, 2)
                CliArgs   = @('--archive-compare', $af.FullName, $af.FullName)
                Expect    = @(0)
                MaxWs     = [double]$LargeMaxPeakWsMiB
                TimeoutMs = 600000
            })
        }

        # Adjacent same-project large native archive true-diff pairs (Arch ZSTD adjacent versions + Linux kernel tar.xz)
        $archiveCrossPairs = @(
            @('arch_llvm_libs_19.1.6.pkg.tar.zst', 'arch_llvm_libs_19.1.7.pkg.tar.zst', '12_large_stress/archive_zstd_llvm_adjacent'),
            @('arch_qt6_base_6.8.1.pkg.tar.zst', 'arch_qt6_base_6.8.2.pkg.tar.zst', '12_large_stress/archive_zstd_qt6_adjacent'),
            @('linux-6.12.6.tar.xz', 'linux-6.12.7.tar.xz', '12_large_stress/archive_tar_xz_cross')
        )
        foreach ($acp in $archiveCrossPairs) {
            $pa = Join-Path $largeDir $acp[0]
            $pb = Join-Path $largeDir $acp[1]
            if ((Test-Path -LiteralPath $pa -PathType Leaf) -and (Test-Path -LiteralPath $pb -PathType Leaf)) {
                $szTotal = ((Get-Item -LiteralPath $pa).Length + (Get-Item -LiteralPath $pb).Length)
                $largeSpecs.Add([pscustomobject]@{
                    Group     = $acp[2]
                    Mode      = 'archive-compare'
                    Case      = "$($acp[0]) vs $($acp[1])"
                    SizeMiB   = [Math]::Round($szTotal / 1MB, 2)
                    CliArgs   = @('--archive-compare', $pa, $pb)
                    Expect    = @(1)
                    MaxWs     = [double]$LargeMaxPeakWsMiB
                    TimeoutMs = 600000
                })
            }
        }
        foreach ($wf in $rf64WavFiles) {
            $largeSpecs.Add([pscustomobject]@{
                Group     = '12_large_stress/media_rf64_4gb'
                Mode      = 'media-compare'
                Case      = $wf.Name
                SizeMiB   = [Math]::Round($wf.Length / 1MB, 2)
                CliArgs   = @('--media-compare', $wf.FullName, $wf.FullName)
                Expect    = @(0)
                MaxWs     = [double]$LargeMaxPeakWsMiB
                TimeoutMs = 600000
            })
        }

        $largeTextDir = Join-Path $samplesRoot '02_text\large_text'
        if (Test-Path -LiteralPath $largeTextDir -PathType Container) {
            $txtFiles = @(Get-ChildItem -LiteralPath $largeTextDir -File | Where-Object { $_.Length -ge 64MB -and $_.Extension -ne '.json' } | Sort-Object Length -Descending)
            if ($txtFiles.Count -ge 1) {
                $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_text'; Mode = 'text-compare'; Case = "$(Split-Path $txtFiles[0].FullName -Leaf) vs $(Split-Path $txtFiles[0].FullName -Leaf)"; SizeMiB = [Math]::Round($txtFiles[0].Length / 1MB, 2); CliArgs = @('--text-compare', $txtFiles[0].FullName, $txtFiles[0].FullName); Expect = @(0); MaxWs = [double]$LargeMaxPeakWsMiB; TimeoutMs = 600000 })
            }
            if ($txtFiles.Count -ge 2) {
                $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_text_cross'; Mode = 'text-compare'; Case = "$(Split-Path $txtFiles[0].FullName -Leaf) vs $(Split-Path $txtFiles[1].FullName -Leaf)"; SizeMiB = [Math]::Round(($txtFiles[0].Length + $txtFiles[1].Length) / 1MB, 2); CliArgs = @('--text-compare', $txtFiles[0].FullName, $txtFiles[1].FullName); Expect = @(0, 1); MaxWs = [double]$LargeMaxPeakWsMiB; TimeoutMs = 600000 })
            }
            $bigJson = Join-Path $largeTextDir 'sf_citylots_190mb.json'
            if (Test-Path -LiteralPath $bigJson -PathType Leaf) {
                $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_json_180mb'; Mode = 'text-compare'; Case = 'sf_citylots_190mb.json'; SizeMiB = [Math]::Round((Get-Item -LiteralPath $bigJson).Length / 1MB, 2); CliArgs = @('--text-compare', $bigJson, $bigJson); Expect = @(0); MaxWs = [double]($LargeMaxPeakWsMiB * 2); TimeoutMs = 600000 })
            }
        }
        $largeTableDir = Join-Path $samplesRoot '01_table\large_table'
        if (Test-Path -LiteralPath $largeTableDir -PathType Container) {
            foreach ($tf in @(Get-ChildItem -LiteralPath $largeTableDir -File | Where-Object { $_.Length -ge 50MB -and $_.Name -notlike 'noaa_ghcnd_*' } | Sort-Object Length)) {
                $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_table'; Mode = 'table-compare'; Case = "$(Split-Path $tf.FullName -Leaf) vs $(Split-Path $tf.FullName -Leaf)"; SizeMiB = [Math]::Round($tf.Length / 1MB, 2); CliArgs = @('--table-compare', $tf.FullName, $tf.FullName); Expect = @(0); MaxWs = [double]($LargeMaxPeakWsMiB * 2); TimeoutMs = 600000 })
            }
            $noaa24 = Join-Path $largeTableDir 'noaa_ghcnd_2024.csv'
            $noaa25 = Join-Path $largeTableDir 'noaa_ghcnd_2025.csv'
            if ((Test-Path -LiteralPath $noaa24 -PathType Leaf) -and (Test-Path -LiteralPath $noaa25 -PathType Leaf)) {
                $noaaSz = (Get-Item -LiteralPath $noaa24).Length + (Get-Item -LiteralPath $noaa25).Length
                $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_table_cross'; Mode = 'table-compare'; Case = 'noaa_ghcnd_2024.csv vs noaa_ghcnd_2025.csv'; SizeMiB = [Math]::Round($noaaSz / 1MB, 2); CliArgs = @('--table-compare', $noaa24, $noaa25); Expect = @(1); MaxWs = [double]($LargeMaxPeakWsMiB * 3); TimeoutMs = 600000 })
            }
        }
        $linuxLeft = Join-Path $samplesRoot '04_folder\linux_large_pair\left'
        $linuxRight = Join-Path $samplesRoot '04_folder\linux_large_pair\right'
        if ((Test-Path -LiteralPath $linuxLeft -PathType Container) -and (Test-Path -LiteralPath $linuxRight -PathType Container)) {
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_folder_172k'; Mode = 'folder-compare'; Case = 'left vs right'; SizeMiB = 0; CliArgs = @('--folder-compare', $linuxLeft, $linuxRight); Expect = @(0, 1); MaxWs = [double]($LargeMaxPeakWsMiB * 2); TimeoutMs = 600000 })
        }
        # Windows FS edge folder test (long path >260 chars + safe directory junction + ReadOnly/Hidden attrs in tempWorkDir)
        $fsEdgeSrc = Join-Path $samplesRoot '02_text\poi_sample_show.pptx'
        if (Test-Path -LiteralPath $fsEdgeSrc -PathType Leaf) {
            $edgeLeft = Join-Path $tempWorkDir 'win_fs_edge_left'
            $edgeRight = Join-Path $tempWorkDir 'win_fs_edge_right'
            $deepRel = 'deep_long_path_segment_alpha_0123456789\segment_beta_0123456789\segment_gamma_0123456789\segment_delta_0123456789\segment_epsilon_0123456789\segment_zeta_0123456789'
            $deepL = "\\?\" + (Join-Path $edgeLeft $deepRel)
            $deepR = "\\?\" + (Join-Path $edgeRight $deepRel)
            New-Item -ItemType Directory -Path $deepL, $deepR, (Join-Path $edgeLeft 'real_target'), (Join-Path $edgeRight 'real_target') -Force | Out-Null
            Copy-Item -LiteralPath $fsEdgeSrc -Destination (Join-Path $deepL 'long_path_doc.pptx') -Force
            Copy-Item -LiteralPath $fsEdgeSrc -Destination (Join-Path $deepR 'long_path_doc.pptx') -Force
            Copy-Item -LiteralPath $fsEdgeSrc -Destination (Join-Path $edgeLeft 'real_target\ro_hidden.pptx') -Force
            Copy-Item -LiteralPath $fsEdgeSrc -Destination (Join-Path $edgeRight 'real_target\ro_hidden.pptx') -Force
            [System.IO.File]::SetAttributes((Join-Path $edgeLeft 'real_target\ro_hidden.pptx'), [System.IO.FileAttributes]::ReadOnly -bor [System.IO.FileAttributes]::Hidden)
            cmd /c "mklink /J `"$edgeLeft\junc_link`" `"$edgeLeft\real_target`"" 2>&1 | Out-Null
            cmd /c "mklink /J `"$edgeRight\junc_link`" `"$edgeRight\real_target`"" 2>&1 | Out-Null
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/win_fs_edge'; Mode = 'folder-compare'; Case = 'longpath+junction+attrs'; SizeMiB = 0; CliArgs = @('--folder-compare', $edgeLeft, $edgeRight); Expect = @(0, 1); MaxWs = [double]$LargeMaxPeakWsMiB; TimeoutMs = 120000 })
        }
        $largeImgFiles = @(Get-ChildItem -LiteralPath (Join-Path $samplesRoot '07_image') -File -Filter 'esa_*.jpg' -ErrorAction SilentlyContinue | Sort-Object Length -Descending)
        if ($largeImgFiles.Count -ge 2) {
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_image_ultra_mp'; Mode = 'image-compare'; Case = "$(Split-Path $largeImgFiles[0].FullName -Leaf) vs $(Split-Path $largeImgFiles[1].FullName -Leaf)"; SizeMiB = [Math]::Round(($largeImgFiles[0].Length + $largeImgFiles[1].Length) / 1MB, 2); CliArgs = @('--image-compare', $largeImgFiles[0].FullName, $largeImgFiles[1].FullName); Expect = @(0, 1); MaxWs = [double]($LargeMaxPeakWsMiB * 3); TimeoutMs = 600000 })
        }
        $largePeFiles = @(Get-ChildItem -LiteralPath (Join-Path $samplesRoot '09_pe_executable\large_pe') -File -Filter 'electron_v*.exe' -ErrorAction SilentlyContinue | Sort-Object Name)
        if ($largePeFiles.Count -ge 2) {
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_pe_160mb'; Mode = 'executable-compare'; Case = "$(Split-Path $largePeFiles[0].FullName -Leaf) vs $(Split-Path $largePeFiles[1].FullName -Leaf)"; SizeMiB = [Math]::Round(($largePeFiles[0].Length + $largePeFiles[1].Length) / 1MB, 2); CliArgs = @('--executable-compare', $largePeFiles[0].FullName, $largePeFiles[1].FullName); Expect = @(0, 1); MaxWs = [double]$LargeMaxPeakWsMiB; TimeoutMs = 600000 })
        }
        $largeArmPeFiles = @(Get-ChildItem -LiteralPath (Join-Path $samplesRoot '09_pe_executable\large_pe') -File -Filter 'electron_arm64_v*.exe' -ErrorAction SilentlyContinue | Sort-Object Name)
        if ($largeArmPeFiles.Count -ge 2) {
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_pe_arm64_180mb'; Mode = 'executable-compare'; Case = "$(Split-Path $largeArmPeFiles[0].FullName -Leaf) vs $(Split-Path $largeArmPeFiles[1].FullName -Leaf)"; SizeMiB = [Math]::Round(($largeArmPeFiles[0].Length + $largeArmPeFiles[1].Length) / 1MB, 2); CliArgs = @('--executable-compare', $largeArmPeFiles[0].FullName, $largeArmPeFiles[1].FullName); Expect = @(0, 1); MaxWs = [double]$LargeMaxPeakWsMiB; TimeoutMs = 600000 })
        }
        $largeMediaFiles = @(Get-ChildItem -LiteralPath (Join-Path $samplesRoot '10_media\large_media') -File -ErrorAction SilentlyContinue | Where-Object { $_.Length -ge 100MB } | Sort-Object Length -Descending)
        if ($largeMediaFiles.Count -ge 2) {
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_media_4k'; Mode = 'media-compare'; Case = "$(Split-Path $largeMediaFiles[0].FullName -Leaf) vs $(Split-Path $largeMediaFiles[1].FullName -Leaf)"; SizeMiB = [Math]::Round(($largeMediaFiles[0].Length + $largeMediaFiles[1].Length) / 1MB, 2); CliArgs = @('--media-compare', $largeMediaFiles[0].FullName, $largeMediaFiles[1].FullName); Expect = @(0, 1); MaxWs = [double]$LargeMaxPeakWsMiB; TimeoutMs = 600000 })
        }
        $largeRegFiles = @(Get-ChildItem -LiteralPath (Join-Path $samplesRoot '11_registry\large_registry') -File -Filter '*.reg' -ErrorAction SilentlyContinue | Sort-Object Length -Descending)
        if ($largeRegFiles.Count -ge 1) {
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_registry'; Mode = 'registry-compare'; Case = "$(Split-Path $largeRegFiles[0].FullName -Leaf) vs $(Split-Path $largeRegFiles[0].FullName -Leaf)"; SizeMiB = [Math]::Round($largeRegFiles[0].Length / 1MB, 2); CliArgs = @('--registry-compare', $largeRegFiles[0].FullName, $largeRegFiles[0].FullName); Expect = @(0); MaxWs = [double]$LargeMaxPeakWsMiB; TimeoutMs = 600000 })
        }
        if ($largeRegFiles.Count -ge 2) {
            $largeSpecs.Add([pscustomobject]@{ Group = '12_large_stress/large_registry_cross'; Mode = 'registry-compare'; Case = "$(Split-Path $largeRegFiles[0].FullName -Leaf) vs $(Split-Path $largeRegFiles[1].FullName -Leaf)"; SizeMiB = [Math]::Round(($largeRegFiles[0].Length + $largeRegFiles[1].Length) / 1MB, 2); CliArgs = @('--registry-compare', $largeRegFiles[0].FullName, $largeRegFiles[1].FullName); Expect = @(1); MaxWs = [double]($LargeMaxPeakWsMiB * 2); TimeoutMs = 600000 })
        }

        $effectiveLargeWorkers = [Math]::Max(1, [Math]::Min(2, [Math]::Min($LargeWorkers, $largeSpecs.Count)))
        $largeRuns = if ($effectiveLargeWorkers -le 1) {
            @(foreach ($spec in $largeSpecs) {
                $r = Invoke-CompareCli -CliArgs $spec.CliArgs -TimeoutMs $spec.TimeoutMs -TrackMemory
                [pscustomobject]@{ Spec = $spec; Result = $r }
            })
        } else {
            $exePath = $CompareExe
            $workDir = $exeDir
            $pathEnv = $runPath
            @($largeSpecs | ForEach-Object -Parallel {
                $spec = $_
                $sw = [System.Diagnostics.Stopwatch]::StartNew()
                $psi = [System.Diagnostics.ProcessStartInfo]::new()
                $psi.FileName = $using:exePath
                $psi.WorkingDirectory = $using:workDir
                $psi.UseShellExecute = $false
                $psi.CreateNoWindow = $true
                $psi.RedirectStandardOutput = $true
                $psi.RedirectStandardError = $true
                $psi.StandardOutputEncoding = [System.Text.UTF8Encoding]::new($false)
                $psi.StandardErrorEncoding = [System.Text.UTF8Encoding]::new($false)
                foreach ($a in $spec.CliArgs) { [void]$psi.ArgumentList.Add([string]$a) }
                $psi.Environment['PATH'] = $using:pathEnv
                $psi.Environment['QT_QPA_PLATFORM'] = 'offscreen'

                $proc = [System.Diagnostics.Process]::new()
                $proc.StartInfo = $psi
                [void]$proc.Start()
                $outTask = $proc.StandardOutput.ReadToEndAsync()
                $errTask = $proc.StandardError.ReadToEndAsync()
                $peakWsBytes = [int64]0
                $peakPrivateBytes = [int64]0
                try {
                    while (-not $proc.WaitForExit(100)) {
                        try {
                            $proc.Refresh()
                            if ($proc.PeakWorkingSet64 -gt $peakWsBytes) { $peakWsBytes = $proc.PeakWorkingSet64 }
                            if ($proc.PrivateMemorySize64 -gt $peakPrivateBytes) { $peakPrivateBytes = $proc.PrivateMemorySize64 }
                        } catch { }
                        if ($sw.ElapsedMilliseconds -ge [int]$spec.TimeoutMs) {
                            $proc.Kill($true)
                            return [pscustomobject]@{
                                Spec   = $spec
                                Result = [pscustomobject]@{
                                    ExitCode    = -999
                                    ElapsedMs   = $sw.ElapsedMilliseconds
                                    PeakWsMiB   = [Math]::Round($peakWsBytes / 1MB, 2)
                                    PeakPrivMiB = [Math]::Round($peakPrivateBytes / 1MB, 2)
                                    Stdout      = ''
                                    Stderr      = 'TIMEOUT'
                                }
                            }
                        }
                    }
                    try {
                        $proc.Refresh()
                        if ($proc.PeakWorkingSet64 -gt $peakWsBytes) { $peakWsBytes = $proc.PeakWorkingSet64 }
                        if ($proc.PrivateMemorySize64 -gt $peakPrivateBytes) { $peakPrivateBytes = $proc.PrivateMemorySize64 }
                    } catch { }
                    return [pscustomobject]@{
                        Spec   = $spec
                        Result = [pscustomobject]@{
                            ExitCode    = $proc.ExitCode
                            ElapsedMs   = $sw.ElapsedMilliseconds
                            PeakWsMiB   = [Math]::Round($peakWsBytes / 1MB, 2)
                            PeakPrivMiB = [Math]::Round($peakPrivateBytes / 1MB, 2)
                            Stdout      = $outTask.GetAwaiter().GetResult()
                            Stderr      = $errTask.GetAwaiter().GetResult()
                        }
                    }
                } finally {
                    $proc.Dispose()
                }
            } -ThrottleLimit $effectiveLargeWorkers)
        }

        foreach ($run in $largeRuns) {
            $spec = $run.Spec
            $r = $run.Result
            $largeTotal++
            $memOk = ($r.PeakWsMiB -le [double]$spec.MaxWs)
            $codeOk = ($r.ExitCode -in $spec.Expect)
            if ($codeOk -and $memOk) {
                $largePassed++
            } else {
                $detail = if (-not $memOk) { "PeakWsMiB=$($r.PeakWsMiB) exceeded ceiling $($spec.MaxWs) MiB" } else { "expected exit in [$($spec.Expect -join ',')], got $($r.ExitCode); $($r.Stderr.Trim())" }
                $failures.Add([pscustomobject]@{ Group = $spec.Group; Case = $spec.Case; ExitCode = $r.ExitCode; Detail = $detail })
            }
            $results.Add([pscustomobject]@{
                Group       = $spec.Group
                Mode        = $spec.Mode
                Case        = $spec.Case
                SizeMiB     = $spec.SizeMiB
                ExitCode    = $r.ExitCode
                ElapsedMs   = $r.ElapsedMs
                PeakWsMiB   = $r.PeakWsMiB
                PeakPrivMiB = $r.PeakPrivMiB
            })
        }

        if ($IncludeExtreme) {
            $extPoolDir = ''
            $ptrFile = Join-Path $largeDir 'extreme_pool_path.txt'
            if (-not [string]::IsNullOrWhiteSpace($env:BFC_EXTREME_SAMPLES_DIR)) {
                $extPoolDir = $env:BFC_EXTREME_SAMPLES_DIR
            } elseif (Test-Path -LiteralPath $ptrFile -PathType Leaf) {
                $extPoolDir = (Get-Content -LiteralPath $ptrFile -Raw).Trim()
            }
            if ($extPoolDir -and (Test-Path -LiteralPath $extPoolDir -PathType Container)) {
                $extFiles = @(Get-ChildItem -LiteralPath $extPoolDir -File | Where-Object { $_.Length -ge 10GB } | Sort-Object Length -Descending)
                $extBinaryFiles = @($extFiles | Where-Object { $_.Extension.ToLowerInvariant() -notin @('.xml', '.txt', '.log', '.json', '.csv', '.tsv') })
                $extTextFiles = @($extFiles | Where-Object { $_.Extension.ToLowerInvariant() -in @('.xml', '.txt', '.log', '.json', '.csv', '.tsv') })
                foreach ($ef in $extBinaryFiles) {
                    $largeTotal++
                    $r = Invoke-CompareCli -CliArgs @('--binary-compare', $ef.FullName, $ef.FullName) -TimeoutMs 1800000 -TrackMemory
                    $memOk = ($r.PeakWsMiB -le $LargeMaxPeakWsMiB)
                    if ($r.ExitCode -eq 0 -and $memOk) {
                        $largePassed++
                    } else {
                        $detail = if (-not $memOk) { "PeakWsMiB=$($r.PeakWsMiB) exceeded ceiling $LargeMaxPeakWsMiB MiB" } else { $r.Stderr.Trim() }
                        $failures.Add([pscustomobject]@{ Group = '12_large_stress/extreme_binary'; Case = $ef.Name; ExitCode = $r.ExitCode; Detail = $detail })
                    }
                    $results.Add([pscustomobject]@{
                        Group       = '12_large_stress/extreme_binary'
                        Mode        = 'binary-compare'
                        Case        = $ef.Name
                        SizeMiB     = [Math]::Round($ef.Length / 1MB, 2)
                        ExitCode    = $r.ExitCode
                        ElapsedMs   = $r.ElapsedMs
                        PeakWsMiB   = $r.PeakWsMiB
                        PeakPrivMiB = $r.PeakPrivMiB
                    })
                }
                if ($extBinaryFiles.Count -ge 2) {
                    $ea = $extBinaryFiles[0]
                    $eb = $extBinaryFiles[1]
                    $largeTotal++
                    $r = Invoke-CompareCli -CliArgs @('--binary-compare', $ea.FullName, $eb.FullName) -TimeoutMs 1800000 -TrackMemory
                    $memOk = ($r.PeakWsMiB -le $LargeMaxPeakWsMiB)
                    if ($r.ExitCode -eq 1 -and $memOk) {
                        $largePassed++
                    } else {
                        $detail = if (-not $memOk) { "PeakWsMiB=$($r.PeakWsMiB) exceeded ceiling $LargeMaxPeakWsMiB MiB" } else { "expected exit=1, got $($r.ExitCode); $($r.Stderr.Trim())" }
                        $failures.Add([pscustomobject]@{ Group = '12_large_stress/extreme_binary_cross'; Case = "$($ea.Name) vs $($eb.Name)"; ExitCode = $r.ExitCode; Detail = $detail })
                    }
                    $results.Add([pscustomobject]@{
                        Group       = '12_large_stress/extreme_binary_cross'
                        Mode        = 'binary-compare'
                        Case        = "$($ea.Name) vs $($eb.Name)"
                        SizeMiB     = [Math]::Round(($ea.Length + $eb.Length) / 1MB, 2)
                        ExitCode    = $r.ExitCode
                        ElapsedMs   = $r.ElapsedMs
                        PeakWsMiB   = $r.PeakWsMiB
                        PeakPrivMiB = $r.PeakPrivMiB
                    })
                }
                foreach ($etf in $extTextFiles) {
                    $largeTotal++
                    $r = Invoke-CompareCli -CliArgs @('--text-compare', $etf.FullName, $etf.FullName) -TimeoutMs 1800000 -TrackMemory
                    $memOk = ($r.PeakWsMiB -le $LargeMaxPeakWsMiB)
                    if ($r.ExitCode -eq 0 -and $memOk) {
                        $largePassed++
                    } else {
                        $detail = if (-not $memOk) { "PeakWsMiB=$($r.PeakWsMiB) exceeded ceiling $LargeMaxPeakWsMiB MiB" } else { $r.Stderr.Trim() }
                        $failures.Add([pscustomobject]@{ Group = '12_large_stress/extreme_text_100gb'; Case = $etf.Name; ExitCode = $r.ExitCode; Detail = $detail })
                    }
                    $results.Add([pscustomobject]@{
                        Group       = '12_large_stress/extreme_text_100gb'
                        Mode        = 'text-compare'
                        Case        = $etf.Name
                        SizeMiB     = [Math]::Round($etf.Length / 1MB, 2)
                        ExitCode    = $r.ExitCode
                        ElapsedMs   = $r.ElapsedMs
                        PeakWsMiB   = $r.PeakWsMiB
                        PeakPrivMiB = $r.PeakPrivMiB
                    })
                }
            }
        }
    }

    $modeLabel = @($(if ($Quick) { 'Quick' }), $(if ($Full) { 'Full' }), $(if ($Large) { 'Large' })) | Where-Object { $_ } | Join-String -Separator '+'
    $summary = [ordered]@{
        mode                    = $modeLabel
        compareExe              = $CompareExe
        cleanPath               = $CleanPath.IsPresent
        workerCount             = $WorkerCount
        largeWorkers            = $LargeWorkers
        cliVersion              = $verRes.Stdout.Trim()
        malformedPassed         = $malPassed
        malformedTotal          = $malTotal
        parserFallbackTriggered = $parserFallbackTriggered
        parserErrorTriggered    = $parserErrorTriggered
        html5Exercised          = $html5Exercised
        pairsPassed             = $pairPassed
        pairsTotal              = $pairTotal
        largePassed             = $largePassed
        largeTotal              = $largeTotal
        largeMaxPeakWsMiB       = $LargeMaxPeakWsMiB
        failuresCount           = $failures.Count
        elapsedMs               = $totalSw.ElapsedMilliseconds
        failures                = $failures
        details                 = $results
    }

    if (-not [string]::IsNullOrWhiteSpace($ReportJson)) {
        $parentDir = Split-Path $ReportJson -Parent
        if ($parentDir) { New-Item -ItemType Directory -Path $parentDir -Force | Out-Null }
        $summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $ReportJson -Encoding utf8
    }

    if ($Compact -and [string]::IsNullOrWhiteSpace($ReportJson)) {
        $compactLogDir = Join-Path $repoRoot '_build\logs'
        New-Item -ItemType Directory -Path $compactLogDir -Force | Out-Null
        $summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $compactLogDir 'test_real_samples.json') -Encoding utf8
    }

    Write-Output ("RESULT=REAL_SAMPLES_{0}; mode={1}; workers={2}; largeWorkers={3}; malformed={4}/{5} (fallback={6},err={7},html5={8}); workflowPairs={9}/{10}; large={11}/{12}; failures={13}; elapsedMs={14}" -f
        $(if ($failures.Count -eq 0) { 'PASS' } else { 'FAIL' }),
        $modeLabel, $WorkerCount, $LargeWorkers, $malPassed, $malTotal, $parserFallbackTriggered, $parserErrorTriggered, $html5Exercised,
        $pairPassed, $pairTotal, $largePassed, $largeTotal, $failures.Count, $totalSw.ElapsedMilliseconds)

    if ($failures.Count -gt 0) {
        $limit = if ($Compact) { 20 } else { $failures.Count }
        foreach ($fail in ($failures | Select-Object -First $limit)) {
            Write-Error "FAIL [$($fail.Group)] $($fail.Case) exit=$($fail.ExitCode) $($fail.Detail)"
        }
        exit 1
    }
    exit 0
} finally {
    if (Test-Path -LiteralPath $tempWorkDir) {
        foreach ($junc in @('win_fs_edge_left\junc_link', 'win_fs_edge_right\junc_link')) {
            $jp = Join-Path $tempWorkDir $junc
            if (Test-Path -LiteralPath $jp) { cmd /c "rmdir `"$jp`"" 2>&1 | Out-Null }
        }
        $roFile = Join-Path $tempWorkDir 'win_fs_edge_left\real_target\ro_hidden.pptx'
        if (Test-Path -LiteralPath $roFile) {
            try { [System.IO.File]::SetAttributes($roFile, [System.IO.FileAttributes]::Normal) } catch { }
        }
        Remove-Item -LiteralPath ("\\?\" + $tempWorkDir) -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $tempWorkDir) {
            Remove-Item -LiteralPath $tempWorkDir -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}
