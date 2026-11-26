param([ValidateSet('Release','Debug')][string]$Configuration='Release')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
if(!(Test-Path -LiteralPath $zig)){throw 'The workspace Zig 0.15.2 toolchain is unavailable.'}
$testOutput=Join-Path $projectRoot '.generated/tests'
New-Item -ItemType Directory -Force $testOutput | Out-Null
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $projectRoot '.generated/zig-local'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $projectRoot '.generated/zig-global'
$exe=Join-Path $testOutput 'LianLiStrimerProtocolTests.exe'
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-DHOSHIZORA_BETA_SAFE')
if($Configuration -eq 'Release'){$flags+=@('-O2','-s')}else{$flags+=@('-O0','-g')}
Push-Location $projectRoot
try{
 & $zig @flags 'tests/lianli_strimer_protocol_tests.cpp' 'src/lianli_strimer_backend.cpp' '-o' $exe '-lhid' '-lsetupapi'
 if($LASTEXITCODE -ne 0){throw 'Strimer protocol/adapter test compilation failed.'}
 & $exe
 if($LASTEXITCODE -ne 0){throw 'Strimer protocol/adapter tests failed.'}
}finally{Pop-Location}
