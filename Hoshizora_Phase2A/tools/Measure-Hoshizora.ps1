param([ValidateSet('Baseline','Beta2','Beta3','Current')][string]$Variant='Current', [switch]$Quick, [switch]$BuildOnly, [switch]$SkipBuild, [string]$OutputPath='')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$outputRoot=Join-Path $projectRoot '.generated/hoshizora-bench'
New-Item -ItemType Directory -Force $outputRoot | Out-Null
$exe=Join-Path $outputRoot ('measure-'+$Variant.ToLowerInvariant()+'.exe')
$report=Join-Path $projectRoot ('report/HOSHIZORA_'+$Variant.ToUpperInvariant()+'_PERF.json')
if($OutputPath){$report=[IO.Path]::GetFullPath($OutputPath)}
$compileLog=Join-Path (Join-Path $projectRoot 'report/logs') ('compile-'+$Variant.ToLowerInvariant()+'.log')
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-municode','-O2','-s','-Wno-cast-function-type-mismatch')
if($Variant -eq 'Baseline'){$flags+='-DHOSHI_BENCH_FROZEN'}
if($Variant -eq 'Beta2'){$flags+='-DHOSHI_BENCH_BETA2'}
if($Variant -eq 'Beta3'){$flags+='-DHOSHI_BENCH_BETA3'}
if($Variant -eq 'Current'){$flags+='-DHOSHIZORA_BETA_SAFE'}
Push-Location $projectRoot
try {
    if(!$SkipBuild){
        & $zig @flags 'tests/hoshizora_baseline_perf.cpp' '-o' $exe '-lcomctl32' '-lcomdlg32' '-lgdi32' '-lgdiplus' '-ldwmapi' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lpsapi' *> $compileLog
        if($LASTEXITCODE -ne 0){Get-Content -LiteralPath $compileLog -Tail 40;throw 'Offline GUI performance harness compile failed'}
    }
    if($BuildOnly){return}
    $arguments=@(('"'+$report+'"'))
    if($Quick){$arguments+='--quick'}
    $process=Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if(!$process.WaitForExit(120000)){Stop-Process -Id $process.Id -Force;throw 'Offline GUI performance harness timed out'}
    if($process.ExitCode -ne 0){throw "Offline GUI performance harness failed: $($process.ExitCode)"}
    Get-Content -LiteralPath $report
} finally {Pop-Location}
