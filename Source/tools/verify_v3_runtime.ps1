#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Cli', 'Gui', 'UiTest', 'WidgetTest')]
    [string]$Mode,

    [string]$RuntimeDir,
    [string]$TestExecutable,
    [string]$ExpectedSummary,
    [string[]]$TestArguments = @(),
    [switch]$ExpectedSummaryIsRegex,
    [string]$QtBin = 'C:\Qt\6.8.3\msvc2022_64\bin',

    [Parameter(Mandatory = $true)]
    [ValidateSet('1', '1.5', '2')]
    [string]$ScaleFactor,

    [string]$ExpectedVersion = 'V3.79',
    [string]$ExpectedBuild = '20260816_125839'
)

$ErrorActionPreference = 'Stop'

function New-ProcessStartInfo {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Executable,
        [Parameter(Mandatory = $true)]
        [string]$WorkingDirectory,
        [string[]]$Arguments = @(),
        [string]$DependencyPath,
        [switch]$Redirect
    )

    $info = [System.Diagnostics.ProcessStartInfo]::new()
    $info.FileName = $Executable
    $info.WorkingDirectory = $WorkingDirectory
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $Redirect.IsPresent
    $info.RedirectStandardOutput = $Redirect.IsPresent
    $info.RedirectStandardError = $Redirect.IsPresent
    foreach ($argument in $Arguments) {
        [void]$info.ArgumentList.Add($argument)
    }

    $cleanPath = @(
        (Join-Path $env:SystemRoot 'System32'),
        $env:SystemRoot,
        (Join-Path $env:SystemRoot 'System32\Wbem')
    ) -join ';'
    if (-not [string]::IsNullOrWhiteSpace($DependencyPath)) {
        $cleanPath = $DependencyPath + ';' + $cleanPath
    }
    $info.Environment['PATH'] = $cleanPath
    $info.Environment['QT_QPA_PLATFORM'] = 'windows'
    $info.Environment['QT_SCALE_FACTOR'] = $ScaleFactor
    return $info
}

function Invoke-RedirectedProcess {
    param(
        [Parameter(Mandatory = $true)]
        [System.Diagnostics.ProcessStartInfo]$StartInfo,
        [int]$TimeoutMilliseconds = 120000
    )

    $process = [System.Diagnostics.Process]::new()
    $process.StartInfo = $StartInfo
    if (-not $process.Start()) {
        throw "无法启动进程：$($StartInfo.FileName)"
    }
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    if (-not $process.WaitForExit($TimeoutMilliseconds)) {
        $process.Kill($true)
        throw "进程在 $TimeoutMilliseconds 毫秒内未结束：$($StartInfo.FileName)"
    }
    $stdout = $stdoutTask.GetAwaiter().GetResult()
    $stderr = $stderrTask.GetAwaiter().GetResult()
    if ($process.ExitCode -ne 0) {
        throw "进程退出码为 $($process.ExitCode)：$($StartInfo.FileName)`n$stdout`n$stderr"
    }
    return [pscustomobject]@{
        Stdout = $stdout
        Stderr = $stderr
        ExitCode = $process.ExitCode
    }
}

switch ($Mode) {
    'Cli' {
        if ([string]::IsNullOrWhiteSpace($RuntimeDir)) {
            throw 'Cli 模式必须提供 RuntimeDir。'
        }
        $resolvedRuntime = (Resolve-Path -LiteralPath $RuntimeDir).Path
        $executable = Join-Path $resolvedRuntime 'Compare.exe'
        if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
            throw "找不到 Compare.exe：$executable"
        }
        $info = New-ProcessStartInfo -Executable $executable -WorkingDirectory $resolvedRuntime -Arguments @('--cli-version') -Redirect
        $result = Invoke-RedirectedProcess -StartInfo $info -TimeoutMilliseconds 30000
        $expected = "$ExpectedVersion $ExpectedBuild"
        if ($result.Stdout.Trim() -ne $expected) {
            throw "CLI 版本不匹配，期望 '$expected'，实际 '$($result.Stdout.Trim())'。"
        }
        if (-not [string]::IsNullOrEmpty($result.Stderr)) {
            throw "CLI stderr 必须为空：$($result.Stderr)"
        }
        Write-Output "RESULT=CLI_READY; scale=$ScaleFactor; version=$expected; runtime=$resolvedRuntime; stderr=empty"
    }
    'Gui' {
        if ([string]::IsNullOrWhiteSpace($RuntimeDir)) {
            throw 'Gui 模式必须提供 RuntimeDir。'
        }
        $resolvedRuntime = (Resolve-Path -LiteralPath $RuntimeDir).Path
        $executable = Join-Path $resolvedRuntime 'Compare.exe'
        if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
            throw "找不到 Compare.exe：$executable"
        }
        $info = New-ProcessStartInfo -Executable $executable -WorkingDirectory $resolvedRuntime
        $process = [System.Diagnostics.Process]::new()
        $process.StartInfo = $info
        if (-not $process.Start()) {
            throw "无法启动 Compare：$executable"
        }
        $deadline = [DateTime]::UtcNow.AddSeconds(15)
        do {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
        } while ((-not $process.HasExited) -and ($process.MainWindowHandle -eq 0) -and ([DateTime]::UtcNow -lt $deadline))

        if ($process.HasExited) {
            throw "Compare 在形成可见窗口前退出，退出码 $($process.ExitCode)。"
        }
        if ($process.MainWindowHandle -eq 0) {
            $process.Kill($true)
            throw 'Compare 在 15 秒内没有形成 Win32 主窗口句柄。'
        }
        if (-not $process.Responding) {
            $process.Kill($true)
            throw 'Compare 主窗口没有响应。'
        }
        $windowHandle = ('0x{0:X}' -f $process.MainWindowHandle.ToInt64())
        $windowTitle = $process.MainWindowTitle
        [void]$process.CloseMainWindow()
        if (-not $process.WaitForExit(10000)) {
            $process.Kill($true)
            throw 'Compare 未在关闭主窗口后 10 秒内退出。'
        }
        if ($process.ExitCode -ne 0) {
            throw "Compare 关闭后的退出码为 $($process.ExitCode)。"
        }
        Write-Output "RESULT=GUI_READY; scale=$ScaleFactor; hwnd=$windowHandle; title=$windowTitle; runtime=$resolvedRuntime"
    }
    'WidgetTest' {
        if ([string]::IsNullOrWhiteSpace($TestExecutable)) {
            throw 'WidgetTest 模式必须提供 TestExecutable。'
        }
        if ($ExpectedSummaryIsRegex.IsPresent -and [string]::IsNullOrWhiteSpace($ExpectedSummary)) {
            throw '使用正则摘要时必须提供 ExpectedSummary。'
        }
        $resolvedTest = (Resolve-Path -LiteralPath $TestExecutable).Path
        $resolvedQtBin = (Resolve-Path -LiteralPath $QtBin).Path
        $info = New-ProcessStartInfo -Executable $resolvedTest -WorkingDirectory (Split-Path $resolvedTest -Parent) -Arguments $TestArguments -DependencyPath $resolvedQtBin -Redirect
        $result = Invoke-RedirectedProcess -StartInfo $info -TimeoutMilliseconds 300000
        $actualSummary = $result.Stdout.Trim()
        if (-not [string]::IsNullOrWhiteSpace($ExpectedSummary)) {
            $summaryMatches = if ($ExpectedSummaryIsRegex.IsPresent) {
                $actualSummary -match $ExpectedSummary
            } else {
                $actualSummary -eq $ExpectedSummary
            }
            if (-not $summaryMatches) {
                throw "界面测试成功摘要不匹配，期望 '$ExpectedSummary'，实际 '$actualSummary'。"
            }
        }
        if (-not [string]::IsNullOrEmpty($result.Stderr)) {
            throw "界面测试 stderr 必须为空：$($result.Stderr)"
        }
        $summaryStatus = if ([string]::IsNullOrWhiteSpace($ExpectedSummary)) { 'exitCode=0' } else { $ExpectedSummary }
        Write-Output "RESULT=WIDGET_TEST_READY; scale=$ScaleFactor; platform=windows; summary=$summaryStatus; stderr=empty; executable=$resolvedTest"
    }
    'UiTest' {
        if ([string]::IsNullOrWhiteSpace($TestExecutable)) {
            throw 'UiTest 模式必须提供 TestExecutable。'
        }
        $resolvedTest = (Resolve-Path -LiteralPath $TestExecutable).Path
        $resolvedQtBin = (Resolve-Path -LiteralPath $QtBin).Path
        $testLog = Join-Path ([System.IO.Path]::GetTempPath()) ("compare-ui-test-" + [guid]::NewGuid().ToString('N') + '.txt')
        $defaultArguments = @(
            'multiTabSessionsSwitchCloseReorderAndRestore',
            'queuedRecompareStaysWithOriginalSession',
            'closingSessionDiscardsQueuedRecompare',
            'textInlineEditsMarkSessionDirtyAndSave',
            'binaryTabsIsolateSharedViewState',
            'binarySessionTransitionsAndWindowCloseAreGuarded',
            'binaryEditsDynamicallyRecompareWithoutSaving',
            'binaryDynamicRecompareLimitUsesChineseBoundary',
            'filesDroppedOnRightTablePathRegionStayOnRight',
            'sessionCountLimitUsesChineseWarning',
            'dirtyWorkspaceReplacementRequiresConfirmation',
            'allWorkflowSessionsSearchRenameDeleteAndLock'
        )
        $testCases = if ($TestArguments.Count -gt 0) { $TestArguments } else { $defaultArguments }
        $arguments = [System.Collections.Generic.List[string]]::new()
        foreach ($testCase in $testCases) {
            [void]$arguments.Add([string]$testCase)
        }
        [void]$arguments.Add('-o')
        [void]$arguments.Add("$testLog,txt")
        [void]$arguments.Add('-v1')
        $info = New-ProcessStartInfo -Executable $resolvedTest -WorkingDirectory (Split-Path $resolvedTest -Parent) -Arguments $arguments -DependencyPath $resolvedQtBin -Redirect
        try {
            $result = Invoke-RedirectedProcess -StartInfo $info -TimeoutMilliseconds 300000
            if (-not (Test-Path -LiteralPath $testLog -PathType Leaf)) {
                throw "QtTest 没有生成日志文件：$testLog"
            }
            $testOutput = [System.IO.File]::ReadAllText($testLog)
            if ($testOutput -notmatch 'Totals:\s+\d+ passed, 0 failed') {
                throw "QtTest 没有形成全通过摘要：`n$testOutput"
            }
            if (-not [string]::IsNullOrEmpty($result.Stdout)) {
                throw "QtTest stdout 应为空：$($result.Stdout)"
            }
            if (-not [string]::IsNullOrEmpty($result.Stderr)) {
                throw "QtTest stderr 必须为空：$($result.Stderr)"
            }
            Write-Output $testOutput.TrimEnd()
        } catch {
            $testOutput = if (Test-Path -LiteralPath $testLog -PathType Leaf) {
                [System.IO.File]::ReadAllText($testLog)
            } else {
                'QtTest 未生成诊断日志。'
            }
            $failureLog = Join-Path (Split-Path $resolvedTest -Parent) ("v3_runtime_failure_$ScaleFactor.log")
            [System.IO.File]::WriteAllText($failureLog, $testOutput)
            throw "$($_.Exception.Message)`nQtTest 诊断日志：`n$testOutput"
        } finally {
            if (Test-Path -LiteralPath $testLog) {
                Remove-Item -LiteralPath $testLog -Force
            }
        }
        Write-Output "RESULT=UI_TEST_READY; scale=$ScaleFactor; platform=windows; stderr=empty; executable=$resolvedTest"
    }
}
