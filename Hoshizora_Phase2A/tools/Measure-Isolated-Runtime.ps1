param()
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$generated=Join-Path $beta '.generated/runtime-perf'
$logs=Join-Path $beta 'report/logs'
New-Item -ItemType Directory -Force $generated,$logs | Out-Null
$exe=Join-Path $generated 'RuntimePerf.exe'
& $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -municode -O2 -s -Wall -Wextra (Join-Path $beta 'tests/runtime_perf.cpp') -o $exe -lcomctl32 -lgdi32 -ladvapi32 -lshell32 -lole32 -luuid -lpsapi *> (Join-Path $logs 'runtime-perf-build.log')
if($LASTEXITCODE -ne 0){throw 'Isolated runtime resource harness failed to build'}
$sandbox=Join-Path $generated ('sandbox-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $sandbox | Out-Null
$service=Join-Path $sandbox 'HoshizoraService.exe'
Copy-Item -LiteralPath (Join-Path $beta 'dist/HoshizoraService.exe') -Destination $service
$report=Join-Path $beta 'report/HOSHIZORA_RUNTIME_PERF.json'
& $exe $sandbox $service $report *> (Join-Path $logs 'runtime-perf.log')
if($LASTEXITCODE -ne 0){throw 'Isolated runtime measurement failed; see log and JSON'}
$data=Get-Content -LiteralPath $report -Raw -Encoding UTF8 | ConvertFrom-Json
$data | Add-Member -NotePropertyName measured_utc -NotePropertyValue ([datetime]::UtcNow.ToString('o'))
$data | Add-Member -NotePropertyName build_configuration -NotePropertyValue 'Release (-O2 -s) C++17 x86_64-windows-gnu; measurement harness, service from beta dist'
$data | Add-Member -NotePropertyName sandbox -NotePropertyValue $sandbox
$data | Add-Member -NotePropertyName service_sha256 -NotePropertyValue (Get-FileHash -LiteralPath $service -Algorithm SHA256).Hash
$data | Add-Member -NotePropertyName harness_sha256 -NotePropertyValue (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
$environment=[pscustomobject]@{
 windows=Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber
 processor=Get-CimInstance Win32_Processor | Select-Object Name,NumberOfCores,NumberOfLogicalProcessors
 system=Get-CimInstance Win32_ComputerSystem | Select-Object Manufacturer,Model,TotalPhysicalMemory
 gpu=Get-CimInstance Win32_VideoController | Select-Object Name,CurrentHorizontalResolution,CurrentVerticalResolution
 power_plan=(& powercfg /getactivescheme | Out-String).Trim()
 display_note='Native fixture requests per-monitor-v2 awareness. Window size is 690x470 physical pixels; no real DPI transition measured.'
}
$data | Add-Member -NotePropertyName environment -NotePropertyValue $environment
$data | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $report -Encoding UTF8
Get-Content -LiteralPath (Join-Path $logs 'runtime-perf.log')
