param([switch]$FullPayload)
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
function Find-ZigExecutable([string]$StartDir){$d=[IO.Path]::GetFullPath($StartDir);while($d){$c=Join-Path $d 'tools\zig-x86_64-windows-0.15.2\zig.exe';if(Test-Path -LiteralPath $c -PathType Leaf){return $c};$p=Split-Path -Parent $d;if(!$p -or $p -eq $d){break};$d=$p};return $null}
$zig=Find-ZigExecutable -StartDir $PSScriptRoot
if(!$zig){throw 'Pinned Zig 0.15.2 toolchain not found above workspace.'}
$generated=Join-Path $beta '.generated/setup'
$logs=Join-Path $beta 'report/logs'
New-Item -ItemType Directory -Force $generated,$logs | Out-Null
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-municode','-O2','-s','-Wall','-Wextra')
$libs=@('-lshell32','-lole32','-luuid','-ladvapi32','-lbcrypt','-lgdi32','-lcomctl32','-lpsapi')
Push-Location $beta
try {
 $cases=@(@{source='installer_tests';exe='InstallerTests';log='installer-core'},@{source='installer_process_tests';exe='InstallerProcessTests';log='installer-process'},@{source='installer_migration_tests';exe='InstallerMigrationTests';log='installer-migration'})
 if($FullPayload){$cases+=@{source='installer_runtime_tests';exe='InstallerRuntimeTests';log='installer-runtime'}}
 foreach($case in $cases){
  $prevEap=$ErrorActionPreference;$ErrorActionPreference='Continue'
  & $zig @flags ('tests/'+$case.source+'.cpp') '-o' ('.generated/setup/'+$case.exe+'.exe') @libs *> (Join-Path $logs ($case.log+'-build.log'))
  $buildCode=$LASTEXITCODE;$ErrorActionPreference=$prevEap
  if($buildCode -ne 0){throw "$($case.source) build failed"}
  $sandbox=Join-Path $generated ($case.log+'-'+[guid]::NewGuid().ToString('N'))
  $arguments=@($sandbox);if($case.source -eq 'installer_runtime_tests'){$arguments=@($beta,$sandbox)}
  $testExe=Join-Path $generated ($case.exe+'.exe')
  $binaryHash=(Get-FileHash -LiteralPath $testExe -Algorithm SHA256).Hash.ToLowerInvariant()
  $payload=@();if($case.source -eq 'installer_runtime_tests'){foreach($name in @('Hoshizora.exe','HoshizoraService.exe','HoshizoraSession.exe','Uninstall.exe')){$path=Join-Path $beta ('dist/'+$name);$payload+=@{file=$name;sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()}}}
  $started=[datetime]::UtcNow.ToString('o')
  & $testExe @arguments *> (Join-Path $logs ($case.log+'-tests.log'))
  $code=$LASTEXITCODE
  [pscustomobject]@{test=$case.source;exitCode=$code;isolatedRoot=$sandbox;startedUtc=$started;timestampUtc=[datetime]::UtcNow.ToString('o');executable=$testExe;executableHash=$binaryHash;binaryUnchanged=($binaryHash -eq (Get-FileHash -LiteralPath $testExe -Algorithm SHA256).Hash.ToLowerInvariant());payload=$payload;logHash=(Get-FileHash -LiteralPath (Join-Path $logs ($case.log+'-tests.log')) -Algorithm SHA256).Hash.ToLowerInvariant();scope='Source fixture with isolated files/HKCU; full-payload case runs the copied current GUI. Shipping Setup/Uninstall UI acceptance is separate.'} | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $logs ($case.log+'-run.json')) -Encoding UTF8
  if(Test-Path -LiteralPath (Join-Path $sandbox 'process-resources.csv')){Copy-Item -LiteralPath (Join-Path $sandbox 'process-resources.csv') -Destination (Join-Path $beta 'report/INSTALLER_PROCESS_RESOURCES.csv') -Force}
  Get-Content -LiteralPath (Join-Path $logs ($case.log+'-tests.log')) -Tail 1
  if($code -ne 0){throw "$($case.source) failed ($code); preserve fixture and logs"}
 }
} finally {Pop-Location}
