param(
    [string]$Exe = (Join-Path $PSScriptRoot '..\build\Pickaxe.exe'),
    [string]$Map = (Join-Path $PSScriptRoot '..\examples\demo.map'),
    [string]$OutDir = (Join-Path $env:TEMP 'pickaxe_transform')
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

if (Test-Path $OutDir) {
    Remove-Item $OutDir -Recurse -Force
}
New-Item -ItemType Directory -Path $OutDir | Out-Null
$workMap = Join-Path $OutDir 'test.map'
Copy-Item $Map $workMap

if (-not ('PickaxeTransformInput' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxeTransformInput {
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, IntPtr processId);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint attach, uint attachTo, bool fAttach);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
}
"@
}

$script:hwnd = [IntPtr]::Zero

function FocusWindow([IntPtr]$handle) {
    [PickaxeTransformInput]::SetWindowPos($handle, [IntPtr](-1), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
    [PickaxeTransformInput]::BringWindowToTop($handle) | Out-Null
    $foreground = [PickaxeTransformInput]::GetForegroundWindow()
    $foregroundThread = [PickaxeTransformInput]::GetWindowThreadProcessId($foreground, [IntPtr]::Zero)
    $currentThread = [PickaxeTransformInput]::GetCurrentThreadId()
    [PickaxeTransformInput]::AttachThreadInput($currentThread, $foregroundThread, $true) | Out-Null
    [PickaxeTransformInput]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)
    [PickaxeTransformInput]::SetForegroundWindow($handle) | Out-Null
    [PickaxeTransformInput]::keybd_event(0x12, 0, 0x0002, [UIntPtr]::Zero)
    [PickaxeTransformInput]::AttachThreadInput($currentThread, $foregroundThread, $false) | Out-Null
    [PickaxeTransformInput]::SetWindowPos($handle, [IntPtr](-2), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
    Start-Sleep -Milliseconds 600
}

function MoveTo([int]$x, [int]$y) {
    $point = New-Object PickaxeTransformInput+POINT
    $point.X = $x
    $point.Y = $y
    [PickaxeTransformInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    [PickaxeTransformInput]::SetCursorPos($point.X, $point.Y) | Out-Null
}

function Click([int]$x, [int]$y) {
    MoveTo $x $y
    Start-Sleep -Milliseconds 180
    [PickaxeTransformInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    [PickaxeTransformInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 350
}

function Drag([int]$x1, [int]$y1, [int]$x2, [int]$y2) {
    MoveTo $x1 $y1
    Start-Sleep -Milliseconds 200
    [PickaxeTransformInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 120
    $steps = 18
    for ($step = 1; $step -le $steps; $step++) {
        MoveTo ($x1 + [int](($x2 - $x1) * $step / $steps)) ($y1 + [int](($y2 - $y1) * $step / $steps))
        Start-Sleep -Milliseconds 28
    }
    Start-Sleep -Milliseconds 160
    [PickaxeTransformInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 400
}

function Capture([string]$path) {
    $rect = New-Object PickaxeTransformInput+RECT
    [PickaxeTransformInput]::GetClientRect($hwnd, [ref]$rect) | Out-Null
    $point = New-Object PickaxeTransformInput+POINT
    [PickaxeTransformInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    $bitmap = New-Object System.Drawing.Bitmap ($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size)
    $bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose()
    $bitmap.Dispose()
    Write-Output "Saved $path"
}

function Key([byte]$key) {
    [PickaxeTransformInput]::keybd_event($key, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    [PickaxeTransformInput]::keybd_event($key, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 250
}

function KeyCombo([byte]$modifier, [byte]$key) {
    [PickaxeTransformInput]::keybd_event($modifier, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeTransformInput]::keybd_event($key, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 70
    [PickaxeTransformInput]::keybd_event($key, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeTransformInput]::keybd_event($modifier, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 400
}

function SaveAndCopy([string]$name) {
    KeyCombo 0x11 0x53
    Copy-Item $workMap (Join-Path $OutDir $name) -Force
}

function ReadMap([string]$name) {
    return Get-Content (Join-Path $OutDir $name) -Raw
}

$process = Start-Process -FilePath $Exe -ArgumentList $workMap -PassThru
for ($i = 0; $i -lt 60; $i++) {
    Start-Sleep -Milliseconds 200
    $process.Refresh()
    if ($process.MainWindowHandle -ne 0 -or $process.HasExited) { break }
}
if ($process.HasExited) {
    throw "Process exited early with code $($process.ExitCode)."
}

$script:hwnd = $process.MainWindowHandle
FocusWindow $hwnd
Start-Sleep -Milliseconds 1500

# Save the untouched document so later snapshots can be compared byte for byte.
SaveAndCopy 'baseline.map'

# Select a wall, switch to Move and drag the X axis of the 3D gizmo.
Click 615 640
Key 0x4D
MoveTo 900 340
Start-Sleep -Milliseconds 350
Capture (Join-Path $OutDir '1-move-gizmo.png')
Drag 671 584 640 620
MoveTo 900 340
Start-Sleep -Milliseconds 350
Capture (Join-Path $OutDir '2-moved.png')
SaveAndCopy 'moved.map'

# Undo and redo the move.
KeyCombo 0x11 0x5A
MoveTo 900 340
Start-Sleep -Milliseconds 350
Capture (Join-Path $OutDir '3-undone.png')
SaveAndCopy 'undone.map'

KeyCombo 0x11 0x59
MoveTo 900 340
Start-Sleep -Milliseconds 350
Capture (Join-Path $OutDir '4-redone.png')
SaveAndCopy 'redone.map'

# Return to the original brush, then rotate it with the X ring of the gizmo.
KeyCombo 0x11 0x5A
SaveAndCopy 'pre-rotate.map'
Key 0x52
MoveTo 900 340
Start-Sleep -Milliseconds 300
Capture (Join-Path $OutDir '5-rotate-gizmo.png')
Drag 742 547 707 499
MoveTo 900 340
Start-Sleep -Milliseconds 350
Capture (Join-Path $OutDir '6-rotated.png')
SaveAndCopy 'rotated.map'

KeyCombo 0x11 0x5A
MoveTo 900 340
Start-Sleep -Milliseconds 350
Capture (Join-Path $OutDir '7-rotation-undone.png')
SaveAndCopy 'rotation-undone.map'

Stop-Process -Id $process.Id -Force

$baseline = ReadMap 'baseline.map'
$moved = ReadMap 'moved.map'
$undone = ReadMap 'undone.map'
$redone = ReadMap 'redone.map'
$preRotate = ReadMap 'pre-rotate.map'
$rotated = ReadMap 'rotated.map'
$rotationUndone = ReadMap 'rotation-undone.map'

$checks = [ordered]@{
    'Move changed the map' = ($baseline -ne $moved)
    'Undo restored the move' = ($baseline -eq $undone)
    'Redo restored the move' = ($moved -eq $redone)
    'Move undo before rotation' = ($baseline -eq $preRotate)
    'Rotation changed the map' = ($preRotate -ne $rotated)
    'Undo restored the rotation' = ($preRotate -eq $rotationUndone)
}

$failed = 0
foreach ($entry in $checks.GetEnumerator()) {
    if ($entry.Value) {
        Write-Output "PASS: $($entry.Key)"
    } else {
        Write-Output "FAIL: $($entry.Key)"
        ++$failed
    }
}

Write-Output "Screenshots and map snapshots: $OutDir"
if ($failed -ne 0) {
    throw "$failed transform smoke check(s) failed."
}
Write-Output 'All transform smoke checks passed.'
