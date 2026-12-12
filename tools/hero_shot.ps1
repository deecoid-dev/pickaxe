param(
    [string]$Exe = '.\build\Pickaxe.exe',
    [string]$Map = 'examples/demo.map',
    [string]$Out = (Join-Path $PSScriptRoot '..\docs\screenshot.png')
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
if (-not ('PickaxeHero' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxeHero {
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
}
"@
}

$script:hwnd = [IntPtr]::Zero
function MoveTo([int]$x, [int]$y) {
    $point = New-Object PickaxeHero+POINT
    $point.X = $x
    $point.Y = $y
    [PickaxeHero]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    [PickaxeHero]::SetCursorPos($point.X, $point.Y) | Out-Null
}

function Click([int]$x, [int]$y) {
    MoveTo $x $y
    Start-Sleep -Milliseconds 140
    [PickaxeHero]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 70
    [PickaxeHero]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 250
}

$process = Start-Process -FilePath $Exe -ArgumentList $Map -PassThru
for ($i = 0; $i -lt 50; $i++) {
    Start-Sleep -Milliseconds 200
    $process.Refresh()
    if ($process.MainWindowHandle -ne 0 -or $process.HasExited) { break }
}
if ($process.HasExited) {
    Write-Output "Process exited early with code $($process.ExitCode)"
    exit 1
}
$script:hwnd = $process.MainWindowHandle
[PickaxeHero]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 1800

# Select a brick wall face in the 3D view.
Click 545 585
Start-Sleep -Milliseconds 300

# Make concrete01 active and apply it to the selected face.
Click 1117 220
Start-Sleep -Milliseconds 250
[PickaxeHero]::keybd_event(0x11, 0, 0, [UIntPtr]::Zero)
[PickaxeHero]::keybd_event(0x54, 0, 0, [UIntPtr]::Zero)
[PickaxeHero]::keybd_event(0x54, 0, 0x0002, [UIntPtr]::Zero)
[PickaxeHero]::keybd_event(0x11, 0, 0x0002, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 400

# Park the cursor in a neutral spot so no tooltip covers the UI.
MoveTo 760 340
Start-Sleep -Milliseconds 500

$bitmap = New-Object System.Drawing.Bitmap 1334, 699
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$point = New-Object PickaxeHero+POINT
[PickaxeHero]::ClientToScreen($hwnd, [ref]$point) | Out-Null
$graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size)
$directory = Split-Path -Parent $Out
if ($directory) { New-Item -ItemType Directory -Path $directory -Force | Out-Null }
$bitmap.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$graphics.Dispose()
$bitmap.Dispose()
Write-Output "Saved $Out"

[PickaxeHero]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 600
if (-not $process.HasExited) {
    Stop-Process -Id $process.Id -Force
}
