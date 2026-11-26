$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force (Join-Path $beta 'report/screenshots') | Out-Null
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
Push-Location $beta
try {
 & $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -DHOSHIZORA_BETA_SAFE -municode -O2 -s -Wall -Wextra tests/gui_ipc_integration.cpp -o .generated/tests/GuiIpcIntegration.exe -lcomctl32 -lcomdlg32 -lgdi32 -lgdiplus -ldwmapi -ladvapi32 -lshell32 -lole32 -luuid -lhid -lsetupapi -lcfgmgr32 *> report/logs/gui-ipc-compile.log
 if($LASTEXITCODE -ne 0){throw 'GUI IPC compile failed'}
 $run=Join-Path $beta ('.generated/gui-ipc-'+[guid]::NewGuid().ToString('N'))
 New-Item -ItemType Directory -Force $run | Out-Null
 Copy-Item -LiteralPath "$beta/dist/HoshizoraService.exe" -Destination "$run/HoshizoraService.exe"
 $server=Start-Process -FilePath "$run/HoshizoraService.exe" -ArgumentList '--mock' -WindowStyle Hidden -PassThru
 try {
  Start-Sleep -Milliseconds 300
  & "$beta/.generated/tests/GuiIpcIntegration.exe" "$beta/report/screenshots/devices-no-device-mock.png" *> "$beta/report/logs/gui-ipc-integration.log"
  if($LASTEXITCODE -ne 0){throw 'GUI IPC integration failed'}
  if(!$server.WaitForExit(5000)){throw 'Mock did not exit'}
  if($server.ExitCode -ne 0){throw 'Mock service exit failure'}
 } finally {if(!$server.HasExited){Stop-Process -Id $server.Id -Force}}
 Get-Content "$beta/report/logs/gui-ipc-integration.log"
} finally {Pop-Location}
