param(
    [string]$Exe = (Join-Path $PSScriptRoot '..\build\Pickaxe.exe'),
    [string]$Map = (Join-Path $PSScriptRoot '..\examples\demo.map'),
    [string]$OutDir = (Join-Path $env:TEMP 'pickaxe_history')
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

if (Test-Path $OutDir) {
    Remove-Item $OutDir -Recurse -Force
}
New-Item -ItemType Directory -Path $OutDir | Out-Null
$workMap = Join-Path $OutDir 'test.map'
Copy-Item $Map $workMap

if (-not ('PickaxeHistoryInput' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxeHistoryInput {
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
    [PickaxeHistoryInput]::SetWindowPos($handle, [IntPtr](-1), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
    [PickaxeHistoryInput]::BringWindowToTop($handle) | Out-Null
    $foreground = [PickaxeHistoryInput]::GetForegroundWindow()
    $foregroundThread = [PickaxeHistoryInput]::GetWindowThreadProcessId($foreground, [IntPtr]::Zero)
    $currentThread = [PickaxeHistoryInput]::GetCurrentThreadId()
    [PickaxeHistoryInput]::AttachThreadInput($currentThread, $foregroundThread, $true) | Out-Null
    [PickaxeHistoryInput]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)
    [PickaxeHistoryInput]::SetForegroundWindow($handle) | Out-Null
    [PickaxeHistoryInput]::keybd_event(0x12, 0, 0x0002, [UIntPtr]::Zero)
    [PickaxeHistoryInput]::AttachThreadInput($currentThread, $foregroundThread, $false) | Out-Null
    [PickaxeHistoryInput]::SetWindowPos($handle, [IntPtr](-2), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
    Start-Sleep -Milliseconds 600
}

function MoveTo([int]$x, [int]$y) {
    $point = New-Object PickaxeHistoryInput+POINT
    $point.X = $x
    $point.Y = $y
    [PickaxeHistoryInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    [PickaxeHistoryInput]::SetCursorPos($point.X, $point.Y) | Out-Null
}

function Click([int]$x, [int]$y) {
    MoveTo $x $y
    Start-Sleep -Milliseconds 160
    [PickaxeHistoryInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 70
    [PickaxeHistoryInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 300
}

function Drag([int]$x1, [int]$y1, [int]$x2, [int]$y2) {
    MoveTo $x1 $y1
    Start-Sleep -Milliseconds 180
    [PickaxeHistoryInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 100
    $steps = 14
    for ($step = 1; $step -le $steps; $step++) {
        MoveTo ($x1 + [int](($x2 - $x1) * $step / $steps)) ($y1 + [int](($y2 - $y1) * $step / $steps))
        Start-Sleep -Milliseconds 26
    }
    Start-Sleep -Milliseconds 120
    [PickaxeHistoryInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 350
}

function Key([byte]$key) {
    [PickaxeHistoryInput]::keybd_event($key, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 70
    [PickaxeHistoryInput]::keybd_event($key, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 300
}

function DragCancel([int]$x1, [int]$y1, [int]$x2, [int]$y2) {
    MoveTo $x1 $y1
    Start-Sleep -Milliseconds 180
    [PickaxeHistoryInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 100
    $steps = 8
    for ($step = 1; $step -le $steps; $step++) {
        MoveTo ($x1 + [int](($x2 - $x1) * $step / $steps)) ($y1 + [int](($y2 - $y1) * $step / $steps))
        Start-Sleep -Milliseconds 26
    }
    Start-Sleep -Milliseconds 100
    Key 0x1B
    [PickaxeHistoryInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 350
}

function KeyCombo([byte]$modifier, [byte]$key) {
    [PickaxeHistoryInput]::keybd_event($modifier, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeHistoryInput]::keybd_event($key, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 70
    [PickaxeHistoryInput]::keybd_event($key, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeHistoryInput]::keybd_event($modifier, 0, 0x0002, [UIntPtr]::Zero)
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

# Baseline document.
SaveAndCopy 'baseline.map'

# Create a brush with the Box tool.
Click 516 47
Drag 600 210 660 250
SaveAndCopy 'created.map'

# Apply a real texture to the new brush.
Click 1117 220
KeyCombo 0x11 0x54
SaveAndCopy 'textured.map'

# Delete the brush, then undo and redo the deletion.
Key 0x2E
SaveAndCopy 'deleted.map'
KeyCombo 0x11 0x5A
SaveAndCopy 'delete-undone.map'
KeyCombo 0x11 0x59
SaveAndCopy 'delete-redone.map'

# Undo the deletion and the texture application.
KeyCombo 0x11 0x5A
KeyCombo 0x11 0x5A
SaveAndCopy 'texture-undone.map'

# Undo the creation.
KeyCombo 0x11 0x5A
SaveAndCopy 'creation-undone.map'

# Redo creation with Ctrl+Shift+Z, then redo the texture application.
[PickaxeHistoryInput]::keybd_event(0x11, 0, 0, [UIntPtr]::Zero)
[PickaxeHistoryInput]::keybd_event(0x10, 0, 0, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 60
[PickaxeHistoryInput]::keybd_event(0x5A, 0, 0, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 70
[PickaxeHistoryInput]::keybd_event(0x5A, 0, 0x0002, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 60
[PickaxeHistoryInput]::keybd_event(0x10, 0, 0x0002, [UIntPtr]::Zero)
[PickaxeHistoryInput]::keybd_event(0x11, 0, 0x0002, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 400
SaveAndCopy 'creation-redone.map'
KeyCombo 0x11 0x59
SaveAndCopy 'texture-redone.map'

# Escape must cancel an in-progress 2D move without changing the map.
Key 0x56
DragCancel 630 230 660 250
SaveAndCopy 'esc-cancelled.map'

Stop-Process -Id $process.Id -Force

$baseline = ReadMap 'baseline.map'
$created = ReadMap 'created.map'
$textured = ReadMap 'textured.map'
$deleted = ReadMap 'deleted.map'
$deleteUndone = ReadMap 'delete-undone.map'
$deleteRedone = ReadMap 'delete-redone.map'
$textureUndone = ReadMap 'texture-undone.map'
$creationUndone = ReadMap 'creation-undone.map'
$creationRedone = ReadMap 'creation-redone.map'
$textureRedone = ReadMap 'texture-redone.map'
$escCancelled = ReadMap 'esc-cancelled.map'

$checks = [ordered]@{
    'Create changed the map' = ($baseline -ne $created)
    'Apply texture changed the map' = ($created -ne $textured)
    'Delete removed the brush' = ($textured -ne $deleted)
    'Undo restored the deleted brush' = ($textured -eq $deleteUndone)
    'Redo removed the brush again' = ($deleted -eq $deleteRedone)
    'Undo restored the untextured brush' = ($created -eq $textureUndone)
    'Undo restored the original map' = ($baseline -eq $creationUndone)
    'Ctrl+Shift+Z restored the brush' = ($created -eq $creationRedone)
    'Redo restored the texture' = ($textured -eq $textureRedone)
    'Escape cancelled the 2D move' = ($textured -eq $escCancelled)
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

Write-Output "Map snapshots: $OutDir"
if ($failed -ne 0) {
    throw "$failed history smoke check(s) failed."
}
Write-Output 'All history smoke checks passed.'
