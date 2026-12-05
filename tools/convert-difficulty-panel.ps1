param(
    [Parameter(Mandatory)][string]$Layout,
    [Parameter(Mandatory)][int]$TagOffset,
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9_.-]+[.]png_pc\z')][string]$TextureName,
    [Parameter(Mandatory)][string]$Output
)

$ErrorActionPreference = 'Stop'
$bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Layout).Path)
if ($TagOffset -lt 36 -or $TagOffset -gt $bytes.Length - 28 -or
    [BitConverter]::ToUInt32($bytes, $TagOffset) -ne 3611575049 -or
    [BitConverter]::ToUInt32($bytes, $TagOffset - 4) -ne 1 -or
    [BitConverter]::ToUInt32($bytes, $TagOffset - 16) -ne [uint32]::MaxValue -or
    [BitConverter]::ToUInt32($bytes, $TagOffset - 12) -ne [uint32]::MaxValue) {
    throw 'The supplied offset does not identify a supported scene instance record'
}

$text = [Text.Encoding]::Latin1.GetString($bytes, 0, $TagOffset)
$table = $text.IndexOf("root" + [char]0 + "StateGraphDriver" + [char]0, [StringComparison]::Ordinal)
$sceneIndex = [BitConverter]::ToUInt32($bytes, $TagOffset - 8)
if ($table -lt 0) { throw 'Difficulty scene string table not found' }
$strings = $text.Substring($table).Split([char]0)
if ($sceneIndex -ge $strings.Count -or $strings[$sceneIndex] -cne 'ui/difficulty/difficulty.scene') {
    throw 'The scene instance does not reference the difficulty scene'
}

$rect = @(0..3 | ForEach-Object { [BitConverter]::ToSingle($bytes, $TagOffset + 12 + 4 * $_) })
if ($rect | Where-Object { ![single]::IsFinite($_) }) { throw 'Nonfinite projection field' }

# Project against the authored 96x96 RB4PC widget at matching aspect.
$x = [Math]::Round(1056 + ($rect[0] + 0.5 - 0.5 * $rect[2]) * 96)
$y = [Math]::Round(80 + ($rect[1] + 0.5 - 0.5 * $rect[3]) * 96)
$width = [Math]::Round(96 * $rect[2])
$height = [Math]::Round(96 * $rect[3])
if ($x -lt 980 -or $x -gt 1248 -or $y -lt 64 -or $y -gt 400 -or
    $width -lt 32 -or $width -gt 128 -or $height -lt 32 -or $height -gt 128 -or
    $width -gt 1280 - $x) {
    throw 'Projected rectangle does not fit the RB4PC difficulty artwork bounds'
}

$path = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$descriptor = "RB4PC-DIFFICULTY-1 $TextureName $([int]$x) $([int]$y) $([int]$width) $([int]$height)`n"
$stream = [IO.File]::Open($path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try {
    $encoded = [Text.UTF8Encoding]::new($false).GetBytes($descriptor)
    $stream.Write($encoded, 0, $encoded.Length)
} finally {
    $stream.Dispose()
}
