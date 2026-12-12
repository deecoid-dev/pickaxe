param(
    [string]$Exe = '.\build\Pickaxe.exe',
    [string]$Map = 'examples/demo.map',
    [string]$OutPrefix = (Join-Path $env:TEMP 'pickaxe_modal')
)

$ErrorActionPreference = 'Stop'
if (-not ('PickaxeModalInput' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxeModalInput {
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

function MoveTo([int]$x, [int]$y) {
    $point = New-Object PickaxeModalInput+POINT
    $point.X = $x
    $point.Y = $y
    [PickaxeModalInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    [PickaxeModalInput]::SetCursorPos($point.X, $point.Y) | Out-Null
}

function Click([int]$x, [int]$y) {
    MoveTo $x $y
    Start-Sleep -Milliseconds 120
    [PickaxeModalInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeModalInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 200
}

function Drag([int]$x1, [int]$y1, [int]$x2, [int]$y2) {
    MoveTo $x1 $y1
    Start-Sleep -Milliseconds 120
    [PickaxeModalInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    for ($step = 1; $step -le 12; $step++) {
        $x = $x1 + [int](($x2 - $x1) * $step / 12)
        $y = $y1 + [int](($y2 - $y1) * $step / 12)
        MoveTo $x $y
        Start-Sleep -Milliseconds 24
    }
    Start-Sleep -Milliseconds 100
    [PickaxeModalInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 300
}

function KeyCombo([byte]$modifier, [byte]$key) {
    [PickaxeModalInput]::keybd_event($modifier, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeModalInput]::keybd_event($key, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeModalInput]::keybd_event($key, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeModalInput]::keybd_event($modifier, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 500
}

function Capture([string]$path) {
    Add-Type -AssemblyName System.Drawing
    $bitmap = New-Object System.Drawing.Bitmap 1334, 699
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $point = New-Object PickaxeModalInput+POINT
    [PickaxeModalInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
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
if ($process.HasExited) {
    Write-Output "Process exited early with code $($process.ExitCode)"
    exit 1
}
$script:hwnd = $process.MainWindowHandle
[PickaxeModalInput]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 1800

Click 397 47
Start-Sleep -Milliseconds 250
Drag 600 210 660 250
KeyCombo 0x11 0x4E
Capture "$OutPrefix-1-popup.png"

# Cancel button: third button in the modal, right side.
Click 783 405
Start-Sleep -Milliseconds 400
Capture "$OutPrefix-2-cancelled.png"

[PickaxeModalInput]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 700
if (-not $process.HasExited) {
    Stop-Process -Id $process.Id -Force
}
Write-Output "Done."
