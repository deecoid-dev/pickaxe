param(
    [string]$Exe = '.\build\Pickaxe.exe',
    [string]$Map = 'examples/demo.map',
    [string]$OutPrefix = (Join-Path $env:TEMP 'pickaxe_save')
)

$ErrorActionPreference = 'Stop'
$testMap = Join-Path $env:TEMP 'pickaxe_save_test.map'
Copy-Item -Path $Map -Destination $testMap -Force
$before = (Select-String -Path $testMap -Pattern '^\{').Count
Write-Output "Brush entity opens before: $before"

if (-not ('PickaxeSaveInput' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxeSaveInput {
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
}
"@
}

function MoveTo([int]$x, [int]$y) {
    $point = New-Object PickaxeSaveInput+POINT
    $point.X = $x
    $point.Y = $y
    [PickaxeSaveInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    [PickaxeSaveInput]::SetCursorPos($point.X, $point.Y) | Out-Null
}

function Click([int]$x, [int]$y) {
    MoveTo $x $y
    Start-Sleep -Milliseconds 120
    [PickaxeSaveInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeSaveInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 200
}

function Drag([int]$x1, [int]$y1, [int]$x2, [int]$y2) {
    MoveTo $x1 $y1
    Start-Sleep -Milliseconds 120
    [PickaxeSaveInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    $steps = 12
    for ($step = 1; $step -le $steps; $step++) {
        $x = $x1 + [int](($x2 - $x1) * $step / $steps)
        $y = $y1 + [int](($y2 - $y1) * $step / $steps)
        MoveTo $x $y
        Start-Sleep -Milliseconds 24
    }
    Start-Sleep -Milliseconds 100
    [PickaxeSaveInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 300
}

$process = Start-Process -FilePath $Exe -ArgumentList $testMap -PassThru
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
[PickaxeSaveInput]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 1800

Click 397 47
Start-Sleep -Milliseconds 250
Drag 600 220 660 260

[PickaxeSaveInput]::keybd_event(0x11, 0, 0, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 60
[PickaxeSaveInput]::keybd_event(0x53, 0, 0, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 60
[PickaxeSaveInput]::keybd_event(0x53, 0, 0x0002, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 60
[PickaxeSaveInput]::keybd_event(0x11, 0, 0x0002, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 1200

# Capture the status line before closing.
Add-Type -AssemblyName System.Drawing
$bitmap = New-Object System.Drawing.Bitmap 1334, 699
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$point = New-Object PickaxeSaveInput+POINT
[PickaxeSaveInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
$graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size)
$shot = "$OutPrefix-status.png"
$bitmap.Save($shot, [System.Drawing.Imaging.ImageFormat]::Png)
$graphics.Dispose()
$bitmap.Dispose()

Start-Sleep -Milliseconds 300
Stop-Process -Id $process.Id -Force
Start-Sleep -Milliseconds 400

$after = (Select-String -Path $testMap -Pattern '^\{').Count
$content = Get-Content -Path $testMap -Raw
Write-Output "Brush entity opens after: $after"
Write-Output "Saved path: $testMap"
Write-Output "Contains Valve 220: $($content.Contains('Format: Valve 220'))"
Write-Output "Screenshot: $shot"
