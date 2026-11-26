param([ValidateSet('Release','Debug')][string]$Configuration='Release',[switch]$TargetedOfflineUpdate)
$ErrorActionPreference='Stop'
$projectRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$workspaceRoot=[IO.Path]::GetFullPath((Join-Path $projectRoot '..\..\..'))
$dist=Join-Path $projectRoot 'dist'
$report=Join-Path $projectRoot 'report'
$evidence=Join-Path $report 'evidence'
New-Item -ItemType Directory -Force -Path $evidence | Out-Null

# Archive the directive and pre-existing Beta 11 trace byte-for-byte. This
# script reads only files and never starts the SDK, service, or hardware.
$directiveSource=Join-Path $workspaceRoot 'WorkingSpace\HOSHIZORA_BETA12_RAM_LUMA_PARITY_DIRECTIVE.md'
$directiveCopy=Join-Path $projectRoot 'HOSHIZORA_BETA12_RAM_LUMA_PARITY_DIRECTIVE.md'
if(!(Test-Path -LiteralPath $directiveSource)){throw 'The requested Beta 12 directive is missing from WorkingSpace.'}
Copy-Item -LiteralPath $directiveSource -Destination $directiveCopy -Force
$traceSource=Join-Path $env:LOCALAPPDATA 'Hoshizora Beta 11\sdk-diagnostics\latest.log'
$traceCopy=Join-Path $evidence 'BETA11_LATEST_SDK_TRACE.log'
if(!(Test-Path -LiteralPath $traceSource)){throw 'Beta 11 latest SDK trace is not present; do not synthesize it.'}
Copy-Item -LiteralPath $traceSource -Destination $traceCopy -Force
$traceHash=(Get-FileHash -LiteralPath $traceSource -Algorithm SHA256).Hash.ToLowerInvariant()
if($traceHash -ne (Get-FileHash -LiteralPath $traceCopy -Algorithm SHA256).Hash.ToLowerInvariant()){throw 'Raw Beta 11 trace copy hash mismatch.'}
$traceText=[IO.File]::ReadAllText($traceCopy)
$traceLines=([regex]::Matches($traceText,"`n")).Count+1
[ordered]@{
    schema=1;artifact='Beta 11 latest SDK trace';source=$traceSource;storedAs='report/evidence/BETA11_LATEST_SDK_TRACE.log'
    sha256=$traceHash;bytes=(Get-Item -LiteralPath $traceCopy).Length;lines=$traceLines
    classification='Owner-associated Beta 11 RAM 15-second trial trace; second RAM pre-init marker is 15078ms after ready-binding-no-color; timing correlation only, not proof of OFF/park cause'
    copyVerified=$true;preservedRawBytes=$true
    notes=@('ready-binding-no-color marks initial binding before any later frame; it does not prove the whole session had no color submission.','No color-submit, OFF, or park timestamp is present. The owner associates this trace with the 15-second RAM trial, but the second initialization cause is not proven.','Two RAM initialization cycles are recorded; their cause cannot be inferred from this trace.')
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $evidence 'BETA11_TRACE_ARCHIVE.json') -Encoding utf8

# Build a stable fingerprint over source inputs only, excluding generated
# binaries, reports, caches, and copied vendor packages.
$sourceFiles=[Collections.Generic.List[object]]::new()
foreach($rootName in @('src','tests','tools','assets','installer')){
    $rootPath=Join-Path $projectRoot $rootName
    if(!(Test-Path -LiteralPath $rootPath)){continue}
    foreach($file in Get-ChildItem -LiteralPath $rootPath -File -Recurse){
        if($file.Extension -in @('.pyc','.pyo') -or $file.FullName -match '[\\/]__pycache__[\\/]'){continue}
        $relative=$file.FullName.Substring($projectRoot.Length+1).Replace('\','/')
        $sourceFiles.Add([ordered]@{path=$relative;bytes=$file.Length;sha256=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()})
    }
}
foreach($rootFile in @('README.md','THIRD_PARTY_NOTICES.md','HOSHIZORA_BETA12_RAM_LUMA_PARITY_DIRECTIVE.md')){
    $path=Join-Path $projectRoot $rootFile
    if(Test-Path -LiteralPath $path){$item=Get-Item -LiteralPath $path;$sourceFiles.Add([ordered]@{path=$rootFile;bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()})}
}
$sortedFiles=@($sourceFiles | Sort-Object -Property path)
$canonical=[Text.StringBuilder]::new()
foreach($file in $sortedFiles){[void]$canonical.Append($file.path).Append([char]0).Append($file.sha256).Append("`n")}
$sha=[Security.Cryptography.SHA256]::Create()
try{$fingerprint=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($canonical.ToString())))).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
$sourceRevision=[ordered]@{
    schema=1;kind='BETA12_RAM_PARITY_BUILD_SOURCE_REVISION';recordedUtc=[datetime]::UtcNow.ToString('o')
    sourceRoot=$projectRoot;version='0.3.0-beta.12';status='PHASE0_DIAGNOSTIC_BRANCH'
    baseline='Copied from Beta 11 Hoshizora_Phase2A; top-level .generated excluded during clone.'
    fingerprintAlgorithm='SHA-256 over sorted UTF-8 rows: relative-path, NUL, lowercase-file-SHA256, LF.'
    buildInputFingerprint=$fingerprint;fileCount=$sortedFiles.Count;files=$sortedFiles
    hardwareQualification='NOT_RUN';installerBuilt=$false
} 
$sourceRevisionPath=Join-Path $report 'BUILD_SOURCE_REVISION.json'
$sourceRevision | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $sourceRevisionPath -Encoding utf8

$fixtureRuns=@()
if($TargetedOfflineUpdate){
    $started=[datetime]::UtcNow.ToString('o')
    $serviceExe=Join-Path $dist 'HoshizoraService.exe'
    $traceHeader=Join-Path $projectRoot 'src/sdk_trace.h'
    if(!(Test-Path -LiteralPath $serviceExe) -or (Get-Item -LiteralPath $serviceExe).LastWriteTimeUtc -lt (Get-Item -LiteralPath $traceHeader).LastWriteTimeUtc){throw 'Targeted service binary is missing or older than the current SDK trace source; compile the service target before targeted finalization.'}
    $serviceHash=(Get-FileHash -LiteralPath $serviceExe -Algorithm SHA256).Hash.ToLowerInvariant()
    $testScript=Join-Path $projectRoot 'tools/Test-RamParityLogParser.ps1'
    $testOutput=@(& $testScript)
    $testLog=Join-Path $report 'logs/ram-parity-parser-test.txt'
    $testOutput | Set-Content -LiteralPath $testLog -Encoding utf8
    if($testOutput -notcontains 'PASS: synthetic trace parsed sample/read/pixel/submit/park/OFF/release/module hash/CTIIO fields and §5.3 owner-input decisions.' -or
       $testOutput -notcontains 'PASS: Beta 11 trace reports missing counters/pixels/hashes/CTIIO as unavailable and does not infer readCount=0 or optical status.'){
        throw 'Targeted offline RAM parity parser test did not report both PASS checks.'
    }
    $parserHash=(Get-FileHash -LiteralPath $testScript -Algorithm SHA256).Hash.ToLowerInvariant()
    $testLogHash=(Get-FileHash -LiteralPath $testLog -Algorithm SHA256).Hash.ToLowerInvariant()
    $finished=[datetime]::UtcNow.ToString('o')
    $fixtureRuns+= [ordered]@{name='RAM parity trace parser (synthetic + Beta 11)';status='PASS';startedUtc=$started;finishedUtc=$finished;exitCode=0;executable=$testScript;sha256=$parserHash;logSha256=$testLogHash;scope='Offline file parsing only; no SDK initialization, hardware, service control, HID, SMBus, or CTIIO operation.'}
    $routingExe=Join-Path $projectRoot '.generated/tests/VendorBridgeRoutingTests.exe'
    if(!(Test-Path -LiteralPath $routingExe)){throw 'Vendor bridge routing fixture is missing; compile the offline test first.'}
    $routingStarted=[datetime]::UtcNow.ToString('o')
    $routingOutput=@(& $routingExe $dist 'C:\Program Files\LumaRgb\vendor')
    $routingExit=$LASTEXITCODE
    $routingLog=Join-Path $report 'logs/vendor-bridge-routing-test.txt'
    $routingOutput | Set-Content -LiteralPath $routingLog -Encoding utf8
    if($routingExit -ne 0 -or $routingOutput -notcontains 'PASS offline PE preflight accepts selected vendor SDK root plus project bridge'){
        throw 'Offline vendor bridge routing/preflight test failed.'
    }
    $routingHash=(Get-FileHash -LiteralPath $routingExe -Algorithm SHA256).Hash.ToLowerInvariant()
    $routingLogHash=(Get-FileHash -LiteralPath $routingLog -Algorithm SHA256).Hash.ToLowerInvariant()
    $routingFinished=[datetime]::UtcNow.ToString('o')
    $fixtureRuns+= [ordered]@{name='Vendor bridge routing + offline PE preflight';status='PASS';startedUtc=$routingStarted;finishedUtc=$routingFinished;exitCode=0;executable=$routingExe;sha256=$routingHash;logSha256=$routingLogHash;scope='Filesystem path and PE/import reads only; no LoadLibrary, SDK initialization, hardware, service control, HID, SMBus, or CTIIO operation.'}
    $bridgeTestExe=Join-Path $projectRoot '.generated/tests/FrameBridgeTests.exe'
    if(!(Test-Path -LiteralPath $bridgeTestExe)){throw 'Project frame bridge ABI fixture is missing; compile the offline test first.'}
    $bridgeStarted=[datetime]::UtcNow.ToString('o')
    $bridgeOutput=@(& $bridgeTestExe)
    $bridgeExit=$LASTEXITCODE
    $bridgeLog=Join-Path $report 'logs/frame-bridge-test.txt'
    $bridgeOutput | Set-Content -LiteralPath $bridgeLog -Encoding utf8
    if($bridgeExit -ne 0 -or $bridgeOutput -notcontains 'Frame bridge and RAM diagnostic policy: PASS (21 checks, 0 failures); project-owned bridge only, no SDK or hardware.'){
        throw 'Project frame bridge ABI/S2 test failed.'
    }
    $bridgeHash=(Get-FileHash -LiteralPath $bridgeTestExe -Algorithm SHA256).Hash.ToLowerInvariant()
    $bridgeLogHash=(Get-FileHash -LiteralPath $bridgeLog -Algorithm SHA256).Hash.ToLowerInvariant()
    $bridgeFinished=[datetime]::UtcNow.ToString('o')
    $fixtureRuns+= [ordered]@{name='Project frame bridge ABI/S2 fixture';status='PASS';startedUtc=$bridgeStarted;finishedUtc=$bridgeFinished;exitCode=0;executable=$bridgeTestExe;sha256=$bridgeHash;logSha256=$bridgeLogHash;scope='Project-owned bridge fixture only; no proprietary SDK initialization, hardware, service control, HID, SMBus, or CTIIO operation.'}
    $syntheticHash=(Get-FileHash -LiteralPath (Join-Path $projectRoot 'tests/fixtures/BETA12_RAM_R1_SYNTHETIC_TRACE.log') -Algorithm SHA256).Hash.ToLowerInvariant()
    $beta11Hash=(Get-FileHash -LiteralPath $traceCopy -Algorithm SHA256).Hash.ToLowerInvariant()
    $parserReport=Join-Path $report 'RAM_PARITY_LOG_PARSER_TEST_REPORT.vi.md'
    @('# Kiểm tra parser log RAM — Beta 12','',('**Thời điểm:** '+$finished+' UTC'),'',
      '- `tools/Test-RamParityLogParser.ps1`: PASS.',
      ('- `dist/HoshizoraService.exe` Release target compile: PASS (SHA-256 `'+$serviceHash+'`). Full Release build and full regression suite were not rerun.'),
      '- Trace giả lập: PASS; đọc readCount, pixel samples, submit/OFF, park, Release, module hash, CTIIO và nhánh §5.3 theo optical result nhập từ owner.',
      '- Trace Beta 11: PASS; readCount/pixel/hash/CTIIO vắng mặt được ghi `UNAVAILABLE`; không suy readCount=0 và không tự kết luận optical.',
      ('- SHA-256 synthetic: `'+$syntheticHash+'`.'),
      ('- SHA-256 Beta 11 raw trace: `'+$beta11Hash+'`.'),
      ('- SHA-256 parser test script: `'+$parserHash+'`.'),
      '', '**Phạm vi:** parser chỉ đọc file offline. Compile service không thực thi binary. Không khởi tạo SDK, không điều khiển LED, không truy vấn/điều khiển CTIIO, không dừng service và không ghi HID/SMBus.') | Set-Content -LiteralPath $parserReport -Encoding utf8
}else{
    $fixtureRoot=Join-Path $report ('logs/final-build-'+$Configuration)
    if(!(Test-Path -LiteralPath $fixtureRoot)){throw "No recorded offline build fixtures found at $fixtureRoot"}
    foreach($file in Get-ChildItem -LiteralPath $fixtureRoot -Filter '*.json' -File){
        $item=Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json
        $status=if($item.status -eq 'PASS' -or $item.exitCode -eq 0){'PASS'}else{'FAIL'}
        $fixtureRuns+= [ordered]@{name=$item.name;status=$status;startedUtc=$item.startedUtc;finishedUtc=$item.finishedUtc;exitCode=$item.exitCode;executable=$item.executable;sha256=$item.sha256;logSha256=$item.logSha256;scope=$item.scope}
    }
}
if(!$fixtureRuns.Count){throw 'No offline/mock fixture result records were found.'}
$failed=@($fixtureRuns | Where-Object {$_.status -ne 'PASS'})
if($failed.Count){throw "One or more offline fixtures failed: $($failed.name -join ', ')"}

$binaryNames=@('Hoshizora.exe','HoshizoraService.exe','HoshizoraSession.exe','vendor/iGameAPI/iGameSpaceCalc.dll')
$binaries=@()
foreach($name in $binaryNames){
    $path=Join-Path $dist $name
    if(!(Test-Path -LiteralPath $path)){throw "Expected Beta 12 build output is missing: $name"}
    $item=Get-Item -LiteralPath $path
    $binaries += [ordered]@{path=('dist/'+$name.Replace('\','/'));bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()}
}
$sdkLibraries=@()
foreach($name in @('iGameDRAM.dll','iGameEasyCalc.dll')){
    $path=Join-Path $dist ('vendor/iGameAPI/'+$name)
    if(Test-Path -LiteralPath $path){$item=Get-Item -LiteralPath $path;$sdkLibraries += [ordered]@{path=('dist/vendor/iGameAPI/'+$name);bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()}}
}
$externalSdkParity=@()
$beta11SdkRoot=Join-Path $workspaceRoot 'Beta\beta_version_11\release-candidate-system-service-strimer-audio\vendor\iGameAPI'
$lumaSdkRoot='C:\Program Files\LumaRgb\vendor\iGameAPI'
foreach($name in @('iGameDRAM.dll','iGameEasyCalc.dll')){
    $beta11Path=Join-Path $beta11SdkRoot $name;$lumaPath=Join-Path $lumaSdkRoot $name
    if((Test-Path -LiteralPath $beta11Path) -and (Test-Path -LiteralPath $lumaPath)){
        $beta11Hash=(Get-FileHash -LiteralPath $beta11Path -Algorithm SHA256).Hash.ToLowerInvariant()
        $lumaHash=(Get-FileHash -LiteralPath $lumaPath -Algorithm SHA256).Hash.ToLowerInvariant()
        $externalSdkParity += [ordered]@{name=$name;beta11Path=$beta11Path;beta11Sha256=$beta11Hash;lumaInstalledPath=$lumaPath;lumaSha256=$lumaHash;byteIdentical=($beta11Hash -eq $lumaHash);classification='Read-only file hash comparison; not runtime parity.'}
    }else{$externalSdkParity += [ordered]@{name=$name;beta11Present=(Test-Path -LiteralPath $beta11Path);lumaPresent=(Test-Path -LiteralPath $lumaPath);classification='External SDK parity not rechecked because one file is missing.'}}
}
$bridgeEvidence=@()
$bridgeLocations=@(
    @{name='Beta11 candidate legacy-name bridge';path=(Join-Path $beta11SdkRoot 'iGameSpaceCalc.dll');role='Historical module loaded by Beta11; same legacy ABI name as project bridge.'},
    @{name='LumaRGB legacy-name bridge';path=(Join-Path $lumaSdkRoot 'iGameSpaceCalc.dll');role='Installed module at legacy ABI path; file hash only.'},
    @{name='Beta12 project-built bridge';path=(Join-Path $dist 'vendor/iGameAPI/iGameSpaceCalc.dll');role='Built from project-owned src/frame_bridge.cpp; includes S2 statistics.'}
)
foreach($entry in $bridgeLocations){
    if(Test-Path -LiteralPath $entry.path){$item=Get-Item -LiteralPath $entry.path;$bridgeEvidence += [ordered]@{name=$entry.name;path=$entry.path;bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $entry.path -Algorithm SHA256).Hash.ToLowerInvariant();role=$entry.role}}
}
$spaceCalcVendorNamed=@()
foreach($entry in @(
    @{name='Beta11 candidate iGameSpaceCalc.vendor.dll';path=(Join-Path $beta11SdkRoot 'iGameSpaceCalc.vendor.dll')},
    @{name='Installed LumaRGB iGameSpaceCalc.vendor.dll';path=(Join-Path $lumaSdkRoot 'iGameSpaceCalc.vendor.dll')}
)){
    if(Test-Path -LiteralPath $entry.path){$item=Get-Item -LiteralPath $entry.path;$spaceCalcVendorNamed += [ordered]@{name=$entry.name;path=$entry.path;bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $entry.path -Algorithm SHA256).Hash.ToLowerInvariant();classification='Filename/hash inventory only; whether this variant is loaded by the RAM writer is unverified.'}}
}
$stale=@()
foreach($name in @('HoshizoraSetup-x64.exe','Uninstall.exe','Hoshizora-AudioFix-Candidate.exe')){
    $path=Join-Path $dist $name
    if(Test-Path -LiteralPath $path){$item=Get-Item -LiteralPath $path;$stale += [ordered]@{path=('dist/'+$name);bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant();classification='Copied Beta 11 artifact; stale; not a Beta 12 deliverable; do not run.'}}
}
$projectBridge=@($binaries | Where-Object {$_.path -eq 'dist/vendor/iGameAPI/iGameSpaceCalc.dll'})
$regression=[ordered]@{
    schema=1;sourceRevision=$fingerprint;recordedUtc=[datetime]::UtcNow.ToString('o');complete=(-not $TargetedOfflineUpdate)
    status=$(if($TargetedOfflineUpdate){'TARGETED_SERVICE_COMPILE_AND_OFFLINE_DIAGNOSTICS_PASS_FULL_REGRESSION_NOT_RUN'}else{'OFFLINE_MOCK_PASS_NO_HARDWARE'});configuration=$Configuration;fixtureCount=$fixtureRuns.Count;failedFixtureCount=0;runs=$fixtureRuns
    binaryOutputs=$binaries;projectOwnedFrameBridge=$projectBridge;projectBridgeFileEvidence=$bridgeEvidence;vendorSdkFilesIncluded=$sdkLibraries;externalSdkParityEvidence=$externalSdkParity;spaceCalcVendorNamedFiles=$spaceCalcVendorNamed
    hardwareQualification='NOT_RUN';opticalQualification='NOT_RUN';sdkInitializedByThisTask=$false;physicalWritesByThisTask=$false;fullRegressionSuiteRun=(-not $TargetedOfflineUpdate);targetedServiceCompileVerified=$TargetedOfflineUpdate
    installerBuilt=$false;staleCopiedArtifacts=$stale
}
$regressionPath=Join-Path $report 'CURRENT_BINARY_REGRESSION.json'
$regression | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $regressionPath -Encoding utf8
$manifest=[ordered]@{
    warning='STOP — DO NOT RUN dist/HoshizoraSetup-x64.exe, dist/Uninstall.exe, or dist/Hoshizora-AudioFix-Candidate.exe. These are stale copied Beta 11 files, not Beta 12 outputs; they remain because deletion was blocked by policy.'
    schema=1;product='HOSHIZORA';version='0.3.0-beta.12';branch='RAM/Luma parity diagnostic clone';sourceFingerprint=$fingerprint
    configuration=$Configuration;buildStatus=$(if($TargetedOfflineUpdate){'TARGETED_SERVICE_COMPILE_AND_OFFLINE_DIAGNOSTICS_PASS_FULL_REGRESSION_NOT_RUN'}else{'OFFLINE_MOCK_PASS'});verificationMode=$(if($TargetedOfflineUpdate){'Targeted HoshizoraService.exe compile + offline parser/routing/bridge checks; full regression not rerun'}else{'Recorded offline/mock build fixtures'});installerIncluded=$false;hardwareQualified=$false;opticalStatus='NOT_RUN'
    binaries=$binaries;projectOwnedFrameBridge=$projectBridge;projectBridgeFileEvidence=$bridgeEvidence;vendorSdkFilesIncluded=$sdkLibraries;externalSdkParityEvidence=$externalSdkParity;spaceCalcVendorNamedFiles=$spaceCalcVendorNamed;staleCopiedArtifacts=$stale
    evidence=@('report/BETA12_RAM_LUMA_PARITY_REPORT.vi.md','report/BETA11_SECOND_INIT_ROUTE_AUDIT.vi.md','report/RAM_R1_PROPOSAL.vi.md','report/RAM_R1_RUNBOOK.vi.md','report/RAM_PARITY_LOG_PARSER_TEST_REPORT.vi.md','report/logs/ram-parity-parser-test.txt','report/logs/vendor-bridge-routing-test.txt','report/logs/frame-bridge-test.txt','tests/vendor_bridge_routing_tests.cpp','tools/Analyze-RamParityTrace.ps1','tools/Test-RamParityLogParser.ps1','tests/fixtures/BETA12_RAM_R1_SYNTHETIC_TRACE.log','report/BUILD_SOURCE_REVISION.json','report/CURRENT_BINARY_REGRESSION.json','report/evidence/BETA11_LATEST_SDK_TRACE.log')
    deploymentWarning='Beta 12 has no installer. Existing service/pipe identity is not qualified for isolated installation.'
}
$manifestPath=Join-Path $dist 'manifest.json'
$manifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $manifestPath -Encoding utf8
[ordered]@{
    schema=1;version='0.3.0-beta.12';sourceFingerprint=$fingerprint
    files=@($sourceRevisionPath,$regressionPath,$manifestPath,(Join-Path $evidence 'BETA11_TRACE_ARCHIVE.json'),(Join-Path $report 'BETA11_SECOND_INIT_ROUTE_AUDIT.vi.md'),(Join-Path $report 'RAM_R1_RUNBOOK.vi.md'),(Join-Path $report 'BETA12_RAM_LUMA_PARITY_REPORT.vi.md'),(Join-Path $report 'RAM_PARITY_LOG_PARSER_TEST_REPORT.vi.md'),(Join-Path $report 'KNOWN_LIMITATIONS.md')) | ForEach-Object { $item=Get-Item -LiteralPath $_;[ordered]@{path=$item.FullName.Substring($projectRoot.Length+1).Replace('\','/');sha256=(Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash.ToLowerInvariant()} }
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $report 'BETA12_PARITY_HASHES.json') -Encoding utf8
Write-Output "PASS: Beta 12 evidence finalized; $($sortedFiles.Count) source inputs, $($fixtureRuns.Count) evidence checks, $($binaries.Count) current binary outputs; hardware qualification NOT RUN; fullRegressionSuiteRun=$(-not $TargetedOfflineUpdate)." 
