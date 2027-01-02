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
    [string]$QtBin = '',

    [Parameter(Mandatory = $true)]
    [ValidateSet('1', '1.5', '2')]
    [string]$ScaleFactor,

    [ValidateSet('windows', 'offscreen')]
    [string]$Platform = 'windows',

    [string]$ExpectedVersion,
    [string]$ExpectedBuild
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

function Resolve-QtBinDirectory {
    param([string]$Requested)

    $resolved = Resolve-BfcQtBin -Requested $Requested
    if ($resolved) { return $resolved }

    $candidates = [System.Collections.Generic.List[string]]::new()
    if (-not [string]::IsNullOrWhiteSpace($Requested)) {
        [void]$candidates.Add($Requested)
    }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_QT_BIN)) {
        [void]$candidates.Add($env:BFC_QT_BIN)
    }
    if (-not [string]::IsNullOrWhiteSpace($env:Qt6_DIR)) {
        $qtRoot = $env:Qt6_DIR
        if (Test-Path -LiteralPath (Join-Path $qtRoot 'bin\Qt6Core.dll') -PathType Leaf) {
            [void]$candidates.Add((Join-Path $qtRoot 'bin'))
        } elseif (Test-Path -LiteralPath (Join-Path $qtRoot '..\..\..\bin\Qt6Core.dll') -PathType Leaf) {
            [void]$candidates.Add((Resolve-Path -LiteralPath (Join-Path $qtRoot '..\..\..\bin')).Path)
        }
    }
    foreach ($tool in @('qtpaths6.exe', 'qmake6.exe', 'windeployqt6.exe')) {
        $cmd = Get-Command $tool -ErrorAction SilentlyContinue
        if ($cmd -and -not [string]::IsNullOrWhiteSpace($cmd.Source)) {
            [void]$candidates.Add((Split-Path $cmd.Source -Parent))
        }
    }
    foreach ($entry in ($env:PATH -split ';')) {
        if (-not [string]::IsNullOrWhiteSpace($entry) -and
            (Test-Path -LiteralPath (Join-Path $entry 'Qt6Core.dll') -PathType Leaf)) {
            [void]$candidates.Add($entry)
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($TestExecutable) -and
        (Test-Path -LiteralPath $TestExecutable -PathType Leaf)) {
        $probeDir = Split-Path (Resolve-Path -LiteralPath $TestExecutable).Path -Parent
        for ($depth = 0; $depth -lt 4 -and -not [string]::IsNullOrWhiteSpace($probeDir); $depth++) {
            $cachePath = Join-Path $probeDir 'CMakeCache.txt'
            if (Test-Path -LiteralPath $cachePath -PathType Leaf) {
                $prefixLine = Select-String -LiteralPath $cachePath -Pattern '^QT6_INSTALL_PREFIX:[^=]*=(.+)$' | Select-Object -First 1
                if ($prefixLine) {
                    [void]$candidates.Add((Join-Path $prefixLine.Matches[0].Groups[1].Value.Trim() 'bin'))
                }
                $qtDirLine = Select-String -LiteralPath $cachePath -Pattern '^Qt6_DIR:[^=]*=(.+)$' | Select-Object -First 1
                if ($qtDirLine) {
                    $qtDirVal = $qtDirLine.Matches[0].Groups[1].Value.Trim()
                    $binFromDir = Join-Path $qtDirVal '..\..\..\bin'
                    if (Test-Path -LiteralPath $binFromDir -PathType Container) {
                        [void]$candidates.Add((Resolve-Path -LiteralPath $binFromDir).Path)
                    }
                }
                break
            }
            $probeDir = Split-Path $probeDir -Parent
        }
    }
    foreach ($candidate in $candidates) {
        if (-not [string]::IsNullOrWhiteSpace($candidate) -and
            (Test-Path -LiteralPath (Join-Path $candidate 'Qt6Core.dll') -PathType Leaf)) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }
    throw '未找到 Qt6 bin 目录（请通过 -QtBin、BFC_QT_BIN、Qt6_DIR 或 PATH 提供）。'
}

if ([string]::IsNullOrWhiteSpace($ExpectedVersion) -or
    [string]::IsNullOrWhiteSpace($ExpectedBuild)) {
    $versionPath = Join-Path $PSScriptRoot '..\VERSION.txt'
    if (-not (Test-Path -LiteralPath $versionPath -PathType Leaf)) {
        throw "找不到当前版本文件：$versionPath"
    }
    $versionValues = @{}
    foreach ($line in Get-Content -LiteralPath $versionPath) {
        if ($line -match '^([^:]+):\s*(.+)$') {
            $versionValues[$matches[1].Trim()] = $matches[2].Trim()
        }
    }
    if ([string]::IsNullOrWhiteSpace($ExpectedVersion)) {
        $ExpectedVersion = $versionValues['Software-Version']
    }
    if ([string]::IsNullOrWhiteSpace($ExpectedBuild)) {
        $ExpectedBuild = $versionValues['Build']
    }
}
if ([string]::IsNullOrWhiteSpace($ExpectedVersion) -or
    [string]::IsNullOrWhiteSpace($ExpectedBuild)) {
    throw "当前版本文件缺少 Software-Version 或 Build。"
}

# Read the physical working area and the DPI of a hidden handle on that same screen.
# This only changes the verifier process, never the Windows display settings.
if ($Platform -eq 'offscreen') {
    $workArea = [pscustomobject]@{ Width = 1920; Height = 1080 }
    $nativeDpi = 96
    $qtScale = $ScaleFactor
    Write-Output "DISPLAY platform=offscreen; requestedDpr=$ScaleFactor; qtFactor=$qtScale"
} else {
    Add-Type -AssemblyName System.Windows.Forms
    if (-not [System.Windows.Forms.Application]::SetHighDpiMode([System.Windows.Forms.HighDpiMode]::PerMonitorV2) -and
        [System.Windows.Forms.Application]::HighDpiMode -ne [System.Windows.Forms.HighDpiMode]::PerMonitorV2) {
        throw '当前验证进程不能按显示器读取真实 DPI，请从新的 pwsh 进程运行。'
    }
    $screen = [System.Windows.Forms.Screen]::PrimaryScreen
    if (-not $screen) { throw '无法读取 Windows 主屏，不能验证实窗比例。' }
    $workArea = $screen.WorkingArea
    $probe = [System.Windows.Forms.Form]::new()
    try {
        $probe.StartPosition = 'Manual'
        $probe.Location = $workArea.Location
        $null = $probe.Handle
        $nativeDpi = $probe.DeviceDpi
    } finally {
        $probe.Dispose()
    }
    $qtScale = ([double]$ScaleFactor * 96 / $nativeDpi).ToString('R', [cultureinfo]::InvariantCulture)
    Write-Output "DISPLAY requestedDpr=$ScaleFactor; nativeDpi=$nativeDpi; qtFactor=$qtScale; physicalWork=$($workArea.Width)x$($workArea.Height)"
}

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
    $info.Environment['QT_QPA_PLATFORM'] = $Platform
    $info.Environment['QT_SCALE_FACTOR'] = $qtScale
    if ($Platform -eq 'offscreen') {
        $info.Environment['QT_QUICK_BACKEND'] = 'software'
    }
    $info.Environment['BFC_EXPECTED_DEVICE_PIXEL_RATIO'] = $ScaleFactor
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

function Test-HostUiBudget {
    param(
        [Parameter(Mandatory = $true)]
        [ValidateSet('UiTest', 'WidgetTest')]
        [string]$TestKind
    )

    if ($Platform -eq 'offscreen') {
        return $true
    }

    $scale = [double]$ScaleFactor
    $requested = if ($TestKind -eq 'UiTest') {
        [System.Drawing.Size]::new(1200, 760)
    } else {
        [System.Drawing.Size]::new(1200, 720)
    }
    $availableWidth = [Math]::Floor($workArea.Width / $scale)
    $availableHeight = [Math]::Floor($workArea.Height / $scale)
    if ($requested.Width -gt $availableWidth -or $requested.Height -gt $availableHeight) {
        $format = 'RESULT={0}_SKIPPED_HOST_LIMIT; scale={1}; workArea={2}x{3}; ' +
            'requestedMax={4}x{5}; availableLogical={6}x{7}; ' +
            'reason=宿主主屏工作区不足，未启动超出范围的实窗测试。'
        $script:HostUiBudgetSkipMessage = $format -f
            $TestKind.ToUpperInvariant(), $ScaleFactor, $workArea.Width, $workArea.Height,
            $requested.Width, $requested.Height, $availableWidth, $availableHeight
        return $false
    }
    return $true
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
        $compareCom = Join-Path $resolvedRuntime 'Compare.com'
        if (-not (Test-Path -LiteralPath $compareCom -PathType Leaf)) {
            throw "找不到 Compare.com：$compareCom"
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
        $comInfo = New-ProcessStartInfo -Executable $compareCom -WorkingDirectory $resolvedRuntime -Arguments @('--version') -Redirect
        $comResult = Invoke-RedirectedProcess -StartInfo $comInfo -TimeoutMilliseconds 30000
        if ($comResult.Stdout.Trim() -ne $expected) {
            throw "Compare.com --version 不匹配，期望 '$expected'，实际 '$($comResult.Stdout.Trim())'。"
        }
        if (-not [string]::IsNullOrEmpty($comResult.Stderr)) {
            throw "Compare.com stderr 必须为空：$($comResult.Stderr)"
        }
        Write-Output "RESULT=CLI_READY; scale=$ScaleFactor; version=$expected; runtime=$resolvedRuntime; compareCom=OK; stderr=empty"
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
        $tempPortableRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_verify_gui_" + [System.Guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $tempPortableRoot -Force | Out-Null
        $info = New-ProcessStartInfo -Executable $executable -WorkingDirectory $resolvedRuntime
        $info.Environment['COMPARE_CONFIG_FILE'] = (Join-Path $tempPortableRoot 'Compare.ini')
        $process = [System.Diagnostics.Process]::new()
        $process.StartInfo = $info
        try {
        if (-not $process.Start()) {
            throw "无法启动 Compare：$executable"
        }
        if (-not ('CompareRuntimeWindowHelper' -as [type])) {
            Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class CompareRuntimeWindowHelper {
    private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetWindowText(IntPtr hWnd, StringBuilder lpString, int nMaxCount);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] private static extern IntPtr GetWindow(IntPtr hWnd, uint uCmd);
    [DllImport("user32.dll")] private static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

    public static IntPtr FindTitledWindow(uint pid, out string title) {
        const uint GW_OWNER = 4;
        IntPtr found = IntPtr.Zero;
        string foundTitle = string.Empty;
        EnumWindows((h, l) => {
            uint wp;
            GetWindowThreadProcessId(h, out wp);
            if (wp == pid && IsWindowVisible(h) && GetWindow(h, GW_OWNER) == IntPtr.Zero) {
                var sb = new StringBuilder(256);
                if (GetWindowText(h, sb, sb.Capacity) > 0) {
                    string text = sb.ToString();
                    if (text.Contains("Compare")) {
                        found = h;
                        foundTitle = text;
                        return false;
                    }
                }
            }
            return true;
        }, IntPtr.Zero);
        title = foundTitle;
        return found;
    }

    public static bool RequestClose(IntPtr hWnd) {
        const uint WM_CLOSE = 0x0010;
        return PostMessage(hWnd, WM_CLOSE, IntPtr.Zero, IntPtr.Zero);
    }
}
"@
        }
        $deadline = [DateTime]::UtcNow.AddSeconds(15)
        $targetHwnd = [IntPtr]::Zero
        $windowTitle = ''
        do {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
            $targetHwnd = [CompareRuntimeWindowHelper]::FindTitledWindow([uint32]$process.Id, [ref]$windowTitle)
        } while ((-not $process.HasExited) -and ($targetHwnd -eq [IntPtr]::Zero) -and ([DateTime]::UtcNow -lt $deadline))

        if ($process.HasExited) {
            throw "Compare 在形成可见窗口前退出，退出码 $($process.ExitCode)。"
        }
        if ($targetHwnd -eq [IntPtr]::Zero) {
            $process.Kill($true)
            throw 'Compare 在 15 秒内没有形成带标题的 Win32 主窗口句柄。'
        }
        if (-not $process.Responding) {
            $process.Kill($true)
            throw 'Compare 主窗口没有响应。'
        }
        $windowHandle = ('0x{0:X}' -f $targetHwnd.ToInt64())
        [void][CompareRuntimeWindowHelper]::RequestClose($targetHwnd)
        if (-not $process.WaitForExit(10000)) {
            $process.Kill($true)
            throw 'Compare 未在关闭主窗口后 10 秒内退出。'
        }
        if ($process.ExitCode -ne 0) {
            throw "Compare 关闭后的退出码为 $($process.ExitCode)。"
        }
        Write-Output "RESULT=GUI_READY; scale=$ScaleFactor; hwnd=$windowHandle; title=$windowTitle; runtime=$resolvedRuntime"
        } finally {
            Remove-Item -LiteralPath $tempPortableRoot -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
    'WidgetTest' {
        if ([string]::IsNullOrWhiteSpace($TestExecutable)) {
            throw 'WidgetTest 模式必须提供 TestExecutable。'
        }
        if (-not (Test-HostUiBudget -TestKind 'WidgetTest')) {
            Write-Output $script:HostUiBudgetSkipMessage
            return
        }
        if ($ExpectedSummaryIsRegex.IsPresent -and [string]::IsNullOrWhiteSpace($ExpectedSummary)) {
            throw '使用正则摘要时必须提供 ExpectedSummary。'
        }
        $resolvedTest = (Resolve-Path -LiteralPath $TestExecutable).Path
        $resolvedQtBin = Resolve-QtBinDirectory -Requested $QtBin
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
        if (-not (Test-HostUiBudget -TestKind 'UiTest')) {
            Write-Output $script:HostUiBudgetSkipMessage
            return
        }
        $resolvedTest = (Resolve-Path -LiteralPath $TestExecutable).Path
        $resolvedQtBin = Resolve-QtBinDirectory -Requested $QtBin
        $testLog = Join-Path ([System.IO.Path]::GetTempPath()) ("compare-ui-test-" + [guid]::NewGuid().ToString('N') + '.txt')
        $defaultArguments = @(
            'startupRestore',
            'tabRestore',
            'workspaceRoundTrip',
            'startupPage',
            'queuedSession',
            'closeQueuedFolder',
            'inlineSave',
            'shellActions',
            'binaryTabs',
            'binaryClose',
            'binaryEdit',
            'binaryLimit',
            'binaryEnd',
            'binaryStop',
            'hexSaveGuard',
            'mergeDirtyGuard',
            'folderDropEvents',
            'folderListDrop',
            'folderShell',
            'folderLifecycle',
            'dropRejects',
            'dropConfirm',
            'dropStatus',
            'textDropEvents',
            'textDropSides',
            'originDefaults',
            'runningDrop',
            'switchCancel',
            'closeCancelsText',
            'closeInactive',
            'queuedRecompare',
            'closeQueued',
            'recompareState',
            'cancelTask',
            'sessionIsolation',
            'textTaskHistory',
            'textReadErrors',
            'textViewport',
            'tableRightDrop',
            'sessionLimit',
            'dirtyReplace',
            'sessionCrudLock',
            'preferencesBusAndShortcuts'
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
            if ($testOutput -notmatch 'Totals:\s+\d+ passed, 0 failed, 0 skipped, 0 blacklisted') {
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
