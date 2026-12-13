<#
.SYNOPSIS
Builds Pickaxe and runs the core tests.

.PARAMETER Configuration
Debug or Release. Defaults to Release.

.PARAMETER BuildDir
Build directory relative to the repository root. Defaults to "build".

.PARAMETER NoTests
Skip the CTest run after a successful build.
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$BuildDir = 'build',
    [switch]$NoTests
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$buildPath = Join-Path $root $BuildDir

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw 'CMake was not found in PATH. Install CMake 3.20 or newer.'
}

$configureArgs = @('-S', $root, '-B', $buildPath)
if (Get-Command ninja -ErrorAction SilentlyContinue) {
    $configureArgs += @('-G', 'Ninja')
}
$configureArgs += "-DCMAKE_BUILD_TYPE=$Configuration"

Write-Host "Configuring Pickaxe ($Configuration) in $buildPath" -ForegroundColor Cyan
& cmake @configureArgs
if ($LASTEXITCODE -ne 0) {
    throw "CMake configuration failed with exit code $LASTEXITCODE."
}

Write-Host 'Building Pickaxe' -ForegroundColor Cyan
& cmake --build $buildPath --config $Configuration
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE."
}

if (-not $NoTests) {
    Write-Host 'Running core tests' -ForegroundColor Cyan
    & ctest --test-dir $buildPath -C $Configuration --output-on-failure
    if ($LASTEXITCODE -ne 0) {
        throw "Tests failed with exit code $LASTEXITCODE."
    }
}

$exe = Join-Path $buildPath 'Pickaxe.exe'
Write-Host "Done. Run: $exe" -ForegroundColor Green
