$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$exe=Join-Path $beta '.generated/tests/GuiRuntimeSafety.exe'
& $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -municode -O2 -s -Wall -Wextra (Join-Path $beta 'tests/gui_runtime_safety.cpp') -o $exe -lcomctl32 -lcomdlg32 -lgdi32 -lgdiplus -ldwmapi -ladvapi32 -lshell32 -lole32 -luuid -lhid -lsetupapi -lcfgmgr32 *> (Join-Path $beta 'report/logs/gui-runtime-build.log')
if($LASTEXITCODE -ne 0){throw 'GUI runtime fixture build failed'}
& $exe *> (Join-Path $beta 'report/logs/gui-runtime-tests.log')
if($LASTEXITCODE -ne 0){throw 'GUI runtime fixture failed'}
Get-Content (Join-Path $beta 'report/logs/gui-runtime-tests.log') -Tail 1
