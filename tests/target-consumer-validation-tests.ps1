param([Parameter(Mandatory = $true)][string]$ScriptPath)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = Join-Path (Join-Path $PSScriptRoot '..\build') ('target-validation-test-' + [Guid]::NewGuid().ToString('N'))
$package = Join-Path $root 'package'
$game = Join-Path $root 'game'
$evidence = Join-Path $root 'evidence'
$builder = Join-Path $root 'builder.exe'
$installed = Join-Path $game 'fixture_pc.hdr'

try {
    [IO.Directory]::CreateDirectory($package) | Out-Null
    [IO.Directory]::CreateDirectory($game) | Out-Null
    [IO.Directory]::CreateDirectory($evidence) | Out-Null
    [IO.File]::WriteAllBytes($builder, [byte[]](0))
    [IO.File]::WriteAllBytes($installed, [byte[]](1, 2, 3, 4))
    $hash = (Get-FileHash -LiteralPath $installed -Algorithm SHA256).Hash.ToLowerInvariant()
    $receipt = [ordered]@{
        schemaVersion = 2
        scope = 'manual-original-game-consumer-validation'
        packageDirectory = $package
        gameDirectory = $game
        preparedUtc = [DateTime]::UtcNow.ToString('o')
        files = @([ordered]@{ name = 'fixture_pc.hdr'; size = 4; sha256 = $hash })
        packageValidated = $true
        gameValidated = $false
        gameValidationStatus = 'not-tested'
        nativeConversionComplete = $false
    }
    [IO.File]::WriteAllText((Join-Path $evidence 'target-validation-receipt.json'),
        ($receipt | ConvertTo-Json -Depth 6), (New-Object Text.UTF8Encoding($false)))

    & $ScriptPath -Mode Collect -BuilderPath $builder -PackageDirectory $package `
        -GameDirectory $game -EvidenceDirectory $evidence -Outcome Blocked `
        -Observation 'No compatible headset was available.'
    $result = Get-Content -LiteralPath (Join-Path $evidence 'target-consumer-result.json') -Raw | ConvertFrom-Json
    if ($result.schemaVersion -ne 2 -or -not $result.packageValidated -or $result.gameValidated -or
        $result.gameValidationStatus -ne 'blocked' -or $result.provesOriginalGameAcceptance -or
        $result.nativeConversionComplete) {
        throw 'Blocked result did not preserve the package/game validation boundary.'
    }

    [IO.File]::WriteAllBytes($installed, [byte[]](1, 2, 3, 5))
    $rejected = $false
    try {
        & $ScriptPath -Mode Collect -BuilderPath $builder -PackageDirectory $package `
            -GameDirectory $game -EvidenceDirectory $evidence -Outcome Failed -Observation 'tamper probe'
    } catch {
        $rejected = $_.Exception.Message -like '*changed after deployment*'
    }
    if (-not $rejected) { throw 'Changed installed payload was not rejected before collection.' }
    Write-Output 'Target-consumer validation tests passed.'
} finally {
    if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
}