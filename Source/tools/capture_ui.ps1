#Requires -Version 7.0
<#
.SYNOPSIS
    Parameterized PerMonitorV2 real-desktop UI capture helper (dynamically reads live physical screen bounds & DPI, clamps window size, captures PNGs cleanly).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/capture_ui.ps1 -CompareExe _build\gate-check\Compare.exe -OutDir C:\temp\cap -Theme both -Args @('_real_samples\02_text\a.cpp', '_real_samples\02_text\b.cpp')
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$CompareExe,

    [Parameter(Mandatory = $true)]
    [string]$OutDir,

    [ValidateSet('light', 'dark', 'both')]
    [string]$Theme = 'light',

    [string[]]$Args = @(),

    [int]$LogicalWidth = 1440,
    [int]$LogicalHeight = 860,
    [int]$WaitMs = 2200,
    [string]$Prefix = 'capture'
)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $CompareExe -PathType Leaf)) {
    throw "找不到可执行文件：$CompareExe"
}
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null

if (-not ('BfcCaptureWin32' -as [type])) {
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

public static class BfcCaptureWin32 {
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

    public static void EnablePerMonitorV2() {
        SetProcessDpiAwarenessContext(new IntPtr(-4));
    }

    public static int[] GetPrimaryMetrics() {
        var s = Screen.PrimaryScreen;
        var form = new Form { StartPosition = FormStartPosition.Manual, Bounds = new Rectangle(0, 0, 10, 10) };
        uint dpi = GetDpiForWindow(form.Handle);
        form.Dispose();
        if (dpi == 0) dpi = 96;
        return new int[] { s.Bounds.Width, s.Bounds.Height, s.WorkingArea.Width, s.WorkingArea.Height, (int)dpi };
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

    public static void PlaceAndCapture(IntPtr hwnd, int physW, int physH, string pngPath) {
        MoveWindow(hwnd, 0, 0, physW, physH, true);
        SetWindowPos(hwnd, new IntPtr(-1), 0, 0, physW, physH, 0x0040);
        Sleep(300);
        RECT rc;
        GetWindowRect(hwnd, out rc);
        int w = Math.Max(1, rc.Right - rc.Left);
        int h = Math.Max(1, rc.Bottom - rc.Top);
        using (var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb)) {
            using (var g = Graphics.FromImage(bmp)) {
                IntPtr hdc = g.GetHdc();
                bool ok = PrintWindow(hwnd, hdc, 2);
                g.ReleaseHdc(hdc);
                if (!ok) {
                    g.CopyFromScreen(rc.Left, rc.Top, 0, 0, new Size(w, h));
                }
            }
            bmp.Save(pngPath, ImageFormat.Png);
        }
        SetWindowPos(hwnd, new IntPtr(-2), 0, 0, 0, 0, 0x0003);
    }

    public static void CloseWindow(IntPtr hwnd) {
        PostMessage(hwnd, 0x0010, IntPtr.Zero, IntPtr.Zero);
    }
}
"@
}

[BfcCaptureWin32]::EnablePerMonitorV2()
$metrics = [BfcCaptureWin32]::GetPrimaryMetrics()
$boundsW = $metrics[0]; $boundsH = $metrics[1]
$workW = $metrics[2];   $workH = $metrics[3]
$dpi = $metrics[4];     $scale = $dpi / 96.0

$maxLogicalW = [int][Math]::Floor($workW / $scale)
$maxLogicalH = [int][Math]::Floor($workH / $scale)
$clampedLogicalW = [Math]::Min($LogicalWidth, $maxLogicalW)
$clampedLogicalH = [Math]::Min($LogicalHeight, $maxLogicalH)
$physW = [Math]::Min($workW, [int][Math]::Round($clampedLogicalW * $scale))
$physH = [Math]::Min($workH, [int][Math]::Round($clampedLogicalH * $scale))

Write-Output "DISPLAY_METRICS: Bounds=${boundsW}x${boundsH}; WorkingArea=${workW}x${workH}; DPI=$dpi ($([Math]::Round($scale * 100))%); ClampedPhysical=${physW}x${physH}"

$themesToRun = if ($Theme -eq 'both') { @('light', 'dark') } else { @($Theme) }
$captured = [System.Collections.Generic.List[string]]::new()

foreach ($t in $themesToRun) {
    $psi = [System.Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = (Resolve-Path -LiteralPath $CompareExe).Path
    $psi.WorkingDirectory = Split-Path $psi.FileName -Parent
    $psi.UseShellExecute = $false
    foreach ($a in $Args) { [void]$psi.ArgumentList.Add($a) }
    $psi.Environment['BFC_FORCE_THEME'] = $t

    $proc = [System.Diagnostics.Process]::Start($psi)
    try {
        $deadline = [DateTime]::UtcNow.AddSeconds(15)
        $hwnd = [IntPtr]::Zero
        while ((-not $proc.HasExited) -and ($hwnd -eq [IntPtr]::Zero) -and ([DateTime]::UtcNow -lt $deadline)) {
            Start-Sleep -Milliseconds 120
            $proc.Refresh()
            $hwnd = [BfcCaptureWin32]::FindMainWindow([uint32]$proc.Id)
        }
        if ($hwnd -eq [IntPtr]::Zero) {
            throw "主题 '$t' 下 15 秒内未检测到 Compare 主窗口。"
        }
        Start-Sleep -Milliseconds $WaitMs
        $outPng = Join-Path $OutDir "${Prefix}_${t}.png"
        [BfcCaptureWin32]::PlaceAndCapture($hwnd, $physW, $physH, $outPng)
        $captured.Add($outPng)
        [BfcCaptureWin32]::CloseWindow($hwnd)
        if (-not $proc.WaitForExit(5000)) {
            $proc.Kill($true)
        }
    } finally {
        if (-not $proc.HasExited) { $proc.Kill($true) }
    }
}

Write-Output ("RESULT=CAPTURE_OK; count=$($captured.Count); files=" + ($captured -join ','))
