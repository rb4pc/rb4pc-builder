param(
    [Parameter(Mandatory = $true)][string]$CatalogPath,
    [Parameter(Mandatory = $true)][string]$IndependentReaderReportPath,
    [Parameter(Mandatory = $true)][string]$RebuiltIndependentReaderReportPath,
    [Parameter(Mandatory = $true)][string]$TargetReceiptPath,
    [Parameter(Mandatory = $true)][string]$TargetResultPath,
    [Parameter(Mandatory = $true)][string]$RebuiltPackageDirectory,
    [Parameter(Mandatory = $true)][string]$OutputPath
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Read-JsonFile([string]$Path, [string]$Label) {
    $full = [IO.Path]::GetFullPath($Path)
    if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { throw "$Label does not exist: $full" }
    try { return Get-Content -LiteralPath $full -Raw | ConvertFrom-Json }
    catch { throw "$Label is not valid JSON: $($_.Exception.Message)" }
}
function Get-Sha256([string]$Path) {
    $stream = [IO.File]::OpenRead([IO.Path]::GetFullPath($Path))
    try {
        $sha = [Security.Cryptography.SHA256]::Create()
        try { return [Convert]::ToHexString($sha.ComputeHash($stream)).ToLowerInvariant() }
        finally { $sha.Dispose() }
    } finally { $stream.Dispose() }
}
function Get-FileMap($Files, [string]$Label) {
    $map = @{}
    foreach ($file in @($Files)) {
        $name = [string]$file.name
        if ([string]::IsNullOrWhiteSpace($name) -or $map.ContainsKey($name)) { throw "$Label contains an empty or duplicate filename." }
        $hash = ([string]$file.sha256).ToLowerInvariant()
        if ($hash -notmatch '^[0-9a-f]{64}$' -or [long]$file.size -lt 0) { throw "$Label contains invalid size/hash evidence for $name." }
        $map[$name] = [ordered]@{ size = [long]$file.size; sha256 = $hash }
    }
    if ($map.Count -lt 2) { throw "$Label must describe at least one HDR and one ARK." }
    return $map
}
function Test-PhysicalFileMap([string]$Root, $Map, [string]$Label) {
    $fullRoot = [IO.Path]::GetFullPath($Root)
    if (-not (Test-Path -LiteralPath $fullRoot -PathType Container)) { throw "$Label directory does not exist: $fullRoot" }
    $verified = New-Object System.Collections.Generic.List[object]
    foreach ($name in ($Map.Keys | Sort-Object)) {
        $path = [IO.Path]::GetFullPath((Join-Path $fullRoot $name))
        if ([IO.Path]::GetDirectoryName($path) -ne $fullRoot) { throw "$Label filename escapes its directory: $name" }
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "$Label file is missing: $name" }
        $item = Get-Item -LiteralPath $path
        $hash = Get-Sha256 $path
        if ([long]$item.Length -ne [long]$Map[$name].size -or $hash -ne [string]$Map[$name].sha256) {
            throw "$Label physical file differs from its evidence: $name"
        }
        $verified.Add([ordered]@{ name = $name; size = [long]$item.Length; sha256 = $hash })
    }
    return $verified
}

$catalogFull = [IO.Path]::GetFullPath($CatalogPath)
$readerFull = [IO.Path]::GetFullPath($IndependentReaderReportPath)
$rebuiltReaderFull = [IO.Path]::GetFullPath($RebuiltIndependentReaderReportPath)
$receiptFull = [IO.Path]::GetFullPath($TargetReceiptPath)
$resultFull = [IO.Path]::GetFullPath($TargetResultPath)
$outputFull = [IO.Path]::GetFullPath($OutputPath)
if (Test-Path -LiteralPath $outputFull) { throw 'Output evidence report already exists.' }
$parent = [IO.Path]::GetDirectoryName($outputFull)
if (-not (Test-Path -LiteralPath $parent -PathType Container)) { throw 'Output parent directory does not exist.' }

$catalog = Read-JsonFile $catalogFull 'Catalog'
$reader = Read-JsonFile $readerFull 'Independent-reader report'
$rebuiltReader = Read-JsonFile $rebuiltReaderFull 'Rebuilt independent-reader report'
$receipt = Read-JsonFile $receiptFull 'Target receipt'
$result = Read-JsonFile $resultFull 'Target result'

if ([int]$catalog.schemaVersion -ne 2 -or [int]$catalog.songCount -lt 1 -or [int]$catalog.readySongCount -ne [int]$catalog.songCount) {
    throw 'Catalog does not prove that every packaged song is ready.'
}
$recordCount = 0
foreach ($song in @($catalog.songs)) {
    if (-not [bool]$song.ready -or -not [bool]$song.content.coreComplete) { throw "Catalog song is not core-complete: $($song.shortName)" }
    $recordCount += [int]$song.records
}
$required = @('compiledMoggDta','mogg','moggsong','rbmid','rbsong','songdata')
$reportedRequired = @($reader.requiredFamilies | ForEach-Object { [string]$_ } | Sort-Object)
if (($reportedRequired -join '|') -ne (($required | Sort-Object) -join '|')) { throw 'Independent-reader required-family contract differs from the pinned six-family contract.' }
if (-not [bool]$reader.allEntriesBounded -or -not [bool]$reader.independentReaderComplete -or @($reader.missingOrRejectedRequiredFamilies).Count -ne 0) {
    throw 'Independent-reader report does not accept every required family.'
}
if ([int]$reader.recordCount -ne $recordCount) { throw 'Catalog and independent-reader record counts differ.' }
$acceptedFamilies = @($reader.checks | Where-Object { [bool]$_.accepted } | ForEach-Object { [string]$_.family } | Sort-Object -Unique)
foreach ($family in $required) { if ($acceptedFamilies -notcontains $family) { throw "Independent reader lacks an accepted check for $family." } }
$rebuiltRequired = @($rebuiltReader.requiredFamilies | ForEach-Object { [string]$_ } | Sort-Object)
if (($rebuiltRequired -join '|') -ne (($required | Sort-Object) -join '|') -or -not [bool]$rebuiltReader.allEntriesBounded -or
    -not [bool]$rebuiltReader.independentReaderComplete -or @($rebuiltReader.missingOrRejectedRequiredFamilies).Count -ne 0) {
    throw 'Rebuilt independent-reader report does not accept every required family.'
}
if ([int]$rebuiltReader.recordCount -ne $recordCount) { throw 'Rebuilt independent-reader record count differs from the catalog.' }
$rebuiltAcceptedFamilies = @($rebuiltReader.checks | Where-Object { [bool]$_.accepted } | ForEach-Object { [string]$_.family } | Sort-Object -Unique)
foreach ($family in $required) { if ($rebuiltAcceptedFamilies -notcontains $family) { throw "Rebuilt independent reader lacks an accepted check for $family." } }
if (([string]$rebuiltReader.headerSha256).ToLowerInvariant() -ne ([string]$reader.headerSha256).ToLowerInvariant()) { throw 'Original and rebuilt independent-reader HDR hashes differ.' }
$assemblyNames = @($reader.assemblySha256.PSObject.Properties.Name | Sort-Object)
$rebuiltAssemblyNames = @($rebuiltReader.assemblySha256.PSObject.Properties.Name | Sort-Object)
if (($assemblyNames -join '|') -ne ($rebuiltAssemblyNames -join '|')) { throw 'Independent-reader assembly sets differ.' }
foreach ($name in $assemblyNames) {
    if (([string]$reader.assemblySha256.$name).ToLowerInvariant() -ne ([string]$rebuiltReader.assemblySha256.$name).ToLowerInvariant()) {
        throw "Independent-reader assembly hash differs: $name"
    }
}

if ([string]$receipt.scope -ne 'manual-original-game-consumer-validation') { throw 'Target receipt has the wrong scope.' }
if ([string]$result.scope -ne 'user-observed-original-game-consumer-result' -or [int]$result.schemaVersion -ne 2) { throw 'Target result has the wrong schema or scope.' }
$receiptFiles = Get-FileMap $receipt.files 'Target receipt'
$resultFiles = Get-FileMap $result.verifiedFiles 'Target result'
if ($receiptFiles.Count -ne $resultFiles.Count) { throw 'Receipt and target-result file counts differ.' }
foreach ($name in $receiptFiles.Keys) {
    if (-not $resultFiles.ContainsKey($name) -or $receiptFiles[$name].size -ne $resultFiles[$name].size -or
        $receiptFiles[$name].sha256 -ne $resultFiles[$name].sha256) { throw "Receipt/result evidence differs for $name." }
}
$sourceFiles = Test-PhysicalFileMap ([string]$receipt.packageDirectory) $receiptFiles 'Source package'
$installedFiles = Test-PhysicalFileMap ([string]$receipt.gameDirectory) $receiptFiles 'Installed package'
$rebuiltFiles = Test-PhysicalFileMap $RebuiltPackageDirectory $receiptFiles 'Rebuilt package'
$headers = @($receiptFiles.Keys | Where-Object { $_ -like '*_pc.hdr' })
$archives = @($receiptFiles.Keys | Where-Object { $_ -like '*_pc_*.ark' })
if ($headers.Count -ne 1 -or $archives.Count -lt 1) { throw 'Target evidence must contain one HDR and at least one ARK.' }
if ($receiptFiles[$headers[0]].sha256 -ne ([string]$reader.headerSha256).ToLowerInvariant()) { throw 'Installed HDR and independent-reader header hashes differ.' }
if (-not [bool]$result.packageValidated) { throw 'Target result does not affirm package validation.' }
$status = [string]$result.gameValidationStatus
if ($status -notin @('accepted','rejected','blocked')) { throw 'Target result has an unsupported game-validation status.' }
$gameValidated = [bool]$result.gameValidated
$provesAcceptance = [bool]$result.provesOriginalGameAcceptance
if (($status -eq 'accepted') -ne $gameValidated -or $gameValidated -ne $provesAcceptance) { throw 'Game-validation booleans disagree with the status.' }

$report = [ordered]@{
    schemaVersion = 1
    scope = 'composed-native-song-conversion-evidence'
    composedUtc = [DateTime]::UtcNow.ToString('o')
    songCount = [int]$catalog.songCount
    recordCount = $recordCount
    requiredFamilies = $required
    packageValidated = $true
    independentReaderValidated = $true
    rebuiltIndependentReaderValidated = $true
    installationHashesValidated = $true
    sourcePackageFilesValidated = $true
    installedFilesValidatedLive = $true
    deterministicRebuildValidated = $true
    gameValidated = $gameValidated
    gameValidationStatus = $status
    completionReviewReady = $gameValidated
    nativeConversionComplete = $false
    evidence = [ordered]@{
        catalogSha256 = Get-Sha256 $catalogFull
        independentReaderReportSha256 = Get-Sha256 $readerFull
        rebuiltIndependentReaderReportSha256 = Get-Sha256 $rebuiltReaderFull
        targetReceiptSha256 = Get-Sha256 $receiptFull
        targetResultSha256 = Get-Sha256 $resultFull
        sourcePackageFiles = $sourceFiles
        installedFiles = $installedFiles
        rebuiltPackageFiles = $rebuiltFiles
    }
}
$temporary = $outputFull + '.rb4pc-part'
if (Test-Path -LiteralPath $temporary) { throw 'Temporary output already exists.' }
try {
    [IO.File]::WriteAllText($temporary, ($report | ConvertTo-Json -Depth 8), (New-Object Text.UTF8Encoding($false)))
    $roundTrip = Get-Content -LiteralPath $temporary -Raw | ConvertFrom-Json
    if (-not [bool]$roundTrip.packageValidated -or [bool]$roundTrip.nativeConversionComplete -or [string]$roundTrip.gameValidationStatus -ne $status) {
        throw 'Composed report failed its semantic round-trip.'
    }
    [IO.File]::Move($temporary, $outputFull)
} catch {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
    throw
}
Write-Output "Composed conversion evidence: $outputFull"