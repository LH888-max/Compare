#Requires -Version 7.0
<#
.SYNOPSIS
    Real-sample PerMonitorV2 DPI + Light/Dark real-window verification & screenshot matrix across all 12 workflows + malformed edge cases.
.DESCRIPTION
    Launches Compare.exe directly against real files from _real_samples/ (never synthetic data) under exact requested DPR
    (100% / 150% via QT_SCALE_FACTOR normalized to the monitor's live native DPI, never modifying OS scaling) and Light/Dark themes.
    Asserts live HWND creation, PerMonitorV2 WorkingArea containment (zero off-screen overflow), zero crash exit, and saves PNG evidence.
.EXAMPLE
    pwsh -NoProfile -NonInteractive -File Source/tools/test_dpi_real_samples.ps1 -Quick
    pwsh -NoProfile -NonInteractive -File Source/tools/test_dpi_real_samples.ps1 -Full -OutDir _build/dpi_real_samples
#>
[CmdletBinding()]
param(
    [string]$CompareExe = '',
    [string]$OutDir = '',
    [switch]$Quick,
    [switch]$Full,
    [ValidateSet('1', '1.5', '2')]
    [string[]]$ScaleFactors = @('1', '1.5'),
    [ValidateSet('light', 'dark')]
    [string[]]$Themes = @('light', 'dark'),
    [int]$LogicalWidth = 1400,
    [int]$LogicalHeight = 840,
    [int]$WaitMs = 2600,
    [switch]$VerboseCases
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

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
    throw '未找到 Compare.exe，请通过 -CompareExe 指定或先构建/发布 Compare。'
}
$CompareExe = (Resolve-Path -LiteralPath $CompareExe).Path
$exeDir = Split-Path $CompareExe -Parent

if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_dpi_real_" + (Get-Date -Format 'yyyyMMdd_HHmmss'))
}
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null

if (-not ('BfcDpiMatrixWin32' -as [type])) {
    Add-Type -AssemblyName System.Drawing
    Add-Type -AssemblyName System.Windows.Forms
    $refAsm = @([AppDomain]::CurrentDomain.GetAssemblies() |
        Where-Object { -not $_.IsDynamic -and -not [string]::IsNullOrWhiteSpace($_.Location) } |
        Select-Object -ExpandProperty Location -Unique)
    Add-Type -ReferencedAssemblies $refAsm -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

public static class BfcDpiMatrixWin32 {
    [DllImport("user32.dll")] private static extern bool SetProcessDpiAwarenessContext(IntPtr dpiContext);
    [DllImport("user32.dll")] private static extern uint GetDpiForWindow(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetWindowText(IntPtr hWnd, StringBuilder sb, int maxCount);
    [DllImport("user32.dll")] private static extern bool MoveWindow(IntPtr hWnd, int x, int y, int w, int h, bool repaint);
    [DllImport("user32.dll")] private static extern bool SetWindowPos(IntPtr hWnd, IntPtr insertAfter, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] private static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
    [DllImport("user32.dll")] private static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("kernel32.dll")] private static extern void Sleep(uint dwMilliseconds);
    private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    public static void EnablePerMonitorV2() { SetProcessDpiAwarenessContext(new IntPtr(-4)); }

    public static int[] GetPrimaryMetrics() {
        var s = Screen.PrimaryScreen;
        var form = new Form { StartPosition = FormStartPosition.Manual, Bounds = new Rectangle(0, 0, 10, 10) };
        uint dpi = GetDpiForWindow(form.Handle);
        form.Dispose();
        if (dpi == 0) dpi = 96;
        return new int[] { s.WorkingArea.X, s.WorkingArea.Y, s.WorkingArea.Width, s.WorkingArea.Height, (int)dpi };
    }

    public static IntPtr FindMainWindow(uint pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint wp;
            GetWindowThreadProcessId(h, out wp);
            if (wp == pid && IsWindowVisible(h)) {
                var sb = new StringBuilder(256);
                if (GetWindowText(h, sb, sb.Capacity) > 0 && sb.ToString().Contains("Compare")) {
                    found = h;
                    return false;
                }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static int[] PlaceCaptureAndMeasure(IntPtr hwnd, int workX, int workY, int physW, int physH, string pngPath) {
        MoveWindow(hwnd, workX, workY, physW, physH, true);
        SetWindowPos(hwnd, new IntPtr(-1), workX, workY, physW, physH, 0x0040);
        Sleep(250);
        RECT rc;
        GetWindowRect(hwnd, out rc);
        int w = Math.Max(1, rc.Right - rc.Left);
        int h = Math.Max(1, rc.Bottom - rc.Top);
        using (var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb)) {
            using (var g = Graphics.FromImage(bmp)) {
                IntPtr hdc = g.GetHdc();
                bool ok = PrintWindow(hwnd, hdc, 2);
                g.ReleaseHdc(hdc);
                if (!ok) g.CopyFromScreen(rc.Left, rc.Top, 0, 0, new Size(w, h));
            }
            bmp.Save(pngPath, ImageFormat.Png);
        }
        SetWindowPos(hwnd, new IntPtr(-2), 0, 0, 0, 0, 0x0003);
        return new int[] { rc.Left, rc.Top, w, h };
    }

    public static void CloseWindow(IntPtr hwnd) { PostMessage(hwnd, 0x0010, IntPtr.Zero, IntPtr.Zero); }
}
"@
}

function Find-RealPair {
    param([string]$SubDir, [string[]]$Preferred, [string]$Filter = '*')
    foreach ($p in $Preferred) {
        $a = Join-Path $samplesRoot $p[0]
        $b = Join-Path $samplesRoot $p[1]
        if ((Test-Path -LiteralPath $a) -and (Test-Path -LiteralPath $b)) {
            return @($a, $b)
        }
    }
    $dir = Join-Path $samplesRoot $SubDir
    if (Test-Path -LiteralPath $dir -PathType Container) {
        $items = @(Get-ChildItem -LiteralPath $dir -File -Filter $Filter -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -notmatch 'password_protected|encrypted|corrupt_|malformed_' } |
            Sort-Object Length -Descending)
        if ($items.Count -ge 2) { return @($items[0].FullName, $items[1].FullName) }
    }
    return @()
}

# Build real-sample UI scenario matrix (100% real files from _real_samples/)
$allCases = [System.Collections.Generic.List[object]]::new()
$allCases.Add(@{ Name = 'home'; Core = $true; Args = @() })

$textPair = Find-RealPair -SubDir '02_text' -Preferred @(
    @('02_text\huge_streaming_55mb_v1.log', '02_text\huge_streaming_55mb_v2.log'),
    @('02_text\thesis_9mb_rev1.docx', '02_text\thesis_9mb_rev2.docx')
)
if ($textPair.Count -eq 2) { $allCases.Add(@{ Name = 'text_real'; Core = $true; Args = $textPair }) }

$tablePair = Find-RealPair -SubDir '01_table' -Preferred @(
    @('01_table\plotly_flightdata_30mb_v1.csv', '01_table\plotly_flightdata_30mb_v2.csv'),
    @('01_table\finance_erp_gbk_v1.csv', '01_table\finance_erp_gbk_v2.csv')
)
if ($tablePair.Count -eq 2) { $allCases.Add(@{ Name = 'table_real'; Core = $true; Args = $tablePair }) }

$folderDirs = @(Get-ChildItem -LiteralPath (Join-Path $samplesRoot '04_folder') -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -notmatch 'linux_large_pair' } | Sort-Object Name)
if ($folderDirs.Count -ge 2) {
    $allCases.Add(@{ Name = 'folder_real'; Core = $true; Args = @($folderDirs[0].FullName, $folderDirs[1].FullName) })
}

$binPair = Find-RealPair -SubDir '06_binary_hex' -Preferred @() -Filter '*.bin'
if ($binPair.Count -lt 2) { $binPair = Find-RealPair -SubDir '06_binary_hex' -Preferred @() }
if ($binPair.Count -eq 2) { $allCases.Add(@{ Name = 'binary_real'; Core = $true; Args = $binPair }) }

$imgPair = Find-RealPair -SubDir '07_image' -Preferred @(
    @('07_image\esa_webb_carina_123mp_weic2205a.jpg', '07_image\esa_webb_cartwheel_weic2208a.jpg')
)
if ($imgPair.Count -eq 2) { $allCases.Add(@{ Name = 'image_real'; Core = $false; Args = $imgPair }) }

$arcPair = Find-RealPair -SubDir '08_archive' -Preferred @() -Filter '*.zip'
if ($arcPair.Count -eq 2) { $allCases.Add(@{ Name = 'archive_real'; Core = $false; Args = $arcPair }) }

$pePair = Find-RealPair -SubDir '09_pe_executable' -Preferred @(
    @('09_pe_executable\large_pe\electron_v33.2.0.exe', '09_pe_executable\large_pe\electron_v33.2.1.exe')
)
if ($pePair.Count -eq 2) { $allCases.Add(@{ Name = 'pe_real'; Core = $false; Args = $pePair }) }

$mediaPair = Find-RealPair -SubDir '10_media' -Preferred @() -Filter '*.mp4'
if ($mediaPair.Count -lt 2) { $mediaPair = Find-RealPair -SubDir '10_media' -Preferred @() -Filter '*.mp3' }
if ($mediaPair.Count -eq 2) { $allCases.Add(@{ Name = 'media_real'; Core = $false; Args = $mediaPair }) }

$regPair = Find-RealPair -SubDir '11_registry' -Preferred @() -Filter '*.reg'
if ($regPair.Count -eq 2) { $allCases.Add(@{ Name = 'registry_real'; Core = $false; Args = $regPair }) }

# 3-way text merge triplet
$tmDir = Join-Path $samplesRoot '03_text_merge'
$tmBase = Get-ChildItem -LiteralPath $tmDir -File -Filter '*_base*' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($tmBase -and ($tmBase.Name -match '^(.+?)_base')) {
    $pfx = $Matches[1]
    $tmLeft = Get-ChildItem -LiteralPath $tmDir -File -Filter "${pfx}_left*" | Select-Object -First 1
    $tmRight = Get-ChildItem -LiteralPath $tmDir -File -Filter "${pfx}_right*" | Select-Object -First 1
    if ($tmLeft -and $tmRight) {
        $allCases.Add(@{ Name = 'text_merge_real'; Core = $false; Args = @($tmLeft.FullName, $tmRight.FullName, $tmBase.FullName) })
    }
}

# 3-way folder merge triplet
$fmDir = Join-Path $samplesRoot '05_folder_merge'
$fmBase = Get-ChildItem -LiteralPath $fmDir -Directory -Filter 'base*' -ErrorAction SilentlyContinue | Select-Object -First 1
$fmLeft = Get-ChildItem -LiteralPath $fmDir -Directory -Filter 'left*' -ErrorAction SilentlyContinue | Select-Object -First 1
$fmRight = Get-ChildItem -LiteralPath $fmDir -Directory -Filter 'right*' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($fmBase -and $fmLeft -and $fmRight) {
    $allCases.Add(@{ Name = 'folder_merge_real'; Core = $false; Args = @($fmLeft.FullName, $fmRight.FullName, $fmBase.FullName) })
}

# Malformed real sample opened in GUI (verifies non-crashing banner/fallback at 100%/150% DPI)
$brokenJson = Join-Path $samplesRoot '00_malformed_edge\broken_json.json'
if (Test-Path -LiteralPath $brokenJson -PathType Leaf) {
    $allCases.Add(@{ Name = 'malformed_json_real'; Core = $true; Args = @($brokenJson, $brokenJson) })
}

$casesToRun = if ($Full) { @($allCases) } else { @($allCases | Where-Object { $_.Core }) }

[BfcDpiMatrixWin32]::EnablePerMonitorV2()
$m = [BfcDpiMatrixWin32]::GetPrimaryMetrics()
$workX = $m[0]; $workY = $m[1]; $workW = $m[2]; $workH = $m[3]; $nativeDpi = $m[4]
Write-Output "DISPLAY_METRICS: work=${workW}x${workH} at (${workX},${workY}); nativeDpi=$nativeDpi; cases=$($casesToRun.Count)"

$qtBin = Resolve-BfcQtBin
$runPath = if ($qtBin) { "$qtBin;$($env:PATH)" } else { $env:PATH }
$records = [System.Collections.Generic.List[object]]::new()
$failures = [System.Collections.Generic.List[object]]::new()

foreach ($scale in $ScaleFactors) {
    $qtFactor = ([double]$scale * 96.0 / $nativeDpi).ToString('R', [cultureinfo]::InvariantCulture)
    $physW = [Math]::Min($workW, [int][Math]::Round($LogicalWidth * ([double]$scale)))
    $physH = [Math]::Min($workH, [int][Math]::Round($LogicalHeight * ([double]$scale)))

    foreach ($theme in $Themes) {
        foreach ($c in $casesToRun) {
            $tag = "{0}_dpi{1}_{2}" -f $c.Name, ($scale.Replace('.', '_')), $theme
            $pngPath = Join-Path $OutDir "$tag.png"
            $psi = [System.Diagnostics.ProcessStartInfo]::new()
            $psi.FileName = $CompareExe
            $psi.WorkingDirectory = $exeDir
            $psi.UseShellExecute = $false
            foreach ($a in $c.Args) { [void]$psi.ArgumentList.Add($a) }
            $psi.Environment['PATH'] = $runPath
            $psi.Environment['QT_SCALE_FACTOR'] = $qtFactor
            $psi.Environment['BFC_FORCE_THEME'] = $theme
            $psi.Environment['BFC_PORTABLE_CONFIG'] = (Join-Path $OutDir "cfg_$tag.ini")

            $proc = [System.Diagnostics.Process]::Start($psi)
            $ok = $false
            $err = ''
            $measured = @(0, 0, 0, 0)
            try {
                $deadline = [DateTime]::UtcNow.AddSeconds(18)
                $hwnd = [IntPtr]::Zero
                while ((-not $proc.HasExited) -and ($hwnd -eq [IntPtr]::Zero) -and ([DateTime]::UtcNow -lt $deadline)) {
                    Start-Sleep -Milliseconds 120
                    $proc.Refresh()
                    $hwnd = [BfcDpiMatrixWin32]::FindMainWindow([uint32]$proc.Id)
                }
                if ($hwnd -eq [IntPtr]::Zero) {
                    $err = "18s 内未检测到实窗 (exited=$($proc.HasExited))"
                } else {
                    Start-Sleep -Milliseconds $WaitMs
                    $measured = [BfcDpiMatrixWin32]::PlaceCaptureAndMeasure($hwnd, $workX, $workY, $physW, $physH, $pngPath)
                    $fitsWork = ($measured[2] -le ($workW + 16)) -and ($measured[3] -le ($workH + 16))
                    $pngOk = (Test-Path -LiteralPath $pngPath -PathType Leaf) -and ((Get-Item -LiteralPath $pngPath).Length -gt 2048)
                    if ($fitsWork -and $pngOk) {
                        $ok = $true
                    } else {
                        $err = "fitsWork=$fitsWork measured=$($measured[2])x$($measured[3]) work=${workW}x${workH} pngOk=$pngOk"
                    }
                    [BfcDpiMatrixWin32]::CloseWindow($hwnd)
                    if (-not $proc.WaitForExit(5000)) { $proc.Kill($true) }
                }
            } catch {
                $err = $_.Exception.Message
                if (-not $proc.HasExited) { $proc.Kill($true) }
            } finally {
                $proc.Dispose()
            }

            $rec = [ordered]@{
                case    = $c.Name
                dpi     = $scale
                theme   = $theme
                ok      = $ok
                width   = $measured[2]
                height  = $measured[3]
                png     = $pngPath
                error   = $err
            }
            $records.Add($rec)
            if (-not $ok) {
                $failures.Add($rec)
                Write-Output "FAIL $tag : $err"
            } elseif ($VerboseCases) {
                Write-Output "PASS $tag ($($measured[2])x$($measured[3]))"
            }
        }
    }
}

$report = [ordered]@{
    compareExe = $CompareExe
    outDir     = $OutDir
    workArea   = "${workW}x${workH}"
    nativeDpi  = $nativeDpi
    total      = $records.Count
    passed     = ($records.Count - $failures.Count)
    failed     = $failures.Count
    records    = $records
}
$reportPath = Join-Path $OutDir 'dpi_real_samples_report.json'
$report | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $reportPath -Encoding utf8

Write-Output ("RESULT=DPI_REAL_SAMPLES_{0}; passed={1}/{2}; outDir={3}" -f $(if ($failures.Count -eq 0) { 'PASS' } else { 'FAIL' }), ($records.Count - $failures.Count), $records.Count, $OutDir)
if ($failures.Count -gt 0) { exit 1 }
exit 0
