param(
    [string]$Exe = '.\build\Pickaxe.exe',
    [string]$Map = 'examples/demo.map',
    [string]$OutPrefix = (Join-Path $env:TEMP 'pickaxe_pick')
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
if (-not ('PickaxePick' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxePick {
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
}
"@
}

$script:hwnd = [IntPtr]::Zero
function MoveTo([int]$x, [int]$y) {
    $point = New-Object PickaxePick+POINT
    $point.X = $x
    $point.Y = $y
    [PickaxePick]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    [PickaxePick]::SetCursorPos($point.X, $point.Y) | Out-Null
}

function Click([int]$x, [int]$y) {
    MoveTo $x $y
    Start-Sleep -Milliseconds 200
    [PickaxePick]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 100
    [PickaxePick]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 400
}

function Capture([string]$path) {
    $bitmap = New-Object System.Drawing.Bitmap 1334, 699
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $point = New-Object PickaxePick+POINT
    [PickaxePick]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    $graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size)
    $bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose()
    $bitmap.Dispose()
    Write-Output "Saved $path"
}

$process = Start-Process -FilePath $Exe -ArgumentList $Map -PassThru
for ($i = 0; $i -lt 50; $i++) {
    Start-Sleep -Milliseconds 200
    $process.Refresh()
    if ($process.MainWindowHandle -ne 0 -or $process.HasExited) { break }
}
$script:hwnd = $process.MainWindowHandle
[PickaxePick]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 1800

Click 545 585
MoveTo 900 340
Start-Sleep -Milliseconds 500
Capture "$OutPrefix-1-wall.png"

Click 615 640
MoveTo 900 340
Start-Sleep -Milliseconds 500
Capture "$OutPrefix-2-corner.png"

Click 660 580
MoveTo 900 340
Start-Sleep -Milliseconds 500
Capture "$OutPrefix-3-floor.png"

[PickaxePick]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 500
if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
Write-Output "Done."
