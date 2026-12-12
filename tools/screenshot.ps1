param(
    [string]$Exe = '.\build\Pickaxe.exe',
    [string]$Map = 'examples/demo.map',
    [string]$Out = (Join-Path $env:TEMP 'pickaxe_shot.png'),
    [int]$WaitMs = 2200
)

Add-Type -AssemblyName System.Drawing

if (-not ('PickaxeShot' -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PickaxeShot {
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
}
"@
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
$hwnd = $process.MainWindowHandle
Write-Output "HWND=$hwnd"
[PickaxeShot]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds $WaitMs

$rect = New-Object PickaxeShot+RECT
[PickaxeShot]::GetClientRect($hwnd, [ref]$rect) | Out-Null
$point = New-Object PickaxeShot+POINT
[PickaxeShot]::ClientToScreen($hwnd, [ref]$point) | Out-Null
$width = $rect.Right - $rect.Left
$height = $rect.Bottom - $rect.Top
Write-Output "Client=$($point.X),$($point.Y) ${width}x${height}"

$bitmap = New-Object System.Drawing.Bitmap $width, $height
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size)
$bitmap.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$graphics.Dispose()
$bitmap.Dispose()
Write-Output "Saved $Out"

[PickaxeShot]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
Start-Sleep -Seconds 1
if (-not $process.HasExited) {
    Stop-Process -Id $process.Id -Force
}
