param([ValidateRange(2,10)][int]$Rounds=3,[switch]$BuildOnly,[switch]$RunOnly)
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$build=Join-Path $beta '.generated/beta10-comparison'
$logs=Join-Path $beta 'report/logs'
New-Item -ItemType Directory -Force $build,$logs|Out-Null
$source=Join-Path $beta 'tests/beta10_performance_comparison.cpp'
function Source-Snapshot($root){
 $base=[IO.Path]::GetFullPath($root)
 return @(Get-ChildItem -LiteralPath (Join-Path $base 'src') -File -Recurse|Sort-Object FullName|ForEach-Object{[ordered]@{file=$_.FullName.Substring($base.Length+1).Replace('\','/');sha256=(Get-FileHash -LiteralPath $_.FullName).Hash}})
}
if(!$RunOnly){foreach($variant in @('Beta9','Beta10')){
 $flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-DHOSHIZORA_BETA_SAFE','-municode','-O2','-s')
 if($variant -eq 'Beta9'){$flags+='-DHOSHI_BENCH_BETA9'}
 $root=if($variant -eq 'Beta9'){Join-Path (Split-Path $beta -Parent) 'beta_version_9'}else{$beta}
 $snapshot=Source-Snapshot $root
 & $zig @flags $source -o (Join-Path $build "$variant.exe") -lcomctl32 -lcomdlg32 -lgdi32 -lgdiplus -ldwmapi -ladvapi32 -lshell32 -lole32 -luuid -lhid -lsetupapi -lcfgmgr32 -lpsapi *> (Join-Path $logs "beta10-comparison-$variant-build.log")
 if($LASTEXITCODE -ne 0){throw "Benchmark compile failed: $variant"}
 if((ConvertTo-Json -Depth 5 -Compress -InputObject $snapshot) -ne (ConvertTo-Json -Depth 5 -Compress -InputObject (Source-Snapshot $root))){throw 'Source changed during benchmark compilation'}
 [ordered]@{variant=$variant;scope='Embedded source fixture; does not execute the shipping GUI';sourceRoot=$root;sourceFiles=$snapshot;measurementSourceSha256=(Get-FileHash -LiteralPath $source).Hash;executableSha256=(Get-FileHash -LiteralPath (Join-Path $build "$variant.exe")).Hash;compilerSha256=(Get-FileHash -LiteralPath $zig).Hash;builtUtc=[datetime]::UtcNow.ToString('o')}|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $build "$variant-build.json") -Encoding UTF8
}}
if($BuildOnly){Write-Output $build;return}
$folder=Join-Path $beta ('report/performance-comparison-'+[datetime]::UtcNow.ToString('yyyyMMddTHHmmssZ'))
New-Item -ItemType Directory $folder|Out-Null
$runs=@()
for($round=0;$round -lt $Rounds;$round++){
 $order=if($round%2){@('Beta10','Beta9')}else{@('Beta9','Beta10')}
 foreach($variant in $order){
  $exe=Join-Path $build "$variant.exe";$name="$variant-$round.json";$out=Join-Path $folder $name
  $provenance=Get-Content -LiteralPath (Join-Path $build "$variant-build.json") -Raw|ConvertFrom-Json
  if($provenance.executableSha256 -ne (Get-FileHash -LiteralPath $exe).Hash){throw 'Harness binary differs from its build provenance'}
  if($provenance.measurementSourceSha256 -ne (Get-FileHash -LiteralPath $source).Hash){throw 'Measurement source changed after build'}
  $currentSnapshot=Source-Snapshot $provenance.sourceRoot
  if(($currentSnapshot|ConvertTo-Json -Depth 5 -Compress) -ne ($provenance.sourceFiles|ConvertTo-Json -Depth 5 -Compress)){throw 'Embedded GUI source changed after build'}
  $p=Start-Process -FilePath $exe -ArgumentList ('"'+$out+'"') -WindowStyle Hidden -Wait -PassThru
  $exitCode=$p.ExitCode;$p.Dispose()
  $runs+=[ordered]@{variant=$variant;round=$round;file=$name;sha256=$(if(Test-Path -LiteralPath $out){(Get-FileHash -LiteralPath $out).Hash}else{$null});executableSha256=$provenance.executableSha256;exitCode=$exitCode}
  Copy-Item -LiteralPath (Join-Path $build "$variant-build.json") -Destination (Join-Path $folder "$variant-build.json") -Force
  [ordered]@{roundsPerVariant=$Rounds;runs=$runs;measuredUtc=[datetime]::UtcNow.ToString('o');scope='Identical hidden native GUI source fixture, default Lighting page; no IPC/hardware. Alternating order, no discarded samples. Actual shipping GUI process measurements are separate.';complete=($runs.Count -eq $Rounds*2)}|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $folder 'run-manifest.json') -Encoding UTF8
  if($exitCode -ne 0){throw "Benchmark failed: $variant exit $exitCode"}
 }
}
function Stats($values){$v=@($values|Sort-Object);[ordered]@{n=$v.Count;mean=($v|Measure-Object -Average).Average;p95=$v[[Math]::Ceiling($v.Count*.95)-1];minimum=$v[0];maximum=$v[-1]}}
$result=[ordered]@{schema=1;percentile='Nearest rank; no outliers removed';variants=[ordered]@{}}
foreach($variant in @('Beta9','Beta10')){
 $records=@($runs|Where-Object{$_.variant -eq $variant}|ForEach-Object{Get-Content -LiteralPath (Join-Path $folder $_.file) -Raw|ConvertFrom-Json})
 $values=[ordered]@{}
 foreach($key in @('first_window_and_paint_ms','paint_mean_ms','paint_p95_ms','idle_cpu_percent_one_core','minimize_notification_cpu_percent_one_core')){$values[$key]=Stats @($records|ForEach-Object{$_.$key})}
 foreach($phase in @('after_idle','minimize_notification','after_resize','first_closed','final_closed')){
  $values[$phase]=[ordered]@{}
  foreach($key in @('private_bytes','working_set_bytes','gdi_objects','user_objects','handles','threads')){$values[$phase][$key]=Stats @($records|ForEach-Object{$_.$phase.$key})}
 }
 $values.closeCycleDelta=[ordered]@{}
 foreach($key in @('private_bytes','working_set_bytes','gdi_objects','user_objects','handles','threads')){$values.closeCycleDelta[$key]=Stats @($records|ForEach-Object{$_.final_closed.$key-$_.first_closed.$key})}
 $result.variants[$variant]=$values
}
$result|ConvertTo-Json -Depth 10|Set-Content -LiteralPath (Join-Path $folder 'summary.json') -Encoding UTF8
Write-Output "Evidence: $folder"
