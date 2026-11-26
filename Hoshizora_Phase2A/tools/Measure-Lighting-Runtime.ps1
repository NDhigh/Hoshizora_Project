param([ValidateRange(2,3600)][int]$Seconds=60,[switch]$BuildOnly,[switch]$SkipBuild)
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$generated=Join-Path $beta '.generated/lighting-benchmark'
New-Item -ItemType Directory -Force $generated | Out-Null
$exe=Join-Path $generated 'LightingRuntimeBenchmark.exe'
if(!$SkipBuild){
 & $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -DHOSHIZORA_BETA_SAFE -municode -O2 -s -Wall -Wextra (Join-Path $beta 'tests/lighting_runtime_benchmark.cpp') -o $exe -lpsapi -luser32 *> (Join-Path $beta 'report/logs/lighting-benchmark-build.log')
 if($LASTEXITCODE -ne 0){throw 'Lighting runtime benchmark build failed'}
}
if($BuildOnly){Write-Output $exe;return}
$timestamp=[datetime]::UtcNow.ToString('yyyyMMddTHHmmssZ')
$output=Join-Path $beta "report/lighting-benchmark-$timestamp"
New-Item -ItemType Directory -Path $output | Out-Null
$started=[datetime]::UtcNow
& $exe $output $Seconds *> (Join-Path $output 'run.log')
$code=$LASTEXITCODE
$environment=[ordered]@{startedUtc=$started.ToString('o');finishedUtc=[datetime]::UtcNow.ToString('o');exitCode=$code;configuration='Release C++17 -O2 -s x86_64 Windows';executable=$exe;executableSha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;windows=Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber;cpu=Get-CimInstance Win32_Processor | Select-Object Name,NumberOfCores,NumberOfLogicalProcessors;ramBytes=(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory;powerPlan=(& powercfg /getactivescheme | Out-String).Trim();scope='Mock adapters on Windows main host; no service or physical hardware actions';caveat='Other host processes are uncontrolled. CPU percent is one logical core equivalent; do not compare directly to Task Manager total CPU percent.'}
$environment|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $output 'environment.json') -Encoding utf8
Get-Content -LiteralPath (Join-Path $output 'run.log')
if($code -ne 0){throw 'Benchmark failed; retain failure logs and summary'}
Write-Output "Evidence: $output"
