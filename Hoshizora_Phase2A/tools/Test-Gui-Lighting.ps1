param([ValidateSet('Release','Debug')][string]$Configuration='Release')
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$exe=Join-Path $beta '.generated/GuiLightingE2E.exe'
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-DHOSHIZORA_BETA_SAFE','-municode','-Wall','-Wextra')
if($Configuration -eq 'Release'){$flags+=@('-O2','-s')}else{$flags+=@('-O0','-g')}
$tag=$Configuration.ToLowerInvariant()
& $zig @flags (Join-Path $beta 'tests/gui_lighting_e2e.cpp') -o $exe -lcomctl32 -lcomdlg32 -lgdi32 -lgdiplus -ldwmapi -ladvapi32 -lshell32 -lole32 -luuid -lhid -lsetupapi -lcfgmgr32 *> (Join-Path $beta "report/logs/gui-lighting-$tag-build.log")
if($LASTEXITCODE -ne 0){throw 'GUI lighting fixture compile failed'}
$output=Join-Path $beta "report/GUI_LIGHTING_E2E_$($Configuration.ToUpperInvariant()).jsonl"
$started=[datetime]::UtcNow
$process=Start-Process -FilePath $exe -ArgumentList ('"'+$output+'"') -WindowStyle Hidden -Wait -PassThru
@{startedUtc=$started.ToString('o');finishedUtc=[datetime]::UtcNow.ToString('o');exitCode=$process.ExitCode;configuration=$Configuration;executableHash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;evidence=$output;scope='Real Win32 dispatch, hidden fixture, mock adapters only'} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $beta "report/logs/gui-lighting-$tag-run.json") -Encoding utf8
if($process.ExitCode -ne 0){throw 'GUI lighting integration failed; process exit code is part of acceptance'}
Get-Content -LiteralPath $output -Tail 1
