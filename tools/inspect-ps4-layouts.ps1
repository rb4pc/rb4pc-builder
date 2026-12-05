param(
    [Parameter(Mandatory)][string]$Source,
    [Parameter(Mandatory)][string]$Output,
    [string]$XboxSource,
    [string]$SceneIndex
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $Source).Path
if (Test-Path -LiteralPath $Output) { throw "Report already exists: $Output" }
$files = @(Get-ChildItem -LiteralPath $root -Recurse -File -Filter '*.layout_ps4' | Sort-Object FullName)
$xbox = if ($XboxSource) { (Resolve-Path -LiteralPath $XboxSource).Path }
$scenePaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
if ($SceneIndex) {
    foreach ($path in Get-Content -LiteralPath $SceneIndex) { [void]$scenePaths.Add($path.Trim()) }
}
$scenePattern = [regex]::new('(?<=\x00)(?:[A-Za-z0-9_ .-]+/)+[A-Za-z0-9_ .-]+[.]scene(?=\x00)')
$rootMarker = [regex]::new('(?<=\x00)root\x00(?=StateGraphDriver\x00|RBBrutalMode\x00)')
$floatPattern = [Text.Encoding]::Latin1.GetString([byte[]](0,0,0,0,205,204,204,61,0,0,122,68,0,0,128,63,0,0,0,0,0,0,0,0,0,0,0,0,0,0,128,63,0,0,0,0,0,0,0,0,0,0,0,0,0,0,128,63,0,0,0,0,0,0,0,0,0,0,0,0))
if (!$files.Count) { throw 'No PS4 layout files found' }
$format = [regex]::new('^(?:[A-Za-z0-9_ .-]+/)+[A-Za-z0-9_ .-]+[.][A-Za-z0-9_]+$')
function Get-SceneStringOffset([string]$Data, [int]$Root, [uint32]$Index, [int]$End) {
    if ($Root -ge $End -or $Index -ge $End - $Root) { return $End }
    $offset = $Root
    for ($entry = 0; $entry -lt $Index -and $offset -lt $End; $entry++) {
        $terminator = $Data.IndexOf([char]0, $offset, $End - $offset)
        $offset = if ($terminator -ge 0) { $terminator + 1 } else { $End }
    }
    return $offset
}
$reports = foreach ($file in $files) {
    $bytes = [IO.File]::ReadAllBytes($file.FullName)
    $refs = for ($offset = 0; $offset + 4 -lt $bytes.Length; $offset++) {
        $length = [BitConverter]::ToUInt32($bytes, $offset)
        if ($length -lt 8 -or $length -gt 512 -or $length -gt $bytes.Length - $offset - 4) { continue }
        $value = [Text.Encoding]::ASCII.GetString($bytes, $offset + 4, $length)
        if ($format.IsMatch($value)) {
            [ordered]@{ lengthOffset = $offset; byteLength = $length; path = $value }
            $offset += 3 + [int]$length
        }
    }
    $prefix = for ($offset = 0; $offset -lt 20 -and $offset + 4 -le $bytes.Length; $offset += 4) {
        [BitConverter]::ToUInt32($bytes, $offset)
    }
    $symbols = foreach ($match in [regex]::Matches([Text.Encoding]::ASCII.GetString($bytes), 'Transform|UILayout|EntityHeader|SceneInstance')) {
        $offset = $match.Index
        if ($offset -lt 4 -or $offset + $match.Length + 8 -gt $bytes.Length -or
            [BitConverter]::ToUInt32($bytes, $offset - 4) -ne $match.Length) { continue }
        $end = $offset + $match.Length
        [ordered]@{
            name = $match.Value
            lengthOffset = $offset - 4
            followingWords = @([BitConverter]::ToUInt32($bytes, $end), [BitConverter]::ToUInt32($bytes, $end + 4))
        }
    }
    $text = [Text.Encoding]::Latin1.GetString($bytes)
    $sceneReferences = foreach ($match in $scenePattern.Matches($text)) {
        $archivePath = 'ps4/' + $match.Value + '_ps4'
        [ordered]@{
            offset = $match.Index
            path = $match.Value
            archivePath = $archivePath
            inArchive = if ($SceneIndex) { $scenePaths.Contains($archivePath) }
        }
    }
    $tableRoot = $rootMarker.Match($text)
    $sceneByOffset = @{}
    foreach ($reference in $sceneReferences) { $sceneByOffset[$reference.offset] = $reference }
    $tag = [Text.Encoding]::Latin1.GetString([byte[]](1, 0, 0, 0, 9, 67, 68, 215))
    $tuples = for ($record = $text.IndexOf($tag, [StringComparison]::Ordinal);
                   $record -ge 0; $record = $text.IndexOf($tag, $record + $tag.Length, [StringComparison]::Ordinal)) {
        if ($record -lt 48 -or $record + 40 -gt $bytes.Length) { continue }
        if ([BitConverter]::ToUInt32($bytes, $record - 12) -ne [uint32]::MaxValue -or
            [BitConverter]::ToUInt32($bytes, $record - 8) -ne [uint32]::MaxValue -or
            [BitConverter]::ToSingle($bytes, $record - 16) -ne 1) { continue }
        $parameters = @(0..3 | ForEach-Object { [BitConverter]::ToSingle($bytes, $record - 32 + 4 * $_) })
        if (@($parameters | Where-Object { ![single]::IsFinite($_) }).Count) { continue }
        $sceneIndexValue = [BitConverter]::ToUInt32($bytes, $record - 4)
        $sceneReference = $null
        $sceneString = $null
        if ($tableRoot.Success) {
            $entryOffset = Get-SceneStringOffset $text $tableRoot.Index $sceneIndexValue $record
            if ($entryOffset -lt $record) {
                $end = $text.IndexOf([char]0, $entryOffset, $record - $entryOffset)
                if ($end -ge 0) {
                    $sceneString = $text.Substring($entryOffset, $end - $entryOffset)
                    $sceneReference = $sceneByOffset[$entryOffset]
                }
            }
        }
        $maskLists = $null
        $maskOffset = $record + 32
        $firstCount = [BitConverter]::ToUInt32($bytes, $maskOffset)
        if ($firstCount -le [Math]::Floor(($bytes.Length - $maskOffset - 8) / 4)) {
            $secondOffset = $maskOffset + 4 + 4 * [int]$firstCount
            $secondCount = [BitConverter]::ToUInt32($bytes, $secondOffset)
            if ($secondCount -le [Math]::Floor(($bytes.Length - $secondOffset - 4) / 4)) {
                $maskLists = [ordered]@{
                    offset = $maskOffset
                    instanceIds = @(for ($i = 0; $i -lt $firstCount; $i++) {
                        [BitConverter]::ToUInt32($bytes, $maskOffset + 4 + 4 * $i)
                    })
                    dynamicScenes = @(for ($i = 0; $i -lt $secondCount; $i++) {
                        $index = [BitConverter]::ToUInt32($bytes, $secondOffset + 4 + 4 * $i)
                        $target = if ($tableRoot.Success) {
                            $sceneByOffset[(Get-SceneStringOffset $text $tableRoot.Index $index $record)]
                        }
                        [ordered]@{ sceneStringIndex = $index; sceneReference = $target }
                    })
                }
            }
        }
        [ordered]@{
            tagOffset = $record + 4
            valueOffset = $record - 32
            sceneStringIndex = $sceneIndexValue
            sceneString = $sceneString
            sceneReference = $sceneReference
            rawFloatValues = $parameters
            projectionRectCandidate = [ordered]@{
                offset = $record + 16
                values = @(0..3 | ForEach-Object { [BitConverter]::ToSingle($bytes, $record + 16 + 4 * $_) })
            }
            maskListCandidates = $maskLists
            followingWords = @([BitConverter]::ToUInt32($bytes, $record + 8), [BitConverter]::ToUInt32($bytes, $record + 12))
        }
    }
    $relative = [IO.Path]::GetRelativePath($root, $file.FullName).Replace('\', '/')
    $counterpart = $null
    if ($xbox) {
        $mapped = $relative -replace '^ps4/', 'xb1/' -replace '[.]layout_ps4$', '.layout_xb1'
        $path = Join-Path $xbox $mapped
        if (Test-Path -LiteralPath $path -PathType Leaf) {
            $xboxBytes = [IO.File]::ReadAllBytes($path)
            $counterpart = [ordered]@{
                path = $mapped
                bytes = $xboxBytes.Length
                byteIdentical = (Get-FileHash -LiteralPath $file.FullName).Hash -eq (Get-FileHash -LiteralPath $path).Hash
                floatPatternOffset = [Text.Encoding]::Latin1.GetString($xboxBytes).IndexOf($floatPattern, [StringComparison]::Ordinal)
            }
        }
    }
    [ordered]@{
        file = $relative
        bytes = $bytes.Length
        prefixWords = @($prefix)
        referenceCandidates = @($refs)
        sceneReferences = @($sceneReferences)
        lengthPrefixedSymbols = @($symbols)
        geometryCandidates = @($tuples)
        floatPatternOffset = [Text.Encoding]::Latin1.GetString($bytes).IndexOf($floatPattern, [StringComparison]::Ordinal)
        xboxCounterpart = $counterpart
    }
}
$report = [ordered]@{
    schemaVersion = 7
    referenceMethod = 'ASCII relative paths preceded by their exact little-endian byte length'
    geometryVerified = $false
    floatPattern = @(0, 0.1, 1000, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0)
    files = @($reports)
}
[IO.File]::WriteAllText($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output),
    ($report | ConvertTo-Json -Depth 8) + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))