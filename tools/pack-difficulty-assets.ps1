param(
    [Parameter(Mandatory)][string]$Assets,
    [Parameter(Mandatory)][string]$Builder,
    [Parameter(Mandatory)][string]$Output,
    [switch]$FullInterface,
    [switch]$FullGameplay,
    [ValidatePattern('^[A-Za-z0-9_.-]+\z')][string[]]$CoveredSong = @()
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $Assets).Path
$builderPath = (Resolve-Path -LiteralPath $Builder).Path
$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if (Test-Path -LiteralPath $outputPath) { throw "Output already exists: $outputPath" }

if ($FullGameplay) { $FullInterface = $true }

$shared = @(
    'fonts/nobel_regular_32/atlas.png'
    'fonts/nobel_regular_32/glyphs.txt'
    'fonts/nobel_regular_44/atlas.png'
    'fonts/nobel_regular_44/glyphs.txt'
    'gold_bar_top_ui.png'
    'header_background_ui.png'
)
$screens = [ordered]@{
    catalog = @('catalog.panel')
    difficulty = @('difficulty.panel') + $shared
}
if ($FullInterface) {
    $screens.catalog += @('song_list_albumborder_ui.png', 'album_generic_ui.png',
        'rows/row_default.png_pc', 'rows/row_focused.png_pc')
    $screens.result = $shared + @('results/result_guitar.png_pc', 'results/divider_ui.png')
    $coverDir = Join-Path $source 'covers'
    if (Test-Path -LiteralPath $coverDir -PathType Container) {
        $screens.catalog += @(Get-ChildItem -LiteralPath $coverDir -File -Filter '*.png_pc' |
            ForEach-Object { 'covers/' + $_.Name })
    }
    $screens.catalog += @($CoveredSong | ForEach-Object { "covers/$_.png_pc" })
} elseif ($CoveredSong.Count) {
    throw 'CoveredSong requires FullInterface'
}
if ($FullGameplay) {
    $screens.gameplay = @(
        'gameplay/track_surface.png_pc'
        'gameplay/fret_target.png_pc'
        'gameplay/performance_meter.png'
        'gameplay/multiplier.png_pc'
        'gameplay/overdrive_meter.png_pc'
        'gameplay/curves.txt'
        'gameplay/hit_flash.png_pc'
        'gameplay/scene_mesh.txt'
        'gameplay/scene_material.png'
    )
}
foreach ($panel in 'catalog', 'difficulty') {
    $descriptor = Join-Path $source "$panel.panel"
    if (!(Test-Path -LiteralPath $descriptor -PathType Leaf)) { continue }
    $pattern = '^RB4PC-' + $panel.ToUpperInvariant() + '-1 ([a-z0-9_.-]+[.]png_pc) '
    if ([IO.File]::ReadAllText($descriptor) -cnotmatch $pattern) {
        throw "Invalid texture reference in $panel.panel"
    }
    $screens[$panel] += $Matches[1]
}
$dependencies = @($screens.Values | ForEach-Object { $_ } | Sort-Object -Unique)
$missing = @($dependencies | Where-Object {
    !(Test-Path -LiteralPath (Join-Path $source $_) -PathType Leaf)
})
if ($missing.Count) {
    if (!$FullInterface) { throw "Missing difficulty dependencies: $($missing -join ', ')" }
    $details = foreach ($path in $missing) {
        $usedBy = @($screens.Keys | Where-Object { $screens[$_] -contains $path })
        "$path [$($usedBy -join ', ')]"
    }
    throw "Missing interface dependencies: $($details -join '; ')"
}

$parent = Split-Path -Parent $outputPath
[IO.Directory]::CreateDirectory($parent) | Out-Null
$temporary = Join-Path $parent ('.difficulty-' + [Guid]::NewGuid().ToString('N'))
$staged = Join-Path $temporary 'inputs'
$package = Join-Path $temporary 'package'
[IO.Directory]::CreateDirectory($package) | Out-Null

try {
    $inputs = @(foreach ($relativePath in $dependencies) {
        $file = Join-Path $staged $relativePath
        [IO.Directory]::CreateDirectory((Split-Path -Parent $file)) | Out-Null
        Copy-Item -LiteralPath (Join-Path $source $relativePath) -Destination $file
        $inputFile = [ordered]@{
            path = $relativePath
            bytes = (Get-Item -LiteralPath $file).Length
            sha256 = (Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant()
        }
        if ($FullInterface) {
            $inputFile['screens'] = @($screens.Keys | Where-Object { $screens[$_] -contains $relativePath })
        }
        $inputFile
    })

    & $builderPath $staged '--build-pc-archive' $package 'catalog'
    if ($LASTEXITCODE -ne 0) { throw "PC archive builder failed with exit code $LASTEXITCODE" }
    $archives = @(Get-ChildItem -LiteralPath $package -File | Sort-Object Name)
    if (!(Test-Path -LiteralPath (Join-Path $package 'catalog_pc.hdr') -PathType Leaf) -or
        !(Test-Path -LiteralPath (Join-Path $package 'catalog_pc_0.ark') -PathType Leaf)) {
        throw 'PC archive builder did not produce the expected HDR and ARK'
    }
    $manifest = [ordered]@{
        schemaVersion = 1
        inputs = $inputs
        archives = @(foreach ($file in $archives) {
            [ordered]@{
                path = $file.Name
                bytes = $file.Length
                sha256 = (Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant()
            }
        })
    }
    $manifestName = 'difficulty-manifest.json'
    if ($FullInterface) {
        $manifest.schemaVersion = 2
        $manifestName = 'interface-manifest.json'
    }
    $json = ($manifest | ConvertTo-Json -Depth 5) -replace "`r`n", "`n"
    [IO.File]::WriteAllText((Join-Path $package $manifestName), "$json`n", [Text.UTF8Encoding]::new($false))
    [IO.Directory]::Move($package, $outputPath)
} finally {
    $cleanup = (Resolve-Path -LiteralPath $temporary).Path
    if ([IO.Path]::GetDirectoryName($cleanup) -eq $parent -and
        [IO.Path]::GetFileName($cleanup) -match '^[.]difficulty-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $cleanup -Recurse -Force
    }
}
