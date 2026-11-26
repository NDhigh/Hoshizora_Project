param([ValidateSet('Debug','Release','Both')][string]$Configuration='Both')
$ErrorActionPreference='Stop'
$betaRoot=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$generated=Join-Path $betaRoot '.generated/runtime-tests'
$logs=Join-Path $betaRoot 'report/logs'
New-Item -ItemType Directory -Force $generated,$logs | Out-Null
$configs=if($Configuration -eq 'Both'){@('Debug','Release')}else{@($Configuration)}
foreach($config in $configs){
 $suffix=$config.ToLowerInvariant();$exe=Join-Path $generated "LightingRuntime-$suffix.exe"
 $flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-DHOSHIZORA_BETA_SAFE','-municode','-Wall','-Wextra')
 if($config -eq 'Debug'){$flags+=@('-O0','-g')}else{$flags+=@('-O2','-s')}
 & $zig @flags (Join-Path $betaRoot 'tests/lighting_runtime_tests.cpp') -o $exe *> (Join-Path $logs "lighting-runtime-$suffix-build.log")
 if($LASTEXITCODE -ne 0){throw "Lighting runtime $config build failed"}
 $output=Join-Path $betaRoot "report/LIGHTING_RUNTIME_$($config.ToUpperInvariant()).jsonl"
 & $exe $output *> (Join-Path $logs "lighting-runtime-$suffix-tests.log")
 $exitCode=$LASTEXITCODE
 @{configuration=$config;exe=$exe;sha256=(Get-FileHash -LiteralPath $exe).Hash;exitCode=$exitCode;timeUtc=[datetime]::UtcNow.ToString('o');scope='In-memory lighting runtime integration, not GUI dispatch or hardware verification';evidence=$output} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $logs "lighting-runtime-$suffix-run.json") -Encoding utf8
 Get-Content -LiteralPath (Join-Path $logs "lighting-runtime-$suffix-tests.log") -Tail 1
 if($exitCode -ne 0){throw "Lighting runtime $config tests failed"}
}
