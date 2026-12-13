param(
    [string]$Exe = '.\build\Pickaxe.exe',
    [string]$Map = 'examples/demo.map',
    [string]$OutPrefix = (Join-Path $env:TEMP 'pickaxe_interact')
)

Add-Type -AssemblyName System.Drawing

if (-not ('PickaxeInput' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxeInput {
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
}
"@
}

function Capture([string]$path) {
    $rect = New-Object PickaxeInput+RECT
    [PickaxeInput]::GetClientRect($hwnd, [ref]$rect) | Out-Null
    $point = New-Object PickaxeInput+POINT
    [PickaxeInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    $width = $rect.Right - $rect.Left
    $height = $rect.Bottom - $rect.Top
    $bitmap = New-Object System.Drawing.Bitmap $width, $height
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size)
    $bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose()
    $bitmap.Dispose()
    Write-Output "Saved $path"
}

function MoveTo([int]$x, [int]$y) {
    $point = New-Object PickaxeInput+POINT
    $point.X = $x
    $point.Y = $y
    [PickaxeInput]::ClientToScreen($hwnd, [ref]$point) | Out-Null
    [PickaxeInput]::SetCursorPos($point.X, $point.Y) | Out-Null
}

function Click([int]$x, [int]$y) {
    MoveTo $x $y
    Start-Sleep -Milliseconds 120
    [PickaxeInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 180
}

function Drag([int]$x1, [int]$y1, [int]$x2, [int]$y2) {
    MoveTo $x1 $y1
    Start-Sleep -Milliseconds 120
    [PickaxeInput]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    $steps = 12
    for ($step = 1; $step -le $steps; $step++) {
        $x = $x1 + [int](($x2 - $x1) * $step / $steps)
        $y = $y1 + [int](($y2 - $y1) * $step / $steps)
        MoveTo $x $y
        Start-Sleep -Milliseconds 24
    }
    Start-Sleep -Milliseconds 100
    [PickaxeInput]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 250
}

function KeyCombo([byte]$modifier, [byte]$key) {
    [PickaxeInput]::keybd_event($modifier, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeInput]::keybd_event($key, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeInput]::keybd_event($key, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
    [PickaxeInput]::keybd_event($modifier, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 200
}

$arguments = @()
if ($Map) { $arguments += $Map }
$process = Start-Process -FilePath $Exe -ArgumentList $arguments -PassThru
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
[PickaxeInput]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 1800

# Select the Box tool.
Click 516 47
Start-Sleep -Milliseconds 300

# Drag a new 80x60 box in the Top view.
Drag 470 200 550 260
Start-Sleep -Milliseconds 400
Capture "$OutPrefix-1-created.png"

# Pick the brick texture in the browser.
Click 1117 220
Start-Sleep -Milliseconds 300

# Apply the active texture to all faces of the selected brush.
KeyCombo 0x11 0x54
Start-Sleep -Milliseconds 400
Capture "$OutPrefix-2-textured.png"

[PickaxeInput]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 800
if (-not $process.HasExited) {
    # The change guard modal may be open; this smoke test intentionally
    # discards the scratch edits instead of saving over the demo map.
    Stop-Process -Id $process.Id -Force
}
Write-Output "Done."
