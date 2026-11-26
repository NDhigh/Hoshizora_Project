$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
if(!(Test-Path -LiteralPath $zig)){throw 'The workspace Zig 0.15.2 toolchain is unavailable.'}
$out=Join-Path $projectRoot '.generated/tests';New-Item -ItemType Directory -Force $out | Out-Null
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $projectRoot '.generated/zig-local'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $projectRoot '.generated/zig-global'
$exe=Join-Path $out 'LianLiStrimerDiscovery.exe'
Push-Location $projectRoot
try{
 & $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -DHOSHIZORA_BETA_SAFE -O2 -s 'tests/lianli_strimer_discovery_live.cpp' '-o' $exe '-lhid' '-lsetupapi' '-lcfgmgr32'
 if($LASTEXITCODE -ne 0){throw 'Strimer metadata discovery test failed to compile.'}
 & $exe
 if($LASTEXITCODE -ne 0){throw 'Strimer metadata-only discovery did not find the exact interface.'}
}finally{Pop-Location}
