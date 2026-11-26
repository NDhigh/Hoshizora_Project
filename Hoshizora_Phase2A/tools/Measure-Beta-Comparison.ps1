param([ValidateRange(3,30)][int]$Rounds=6)
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$runDir=Join-Path $beta ('report/performance-'+[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ'))
New-Item -ItemType Directory $runDir | Out-Null
$variants=@('Beta2','Beta3','Current')
foreach($variant in $variants){ & (Join-Path $PSScriptRoot 'Measure-Hoshizora.ps1') -Variant $variant -BuildOnly }
$manifest=[ordered]@{
 schema=1; start_utc=[DateTime]::UtcNow.ToString('o'); rounds_per_variant=$Rounds
 conditions='Identical offline harness; Release -O2 -s; hidden 1280x900 lighting page; default settings; 10 warmup paints, 120 sampled paints, 10 x 500 ms idle, 3000 ms minimize notification, 100 resizes, 50 in-process window cycles. No hardware or IPC. Rotating order; six fresh processes per variant by default. Process startup metric begins inside wmain, excludes OS loader and desktop presentation.'
 source_harness_sha256=(Get-FileHash -LiteralPath (Join-Path $beta 'tests/hoshizora_baseline_perf.cpp')).Hash
 build_flags='C++17 x86_64-windows-gnu -O2 -s; Current additionally HOSHIZORA_BETA_SAFE; selfTest/offline on all variants'
 environment=[ordered]@{
  windows=Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber
  processor=Get-CimInstance Win32_Processor | Select-Object Name,NumberOfCores,NumberOfLogicalProcessors
  system=Get-CimInstance Win32_ComputerSystem | Select-Object Manufacturer,Model,TotalPhysicalMemory
  power_plan=(& powercfg /getactivescheme | Out-String).Trim()
  isolation='Physical desktop host with other applications; not a dedicated performance lab. No intentional parallel build/tests during samples.'
 }; runs=@()
}
for($round=0;$round -lt $Rounds;$round++){
 for($position=0;$position -lt 3;$position++){
  $variant=$variants[($position+$round)%3]
  $file=('run-{0:D2}-{1}.json' -f ($round+1),$variant.ToLowerInvariant())
  $path=Join-Path $runDir $file
  $start=[DateTime]::UtcNow.ToString('o')
  & (Join-Path $PSScriptRoot 'Measure-Hoshizora.ps1') -Variant $variant -SkipBuild -OutputPath $path | Out-Null
  $data=Get-Content -LiteralPath $path -Raw -Encoding UTF8 | ConvertFrom-Json
  $exe=Join-Path $beta ('.generated/hoshizora-bench/measure-'+$variant.ToLowerInvariant()+'.exe')
  $manifest.runs+=@{round=$round+1;position=$position+1;variant=$variant;file=$file;start_utc=$start;end_utc=[DateTime]::UtcNow.ToString('o');sha256=(Get-FileHash -LiteralPath $path).Hash;harness_exe_sha256=(Get-FileHash -LiteralPath $exe).Hash}
  $manifest | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $runDir 'run-manifest.json') -Encoding UTF8
  Write-Output ("Round {0}/{1} {2}: startup={3} ms, paint P95={4} ms" -f ($round+1),$Rounds,$variant,$data.first_window_and_paint_ms,$data.paint_p95_ms)
 }
}
& python (Join-Path $PSScriptRoot 'Summarize-Performance.py') $runDir
if($LASTEXITCODE -ne 0){throw 'Performance summary failed'}
Write-Output "Raw measurements: $runDir"
