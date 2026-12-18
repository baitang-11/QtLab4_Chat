# capture.ps1 —— 启动服务器与多个客户端，自动走一遍演示流程并截图
# 用法：powershell -File tools\capture.ps1
# 产物：screenshots\*.png

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$shots = Join-Path $root "screenshots"
$logs  = Join-Path $root "logs"
New-Item -ItemType Directory -Force -Path $shots, $logs | Out-Null

$env:PATH = "D:\Qt\5.12.11\mingw73_64\bin;D:\Qt\Tools\mingw730_64\bin;" + $env:PATH

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms

$code = @"
using System;
using System.Text;
using System.Drawing;
using System.Runtime.InteropServices;

public class Win {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int max);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int ht, bool repaint);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
Add-Type -TypeDefinition $code -ReferencedAssemblies System.Drawing

[void][Win]::SetProcessDPIAware()

function Get-Window([string]$titlePart) {
    $script:found = [IntPtr]::Zero
    $cb = [Win+EnumProc]{
        param($h, $l)
        if ([Win]::IsWindowVisible($h)) {
            $sb = New-Object System.Text.StringBuilder 512
        [void][Win]::GetWindowTextW($h, $sb, 512)
            $t = $sb.ToString()
            if ($t -like "*$titlePart*") { $script:found = $h; return $false }
        }
        return $true
    }
    [void][Win]::EnumWindows($cb, [IntPtr]::Zero)
    return $script:found
}

function Capture-Window([string]$titlePart, [string]$file) {
    $h = Get-Window $titlePart
    if ($h -eq [IntPtr]::Zero) { Write-Host "!! 找不到窗口: $titlePart"; return }
    $r = New-Object Win+RECT
    [void][Win]::GetWindowRect($h, [ref]$r)
    $w = $r.Right - $r.Left; $ht = $r.Bottom - $r.Top
    if ($w -le 0 -or $ht -le 0) { Write-Host "!! 窗口尺寸异常: $titlePart"; return }
    $bmp = New-Object System.Drawing.Bitmap $w, $ht
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [void][Win]::PrintWindow($h, $hdc, 2)
    $g.ReleaseHdc($hdc); $g.Dispose()
    $bmp.Save((Join-Path $shots $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host ("截图 {0}  <-  {1} ({2}x{3})" -f $file, $titlePart, $w, $ht)
}

function Capture-Screen([string]$file) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $g.Dispose()
    $bmp.Save((Join-Path $shots $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host ("截图 {0}  <-  桌面 ({1}x{2})" -f $file, $b.Width, $b.Height)
}

function Tile-Windows([IntPtr]$server, [IntPtr[]]$clients) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $w = [int]($b.Width / 2); $ht = [int]($b.Height / 2)
    [void][Win]::MoveWindow($server, 0, 0, $w, $ht, $true)
    if ($clients.Count -ge 1) { [void][Win]::MoveWindow($clients[0], $w, 0, $w, $ht, $true) }
    if ($clients.Count -ge 2) { [void][Win]::MoveWindow($clients[1], 0, $ht, $w, $ht, $true) }
    if ($clients.Count -ge 3) { [void][Win]::MoveWindow($clients[2], $w, $ht, $w, $ht, $true) }
}

function Restore-Sizes([IntPtr[]]$handles) {
    $i = 0
    foreach ($h in $handles) {
        if ($h -ne [IntPtr]::Zero) {
            $x = 40 + ($i * 30); $y = 30 + ($i * 30)
            [void][Win]::MoveWindow($h, $x, $y, 1780, 1170, $true)
            $i++
        }
    }
}

$serverExe = Join-Path $root "server\release\chatserver.exe"
$clientExe = Join-Path $root "client\release\chatclient.exe"
$port = 8888

Write-Host "== 0. 先截一张客户端未连接状态的界面 =="
$uiProbe = Start-Process -FilePath $clientExe -PassThru
Start-Sleep -Seconds 2
Capture-Window "聊天室客户端" "02-client-ui.png"
Stop-Process -Id $uiProbe.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

Write-Host "== 1. 启动服务器（自动监听 $port） =="
$srv = Start-Process -FilePath $serverExe -ArgumentList "--autostart","--port=$port" -PassThru
Start-Sleep -Seconds 2
Capture-Window "聊天室服务器" "01-server-started.png"

Write-Host "== 2. 启动 3 个客户端 =="
$a = Start-Process -FilePath $clientExe -ArgumentList "--connect","127.0.0.1:$port`:Alice","--demo","$root\demo\alice.txt" -PassThru
Start-Sleep -Milliseconds 700
$b = Start-Process -FilePath $clientExe -ArgumentList "--connect","127.0.0.1:$port`:Bob","--demo","$root\demo\bob.txt" -PassThru
Start-Sleep -Milliseconds 700
$c = Start-Process -FilePath $clientExe -ArgumentList "--connect","127.0.0.1:$port`:Carol","--demo","$root\demo\carol.txt" -PassThru
Start-Sleep -Seconds 4

Write-Host "== 3. 三个客户端同时在线：分别截图 =="
Capture-Window "Alice" "03-client-alice.png"
Capture-Window "Bob"   "04-client-bob.png"
Capture-Window "Carol" "05-client-carol.png"
Capture-Window "聊天室服务器" "07-server-log.png"

Write-Host "== 3b. 四个窗口平铺后截桌面总览 =="
$hSw = Get-Window "聊天室服务器"; $hAw = Get-Window "Alice"
$hBw = Get-Window "Bob";          $hCw = Get-Window "Carol"
Tile-Windows $hSw @($hAw, $hBw, $hCw)
Start-Sleep -Seconds 1
Capture-Screen "06-three-clients-desktop.png"
Restore-Sizes @($hSw, $hAw, $hBw, $hCw)
Start-Sleep -Seconds 1

Write-Host "== 4. 等待演示消息收发完毕 =="
Start-Sleep -Seconds 6
Capture-Window "Alice" "08-client-alice-after-chat.png"
Capture-Window "Bob"   "09-client-bob-after-chat.png"
Capture-Window "聊天室服务器" "10-server-log-after-chat.png"

Write-Host "== 5. Carol 正常退出（点关闭按钮，走 logout） =="
$hc = Get-Window "Carol"
[void][Win]::PostMessage($hc, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
Start-Sleep -Seconds 3
Capture-Window "Alice" "11-client-userlist-after-leave.png"
Capture-Window "聊天室服务器" "12-server-log-after-leave.png"

Write-Host "== 6. Bob 异常掉线（直接杀进程） =="
Stop-Process -Id $b.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 3
Capture-Window "Alice" "13-client-userlist-after-crash.png"
Capture-Window "聊天室服务器" "14-server-log-after-crash.png"

Write-Host "== 7. 服务器被强制关闭（模拟服务器宕机） =="
Stop-Process -Id $srv.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 3
Capture-Window "Alice" "15-client-server-down.png"

Write-Host "== 8. 重启服务器并重新连接 =="
$srv2 = Start-Process -FilePath $serverExe -ArgumentList "--autostart","--port=$port" -PassThru
Start-Sleep -Seconds 2
Stop-Process -Id $a.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500
$d = Start-Process -FilePath $clientExe -ArgumentList "--connect","127.0.0.1:$port`:Alice" -PassThru
Start-Sleep -Seconds 3
Capture-Window "Alice" "16-client-reconnected.png"
Capture-Window "聊天室服务器" "17-server-log-restarted.png"

Write-Host "== 9. 桌面总览（四个窗口平铺） =="
$hs = Get-Window "聊天室服务器"
$ha = Get-Window "Alice"
$hb = Get-Window "Bob"
$hc2 = Get-Window "Carol"
if ($hb -ne [IntPtr]::Zero -and $hc2 -ne [IntPtr]::Zero) {
    Tile-Windows $hs @($ha, $hb, $hc2)
} else {
    Tile-Windows $hs @($ha)
}
Start-Sleep -Seconds 1
Capture-Screen "18-desktop-tiled.png"

Write-Host "== 10. 收尾 =="
Stop-Process -Id $d.Id, $srv2.Id -Force -ErrorAction SilentlyContinue
Get-Process chatserver, chatclient -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Write-Host "完成，截图目录：$shots"