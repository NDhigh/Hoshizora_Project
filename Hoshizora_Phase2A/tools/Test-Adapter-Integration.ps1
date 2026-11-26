param([ValidateSet('Release','Debug')][string]$Configuration='Release')
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $beta '.generated/zig-local'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $beta '.generated/zig-global'
$run=Join-Path $beta ('.generated/adapter-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $run | Out-Null
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-DHOSHIZORA_BETA_SAFE','-municode')
if($Configuration -eq 'Release'){$flags+=@('-O2','-s')}else{$flags+=@('-O0','-g')}
$exe=Join-Path $run 'GuiAdapterE2E.exe'
& $zig @flags (Join-Path $beta 'tests/gui_adapter_e2e.cpp') -o $exe -lcomctl32 -lcomdlg32 -lgdi32 -lgdiplus -ldwmapi -ladvapi32 -lshell32 -lole32 -luuid -lhid -lsetupapi -lcfgmgr32 *> (Join-Path $beta "report/logs/gui-adapter-$Configuration-build.log")
if($LASTEXITCODE -ne 0){throw 'GUI adapter fixture compile failed'}
Copy-Item -LiteralPath (Join-Path $beta 'dist/HoshizoraService.exe') -Destination (Join-Path $run 'HoshizoraService.exe')
$output=Join-Path $beta "report/logs/gui-adapter-$Configuration-tests.log"
$process=Start-Process -FilePath $exe -ArgumentList ('"'+$output+'"') -WindowStyle Hidden -Wait -PassThru
@{exitCode=$process.ExitCode;configuration=$Configuration;harnessHash=(Get-FileHash -LiteralPath $exe).Hash;workerHash=(Get-FileHash -LiteralPath (Join-Path $run 'HoshizoraService.exe')).Hash;scope='GUI + private real adapter preview; physical operations rejected';timeUtc=[datetime]::UtcNow.ToString('o')}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $beta "report/logs/gui-adapter-$Configuration-run.json") -Encoding utf8
Get-Content -LiteralPath $output
if($process.ExitCode -ne 0){throw 'GUI adapter integration failed'}
