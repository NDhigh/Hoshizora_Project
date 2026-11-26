param()
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$out=Join-Path $beta '.generated/beta8-tests';$logs=Join-Path $beta 'report/logs'
New-Item -ItemType Directory -Force $out,$logs|Out-Null
$cases=@(@{name='lighting_state_tests';libs=@()},@{name='lighting_dispatch_tests';libs=@()},@{name='vendor_adapter_tests';libs=@('-ladvapi32','-lshell32','-lole32','-luuid','-lws2_32')},@{name='pilot_metrics_tests';libs=@('-lpsapi','-luser32')})
foreach($c in $cases){
 $exe=Join-Path $out ($c.name+'.exe');$libs=$c.libs;$source=Join-Path $beta ('tests/'+$c.name+'.cpp');$log=Join-Path $logs ($c.name+'.log')
 & $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -DHOSHIZORA_BETA_SAFE -O2 -s -Wall -Wextra $source -o $exe @libs *> (Join-Path $logs ($c.name+'-build.log'))
 if($LASTEXITCODE -ne 0){throw ('Compile failed: '+$c.name)}
 & $exe *> $log;$code=$LASTEXITCODE
 @{name=$c.name;exitCode=$code;sha256=(Get-FileHash -LiteralPath $exe).Hash;sourceHash=(Get-FileHash -LiteralPath $source).Hash;logHash=(Get-FileHash -LiteralPath $log).Hash;scope='Offline lifecycle + retained production vendor backend with ABI stubs; no physical I/O';utc=[datetime]::UtcNow.ToString('o')}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $logs ($c.name+'-run.json')) -Encoding utf8
 Get-Content -LiteralPath $log
 if($code -ne 0){throw ('Test failed: '+$c.name)}
}
