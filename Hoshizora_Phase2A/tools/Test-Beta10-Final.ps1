param()
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$report=Join-Path $beta 'report'
$logs=Join-Path $report ('logs/final-regression-'+[datetime]::UtcNow.ToString('yyyyMMddTHHmmssZ'))
$exeRoot=Join-Path $beta '.generated/final-regression'
New-Item -ItemType Directory -Force $logs,$exeRoot|Out-Null
$snapshot=Get-Content -LiteralPath (Join-Path $report 'BUILD_SOURCE_REVISION.json') -Raw|ConvertFrom-Json
if($snapshot.kind -ne 'PRE_BUILD_SOURCE_FREEZE'){throw 'Freeze source before final tests'}
function Distribution {return @(Get-ChildItem -LiteralPath (Join-Path $beta 'dist') -File -Recurse|Sort-Object FullName|ForEach-Object{[ordered]@{path=$_.FullName.Substring($beta.Length+1).Replace('\','/');sha256=(Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant()}})}
$distribution=Distribution
$runs=[Collections.Generic.List[object]]::new()
$record=Join-Path $report 'CURRENT_BINARY_REGRESSION.json'
function Save-Record($complete){[ordered]@{schema=1;sourceRevision=$snapshot.build_input_fingerprint;recordedUtc=[datetime]::UtcNow.ToString('o');complete=$complete;distribution=$distribution;runs=@($runs.ToArray());scope='Offline regression only. Compiled fixtures are distinguished from shipping executables. Hardware and shipping Setup/Uninstall UI acceptance are separate.'}|ConvertTo-Json -Depth 9|Set-Content -LiteralPath $record -Encoding utf8}
function Run-Recorded([string]$Name,[string]$Scope,[scriptblock]$Action,[string[]]$ExecutedPaths,[string[]]$ExtraEvidence=@()){
 $started=[datetime]::UtcNow.ToString('o');$log=Join-Path $logs ($Name+'.log');$failure=$null
 try{& $Action *> $log}catch{$failure=$_.Exception.Message;Add-Content -LiteralPath $log -Value ('FAIL: '+$failure)}
 $binaries=@();foreach($path in $ExecutedPaths){if(Test-Path -LiteralPath $path -PathType Leaf){$binaries+=[ordered]@{path=$path;sha256=(Get-FileHash -LiteralPath $path).Hash.ToLowerInvariant()}}else{if(!$failure){$failure='Expected executed binary missing: '+$path}}}
 $evidence=@();foreach($path in (@($log)+$ExtraEvidence)){if(Test-Path -LiteralPath $path -PathType Leaf){$evidence+=[ordered]@{path=$path.Substring($report.Length+1).Replace('\','/');sha256=(Get-FileHash -LiteralPath $path).Hash.ToLowerInvariant()}}}
 $runs.Add([ordered]@{name=$Name;scope=$Scope;startedUtc=$started;finishedUtc=[datetime]::UtcNow.ToString('o');status=$(if($failure){'FAIL'}else{'PASS'});failure=$failure;executedBinaries=$binaries;evidence=$evidence});Save-Record $false
 Get-Content -LiteralPath $log -Tail 3
 if($failure){throw $failure}
}
function Script([string]$Name,[string]$Scope,[string[]]$Arguments,[string[]]$Binaries,[string[]]$Evidence=@()){
 $scriptPath=Join-Path $PSScriptRoot ($Name+'.ps1')
 Run-Recorded $Name $Scope {& pwsh -NoProfile -File $scriptPath @Arguments;if($LASTEXITCODE -ne 0){throw "$Name failed ($LASTEXITCODE)"}} $Binaries $Evidence
}
Push-Location $beta
try{
 & python tools/Finalize-Beta-Evidence.py --verify-source;if($LASTEXITCODE -ne 0){throw 'Frozen source mismatch'}
 Run-Recorded 'shipping-gui-selftest' 'Exact final Hoshizora.exe hidden Win32 self-test; no hardware/IPC' { $p=Start-Process -FilePath "$beta/dist/Hoshizora.exe" -ArgumentList @('--self-test',('"'+$report+'/GUI_SELF_TEST.log'+'"')) -WindowStyle Hidden -Wait -PassThru;if($p.ExitCode -ne 0){throw 'Shipping GUI selftest failed'} } @("$beta/dist/Hoshizora.exe") @("$report/GUI_SELF_TEST.log")
 Run-Recorded 'shipping-production-runtime' 'Exact shipping GUI + worker end-to-end, explicit mock sessions, hung/stale child cancellation; no physical I/O' { $p=Start-Process -FilePath "$beta/dist/Hoshizora.exe" -ArgumentList @('--runtime-self-test',('"'+$report+'/SHIPPING_RUNTIME_E2E.log'+'"')) -WindowStyle Hidden -Wait -PassThru;if($p.ExitCode -ne 0){throw 'Shipping production runtime E2E failed'} } @("$beta/dist/Hoshizora.exe","$beta/dist/HoshizoraService.exe") @("$report/SHIPPING_RUNTIME_E2E.log")
 Run-Recorded 'shipping-session-selftest' 'Exact final session helper self-test; no live capture' {& "$beta/dist/HoshizoraSession.exe" --self-test;if($LASTEXITCODE -ne 0){throw 'Session selftest failed'}} @("$beta/dist/HoshizoraSession.exe")
 foreach($fixture in @(@{name='deadline_tests';libs=@()},@{name='adapter_integration_tests';libs=@('-lhid','-lsetupapi','-lcfgmgr32')},@{name='coolmoon_adapter_tests';libs=@('-lhid','-lsetupapi','-lcfgmgr32','-ladvapi32','-lshell32')},@{name='pilot_metadata_tests';libs=@()})){
  $name=$fixture.name;$exe=Join-Path $exeRoot ($name+'.exe');$libs=$fixture.libs
  Run-Recorded $name 'Production bridge/data fixture with fake transport; no physical initialization' {& $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -DHOSHIZORA_BETA_SAFE -O2 -s ("tests/"+$name+'.cpp') -o $exe @libs;if($LASTEXITCODE -ne 0){throw 'Fixture compile failed'};& $exe;if($LASTEXITCODE -ne 0){throw 'Fixture run failed'}} @($exe)
 }
 Run-Recorded 'sdk-location' 'Read-only SDK location/PE preflight; no LoadLibrary or hardware' {& $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -municode -O2 -s tests/sdk_location_tests.cpp -o "$exeRoot/sdk_location_tests.exe";if($LASTEXITCODE -ne 0){throw 'SDK preflight compile failed'};& "$exeRoot/sdk_location_tests.exe" "$beta/dist/Hoshizora.exe";if($LASTEXITCODE -ne 0){throw 'SDK preflight fixture failed'}} @("$exeRoot/sdk_location_tests.exe")
 Script 'Test-Beta8-Lifecycle' 'Production lifecycle, bounded dispatch, vendor ABI bridge and actual process counter fixtures; no physical I/O' @() @("$beta/.generated/beta8-tests/lighting_state_tests.exe","$beta/.generated/beta8-tests/lighting_dispatch_tests.exe","$beta/.generated/beta8-tests/vendor_adapter_tests.exe","$beta/.generated/beta8-tests/pilot_metrics_tests.exe")
 Script 'Test-Lighting-Runtime' 'Embedded generic engine/registry mock fixtures, Debug and Release' @('-Configuration','Both') @("$beta/.generated/runtime-tests/LightingRuntime-debug.exe","$beta/.generated/runtime-tests/LightingRuntime-release.exe") @("$report/LIGHTING_RUNTIME_DEBUG.jsonl","$report/LIGHTING_RUNTIME_RELEASE.jsonl")
 Script 'Test-Gui-Lighting' 'Embedded UI fixture using Win32 dispatch and mock adapters; not shipping GUI' @('-Configuration','Release') @("$beta/.generated/GuiLightingE2E.exe") @("$report/GUI_LIGHTING_E2E_RELEASE.jsonl")
 Script 'Test-Adapter-Integration' 'Embedded UI fixture plus exact final shipping worker copied by hash; preview and live refusal only' @('-Configuration','Release') @("$beta/dist/HoshizoraService.exe") @("$report/logs/gui-adapter-Release-run.json","$report/logs/gui-adapter-Release-tests.log")
 Script 'Test-Gui-Runtime-Safety' 'Embedded UI ownership/lifecycle fixture; no hardware' @() @("$beta/.generated/tests/GuiRuntimeSafety.exe")
 Script 'Test-Offline' 'Exact shipping worker --mock plus isolated IPC client' @() @("$beta/dist/HoshizoraService.exe","$beta/.generated/tests/IpcTests.exe")
 Script 'Test-Profile-Restart' 'Exact worker --mock; isolated saved profile and corrupt-primary recovery' @() @("$beta/dist/HoshizoraService.exe","$beta/.generated/tests/ProfileRestartClient.exe")
 Script 'Test-Gui-Ipc' 'Embedded UI with exact worker --mock; production service not contacted' @() @("$beta/dist/HoshizoraService.exe","$beta/.generated/tests/GuiIpcIntegration.exe")
 Script 'Test-Installer-Lifecycle' 'Isolated installer source/core/process tests and exact copied shipping GUI; shipping Setup/Uninstall NOT executed' @('-FullPayload') @("$beta/.generated/setup/InstallerTests.exe","$beta/.generated/setup/InstallerProcessTests.exe","$beta/.generated/setup/InstallerRuntimeTests.exe","$beta/.generated/setup/InstallerMigrationTests.exe","$beta/dist/Hoshizora.exe") @("$report/logs/installer-core-run.json","$report/logs/installer-process-run.json","$report/logs/installer-runtime-run.json","$report/logs/installer-migration-run.json")
 Script 'Test-Installer-UI' 'Hidden native HWND source fixture with isolated files/HKCU; not shipping Setup/Uninstall' @() @("$beta/.generated/setup/InstallerUiTests.exe") @("$report/logs/installer-ui-run.json")
 Script 'Test-Hoshizora-Processes' 'Exact final shipping GUI 12 offline capture/start/exit cycles' @('-Count','12') @("$beta/dist/Hoshizora.exe") @("$report/HOSHIZORA_PROCESS_STRESS.json")
 & python tools/Finalize-Beta-Evidence.py --verify-source;if($LASTEXITCODE -ne 0){throw 'Source changed during final regression'}
 if((ConvertTo-Json -Compress -InputObject $distribution) -ne (ConvertTo-Json -Compress -InputObject (Distribution))){throw 'Distribution changed during final regression'}
 Save-Record $true
 Write-Output 'PASS current-binary regression. Physical and shipping installer GUI gates remain separate.'
}finally{Pop-Location}
