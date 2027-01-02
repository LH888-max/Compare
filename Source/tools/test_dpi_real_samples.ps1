#Requires -Version 7.0
<#
.SYNOPSIS
    High-speed Real-sample PerMonitorV2 DPI + Light/Dark real-window verification & screenshot matrix across all 12 workflows + malformed edge cases.
.DESCRIPTION
    Launches 1 live Compare.exe window per (ScaleFactor, Theme) group (4 launches total instead of 52) against real files from _real_samples/
    under exact requested DPR (100% / 150% via QT_SCALE_FACTOR normalized to the monitor's live native DPI, never modifying OS scaling).
    Drives subsequent real-sample cases via isolated SingleInstanceIpc WM_COPYDATA + deterministic BFC_DPI_HARNESS_READY_FILE signaling
    (waiting for real async compare completion + paint instead of blind 2600ms sleeps), with automatic per-case crash/timeout recovery.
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
    [switch]$LegacySingleLaunch,
    [ValidateSet('1', '1.5', '2')]
    [string[]]$ScaleFactors = @('1', '1.5'),
    [ValidateSet('light', 'dark')]
    [string[]]$Themes = @('light', 'dark'),
    [ValidateSet('zh_CN', 'en_US')]
    [string[]]$Languages = @('zh_CN', 'en_US'),
    [int]$LogicalWidth = 1400,
    [int]$LogicalHeight = 840,
    [int]$WaitMs = 2600,
    [int]$SettleMs = 150,
    [switch]$VerboseCases,
    [switch]$Compact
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

if (-not ('BfcDpiMatrixWin32V3' -as [type])) {
    Add-Type -AssemblyName System.Drawing
    Add-Type -AssemblyName System.Windows.Forms
    foreach ($rootAsm in @([System.Drawing.Bitmap].Assembly, [System.Windows.Forms.Form].Assembly)) {
        foreach ($ref in $rootAsm.GetReferencedAssemblies()) {
            try { [void][System.Reflection.Assembly]::Load($ref) } catch {}
        }
    }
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

public static class BfcDpiMatrixWin32V3 {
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
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern IntPtr FindWindowExW(IntPtr parent, IntPtr childAfter, string className, string windowName);
    [DllImport("user32.dll")] private static extern IntPtr SendMessageTimeoutW(IntPtr hWnd, uint msg, IntPtr wParam, ref COPYDATASTRUCT lParam, uint fuFlags, uint uTimeout, out UIntPtr lpdwResult);
    [DllImport("kernel32.dll")] private static extern void Sleep(uint dwMilliseconds);
    private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    [StructLayout(LayoutKind.Sequential)]
    public struct COPYDATASTRUCT {
        public UIntPtr dwData;
        public uint cbData;
        public IntPtr lpData;
    }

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

    public static bool SendHarnessIpcByPid(uint targetPid, string jsonUtf8) {
        IntPtr msgParent = new IntPtr(-3); // HWND_MESSAGE
        IntPtr prev = IntPtr.Zero;
        IntPtr target = IntPtr.Zero;
        for (int guard = 0; guard < 256; ++guard) {
            IntPtr h = FindWindowExW(msgParent, prev, "CompareMasterIpcWindowClass", null);
            if (h == IntPtr.Zero) break;
            uint wp;
            GetWindowThreadProcessId(h, out wp);
            if (wp == targetPid) {
                target = h;
                break;
            }
            prev = h;
        }
        if (target == IntPtr.Zero) return false;
        byte[] bytes = Encoding.UTF8.GetBytes(jsonUtf8);
        IntPtr buf = Marshal.AllocHGlobal(bytes.Length);
        try {
            Marshal.Copy(bytes, 0, buf, bytes.Length);
            var cds = new COPYDATASTRUCT {
                dwData = new UIntPtr(0x42464331u),
                cbData = (uint)bytes.Length,
                lpData = buf
            };
            UIntPtr result;
            IntPtr ok = SendMessageTimeoutW(target, 0x004Au, IntPtr.Zero, ref cds, 0x0003u, 5000u, out result);
            return ok != IntPtr.Zero && result.ToUInt64() == 1ul;
        } finally {
            Marshal.FreeHGlobal(buf);
        }
    }

    public static int[] PlaceCaptureAndMeasure(IntPtr hwnd, int workX, int workY, int physW, int physH, string pngPath, int settleMs) {
        MoveWindow(hwnd, workX, workY, physW, physH, true);
        SetWindowPos(hwnd, new IntPtr(-1), workX, workY, physW, physH, 0x0040);
        if (settleMs > 0) Sleep((uint)settleMs);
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

function Get-IpcChannelName([string]$PortableConfigPath) {
    $norm = $PortableConfigPath.ToLowerInvariant()
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($norm)
    $sha1 = [System.Security.Cryptography.SHA1]::Create()
    try {
        $hashHex = [System.Convert]::ToHexString($sha1.ComputeHash($bytes)).ToLowerInvariant().Substring(0, 12)
    } finally {
        $sha1.Dispose()
    }
    return "CompareMaster_SingleInstance_$hashHex"
}

function Wait-ReadySeq {
    param(
        [System.Diagnostics.Process]$Proc,
        [string]$ReadyFile,
        [string]$ExpectedSeq,
        [int]$TimeoutMs = 18000
    )
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ((-not $Proc.HasExited) -and ([DateTime]::UtcNow -lt $deadline)) {
        if (Test-Path -LiteralPath $ReadyFile -PathType Leaf) {
            try {
                $val = ([System.IO.File]::ReadAllText($ReadyFile)).Trim()
                if ($val -eq $ExpectedSeq) { return $true }
            } catch { }
        }
        Start-Sleep -Milliseconds 30
        $Proc.Refresh()
    }
    return $false
}

function Find-RealPair {
    param([string]$SubDir, [object[]]$Preferred, [string]$Filter = '*')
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

$imgPairHeavy = Find-RealPair -SubDir '07_image' -Preferred @(
    @('07_image\esa_webb_carina_123mp_weic2205a.jpg', '07_image\esa_webb_cartwheel_weic2208a.jpg')
)
$imgPairRegular = Find-RealPair -SubDir '07_image' -Preferred @(
    @('07_image\win11_wallpaper_4k_v1.jpg', '07_image\win11_wallpaper_4k_v2.jpg'),
    @('07_image\ui_screen_1920x1080_v1.png', '07_image\ui_screen_1920x1040_cropped_v2.png')
)
if ($imgPairRegular.Count -ne 2) { $imgPairRegular = $imgPairHeavy }
if ($imgPairHeavy.Count -ne 2) { $imgPairHeavy = $imgPairRegular }
if ($imgPairRegular.Count -eq 2) {
    $allCases.Add(@{ Name = 'image_real'; Core = $false; Args = $imgPairRegular; HeavyArgs = $imgPairHeavy })
}

$arcPair = Find-RealPair -SubDir '08_archive' -Preferred @() -Filter '*.zip'
if ($arcPair.Count -eq 2) { $allCases.Add(@{ Name = 'archive_real'; Core = $false; Args = $arcPair }) }

$pePairHeavy = Find-RealPair -SubDir '09_pe_executable' -Preferred @(
    @('09_pe_executable\large_pe\electron_v33.2.0.exe', '09_pe_executable\large_pe\electron_v33.2.1.exe')
)
$pePairRegular = Find-RealPair -SubDir '09_pe_executable' -Preferred @(
    @('09_pe_executable\d3dcompiler_47_v7705.dll', '09_pe_executable\d3dcompiler_47_v9974.dll'),
    @('09_pe_executable\msvcp140_v14.44.dll', '09_pe_executable\msvcp140_v14.52.dll')
)
if ($pePairRegular.Count -ne 2) { $pePairRegular = $pePairHeavy }
if ($pePairHeavy.Count -ne 2) { $pePairHeavy = $pePairRegular }
if ($pePairRegular.Count -eq 2) {
    $allCases.Add(@{ Name = 'pe_real'; Core = $false; Args = $pePairRegular; HeavyArgs = $pePairHeavy })
}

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

[BfcDpiMatrixWin32V3]::EnablePerMonitorV2()
$m = [BfcDpiMatrixWin32V3]::GetPrimaryMetrics()
$workX = $m[0]; $workY = $m[1]; $workW = $m[2]; $workH = $m[3]; $nativeDpi = $m[4]
$totalSw = [System.Diagnostics.Stopwatch]::StartNew()
Write-Output "DISPLAY_METRICS: work=${workW}x${workH} at (${workX},${workY}); nativeDpi=$nativeDpi; cases=$($casesToRun.Count); reuseMode=$(-not $LegacySingleLaunch)"

$qtBin = Resolve-BfcQtBin
$runPath = if ($qtBin) { "$qtBin;$($env:PATH)" } else { $env:PATH }
$records = [System.Collections.Generic.List[object]]::new()
$failures = [System.Collections.Generic.List[object]]::new()

foreach ($lang in $Languages) {
foreach ($scale in $ScaleFactors) {
    $qtFactor = ([double]$scale * 96.0 / $nativeDpi).ToString('R', [cultureinfo]::InvariantCulture)
    $physW = [Math]::Min($workW, [int][Math]::Round($LogicalWidth * ([double]$scale)))
    $physH = [Math]::Min($workH, [int][Math]::Round($LogicalHeight * ([double]$scale)))

    foreach ($theme in $Themes) {
        $useHeavyRealPair = ($lang -eq 'zh_CN' -and $scale -eq '1.5')
        if ($LegacySingleLaunch) {
            foreach ($c in $casesToRun) {
                $caseArgs = if ($useHeavyRealPair -and $c.ContainsKey('HeavyArgs') -and $c.HeavyArgs.Count -eq 2) { $c.HeavyArgs } else { $c.Args }
                $tag = "{0}_{1}_dpi{2}_{3}" -f $c.Name, $lang, ($scale.Replace('.', '_')), $theme
                $pngPath = Join-Path $OutDir "$tag.png"
                $readyFile = Join-Path $OutDir "ready_$tag.txt"
                if (Test-Path -LiteralPath $readyFile) { Remove-Item -LiteralPath $readyFile -Force }

                $psi = [System.Diagnostics.ProcessStartInfo]::new()
                $psi.FileName = $CompareExe
                $psi.WorkingDirectory = $exeDir
                $psi.UseShellExecute = $false
                foreach ($a in $caseArgs) { [void]$psi.ArgumentList.Add($a) }
                $psi.Environment['PATH'] = $runPath
                $psi.Environment['QT_SCALE_FACTOR'] = $qtFactor
                $psi.Environment['BFC_FORCE_THEME'] = $theme
                $psi.Environment['BFC_FORCE_LANGUAGE'] = $lang
                $psi.Environment['COMPARE_CONFIG_FILE'] = (Join-Path $OutDir "cfg_$tag.ini")
                $psi.Environment['BFC_DPI_HARNESS_READY_FILE'] = $readyFile

                $proc = [System.Diagnostics.Process]::Start($psi)
                $ok = $false; $err = ''; $measured = @(0, 0, 0, 0)
                try {
                    $deadline = [DateTime]::UtcNow.AddSeconds(18)
                    $hwnd = [IntPtr]::Zero
                    while ((-not $proc.HasExited) -and ($hwnd -eq [IntPtr]::Zero) -and ([DateTime]::UtcNow -lt $deadline)) {
                        Start-Sleep -Milliseconds 60
                        $proc.Refresh()
                        $hwnd = [BfcDpiMatrixWin32V3]::FindMainWindow([uint32]$proc.Id)
                    }
                    if ($hwnd -eq [IntPtr]::Zero) {
                        $err = "18s 内未检测到实窗 (exited=$($proc.HasExited))"
                    } else {
                        if (-not (Wait-ReadySeq -Proc $proc -ReadyFile $readyFile -ExpectedSeq '0' -TimeoutMs ([Math]::Max($WaitMs, 15000)))) {
                            Start-Sleep -Milliseconds 200
                        }
                        $measured = [BfcDpiMatrixWin32V3]::PlaceCaptureAndMeasure($hwnd, $workX, $workY, $physW, $physH, $pngPath, $SettleMs)
                        $fitsWork = ($measured[2] -le ($workW + 16)) -and ($measured[3] -le ($workH + 16))
                        $pngOk = (Test-Path -LiteralPath $pngPath -PathType Leaf) -and ((Get-Item -LiteralPath $pngPath).Length -gt 2048)
                        if ($fitsWork -and $pngOk) { $ok = $true }
                        else { $err = "fitsWork=$fitsWork measured=$($measured[2])x$($measured[3]) work=${workW}x${workH} pngOk=$pngOk" }
                        [BfcDpiMatrixWin32V3]::CloseWindow($hwnd)
                        if (-not $proc.WaitForExit(5000)) { $proc.Kill($true) }
                    }
                } catch {
                    $err = $_.Exception.Message
                    if (-not $proc.HasExited) { $proc.Kill($true) }
                } finally {
                    $proc.Dispose()
                    Remove-Item -LiteralPath $readyFile -Force -ErrorAction SilentlyContinue
                }

                $rec = [ordered]@{ case = $c.Name; lang = $lang; dpi = $scale; theme = $theme; ok = $ok; width = $measured[2]; height = $measured[3]; png = $pngPath; error = $err }
                $records.Add($rec)
                if (-not $ok) { $failures.Add($rec); Write-Output "FAIL $tag : $err" }
                elseif ($VerboseCases) { Write-Output "PASS $tag ($($measured[2])x$($measured[3]))" }
            }
            continue
        }

        # Reused 1-window-per-(Language, DPI, Theme) mode with per-case crash/timeout auto-recovery
        $groupTag = "{0}_dpi{1}_{2}" -f $lang, ($scale.Replace('.', '_')), $theme
        $cfgPath = Join-Path $OutDir "cfg_$groupTag.ini"
        $readyFile = Join-Path $OutDir "ready_$groupTag.txt"
        $grpState = @{ Proc = $null; Hwnd = [IntPtr]::Zero; Seq = 0 }

        function Stop-GroupWindow([hashtable]$State) {
            if ($null -ne $State.Proc) {
                try {
                    if ($State.Hwnd -ne [IntPtr]::Zero -and -not $State.Proc.HasExited) {
                        [BfcDpiMatrixWin32V3]::CloseWindow($State.Hwnd)
                        if (-not $State.Proc.WaitForExit(4000)) { $State.Proc.Kill($true) }
                    } elseif (-not $State.Proc.HasExited) {
                        $State.Proc.Kill($true)
                    }
                } catch { }
                try { $State.Proc.Dispose() } catch { }
                $State.Proc = $null
                $State.Hwnd = [IntPtr]::Zero
            }
        }

        try {
            for ($idx = 0; $idx -lt $casesToRun.Count; $idx++) {
                $c = $casesToRun[$idx]
                $caseArgs = if ($useHeavyRealPair -and $c.ContainsKey('HeavyArgs') -and $c.HeavyArgs.Count -eq 2) { $c.HeavyArgs } else { $c.Args }
                $tag = "{0}_{1}" -f $c.Name, $groupTag
                $pngPath = Join-Path $OutDir "$tag.png"
                $ok = $false; $err = ''; $measured = @(0, 0, 0, 0)

                try {
                    $needColdLaunch = ($null -eq $grpState.Proc -or $grpState.Proc.HasExited -or $grpState.Hwnd -eq [IntPtr]::Zero)
                    if ($needColdLaunch) {
                        Stop-GroupWindow $grpState
                        if (Test-Path -LiteralPath $readyFile) { Remove-Item -LiteralPath $readyFile -Force }
                        $psi = [System.Diagnostics.ProcessStartInfo]::new()
                        $psi.FileName = $CompareExe
                        $psi.WorkingDirectory = $exeDir
                        $psi.UseShellExecute = $false
                        foreach ($a in $caseArgs) { [void]$psi.ArgumentList.Add($a) }
                        $psi.Environment['PATH'] = $runPath
                        $psi.Environment['QT_SCALE_FACTOR'] = $qtFactor
                        $psi.Environment['BFC_FORCE_THEME'] = $theme
                        $psi.Environment['BFC_FORCE_LANGUAGE'] = $lang
                        $psi.Environment['COMPARE_CONFIG_FILE'] = $cfgPath
                        $psi.Environment['BFC_DPI_HARNESS_READY_FILE'] = $readyFile
                        $grpState.Proc = [System.Diagnostics.Process]::Start($psi)

                        $deadline = [DateTime]::UtcNow.AddSeconds(18)
                        while ((-not $grpState.Proc.HasExited) -and ($grpState.Hwnd -eq [IntPtr]::Zero) -and ([DateTime]::UtcNow -lt $deadline)) {
                            Start-Sleep -Milliseconds 50
                            $grpState.Proc.Refresh()
                            $grpState.Hwnd = [BfcDpiMatrixWin32V3]::FindMainWindow([uint32]$grpState.Proc.Id)
                        }
                        if ($grpState.Hwnd -eq [IntPtr]::Zero) {
                            $err = "18s 内未检测到实窗 (exited=$($grpState.Proc.HasExited))"
                            Stop-GroupWindow $grpState
                        } else {
                            $readyOk = Wait-ReadySeq -Proc $grpState.Proc -ReadyFile $readyFile -ExpectedSeq '0' -TimeoutMs 18000
                            if (-not $readyOk) {
                                $err = "冷启等待就绪信号超时 (exited=$($grpState.Proc.HasExited))"
                                Stop-GroupWindow $grpState
                            }
                        }
                    } else {
                        $grpState.Seq++
                        $seqStr = [string]$grpState.Seq
                        $payloadArgs = [System.Collections.Generic.List[string]]::new()
                        $payloadArgs.Add($seqStr)
                        foreach ($a in $caseArgs) { $payloadArgs.Add([string]$a) }
                        $payloadJson = ([ordered]@{ mode = 'harness_case'; args = @($payloadArgs) } | ConvertTo-Json -Compress -Depth 4)
                        $sent = [BfcDpiMatrixWin32V3]::SendHarnessIpcByPid([uint32]$grpState.Proc.Id, $payloadJson)
                        if (-not $sent) {
                            $err = "IPC 切换用例失败 (pid=$($grpState.Proc.Id))"
                            Stop-GroupWindow $grpState
                        } else {
                            $readyOk = Wait-ReadySeq -Proc $grpState.Proc -ReadyFile $readyFile -ExpectedSeq $seqStr -TimeoutMs 18000
                            if (-not $readyOk) {
                                $err = "切换用例等待就绪超时 seq=$seqStr (exited=$($grpState.Proc.HasExited))"
                                Stop-GroupWindow $grpState
                            }
                        }
                    }

                    if ([string]::IsNullOrEmpty($err) -and $grpState.Hwnd -ne [IntPtr]::Zero -and -not $grpState.Proc.HasExited) {
                        $measured = [BfcDpiMatrixWin32V3]::PlaceCaptureAndMeasure($grpState.Hwnd, $workX, $workY, $physW, $physH, $pngPath, $SettleMs)
                        $fitsWork = ($measured[2] -le ($workW + 16)) -and ($measured[3] -le ($workH + 16))
                        $pngOk = (Test-Path -LiteralPath $pngPath -PathType Leaf) -and ((Get-Item -LiteralPath $pngPath).Length -gt 2048)
                        if ($fitsWork -and $pngOk) {
                            $ok = $true
                        } else {
                            $err = "fitsWork=$fitsWork measured=$($measured[2])x$($measured[3]) work=${workW}x${workH} pngOk=$pngOk"
                        }
                    }
                } catch {
                    $err = $_.Exception.Message
                    Stop-GroupWindow $grpState
                }

                $rec = [ordered]@{ case = $c.Name; lang = $lang; dpi = $scale; theme = $theme; ok = $ok; width = $measured[2]; height = $measured[3]; png = $pngPath; error = $err }
                $records.Add($rec)
                if (-not $ok) {
                    $failures.Add($rec)
                    Write-Output "FAIL $tag : $err"
                } elseif ($VerboseCases -and -not $Compact) {
                    Write-Output "PASS $tag ($($measured[2])x$($measured[3]))"
                }
            }
        } finally {
            Stop-GroupWindow $grpState
            Remove-Item -LiteralPath $readyFile -Force -ErrorAction SilentlyContinue
            Remove-Item -LiteralPath ($readyFile + '.tmp') -Force -ErrorAction SilentlyContinue
        }
    }
}
}

$totalSw.Stop()
$report = [ordered]@{
    compareExe = $CompareExe
    outDir     = $OutDir
    workArea   = "${workW}x${workH}"
    nativeDpi  = $nativeDpi
    reuseMode  = (-not $LegacySingleLaunch)
    elapsedMs  = $totalSw.ElapsedMilliseconds
    total      = $records.Count
    passed     = ($records.Count - $failures.Count)
    failed     = $failures.Count
    records    = $records
}
$reportPath = Join-Path $OutDir 'dpi_real_samples_report.json'
$report | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $reportPath -Encoding utf8

Write-Output ("RESULT=DPI_REAL_SAMPLES_{0}; passed={1}/{2}; elapsedMs={3}; outDir={4}" -f $(if ($failures.Count -eq 0) { 'PASS' } else { 'FAIL' }), ($records.Count - $failures.Count), $records.Count, $totalSw.ElapsedMilliseconds, $OutDir)
if ($failures.Count -gt 0) { exit 1 }
exit 0
