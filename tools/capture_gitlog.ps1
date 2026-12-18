# capture_gitlog.ps1 —— 打开一个控制台窗口展示 git log，并截图
# 用法：powershell -NoProfile -ExecutionPolicy Bypass -File tools\capture_gitlog.ps1
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$shots = Join-Path $root "screenshots"
$logs = Join-Path $root "logs"
New-Item -ItemType Directory -Force -Path $shots, $logs | Out-Null

Add-Type -AssemblyName System.Drawing

$code = @"
using System;
using System.Text;
using System.Drawing;
using System.Runtime.InteropServices;
public class GWin {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int max);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int ht, bool repaint);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
Add-Type -TypeDefinition $code -ReferencedAssemblies System.Drawing
[void][GWin]::SetProcessDPIAware()

function Get-Window([string]$titlePart) {
    $script:found = [IntPtr]::Zero
    $cb = [GWin+EnumProc]{
        param($h, $l)
        if ([GWin]::IsWindowVisible($h)) {
            $sb = New-Object System.Text.StringBuilder 512
            [void][GWin]::GetWindowTextW($h, $sb, 512)
            $t = $sb.ToString()
            if ($t -like "*$titlePart*") { $script:found = $h; return $false }
        }
        return $true
    }
    [void][GWin]::EnumWindows($cb, [IntPtr]::Zero)
    return $script:found
}

$proc = Start-Process -PassThru cmd.exe -ArgumentList "/c", "`"$logs\_tmp_gitlog.cmd`""
Start-Sleep -Seconds 3

$h = [IntPtr]::Zero
for ($i = 0; $i -lt 20 -and $h -eq [IntPtr]::Zero; $i++) {
    $h = Get-Window "git-log"
    if ($h -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 500 }
}
if ($h -eq [IntPtr]::Zero) { Write-Host "!! 找不到窗口"; exit 1 }

[void][GWin]::SetForegroundWindow($h)
Start-Sleep -Milliseconds 900

$r = New-Object GWin+RECT
[void][GWin]::GetWindowRect($h, [ref]$r)
$w = $r.Right - $r.Left; $ht = $r.Bottom - $r.Top
Write-Host ("窗口 {0}x{1} @ {2},{3}" -f $w, $ht, $r.Left, $r.Top)
if ($w -le 0 -or $ht -le 0) { Write-Host "!! 窗口尺寸异常"; exit 1 }

# 先试 PrintWindow（不受遮挡影响）
$bmp = New-Object System.Drawing.Bitmap $w, $ht
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
[void][GWin]::PrintWindow($h, $hdc, 2)
$g.ReleaseHdc($hdc); $g.Dispose()
$outPw = Join-Path $logs "gitlog_printwindow.png"
$bmp.Save($outPw, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()

# 再用屏幕抓取（终端窗口用这种方式更可靠）
Start-Sleep -Milliseconds 300
[void][GWin]::SetForegroundWindow($h)
Start-Sleep -Milliseconds 500
$bmp2 = New-Object System.Drawing.Bitmap $w, $ht
$g2 = [System.Drawing.Graphics]::FromImage($bmp2)
$g2.CopyFromScreen($r.Left, $r.Top, 0, 0, (New-Object System.Drawing.Size($w, $ht)))
$g2.Dispose()
$out = Join-Path $shots "19-git-log.png"
$bmp2.Save($out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp2.Dispose()
Write-Host ("截图 19-git-log.png ({0}x{1})；PrintWindow 备用图 {2}" -f $w, $ht, $outPw)
Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue