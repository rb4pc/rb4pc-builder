param([Parameter(Mandatory = $true)][string]$ScriptPath)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Join-Path (Join-Path $PSScriptRoot '..\build') ('conversion-evidence-test-' + [Guid]::NewGuid().ToString('N'))
try {
    [IO.Directory]::CreateDirectory($root) | Out-Null
    $utf8 = New-Object Text.UTF8Encoding($false)
    function Write-Json([string]$Name, $Value) { $path=Join-Path $root $Name; [IO.File]::WriteAllText($path,($Value|ConvertTo-Json -Depth 8),$utf8); return $path }
    function Get-Hash([string]$Path) { $stream=[IO.File]::OpenRead($Path); try{$sha=[Security.Cryptography.SHA256]::Create();try{return [Convert]::ToHexString($sha.ComputeHash($stream)).ToLowerInvariant()}finally{$sha.Dispose()}}finally{$stream.Dispose()} }
    $package=Join-Path $root 'package'; $game=Join-Path $root 'game'; $rebuilt=Join-Path $root 'rebuilt'; foreach($dir in @($package,$game,$rebuilt)){[IO.Directory]::CreateDirectory($dir)|Out-Null}
    $hdrBytes=[byte[]](0,1,2,3,4,5,6,7,8,9); $arkBytes=[byte[]](10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29)
    foreach($dir in @($package,$game,$rebuilt)){[IO.File]::WriteAllBytes((Join-Path $dir 'test_pc.hdr'),$hdrBytes);[IO.File]::WriteAllBytes((Join-Path $dir 'test_pc_0.ark'),$arkBytes)}
    $hdrHash=Get-Hash (Join-Path $package 'test_pc.hdr'); $arkHash=Get-Hash (Join-Path $package 'test_pc_0.ark')
    $files=@([ordered]@{name='test_pc.hdr';size=10;sha256=$hdrHash},[ordered]@{name='test_pc_0.ark';size=20;sha256=$arkHash})
    $catalog=Write-Json 'catalog.json' ([ordered]@{schemaVersion=2;songCount=1;readySongCount=1;songs=@([ordered]@{shortName='test';records=6;ready=$true;content=[ordered]@{coreComplete=$true}})})
    $families=@('compiledMoggDta','mogg','moggsong','rbmid','rbsong','songdata')
    $checks=@($families|ForEach-Object{[ordered]@{family=$_;accepted=$true}})
    $readerObject=[ordered]@{requiredFamilies=$families;allEntriesBounded=$true;independentReaderComplete=$true;missingOrRejectedRequiredFamilies=@();recordCount=6;headerSha256=$hdrHash;assemblySha256=[ordered]@{'LibForge.dll'='aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa'};checks=$checks}
    $reader=Write-Json 'reader.json' $readerObject
    $rebuiltReader=Write-Json 'rebuilt-reader.json' $readerObject
    $receipt=Write-Json 'receipt.json' ([ordered]@{schemaVersion=2;scope='manual-original-game-consumer-validation';packageDirectory=$package;gameDirectory=$game;files=$files})
    $resultObject=[ordered]@{schemaVersion=2;scope='user-observed-original-game-consumer-result';verifiedFiles=$files;packageValidated=$true;gameValidated=$false;gameValidationStatus='blocked';provesOriginalGameAcceptance=$false}
    $result=Write-Json 'result.json' $resultObject
    $output=Join-Path $root 'composed.json'
    & $ScriptPath -CatalogPath $catalog -IndependentReaderReportPath $reader -RebuiltIndependentReaderReportPath $rebuiltReader -TargetReceiptPath $receipt -TargetResultPath $result -RebuiltPackageDirectory $rebuilt -OutputPath $output
    $composed=Get-Content -LiteralPath $output -Raw|ConvertFrom-Json
    if(-not $composed.packageValidated -or -not $composed.independentReaderValidated -or -not $composed.rebuiltIndependentReaderValidated -or -not $composed.installationHashesValidated -or -not $composed.sourcePackageFilesValidated -or -not $composed.installedFilesValidatedLive -or -not $composed.deterministicRebuildValidated -or $composed.gameValidated -or $composed.gameValidationStatus -ne 'blocked' -or $composed.completionReviewReady -or $composed.nativeConversionComplete){throw 'Composed blocked evidence is incorrect.'}
    $acceptedObject=[ordered]@{schemaVersion=2;scope='user-observed-original-game-consumer-result';verifiedFiles=$files;packageValidated=$true;gameValidated=$true;gameValidationStatus='accepted';provesOriginalGameAcceptance=$true}
    $acceptedResult=Write-Json 'accepted-result.json' $acceptedObject
    $acceptedOutput=Join-Path $root 'accepted-composed.json'
    & $ScriptPath -CatalogPath $catalog -IndependentReaderReportPath $reader -RebuiltIndependentReaderReportPath $rebuiltReader -TargetReceiptPath $receipt -TargetResultPath $acceptedResult -RebuiltPackageDirectory $rebuilt -OutputPath $acceptedOutput
    $accepted=Get-Content -LiteralPath $acceptedOutput -Raw|ConvertFrom-Json
    if(-not $accepted.gameValidated -or $accepted.gameValidationStatus -ne 'accepted' -or -not $accepted.completionReviewReady -or $accepted.nativeConversionComplete){throw 'Accepted evidence did not require an explicit completion review.'}
    $resultObject.verifiedFiles[1].sha256='3333333333333333333333333333333333333333333333333333333333333333'
    $badResult=Write-Json 'bad-result.json' $resultObject
    $badOutput=Join-Path $root 'bad-composed.json'; $rejected=$false
    try { & $ScriptPath -CatalogPath $catalog -IndependentReaderReportPath $reader -RebuiltIndependentReaderReportPath $rebuiltReader -TargetReceiptPath $receipt -TargetResultPath $badResult -RebuiltPackageDirectory $rebuilt -OutputPath $badOutput }
    catch { $rejected=$_.Exception.Message -like '*differs for*' }
    if(-not $rejected -or (Test-Path -LiteralPath $badOutput) -or (Test-Path -LiteralPath ($badOutput+'.rb4pc-part'))){throw 'Cross-evidence tampering was not rejected transactionally.'}
    [IO.File]::WriteAllBytes((Join-Path $game 'test_pc_0.ark'),[byte[]](10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,30))
    $liveOutput=Join-Path $root 'live-tamper.json'; $liveRejected=$false
    try { & $ScriptPath -CatalogPath $catalog -IndependentReaderReportPath $reader -RebuiltIndependentReaderReportPath $rebuiltReader -TargetReceiptPath $receipt -TargetResultPath $result -RebuiltPackageDirectory $rebuilt -OutputPath $liveOutput }
    catch { $liveRejected=$_.Exception.Message -like '*physical file differs*' }
    if(-not $liveRejected -or (Test-Path -LiteralPath $liveOutput) -or (Test-Path -LiteralPath ($liveOutput+'.rb4pc-part'))){throw 'Live installed-file tampering was not rejected transactionally.'}
    [IO.File]::WriteAllBytes((Join-Path $game 'test_pc_0.ark'),$arkBytes)
    [IO.File]::WriteAllBytes((Join-Path $rebuilt 'test_pc.hdr'),[byte[]](0,1,2,3,4,5,6,7,8,10))
    $rebuildOutput=Join-Path $root 'rebuild-tamper.json'; $rebuildRejected=$false
    try { & $ScriptPath -CatalogPath $catalog -IndependentReaderReportPath $reader -RebuiltIndependentReaderReportPath $rebuiltReader -TargetReceiptPath $receipt -TargetResultPath $result -RebuiltPackageDirectory $rebuilt -OutputPath $rebuildOutput }
    catch { $rebuildRejected=$_.Exception.Message -like '*Rebuilt package physical file differs*' }
    if(-not $rebuildRejected -or (Test-Path -LiteralPath $rebuildOutput) -or (Test-Path -LiteralPath ($rebuildOutput+'.rb4pc-part'))){throw 'Non-deterministic rebuilt package was not rejected transactionally.'}
    [IO.File]::WriteAllBytes((Join-Path $rebuilt 'test_pc.hdr'),$hdrBytes)
    $badReaderObject=[ordered]@{requiredFamilies=$families;allEntriesBounded=$true;independentReaderComplete=$false;missingOrRejectedRequiredFamilies=@('rbsong');recordCount=6;headerSha256=$hdrHash;assemblySha256=[ordered]@{'LibForge.dll'='aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa'};checks=$checks}
    $badRebuiltReader=Write-Json 'bad-rebuilt-reader.json' $badReaderObject
    $readerOutput=Join-Path $root 'reader-rejection.json'; $readerRejected=$false
    try { & $ScriptPath -CatalogPath $catalog -IndependentReaderReportPath $reader -RebuiltIndependentReaderReportPath $badRebuiltReader -TargetReceiptPath $receipt -TargetResultPath $result -RebuiltPackageDirectory $rebuilt -OutputPath $readerOutput }
    catch { $readerRejected=$_.Exception.Message -like '*Rebuilt independent-reader report*' }
    if(-not $readerRejected -or (Test-Path -LiteralPath $readerOutput) -or (Test-Path -LiteralPath ($readerOutput+'.rb4pc-part'))){throw 'Incomplete rebuilt independent-reader evidence was not rejected transactionally.'}
    Write-Output 'Conversion-evidence composition tests passed.'
} finally { if(Test-Path -LiteralPath $root){Remove-Item -LiteralPath $root -Recurse -Force} }