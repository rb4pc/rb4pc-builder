param(
    [Parameter(Mandatory)][string]$Layout,
    [Parameter(Mandatory)][int]$TagOffset,
    [switch]$ProjectionRect,
    [string]$Scene,
    [int]$SceneTupleOffset,
    [Parameter(Mandatory)][string]$Texture,
    [Parameter(Mandatory)][string]$Songs,
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9_-]+$')][string]$Song,
    [Parameter(Mandatory)][string]$Binaries,
    [Parameter(Mandatory)][string]$Output
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$inputPath = (Resolve-Path -LiteralPath $Layout).Path
$texturePath = (Resolve-Path -LiteralPath $Texture).Path
$library = (Resolve-Path -LiteralPath $Songs).Path
$bin = (Resolve-Path -LiteralPath $Binaries).Path
$root = (New-Item -ItemType Directory -Path $Output).FullName
$original = [IO.File]::ReadAllBytes($inputPath)
$sourceHash = (Get-FileHash -LiteralPath $inputPath).Hash
$utf8 = [Text.UTF8Encoding]::new($false)
if ($TagOffset -lt 36 -or $TagOffset -gt $original.Length - 28 -or
    [BitConverter]::ToUInt32($original, $TagOffset) -ne 3611575049 -or
    [BitConverter]::ToUInt32($original, $TagOffset - 4) -ne 1 -or
    [BitConverter]::ToUInt32($original, $TagOffset - 16) -ne [uint32]::MaxValue -or
    [BitConverter]::ToUInt32($original, $TagOffset - 12) -ne [uint32]::MaxValue) {
    throw 'The supplied tag is not preceded by the expected four-float record'
}
if ($ProjectionRect -and $Scene) { throw 'Choose either the projection rectangle or the camera fields' }
$offset = if ($ProjectionRect) { $TagOffset + 12 } else { $TagOffset - 36 }
$increment = if ($ProjectionRect) { 0.125 } else { 16 }
$baseline = @(0..3 | ForEach-Object { [BitConverter]::ToSingle($original, $offset + $_ * 4) })
if ($baseline | Where-Object { ![single]::IsFinite($_) }) { throw 'Nonfinite baseline field' }
if ($ProjectionRect -and ($baseline -join ' ') -cne '0 0 1 1') {
    throw 'The difficulty projection rectangle does not match the expected neutral values'
}

$cameraEvidence = $null
if ($Scene) {
    $scenePath = (Resolve-Path -LiteralPath $Scene).Path
    $sceneBytes = [IO.File]::ReadAllBytes($scenePath)
    if ($SceneTupleOffset -lt 64 -or $SceneTupleOffset -gt $sceneBytes.Length - 148 -or
        $offset -lt 64 -or
        [Convert]::ToHexString($sceneBytes, $SceneTupleOffset - 64, 40) -cne [Convert]::ToHexString($original, $offset - 64, 40) -or
        [Convert]::ToHexString($sceneBytes, $SceneTupleOffset + 16, 12) -cne [Convert]::ToHexString($original, $offset + 16, 12)) {
        throw 'The scene and layout do not share the expected record structure'
    }
    $near = [BitConverter]::ToSingle($sceneBytes, $SceneTupleOffset + 92)
    $forward = @(0..2 | ForEach-Object { [BitConverter]::ToSingle($sceneBytes, $SceneTupleOffset + 112 + 4 * $_) })
    $right = @(0..2 | ForEach-Object { [BitConverter]::ToSingle($sceneBytes, $SceneTupleOffset + 100 + 4 * $_) })
    $up = @(0..2 | ForEach-Object { [BitConverter]::ToSingle($sceneBytes, $SceneTupleOffset + 124 + 4 * $_) })
    $sceneDistance = [BitConverter]::ToSingle($sceneBytes, $SceneTupleOffset + 12)
    $originErrors = @(0..2 | ForEach-Object {
        $target = [BitConverter]::ToSingle($sceneBytes, $SceneTupleOffset + 4 * $_)
        $stored = [BitConverter]::ToSingle($sceneBytes, $SceneTupleOffset + 136 + 4 * $_)
        [Math]::Abs($target - (1.1 * $sceneDistance + $near) * $forward[$_] - $stored)
    })
    $maxSceneError = ($originErrors | Measure-Object -Maximum).Maximum
    if (![double]::IsFinite($maxSceneError) -or $maxSceneError -ge 0.001) {
        throw 'The camera model does not reproduce the stored difficulty scene origin'
    }
    $cameraEvidence = [ordered]@{
        sceneSha256 = (Get-FileHash -LiteralPath $scenePath).Hash
        sceneTupleOffset = $SceneTupleOffset
        distanceOffset = $near
        forwardAxis = $forward
        projectionFocalLengthPixels = 1000
        maxSceneOriginAxisError = $maxSceneError
    }
}

# The reference widget and its focal length belong to the RB4PC test screen.
# The console scene provides the camera basis and the inferred origin model.
if ($cameraEvidence) {
    $referenceDepth = 1.1 * $baseline[3] + $near
    if ($referenceDepth -le 0) { throw 'The reference target is behind the camera' }
    $referenceOrigin = @(0..2 | ForEach-Object { $baseline[$_] - $referenceDepth * $forward[$_] })
}
$rect = @(1056, 80, 96, 96)
$launcher = Join-Path $bin 'rb4pc-launcher.exe'
$builder = Join-Path $bin 'RB4PCBuilder.exe'
$jobs = [Collections.Generic.List[object]]::new()
try {
    foreach ($field in -1..3) {
        $name = if ($field -lt 0) { 'baseline' } else { "float-$field" }
        $directory = (New-Item -ItemType Directory -Path (Join-Path $root $name)).FullName
        $assets = (New-Item -ItemType Directory -Path (Join-Path $directory assets)).FullName
        $copy = [byte[]]$original.Clone()
        $changed = $null
        if ($field -ge 0) {
            $changed = $offset + 4 * $field
            $replacement = [BitConverter]::GetBytes([single]($baseline[$field] + $increment))
            [Array]::Copy($replacement, 0, $copy, $changed, 4)
        }
        $copyPath = Join-Path $directory 'difficulty.layout_ps4'
        [IO.File]::WriteAllBytes($copyPath, $copy)
        $saved = [IO.File]::ReadAllBytes($copyPath)
        $changedBytes = 0
        for ($i = 0; $i -lt $original.Length; $i++) {
            if ($original[$i] -eq $saved[$i]) { continue }
            if ($field -lt 0 -or $i -lt $changed -or $i -ge $changed + 4) {
                throw "$name changed bytes outside the selected float"
            }
            $changedBytes++
        }
        if ($field -ge 0 -and !$changedBytes) { throw "$name did not change the selected float" }
        $cameraOrigin = if ($cameraEvidence) {
            $distance = [BitConverter]::ToSingle($saved, $offset + 12)
            @(0..2 | ForEach-Object {
                $target = [BitConverter]::ToSingle($saved, $offset + 4 * $_)
                $target - (1.1 * $distance + $near) * $forward[$_]
            })
        }
        if ($ProjectionRect) {
            $normalized = @(0..3 | ForEach-Object { [BitConverter]::ToSingle($saved, $offset + 4 * $_) })
            # Equal source and target aspect ratios make the horizontal correction 1.
            $projected = @(
                [int]($rect[0] + ($normalized[0] + 0.5 - 0.5 * $normalized[2]) * $rect[2])
                [int]($rect[1] + ($normalized[1] + 0.5 - 0.5 * $normalized[3]) * $rect[3])
                [int]($rect[2] * $normalized[2])
                [int]($rect[3] * $normalized[3])
            )
            $expected = [int[]]$rect.Clone()
            if ($field -ge 0) {
                $expected[$field] += 12
                if ($field -ge 2) { $expected[$field - 2] -= 6 }
            }
        } elseif ($cameraEvidence) {
            # Project a fixed world-space widget centered on the baseline target.
            $translation = @(0..2 | ForEach-Object { $referenceOrigin[$_] - $cameraOrigin[$_] })
            $projectedX = 0.0
            $projectedY = 0.0
            $depth = $referenceDepth
            foreach ($axis in 0..2) {
                $projectedX += $translation[$axis] * $right[$axis]
                $projectedY -= $translation[$axis] * $up[$axis]
                $depth += $translation[$axis] * $forward[$axis]
            }
            if (![double]::IsFinite($depth) -or $depth -le 0) { throw "Invalid camera depth for $name" }
            $scale = $referenceDepth / $depth
            $width = [Math]::Round($rect[2] * $scale)
            $height = [Math]::Round($rect[3] * $scale)
            $x = [Math]::Round($rect[0] + ($rect[2] - $width) / 2 + 1000 * $projectedX / $depth)
            $y = [Math]::Round($rect[1] + ($rect[3] - $height) / 2 + 1000 * $projectedY / $depth)
            $projected = @($x, $y, $width, $height)
            $expected = $projected
        } else {
            $projected = @(0..3 | ForEach-Object {
                $value = [BitConverter]::ToSingle($saved, $offset + $_ * 4)
                [int]($rect[$_] + [Math]::Round($value - $baseline[$_]))
            })
            $expected = [int[]]$rect.Clone()
            if ($field -ge 0) { $expected[$field] += 16 }
            if (($projected -join ' ') -cne ($expected -join ' ')) { throw "Unexpected projection for $name" }
        }
        Copy-Item -LiteralPath $texturePath -Destination (Join-Path $assets 'accent.png_pc')
        [IO.File]::WriteAllText((Join-Path $assets 'catalog.panel'), "RB4PC-CATALOG-1 accent.png_pc 112" + [char]10, $utf8)
        [IO.File]::WriteAllText((Join-Path $assets 'difficulty.panel'),
            "RB4PC-DIFFICULTY-1 accent.png_pc " + ($projected -join ' ') + [char]10, $utf8)
        & $builder $assets --build-pc-archive $directory catalog *> (Join-Path $directory 'pack.log')
        if ($LASTEXITCODE -ne 0) { throw "Could not pack $name" }
        $log = Join-Path $directory 'launcher.log'
        $errorLog = Join-Path $directory 'launcher.err'
        $arguments = @(('"' + $library + '"'), '--play', $Song, '--difficulty', 'EXPERT', '--probe-catalog-artwork')
        $process = Start-Process -FilePath $launcher -ArgumentList $arguments -WorkingDirectory $directory -WindowStyle Hidden -PassThru -RedirectStandardOutput $log -RedirectStandardError $errorLog
        $jobs.Add([pscustomobject]@{ Process = $process; Log = $log; ErrorLog = $errorLog; Name = $name; Expected = $expected; Offset = $changed; ChangedBytes = $changedBytes; CameraOrigin = $cameraOrigin })
    }
    $report = foreach ($job in $jobs) {
        if (!$job.Process.WaitForExit(30000)) { throw "Launcher timed out for $($job.Name)" }
        if ($job.Process.ExitCode -ne 0) { throw "Launcher failed for $($job.Name). See $($job.ErrorLog)" }
        $matches = @(Select-String -LiteralPath $job.Log -Pattern '^Difficulty pixels: (\d+ \d+ \d+ \d+)$')
        if ($matches.Count -ne 1 -or $matches[0].Matches[0].Groups[1].Value -cne ($job.Expected -join ' ') -or
            !(Select-String -LiteralPath $job.Log -SimpleMatch 'Catalog mounted and rendered artwork before and after Quickplay' -Quiet)) {
            throw "Framebuffer verification failed for $($job.Name). See $($job.Log)"
        }
        [ordered]@{ case = $job.Name; changedFloatOffset = $job.Offset; changedBytes = $job.ChangedBytes; renderedBounds = $job.Expected; modeledCameraOrigin = $job.CameraOrigin }
    }
    if ((Get-FileHash -LiteralPath $inputPath).Hash -ne $sourceHash) { throw 'Source layout changed' }
    $result = [ordered]@{ originalSha256 = $sourceHash; nativeSemanticsVerified = $false; tagOffset = $TagOffset; projectionRect = [bool]$ProjectionRect; increment = $increment; cameraEvidence = $cameraEvidence; cases = @($report) }
    $path = Join-Path $root 'report.json'
    [IO.File]::WriteAllText($path, ($result | ConvertTo-Json -Depth 6) + [Environment]::NewLine, $utf8)
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw 'Report is missing' }
    Get-Item -LiteralPath $path
} finally {
    foreach ($job in $jobs) {
        if (!$job.Process.HasExited) { Stop-Process -InputObject $job.Process -Force }
    }
}