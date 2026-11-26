$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$client=Join-Path $beta '.generated/tests/ProfileRestartClient.exe'
& $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -municode -O2 -s (Join-Path $beta 'tests/profile_restart_client.cpp') -o $client
if($LASTEXITCODE -ne 0){throw 'Profile restart client build failed'}
$runtime=Join-Path $beta ('.generated/profile-restart-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $runtime | Out-Null
Copy-Item -LiteralPath (Join-Path $beta 'dist/HoshizoraService.exe') -Destination (Join-Path $runtime 'HoshizoraService.exe')
foreach($phase in @('save','verify','recover')){
 if($phase -eq 'recover'){
  # Corrupt only this private mock's primary. Keep a valid backup as a disk-fault fixture.
  Copy-Item -LiteralPath (Join-Path $runtime 'simulation-data/profile.bin') -Destination (Join-Path $runtime 'simulation-data/profile.bin.previous') -Force
  [IO.File]::WriteAllBytes((Join-Path $runtime 'simulation-data/profile.bin'),[byte[]]@(0,1,2,3))
 }
 $server=Start-Process -FilePath (Join-Path $runtime 'HoshizoraService.exe') -ArgumentList '--mock' -WindowStyle Hidden -PassThru
 try{
  Start-Sleep -Milliseconds 200
  $mode=if($phase -eq 'save'){'save'}else{'verify'}
  & $client $mode
  if($LASTEXITCODE -ne 0){throw "Mock profile phase $phase failed"}
  if(!$server.WaitForExit(5000)-or $server.ExitCode -ne 0){throw 'Mock service failed to exit'}
  if($phase -eq 'recover'){
   if((Get-Item -LiteralPath (Join-Path $runtime 'simulation-data/profile.bin')).Length -ne 4){throw 'Recovery rewrote primary at startup'}
   Write-Output 'PASS corrupt primary recovered from validated backup; startup did not rewrite disk.'
  }
 }finally{if(!$server.HasExited){Stop-Process -Id $server.Id}}
}
Write-Output 'PASS isolated mock process restart. Installed Windows service was never stopped/started or configured.'
