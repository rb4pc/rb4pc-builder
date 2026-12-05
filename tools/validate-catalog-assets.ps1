param(
    [Parameter(Mandatory)][string]$Binaries,
    [Parameter(Mandatory)][string]$Header,
    [Parameter(Mandatory)][string]$WaveRecord,
    [Parameter(Mandatory)][string]$OwnTexture,
    [Parameter(Mandatory)][string]$Songs,
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9_-]+$')][string]$Song,
    [switch]$DifficultyCamera,
    [string]$TextureFamilySource,
    [Parameter(Mandatory)][string]$Output
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$bin = (Resolve-Path -LiteralPath $Binaries).Path
$sourceHeader = (Resolve-Path -LiteralPath $Header).Path
$texture = (Resolve-Path -LiteralPath $OwnTexture).Path
$library = (Resolve-Path -LiteralPath $Songs).Path
$familySource = if ($TextureFamilySource) { (Resolve-Path -LiteralPath $TextureFamilySource).Path }
$root = (New-Item -ItemType Directory -Path $Output).FullName
$assets = (New-Item -ItemType Directory -Path (Join-Path $root assets)).FullName
$converted = (New-Item -ItemType Directory -Path (Join-Path $root converted)).FullName
$duplicate = (New-Item -ItemType Directory -Path (Join-Path $root repacked)).FullName
$utf8 = [Text.UTF8Encoding]::new($false)

function Invoke-Check([string]$Name, [string]$Program, [string[]]$Arguments) {
    $log = Join-Path $root "$Name.log"
    & (Join-Path $bin $Program) @Arguments *> $log
    if ($LASTEXITCODE -ne 0) { throw "$Name failed. Inspect $log." }
    Write-Output "$Name passed"
}

Push-Location -LiteralPath $root
try {
    Invoke-Check texture-conversion rb4pc-texture-probe.exe @('--convert-pc', $texture, (Join-Path $converted 'accent.png_pc'))
    $pcTexture = Join-Path $converted 'accent.png_pc'
    Invoke-Check texture-mipmaps rb4pc-texture-probe.exe @($texture, $pcTexture)
    if (!(Select-String -LiteralPath (Join-Path $root 'texture-mipmaps.log') -SimpleMatch 'Payload compatible: yes' -Quiet)) {
        throw 'Converted texture mipmaps differ from the source'
    }
    if ($familySource) {
        $familyCount = @(Get-ChildItem -LiteralPath $familySource -Recurse -File -Filter '*.png_ps4').Count
        if (!$familyCount) { throw 'The texture family source has no PS4 textures' }
        $familyOutput = Join-Path $root 'texture-family-pc'
        $familyReport = Join-Path $root 'texture-family-verification.json'
        Invoke-Check family-convert RB4PCBuilder.exe @($familySource, '--convert-texture-batch', $familyOutput)
        Invoke-Check family-mipmaps RB4PCBuilder.exe @($familySource, '--verify-texture-batch', $familyOutput, $familyReport)
        $verified = Get-Content -LiteralPath $familyReport -Raw | ConvertFrom-Json
        if ($verified.verified -ne $familyCount -or @($verified.entries).Count -ne $familyCount) {
            throw 'The texture family includes inputs outside the verified conversion'
        }
        Invoke-Check family-pack RB4PCBuilder.exe @($familyOutput, '--build-pc-archive', $root, 'singlemip')
        $familyHeader = Join-Path $root 'singlemip_pc.hdr'
        $rendered = foreach ($entry in $verified.entries) {
            $path = 'pc/songs_download/singlemip/' + $entry.destination
            $renderLog = Join-Path $root 'texture-family-last-render.log'
            & (Join-Path $bin 'rb4pc-runtime-probe.exe') $familyHeader --render-texture $path *> $renderLog
            $renderExit = $LASTEXITCODE
            $lines = @(Get-Content -LiteralPath $renderLog | ForEach-Object { $_.Trim() })
            $checksum = @($lines | Select-String '^Framebuffer checksum: [1-9][0-9]*$')
            if ($renderExit -ne 0 -or $lines -cnotcontains 'Texture rendered: 256x256' -or $checksum.Count -ne 1) {
                throw "Could not verify the rendered family texture: $path. Inspect $renderLog."
            }
            "$path | $($checksum[0].Line)"
        }
        [IO.File]::WriteAllLines((Join-Path $root 'texture-family-render.log'), @($rendered), $utf8)
        Write-Output "family-render passed for $familyCount textures"
    }
    Invoke-Check wave-conversion rb4pc-forge-inspector.exe @($sourceHeader, '--convert-riff', $WaveRecord, '--destination', (Join-Path $converted 'preview.wav'))
    Copy-Item -LiteralPath (Join-Path $converted 'accent.png_pc'), (Join-Path $converted 'preview.wav') -Destination $assets
    [IO.File]::WriteAllText((Join-Path $assets 'catalog.panel'), "RB4PC-CATALOG-1 accent.png_pc 112" + [char]10, $utf8)
    [IO.File]::WriteAllText((Join-Path $assets 'difficulty.panel'), "RB4PC-CATALOG-1 accent.png_pc 96" + [char]10, $utf8)
    Invoke-Check pack RB4PCBuilder.exe @($assets, '--build-pc-archive', $root, 'catalog')
    Invoke-Check repack RB4PCBuilder.exe @($assets, '--build-pc-archive', $duplicate, 'catalog')
    foreach ($name in 'catalog_pc.hdr', 'catalog_pc_0.ark') {
        if ((Get-FileHash (Join-Path $root $name)).Hash -ne (Get-FileHash (Join-Path $duplicate $name)).Hash) {
            throw "Repacking changed $name"
        }
    }
    $catalog = Join-Path $root 'catalog_pc.hdr'
    $prefix = 'pc/songs_download/catalog'
    Invoke-Check texture-render rb4pc-runtime-probe.exe @($catalog, '--render-texture', "$prefix/accent.png_pc")
    Invoke-Check wave-playback rb4pc-audio-play.exe @($catalog, "$prefix/preview.wav")
    $selected = @($library, '--play', $Song, '--difficulty', 'EXPERT')
    Invoke-Check catalog-flow rb4pc-launcher.exe ($selected + '--probe-catalog-artwork')
    if (!(Select-String -LiteralPath (Join-Path $root 'catalog-flow.log') -SimpleMatch 'Difficulty mounted and rendered artwork' -Quiet)) {
        throw 'The launcher did not render the mounted difficulty panel'
    }
    if (!(Select-String -LiteralPath (Join-Path $root 'catalog-flow.log') -SimpleMatch 'Catalog mounted and rendered artwork before and after Quickplay' -Quiet)) {
        throw 'The launcher did not return to the mounted catalog after Quickplay'
    }
    $missingAssets = (New-Item -ItemType Directory -Path (Join-Path $root missing-assets)).FullName
    $missingArchive = (New-Item -ItemType Directory -Path (Join-Path $root missing-archive)).FullName
    [IO.File]::WriteAllText((Join-Path $missingAssets 'catalog.panel'), "RB4PC-CATALOG-1 missing.png_pc 112" + [char]10, $utf8)
    Invoke-Check missing-dependency-pack RB4PCBuilder.exe @($missingAssets, '--build-pc-archive', $missingArchive, 'catalog')
    $missingLog = Join-Path $root 'missing-dependency.log'
    Push-Location -LiteralPath $missingArchive
    try {
        & (Join-Path $bin 'rb4pc-launcher.exe') @selected --probe-catalog-artwork *> $missingLog
        if ($LASTEXITCODE -eq 0 -or !(Select-String -LiteralPath $missingLog -SimpleMatch 'pc/songs_download/catalog/missing.png_pc' -Quiet)) {
            throw 'The loader did not identify the missing catalog dependency'
        }
    } finally {
        Pop-Location
    }
    $replayDir = (New-Item -ItemType Directory -Path (Join-Path $root "replays/$Song")).FullName
    $quickplay = Join-Path $replayDir quickplay.replay
    Invoke-Check quickplay rb4pc-launcher.exe ($selected + @('--simulate-gip', '--record-replay', $quickplay))
    if (!(Select-String -LiteralPath (Join-Path $root 'quickplay.log') -Pattern '^Hits: [1-9][0-9]*$' -Quiet) -or
        !(Select-String -LiteralPath (Join-Path $root 'quickplay.log') -Pattern '^Misses: 0$' -Quiet)) {
        throw 'Quickplay did not finish the test chart'
    }
    Invoke-Check catalog-replay rb4pc-launcher.exe ($selected + '--probe-catalog-key')
    Invoke-Check quickplay-replay-audio rb4pc-launcher.exe ($selected + @('--probe-replay-audio', $quickplay))
    $practice = Join-Path $root practice.replay
    Invoke-Check practice rb4pc-launcher.exe ($selected + @('--simulate-gip', '--practice', '5', '7', '--speed', '75', '--loops', '1', '--record-replay', $practice))
    if (!(Select-String -LiteralPath (Join-Path $root 'practice.log') -Pattern 'hits=[1-9][0-9]* misses=0' -Quiet)) {
        throw 'Practice recorded no clean sequence of notes'
    }
    Invoke-Check practice-replay-audio rb4pc-launcher.exe ($selected + @('--probe-replay-audio', $practice))
    if ($DifficultyCamera) {
        $layoutPath = Join-Path $root 'difficulty.layout_ps4'
        $scenePath = Join-Path $root 'difficulty.scene_ps4'
        Invoke-Check difficulty-layout rb4pc-forge-inspector.exe @($sourceHeader, '--extract', 'ps4/ui/difficulty/difficulty.layout_ps4', '--destination', $layoutPath)
        Invoke-Check difficulty-scene rb4pc-forge-inspector.exe @($sourceHeader, '--extract', 'ps4/ui/difficulty/difficulty.scene_ps4', '--destination', $scenePath)
        $cameraRoot = Join-Path $root 'difficulty-camera'
        # Offsets belong to the verified PS4 difficulty records. The probe checks their structure.
        & (Join-Path $PSScriptRoot 'test-difficulty-layout-fields.ps1') -Layout $layoutPath -TagOffset 1530 `
            -Scene $scenePath -SceneTupleOffset 3724 -Texture $pcTexture -Songs $library -Song $Song -Binaries $bin -Output $cameraRoot
        $cameraReport = Get-Content -LiteralPath (Join-Path $cameraRoot 'report.json') -Raw | ConvertFrom-Json
        $bounds = @($cameraReport.cases | ForEach-Object { $_.renderedBounds -join ' ' })
        if (($bounds -join '|') -cne '1056 80 96 96|1043 78 96 96|1051 84 97 97|1056 93 96 96|1056 80 95 95') {
            throw 'Verified difficulty camera projection changed'
        }
        $rectRoot = Join-Path $root 'difficulty-projection-rect'
        & (Join-Path $PSScriptRoot 'test-difficulty-layout-fields.ps1') -Layout $layoutPath -TagOffset 1530 -ProjectionRect `
            -Texture $pcTexture -Songs $library -Song $Song -Binaries $bin -Output $rectRoot
        $rectReport = Get-Content -LiteralPath (Join-Path $rectRoot 'report.json') -Raw | ConvertFrom-Json
        $rectBounds = @($rectReport.cases | ForEach-Object { $_.renderedBounds -join ' ' })
        if (($rectBounds -join '|') -cne '1056 80 96 96|1068 80 96 96|1056 92 96 96|1050 80 108 96|1056 74 96 108') {
            throw 'Verified difficulty rectangle projection changed'
        }
    }
} finally {
    Pop-Location
}