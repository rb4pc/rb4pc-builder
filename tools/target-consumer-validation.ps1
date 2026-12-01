param(
    [Parameter(Mandatory = $true)][ValidateSet('Prepare','Collect','Rollback')][string]$Mode,
    [Parameter(Mandatory = $true)][string]$BuilderPath,
    [Parameter(Mandatory = $true)][string]$PackageDirectory,
    [Parameter(Mandatory = $true)][string]$GameDirectory,
    [Parameter(Mandatory = $true)][string]$EvidenceDirectory,
    [ValidateSet('NotTested','Passed','Failed','Blocked')][string]$Outcome = 'NotTested',
    [string]$Observation = ''
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Get-NormalizedPath([string]$Path, [bool]$RequireContainer) {
    if ($RequireContainer -and -not (Test-Path -LiteralPath $Path -PathType Container)) {
        throw "Required directory does not exist: $Path"
    }
    return [IO.Path]::GetFullPath($Path)
}
function Get-ReceiptPath { return Join-Path $script:evidenceRoot 'target-validation-receipt.json' }
function Read-Receipt {
    $path = Get-ReceiptPath
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw 'Target-validation receipt does not exist.' }
    return Get-Content -LiteralPath $path -Raw | ConvertFrom-Json
}
function Assert-ReceiptIdentity($receipt) {
    if ($receipt.schemaVersion -notin @(1, 2) -or $receipt.scope -ne 'manual-original-game-consumer-validation') {
        throw 'Target-validation receipt has an unsupported schema or scope.'
    }
    if ([IO.Path]::GetFullPath([string]$receipt.gameDirectory) -ne $script:gameRoot) {
        throw 'Receipt game directory does not match the requested game directory.'
    }
}
function Test-InstalledFiles($receipt) {
    $verified = New-Object System.Collections.Generic.List[object]
    foreach ($file in $receipt.files) {
        $path = [IO.Path]::GetFullPath((Join-Path $script:gameRoot ([string]$file.name)))
        if ([IO.Path]::GetDirectoryName($path) -ne $script:gameRoot) { throw 'Receipt filename escapes the game directory.' }
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Installed validation file is missing: $path" }
        $item = Get-Item -LiteralPath $path
        $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($item.Length -ne [long]$file.size -or $hash -ne [string]$file.sha256) {
            throw "Installed validation file changed after deployment: $path"
        }
        $verified.Add([ordered]@{ name = [string]$file.name; size = [long]$item.Length; sha256 = $hash })
    }
    return $verified
}

$builder = [IO.Path]::GetFullPath($BuilderPath)
if (-not (Test-Path -LiteralPath $builder -PathType Leaf)) { throw 'RB4PCBuilder executable does not exist.' }
$packageRoot = Get-NormalizedPath $PackageDirectory $true
$gameRoot = Get-NormalizedPath $GameDirectory $true
$evidenceRoot = [IO.Path]::GetFullPath($EvidenceDirectory)
$script:gameRoot = $gameRoot
$script:evidenceRoot = $evidenceRoot

switch ($Mode) {
    'Prepare' {
        if (Test-Path -LiteralPath $evidenceRoot) { throw 'Evidence directory already exists.' }
        [IO.Directory]::CreateDirectory($evidenceRoot) | Out-Null
        try {
            $planPath = Join-Path $evidenceRoot 'install-plan.json'
            & $builder $packageRoot '--plan-song-install' $gameRoot $planPath
            if ($LASTEXITCODE -ne 0) { throw 'RB4PC install-plan command failed.' }
            $plan = Get-Content -LiteralPath $planPath -Raw | ConvertFrom-Json
            if ($plan.operationCount -lt 2 -or $plan.collisionCount -ne 0) { throw 'Target validation requires a collision-free ready package.' }
            & $builder $packageRoot '--install-song-packages' $gameRoot
            if ($LASTEXITCODE -ne 0) { throw 'RB4PC installation command failed.' }
            $files = New-Object System.Collections.Generic.List[object]
            foreach ($operation in $plan.operations) {
                $destination = [IO.Path]::GetFullPath([string]$operation.destination)
                if ([IO.Path]::GetDirectoryName($destination) -ne $gameRoot) { throw 'Install plan destination escapes the game directory.' }
                $hash = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
                if ($hash -ne [string]$operation.sha256) { throw 'Installed file hash differs from the plan.' }
                $files.Add([ordered]@{ name = [IO.Path]::GetFileName($destination); size = [long](Get-Item -LiteralPath $destination).Length; sha256 = $hash })
            }
            $receipt = [ordered]@{
                schemaVersion = 2
                scope = 'manual-original-game-consumer-validation'
                packageDirectory = $packageRoot
                gameDirectory = $gameRoot
                preparedUtc = [DateTime]::UtcNow.ToString('o')
                files = $files
                packageValidated = $true
                gameValidated = $false
                gameValidationStatus = 'not-tested'
                nativeConversionComplete = $false
            }
            [IO.File]::WriteAllText((Get-ReceiptPath), ($receipt | ConvertTo-Json -Depth 6), (New-Object Text.UTF8Encoding($false)))
            Write-Output "Prepared target validation: $(Get-ReceiptPath)"
        } catch {
            if (-not (Test-Path -LiteralPath (Get-ReceiptPath))) {
                foreach ($candidate in Get-ChildItem -LiteralPath $gameRoot -File -ErrorAction SilentlyContinue) {
                    if ($candidate.Name -like '*_pc.hdr' -or $candidate.Name -like '*_pc_*.ark') {
                        # Never remove files without a completed receipt; leave them visible for explicit review.
                    }
                }
            }
            throw
        }
    }
    'Collect' {
        $receipt = Read-Receipt
        Assert-ReceiptIdentity $receipt
        $verified = Test-InstalledFiles $receipt
        if ($Outcome -eq 'NotTested') { throw 'Collect requires Outcome Passed, Failed, or Blocked after an original-game test attempt.' }
        if ($Observation.Length -gt 1000) { throw 'Observation is limited to 1000 characters.' }
        if ($Outcome -eq 'Blocked' -and [string]::IsNullOrWhiteSpace($Observation)) {
            throw 'Blocked outcomes require a short observation describing the external blocker.'
        }
        $reportPath = Join-Path $evidenceRoot 'target-consumer-result.json'
        if (Test-Path -LiteralPath $reportPath) { throw 'Target-consumer result already exists.' }
        $report = [ordered]@{
            schemaVersion = 2
            scope = 'user-observed-original-game-consumer-result'
            collectedUtc = [DateTime]::UtcNow.ToString('o')
            outcome = $Outcome
            observation = $Observation
            verifiedFiles = $verified
            packageValidated = $true
            gameValidated = ($Outcome -eq 'Passed')
            gameValidationStatus = switch ($Outcome) {
                'Passed' { 'accepted' }
                'Failed' { 'rejected' }
                'Blocked' { 'blocked' }
            }
            provesOriginalGameAcceptance = ($Outcome -eq 'Passed')
            nativeConversionComplete = $false
        }
        [IO.File]::WriteAllText($reportPath, ($report | ConvertTo-Json -Depth 6), (New-Object Text.UTF8Encoding($false)))
        Write-Output "Collected target result: $reportPath"
    }
    'Rollback' {
        $receipt = Read-Receipt
        Assert-ReceiptIdentity $receipt
        $verified = Test-InstalledFiles $receipt
        $rollback = Join-Path $evidenceRoot 'rollback'
        if (Test-Path -LiteralPath $rollback) { throw 'Rollback directory already exists.' }
        [IO.Directory]::CreateDirectory($rollback) | Out-Null
        $moved = New-Object System.Collections.Generic.List[object]
        try {
            foreach ($file in $verified) {
                $source = Join-Path $gameRoot ([string]$file.name)
                $destination = Join-Path $rollback ([string]$file.name)
                [IO.File]::Move($source, $destination)
                $moved.Add([ordered]@{ source = $source; destination = $destination; sha256 = [string]$file.sha256 })
            }
        } catch {
            foreach ($item in ($moved | Select-Object -Reverse)) {
                if (Test-Path -LiteralPath $item.destination -PathType Leaf) { [IO.File]::Move($item.destination, $item.source) }
            }
            throw
        }
        $rollbackReport = [ordered]@{
            schemaVersion = 1
            rolledBackUtc = [DateTime]::UtcNow.ToString('o')
            recoverable = $true
            files = $moved
        }
        [IO.File]::WriteAllText((Join-Path $evidenceRoot 'rollback.json'), ($rollbackReport | ConvertTo-Json -Depth 6), (New-Object Text.UTF8Encoding($false)))
        Write-Output "Moved validation files to recoverable rollback directory: $rollback"
    }
}