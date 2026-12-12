Add-Type -AssemblyName System.Drawing

$ErrorActionPreference = 'Stop'
$outputDirectory = Join-Path $PSScriptRoot 'textures'
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null

$size = 128
$random = New-Object System.Random 7331

function Clamp-Byte([double]$value) {
    if ($value -lt 0) { return 0 }
    if ($value -gt 255) { return 255 }
    return [int][Math]::Round($value)
}

function New-Texture([string]$name, [scriptblock]$paint) {
    $bitmap = New-Object System.Drawing.Bitmap $size, $size
    for ($y = 0; $y -lt $size; $y++) {
        for ($x = 0; $x -lt $size; $x++) {
            $color = & $paint $x $y
            $bitmap.SetPixel($x, $y, [System.Drawing.Color]::FromArgb(255,
                (Clamp-Byte $color[0]), (Clamp-Byte $color[1]), (Clamp-Byte $color[2])))
        }
    }
    $path = Join-Path $outputDirectory "$name.png"
    $bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bitmap.Dispose()
    Write-Output "Wrote $path"
}

New-Texture 'brick01' {
    param($x, $y)
    $row = [int][Math]::Floor($y / 32)
    $offset = if (($row % 2) -eq 0) { 0 } else { 32 }
    $brickX = (($x + $offset) % 64)
    $mortar = ($y % 32) -lt 3 -or $brickX -lt 3
    $noise = $random.Next(-9, 10)
    if ($mortar) {
        return @((69 + $noise * 0.4), (67 + $noise * 0.4), (63 + $noise * 0.4))
    }
    $brickRow = [int][Math]::Floor(($x + $offset) / 64)
    $variation = (($brickRow * 17 + $row * 29) % 23) - 11
    $baseR = 139 + $variation
    $baseG = 72 + [int]($variation * 0.55)
    $baseB = 51 + [int]($variation * 0.35)
    if (($y % 32) -lt 5 -or $brickX -lt 5) {
        $baseR += 18; $baseG += 13; $baseB += 10
    }
    if (($y % 32) -gt 28 -or $brickX -gt 60) {
        $baseR -= 24; $baseG -= 16; $baseB -= 12
    }
    return @(($baseR + $noise), ($baseG + $noise), ($baseB + $noise))
}

New-Texture 'concrete01' {
    param($x, $y)
    $noise = $random.Next(-13, 14)
    $coarse = $random.Next(-7, 8)
    $wave = [Math]::Sin($x * 0.19) * 4 + [Math]::Cos($y * 0.23) * 3
    $crack = 0
    if ((($x + $y * 2) % 97) -lt 2) { $crack = -22 }
    if ((($x * 2 - $y) % 131) -eq 0) { $crack = -16 }
    $base = 132 + $noise + $coarse + $wave + $crack
    return @($base, ($base + 2), ($base + 4))
}

New-Texture 'metal01' {
    param($x, $y)
    $streak = [Math]::Sin($y * 0.8) * 6 + [Math]::Sin($y * 3.1 + $x * 0.03) * 2
    $noise = $random.Next(-5, 6)
    $seam = ($y % 64) -lt 2 -or ($x % 64) -lt 2
    $rivet = 0
    foreach ($rx in @(16, 48, 80, 112)) {
        foreach ($ry in @(16, 48, 80, 112)) {
            $dx = $x - $rx
            $dy = $y - $ry
            if ($dx * $dx + $dy * $dy -le 9) { $rivet = 32 }
        }
    }
    if ($seam) {
        return @((47 + $noise), (51 + $noise), (56 + $noise))
    }
    $base = 93 + $streak + $noise + $rivet
    return @($base, ($base + 5), ($base + 9))
}

New-Texture 'wood01' {
    param($x, $y)
    $plank = [int][Math]::Floor($x / 32)
    $plankLine = ($x % 32) -lt 2
    $variation = (($plank * 19) % 21) - 10
    $grain = [Math]::Sin($y * 0.55 + $plank * 2.1) * 6 + [Math]::Sin($y * 1.7 + $x * 0.12) * 3
    $knot = 0
    $dx = $x - 46
    $dy = $y - 74
    if (($dx * $dx + $dy * $dy) -lt 24) { $knot = -26 }
    if ($plankLine) {
        return @((63 + $variation * 0.3), (44 + $variation * 0.2), 28)
    }
    $baseR = 139 + $variation + $grain
    $baseG = 93 + $variation + $grain * 0.7
    $baseB = 53 + $variation + $grain * 0.4
    return @(($baseR + $knot), ($baseG + $knot), ($baseB + $knot))
}

New-Texture 'floor01' {
    param($x, $y)
    $tile = ($x % 64) -lt 3 -or ($y % 64) -lt 3
    $noise = $random.Next(-8, 9)
    $variation = if ((([int][Math]::Floor($x / 64) + [int][Math]::Floor($y / 64)) % 2) -eq 0) { 8 } else { -6 }
    if ($tile) {
        return @((54 + $noise), (57 + $noise), (61 + $noise))
    }
    $base = 119 + $variation + $noise
    return @($base, ($base + 3), ($base + 6))
}

New-Texture 'crate01' {
    param($x, $y)
    $border = $x -lt 8 -or $x -ge 120 -or $y -lt 8 -or $y -ge 120
    $brace = [Math]::Abs($x - $y) -lt 6 -or [Math]::Abs(($x + $y) - 127) -lt 6
    $noise = $random.Next(-7, 8)
    if ($border) {
        $base = 95 + $noise
        return @(($base + 18), ($base + 2), ($base - 15))
    }
    if ($brace) {
        $base = 78 + $noise
        return @(($base + 12), $base, ($base - 12))
    }
    $plank = [int][Math]::Floor($y / 22)
    $line = -12 * (($y % 22) -lt 2)
    $grain = [Math]::Sin($y * 0.7 + $x * 0.05) * 4
    $baseR = 146 + $plank * 2 + $grain + $noise + $line
    $baseG = 102 + $plank + $grain * 0.7 + $noise + $line
    $baseB = 59 + $grain * 0.4 + $noise + $line
    return @($baseR, $baseG, $baseB)
}

Write-Output 'Texture generation complete.'
