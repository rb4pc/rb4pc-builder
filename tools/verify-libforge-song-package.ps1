param(
    [Parameter(Mandatory = $true)][string]$PackageHeader,
    [Parameter(Mandatory = $true)][string]$LibForgeDirectory,
    [Parameter(Mandatory = $true)][string]$ReportPath
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $PackageHeader -PathType Leaf)) { throw 'Package HDR does not exist.' }
if (-not (Test-Path -LiteralPath $LibForgeDirectory -PathType Container)) { throw 'LibForge directory does not exist.' }
if (Test-Path -LiteralPath $ReportPath) { throw 'Report destination already exists.' }

$assemblyNames = @('DtxCS.dll', 'GameArchives.dll', 'MidiCS.dll', 'LibOrbisPkg.dll', 'LibForge.dll')
$assemblyHashes = [ordered]@{}
foreach ($name in $assemblyNames) {
    $path = Join-Path $LibForgeDirectory $name
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing reader assembly: $name" }
    [Reflection.Assembly]::LoadFrom($path) | Out-Null
    $assemblyHashes[$name] = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
}

$headerPath = (Resolve-Path -LiteralPath $PackageHeader).Path
$packageDirectory = Split-Path -Parent $headerPath
$archive = [LibForge.Ark.Archive]::new($headerPath)
$arkStreams = New-Object System.Collections.Generic.List[System.IO.FileStream]
$arkStarts = New-Object System.Collections.Generic.List[long]
$totalOffset = [long]0
try {
    for ($index = 0; $index -lt $archive.arkNames.Length; ++$index) {
        $arkPath = Join-Path $packageDirectory $archive.arkNames[$index]
        if (-not (Test-Path -LiteralPath $arkPath -PathType Leaf)) { throw "Declared ARK is missing: $arkPath" }
        $actualSize = (Get-Item -LiteralPath $arkPath).Length
        if ($actualSize -ne $archive.arkSizes[$index]) { throw "Declared ARK size mismatch: $arkPath" }
        $arkStarts.Add($totalOffset)
        $arkStreams.Add([IO.File]::OpenRead($arkPath))
        $totalOffset += [long]$archive.arkSizes[$index]
    }
    function Read-EntryBytes($entry) {
        for ($index = 0; $index -lt $arkStreams.Count; ++$index) {
            $start = $arkStarts[$index]
            $end = $start + $arkStreams[$index].Length
            $entryEnd = [long]$entry.Offset + [long]$entry.Size
            if ($entry.Offset -ge $start -and $entryEnd -le $end) {
                $bytes = New-Object byte[] ([int]$entry.Size)
                $stream = $arkStreams[$index]
                $stream.Position = [long]$entry.Offset - $start
                $read = $stream.Read($bytes, 0, $bytes.Length)
                if ($read -ne $bytes.Length) { throw "Short ARK read for $($entry.Path)" }
                return ,$bytes
            }
        }
        throw "Record crosses or falls outside declared ARK bounds: $($entry.Path)"
    }
    function Find-Entry([string]$suffix) {
        $matches = @($archive.fileEntries | Where-Object { $_.Path.EndsWith($suffix, [StringComparison]::OrdinalIgnoreCase) })
        if ($matches.Count -ne 1) { throw "Expected exactly one $suffix record, found $($matches.Count)." }
        return $matches[0]
    }
    $checks = New-Object System.Collections.Generic.List[object]
    function Add-Check([string]$family, [string]$path, [bool]$accepted, [string]$detail) {
        $checks.Add([ordered]@{ family = $family; path = $path; accepted = $accepted; detail = $detail })
    }
    foreach ($spec in @(
        @{ Family = 'compiledMoggDta'; Suffix = '.mogg.dta_dta_pc'; Kind = 'dtb' },
        @{ Family = 'moggsong'; Suffix = '.moggsong_dta_pc'; Kind = 'dtb' },
        @{ Family = 'songdata'; Suffix = '.songdta_pc'; Kind = 'songdata' },
        @{ Family = 'rbmid'; Suffix = '.rbmid_pc'; Kind = 'rbmid' },
        @{ Family = 'rbsong'; Suffix = '.rbsong'; Kind = 'rbsong' }
    )) {
        $entry = $null
        try {
            $entry = Find-Entry $spec.Suffix
            $bytes = Read-EntryBytes $entry
            $stream = [IO.MemoryStream]::new($bytes, $false)
            switch ($spec.Kind) {
                'dtb' {
                    $encrypted = $false
                    $version = [DtxCS.DTX]::DtbVersion($stream, [ref]$encrypted)
                    $stream.Position = 0
                    $object = [DtxCS.DTX]::FromDtb($stream)
                    Add-Check $spec.Family $entry.Path $true "DtxCS accepted DTB v$version; encrypted=$encrypted; roots=$($object.Children.Count)"
                }
                'songdata' {
                    $object = [LibForge.SongData.SongDataReader]::ReadStream($stream)
                    Add-Check $spec.Family $entry.Path $true "LibForge accepted shortname=$($object.Shortname); songId=$($object.SongId)"
                }
                'rbmid' {
                    $object = [LibForge.Midi.RBMidReader]::ReadStream($stream)
                    Add-Check $spec.Family $entry.Path $true "LibForge accepted format=$($object.Format); lyricTracks=$($object.Lyrics.Length); midiTracks=$($object.MidiTracks.Length)"
                }
                'rbsong' {
                    $object = [LibForge.RBSong.RBSongResource]::new()
                    $object.Load($stream)
                    Add-Check $spec.Family $entry.Path $true "LibForge accepted version=$($object.Version); inlineLayers=$($object.InlineLayerNames.Length)"
                }
            }
            $stream.Dispose()
        } catch {
            Add-Check $spec.Family $(if ($null -eq $entry) { $spec.Suffix } else { $entry.Path }) $false $_.Exception.Message
        }
    }
    $moggEntry = $null
    try {
        $moggEntry = Find-Entry '.mogg'
        $moggBytes = Read-EntryBytes $moggEntry
        if ($moggBytes.Length -lt 4) { throw 'MOGG record is too short.' }
        Add-Check 'mogg' $moggEntry.Path $true "LibForge Archive accepted bounded record; payloadBytes=$($moggBytes.Length); no LibForge MOGG decoder API exists"
    } catch { Add-Check 'mogg' $(if ($null -eq $moggEntry) { '.mogg' } else { $moggEntry.Path }) $false $_.Exception.Message }

    $csvChecks = New-Object System.Collections.Generic.List[object]
    foreach ($entry in @($archive.fileEntries | Where-Object { $_.Path.EndsWith('.csv_pc', [StringComparison]::OrdinalIgnoreCase) })) {
        try {
            $bytes = Read-EntryBytes $entry
            $stream = [IO.MemoryStream]::new($bytes, $false)
            $csv = [LibForge.CSV.CsvData]::LoadFile($stream)
            $csvChecks.Add([ordered]@{ path = $entry.Path; accepted = $true; columns = $csv.headerRow.Length; rows = $csv.rows.Length })
            $stream.Dispose()
        } catch { $csvChecks.Add([ordered]@{ path = $entry.Path; accepted = $false; error = $_.Exception.Message }) }
    }

    $requiredFamilies = @('compiledMoggDta', 'mogg', 'moggsong', 'rbmid', 'rbsong', 'songdata')
    $acceptedFamilies = @($checks | Where-Object { $_.accepted } | ForEach-Object { $_.family })
    $missingOrRejected = @($requiredFamilies | Where-Object { $_ -notin $acceptedFamilies })
    $allEntriesBounded = $true
    foreach ($entry in $archive.fileEntries) {
        try { [void](Read-EntryBytes $entry) } catch { $allEntriesBounded = $false; break }
    }
    $complete = $missingOrRejected.Count -eq 0 -and $allEntriesBounded
    $report = [ordered]@{
        schemaVersion = 1
        consumer = 'LibForge/ForgeTool assemblies supplied by user'
        header = $headerPath
        headerSha256 = (Get-FileHash -LiteralPath $headerPath -Algorithm SHA256).Hash.ToLowerInvariant()
        assemblySha256 = $assemblyHashes
        archiveCount = $archive.arkNames.Length
        recordCount = $archive.fileEntries.Length
        allEntriesBounded = $allEntriesBounded
        requiredFamilies = $requiredFamilies
        missingOrRejectedRequiredFamilies = $missingOrRejected
        checks = $checks
        optionalCsvChecks = $csvChecks
        independentReaderComplete = $complete
        scope = 'tool-reader-acceptance-not-original-game-acceptance'
    }
    $json = $report | ConvertTo-Json -Depth 8
    $reportDirectory = Split-Path -Parent $ReportPath
    if ($reportDirectory -and -not (Test-Path -LiteralPath $reportDirectory)) { throw 'Report parent directory does not exist.' }
    [IO.File]::WriteAllText($ReportPath, $json + [Environment]::NewLine, (New-Object Text.UTF8Encoding($false)))
    if (-not $complete) { throw 'Independent LibForge reader did not accept all required families.' }
} finally { foreach ($stream in $arkStreams) { $stream.Dispose() } }