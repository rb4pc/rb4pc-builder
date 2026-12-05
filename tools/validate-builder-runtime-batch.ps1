param(
    [Parameter(Mandatory)][string]$Manifest,
    [Parameter(Mandatory)][string]$Builder,
    [Parameter(Mandatory)][string]$Launcher,
    [Parameter(Mandatory)][string]$Output,
    [switch]$RequirePass
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$manifestPath = (Resolve-Path -LiteralPath $Manifest).Path
$manifestDirectory = Split-Path -Parent $manifestPath
$builderPath = (Resolve-Path -LiteralPath $Builder).Path
$launcherPath = (Resolve-Path -LiteralPath $Launcher).Path
$outputDirectory = (New-Item -ItemType Directory -Path $Output).FullName
$cases = @(Import-Csv -LiteralPath $manifestPath)
if (!$cases.Count) { throw 'The batch manifest contains no cases' }

function Get-InputPath([string]$Path) {
    if ([IO.Path]::IsPathRooted($Path)) { return $Path }
    return Join-Path $manifestDirectory $Path
}

function Invoke-Stage([string]$Program, [string[]]$Arguments, [string]$LogPath) {
    & $Program @Arguments *> $LogPath
    return $LASTEXITCODE
}

$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$report = foreach ($case in $cases) {
    if ($case.Name -notmatch '^[a-z0-9-]+$' -or !$seen.Add($case.Name)) {
        throw "Case names must be unique lowercase identifiers: $($case.Name)"
    }
    $working = (New-Item -ItemType Directory -Path (Join-Path $outputDirectory $case.Name)).FullName
    $row = [ordered]@{
        Name = $case.Name
        Instrument = if ($case.Instrument) { $case.Instrument.ToUpperInvariant() } else { 'GUITAR' }
        ExpectedFailure = $case.ExpectedFailure
        Status = 'Failed'
        Build = 'Not run'
        Open = 'Not run'
        Practice = 'Not run'
        Quickplay = 'Not run'
        Record = 'Not run'
        Replay = 'Not run'
        Detail = ''
    }
    $stage = 'Build'
    Push-Location -LiteralPath $working
    try {
        if ($row.Instrument -notin 'GUITAR', 'BASS', 'DRUMS') { throw 'Unknown instrument' }
        $speed = if ($case.PracticeSpeed) { $case.PracticeSpeed } else { '75' }
        if ($speed -notin '50', '75', '100') { throw 'Unknown Practice speed' }
        if ($case.ExpectedFailure -and $case.ExpectedFailure -notin 'Build', 'Open') {
            throw 'ExpectedFailure must name Build or Open'
        }
        if ($case.Songs) {
            $songs = Get-InputPath $case.Songs
            $row.Build = 'Historical'
        } else {
            $assembled = Join-Path $working 'assembled'
            $errorLog = Join-Path $working 'build.log'
            $buildArgs = @((Get-InputPath $case.Ini), '--assemble-native-song', (Get-InputPath $case.Midi),
                           (Get-InputPath $case.Mogg), (Get-InputPath $case.Mix), $assembled)
            $code = Invoke-Stage $builderPath $buildArgs $errorLog
            if ($code -ne 0) {
                $row.Build = 'Failed'
                $row.Detail = (Get-Content -LiteralPath $errorLog -Tail 1 | Out-String).Trim()
            } else {
                $row.Build = 'Passed'
                $songs = Join-Path $assembled 'songs'
            }
        }
        if ($row.Build -in 'Historical', 'Passed') {
            $name = $case.Song
            if (!$name) {
                $packages = @(Get-ChildItem -LiteralPath $songs -Directory)
                if ($packages.Count -ne 1) { throw 'Specify Song when a library has multiple packages' }
                $name = $packages[0].Name
            }
            $stage = 'Open'
            $code = Invoke-Stage $launcherPath @($songs, '--validate-library-launch') (Join-Path $working 'open.log')
            $row.Open = if ($code -eq 0) { 'Passed' } else { 'Failed' }
            if ($row.Open -eq 'Failed') {
                $details = Select-String -LiteralPath (Join-Path $working 'open.log') -SimpleMatch ' | ERROR | '
                if ($details) { $row.Detail = ($details.Line -join ' / ') }
            }
            if ($row.Open -eq 'Passed') {
                $stage = 'Practice'
                $practiceArgs = @($songs, '--play', $name, '--instrument', $row.Instrument, '--difficulty', $case.Difficulty, '--simulate-gip',
                                  '--practice', $case.Start, $case.End, '--speed', $speed, '--loops', '1')
                $practiceLog = Join-Path $working 'practice.log'
                $code = Invoke-Stage $launcherPath $practiceArgs $practiceLog
                $row.Practice = if ($code -eq 0 -and (Select-String -LiteralPath $practiceLog -Quiet -Pattern 'hits=[1-9]\d* misses=0')) {
                    'Passed'
                } else { 'Failed' }

                $stage = 'Quickplay'
                $quickplayLog = Join-Path $working 'quickplay.log'
                $trace = Join-Path $working "replays/$name/quickplay.replay"
                New-Item -ItemType Directory -Path (Split-Path -Parent $trace) -Force | Out-Null
                $playArgs = @($songs, '--play', $name, '--instrument', $row.Instrument, '--difficulty', $case.Difficulty)
                $code = Invoke-Stage $launcherPath ($playArgs + @('--simulate-gip', '--record-replay', $trace)) $quickplayLog
                $row.Quickplay = if ($code -eq 0 -and (Select-String -LiteralPath $quickplayLog -Quiet -Pattern '^Hits: [1-9]\d*$') -and
                    (Select-String -LiteralPath $quickplayLog -Quiet -Pattern '^Misses: 0$')) {
                    'Passed'
                } else { 'Failed' }
                if ($row.Quickplay -eq 'Passed') {
                    $chartPattern = '^' + [regex]::Escape("$name | PART $($row.Instrument) $($case.Difficulty) | chords=") + '(\d+)$'
                    $chart = Select-String -LiteralPath (Join-Path $working 'open.log') -Pattern $chartPattern | Select-Object -First 1
                    $hits = Select-String -LiteralPath $quickplayLog -Pattern '^Hits: (\d+)$' | Select-Object -First 1
                    if (!$chart -or !$hits -or $chart.Matches[0].Groups[1].Value -ne $hits.Matches[0].Groups[1].Value) {
                        $row.Quickplay = 'Failed'
                        $row.Detail = 'Quickplay hit count did not equal the imported chart count'
                    }
                }
                if ($row.Quickplay -eq 'Passed') {
                    $source = Select-String -LiteralPath $quickplayLog -Pattern '^Audio source seconds: ([0-9.]+)$' | Select-Object -First 1
                    $elapsed = Select-String -LiteralPath $quickplayLog -Pattern '^Audio elapsed seconds: ([0-9.]+)$' | Select-Object -First 1
                    if (!$source -or !$elapsed -or [Math]::Abs([double]$source.Matches[0].Groups[1].Value -
                        [double]$elapsed.Matches[0].Groups[1].Value) -gt 1) {
                        $row.Quickplay = 'Failed'
                        $row.Detail = 'Quickplay did not preserve full audio duration within one second'
                    }
                }
                if ($row.Quickplay -eq 'Passed') {
                    $stage = 'Record'
                    $recordLog = Join-Path $working 'record-reopen.log'
                    $code = Invoke-Stage $launcherPath ($playArgs + '--check-record') $recordLog
                    $scoreLine = Select-String -LiteralPath $quickplayLog -Pattern '^Score: (\d+)\s*$' | Select-Object -First 1
                    $expectedScore = if ($scoreLine) { $scoreLine.Matches[0].Groups[1].Value }
                    $matchedRecord = $expectedScore -and (Select-String -LiteralPath $recordLog -Quiet -Pattern "^Record score=$expectedScore ")
                    $row.Record = if ($code -eq 0 -and $matchedRecord) { 'Passed' } else { 'Failed' }
                    $stage = 'Replay'
                    $replayLog = Join-Path $working 'replay-reopen.log'
                    $code = Invoke-Stage $launcherPath ($playArgs + '--probe-catalog-replay') $replayLog
                    $row.Replay = if ($code -eq 0 -and (Select-String -LiteralPath $replayLog -Quiet -Pattern "score=$expectedScore verified")) {
                        'Passed'
                    } else { 'Failed' }
                }
            }
            foreach ($stage in 'Open', 'Practice', 'Quickplay', 'Record', 'Replay') {
                if ($row[$stage] -eq 'Failed') {
                    if (!$row.Detail) { $row.Detail = "$stage failed. See the case directory." }
                    break
                }
            }
        }
    } catch {
        $row.Detail = $_.Exception.Message
        $row[$stage] = 'Failed'
    } finally {
        Pop-Location
    }
    if ($case.ExpectedFailure) {
        $reasonMatches = !$case.ExpectedDiagnostic -or $row.Detail.Contains($case.ExpectedDiagnostic)
        if ($row[$case.ExpectedFailure] -eq 'Failed' -and $reasonMatches) {
            $row.Status = 'Expected rejection'
        } else {
            $row.Detail = "Expected rejection in $($case.ExpectedFailure). $($row.Detail)"
        }
    } elseif ($row.Build -in 'Historical', 'Passed' -and $row.Open -eq 'Passed' -and $row.Practice -eq 'Passed' -and
              $row.Quickplay -eq 'Passed' -and $row.Record -eq 'Passed' -and $row.Replay -eq 'Passed') {
        $row.Status = 'Passed'
    }
    [pscustomobject]$row
}
$report | Export-Csv -LiteralPath (Join-Path $outputDirectory 'report.csv') -NoTypeInformation -Encoding UTF8
$report
if ($RequirePass -and ($report | Where-Object Status -eq 'Failed')) {
    throw 'Music regression failed. Inspect report.csv and the case logs.'
}