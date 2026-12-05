param(
    [Parameter(Mandatory)][string]$Launcher,
    [Parameter(Mandatory)][string]$Songs,
    [Parameter(Mandatory)][ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$First,
    [Parameter(Mandatory)][ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Second,
    [Parameter(Mandatory)][string]$Output,
    [ValidateRange(20, 900)][int]$TimeoutSeconds = 60
)

$ErrorActionPreference = 'Stop'
$launcherPath = (Resolve-Path -LiteralPath $Launcher).Path
$songsPath = (Resolve-Path -LiteralPath $Songs).Path
$root = (New-Item -ItemType Directory -Path $Output).FullName
$common = @(('"' + $songsPath + '"'), '--probe-queue-crash', $First, $Second)

function Start-QueueCase([string]$Phase, [string]$Directory) {
    $options = @{
        FilePath = $launcherPath
        ArgumentList = $common + $Phase
        WorkingDirectory = $Directory
        WindowStyle = 'Hidden'
        PassThru = $true
        RedirectStandardOutput = Join-Path $Directory "$Phase.log"
        RedirectStandardError = Join-Path $Directory "$Phase.err"
    }
    Start-Process @options
}

foreach ($phase in 'before', 'after') {
    $directory = (New-Item -ItemType Directory -Path (Join-Path $root $phase)).FullName
    $worker = Start-QueueCase $phase $directory
    $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
    try {
        $marker = Join-Path $directory "$phase.log"
        while (!(Select-String -LiteralPath $marker -Pattern "^KILL_READY $phase$" -Quiet)) {
            if ($worker.HasExited -or [DateTime]::UtcNow -ge $deadline) {
                $detail = Get-Content -LiteralPath (Join-Path $directory "$phase.err") -Raw
                throw "Queue did not reach the $phase publication marker. $detail"
            }
            Start-Sleep -Milliseconds 100
        }
        Stop-Process -InputObject $worker -Force
        $worker.WaitForExit()
    } finally {
        if (!$worker.HasExited) { Stop-Process -InputObject $worker -Force }
    }

    $resumePhase = "resume-$phase"
    $reopened = Start-QueueCase $resumePhase $directory
    try {
        if (!$reopened.WaitForExit($TimeoutSeconds * 2000)) {
            throw "Queue did not finish after the $phase publication stop."
        }
        if ($reopened.ExitCode -ne 0) {
            $detail = Get-Content -LiteralPath (Join-Path $directory "$resumePhase.err") -Raw
            throw "Queue recovery failed after the $phase publication stop. $detail"
        }
        $pending = if ($phase -eq 'before') { [regex]::Escape($First) } else { [regex]::Escape($Second) }
        $count = if ($phase -eq 'before') { 0 } else { 1 }
        $log = Join-Path $directory "$resumePhase.log"
        if (!(Select-String -LiteralPath $log -Pattern "^Resuming at $pending with $count committed results$" -Quiet) -or
            !(Select-String -LiteralPath $log -Pattern '^Exactly two completed results in queue order$' -Quiet)) {
            throw "Queue recovery produced unexpected results. See $log."
        }
        Write-Output "$phase publication passed. $log"
    } finally {
        if (!$reopened.HasExited) { Stop-Process -InputObject $reopened -Force }
    }
}