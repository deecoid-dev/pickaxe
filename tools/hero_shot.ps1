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
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, IntPtr processId);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint attach, uint attachTo, bool fAttach);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
}
"@
}

$script:hwnd = [IntPtr]::Zero
function FocusWindow([IntPtr]$handle) {
    [PickaxeHero]::SetWindowPos($handle, [IntPtr](-1), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
    [PickaxeHero]::BringWindowToTop($handle) | Out-Null
    $foreground = [PickaxeHero]::GetForegroundWindow()
    $foregroundThread = [PickaxeHero]::GetWindowThreadProcessId($foreground, [IntPtr]::Zero)
    $currentThread = [PickaxeHero]::GetCurrentThreadId()
    [PickaxeHero]::AttachThreadInput($currentThread, $foregroundThread, $true) | Out-Null
    [PickaxeHero]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)
    [PickaxeHero]::SetForegroundWindow($handle) | Out-Null
    [PickaxeHero]::keybd_event(0x12, 0, 0x0002, [UIntPtr]::Zero)
    [PickaxeHero]::AttachThreadInput($currentThread, $foregroundThread, $false) | Out-Null
    [PickaxeHero]::SetWindowPos($handle, [IntPtr](-2), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
    Start-Sleep -Milliseconds 600
}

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

function Key([byte]$key) {
    [PickaxeHero]::keybd_event($key, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    [PickaxeHero]::keybd_event($key, 0, 0x0002, [UIntPtr]::Zero)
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
FocusWindow $hwnd
Start-Sleep -Milliseconds 1600

# Select a brick wall face in the 3D view and show the Move gizmo.
Click 615 640
Start-Sleep -Milliseconds 250
Key 0x4D
MoveTo 900 340
Start-Sleep -Milliseconds 500

$rect = New-Object PickaxeHero+RECT
[PickaxeHero]::GetClientRect($hwnd, [ref]$rect) | Out-Null
$point = New-Object PickaxeHero+POINT
[PickaxeHero]::ClientToScreen($hwnd, [ref]$point) | Out-Null
$width = $rect.Right - $rect.Left
$height = $rect.Bottom - $rect.Top
$bitmap = New-Object System.Drawing.Bitmap $width, $height
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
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
