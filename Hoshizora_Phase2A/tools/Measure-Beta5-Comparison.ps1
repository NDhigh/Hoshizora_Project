param([ValidateRange(2,10)][int]$Rounds=3,[switch]$BuildOnly,[switch]$RunOnly)
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$build=Join-Path $beta '.generated/comparison'
New-Item -ItemType Directory -Force $build | Out-Null
if(!$RunOnly){foreach($variant in @('Beta4','Beta5')){
 $flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-DHOSHIZORA_BETA_SAFE','-municode','-O2','-s')
 if($variant -eq 'Beta4'){$flags+='-DHOSHI_BENCH_BETA4'}
 & $zig @flags (Join-Path $beta 'tests/hoshizora_baseline_perf.cpp') -o (Join-Path $build "$variant.exe") -lcomctl32 -lcomdlg32 -lgdi32 -lgdiplus -ldwmapi -ladvapi32 -lshell32 -lole32 -luuid -lhid -lsetupapi -lcfgmgr32 -lpsapi *> (Join-Path $beta "report/logs/comparison-$variant-build.log")
 if($LASTEXITCODE -ne 0){throw "Benchmark compile failed: $variant"}
}}
if($BuildOnly){return}
$folder=Join-Path $beta ('report/performance-'+[datetime]::UtcNow.ToString('yyyyMMddTHHmmssZ'))
New-Item -ItemType Directory $folder | Out-Null
$runs=@()
for($round=0;$round -lt $Rounds;$round++){
 $order=if($round%2){@('Beta5','Beta4')}else{@('Beta4','Beta5')}
 foreach($variant in $order){
  $exe=Join-Path $build "$variant.exe";$name="$variant-$round.json";$out=Join-Path $folder $name
  $p=Start-Process -FilePath $exe -ArgumentList ('"'+$out+'"') -WindowStyle Hidden -Wait -PassThru
  if($p.ExitCode -ne 0){throw "Benchmark failed: $variant exit $($p.ExitCode)"}
  $runs+=@{variant=$variant;file=$name;sha256=(Get-FileHash -LiteralPath $out).Hash;executableSha256=(Get-FileHash -LiteralPath $exe).Hash;exitCode=$p.ExitCode}
 }
}
@{rounds_per_variant=$Rounds;runs=$runs;measuredUtc=[datetime]::UtcNow.ToString('o');scope='Identical native hidden GUI fixture, default lighting page, no IPC/hardware; alternating order; real visible-host measurements recorded separately'}|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $folder 'run-manifest.json') -Encoding utf8
& python (Join-Path $beta 'tools/Summarize-Performance.py') $folder
if($LASTEXITCODE -ne 0){throw 'Performance aggregation failed'}
