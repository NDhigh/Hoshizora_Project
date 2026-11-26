param(
 [Parameter(Mandatory=$true)][int]$ProcessId,
 [Parameter(Mandatory=$true)][string]$ExpectedExecutable,
 [ValidateSet('GUI-visible-idle','GUI-minimized','GUI-lighting-studio','GUI-device-list','GUI-mock-effect','adapter-authorized-idle')][string]$Scenario='GUI-visible-idle',
 [ValidateRange(5,300)][int]$Seconds=30,
 [ValidateRange(250,2000)][int]$IntervalMs=500,
 [string]$Output=''
)
# Read-only attachment to an already-started process. Does not launch, close,
# automate a window, contact IPC, initialize an adapter, or alter its workload.
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$expected=[IO.Path]::GetFullPath($ExpectedExecutable)
if(!(Test-Path -LiteralPath $expected -PathType Leaf)){throw 'Expected executable is absent'}
if(!$Output){$Output=Join-Path $beta ('report/performance-'+[datetime]::UtcNow.ToString('yyyyMMddTHHmmssZ')+'-'+$Scenario+'.json')}
$outputPath=[IO.Path]::GetFullPath($Output)
$reportRoot=[IO.Path]::GetFullPath((Join-Path $beta 'report'))+[IO.Path]::DirectorySeparatorChar
if(!$outputPath.StartsWith($reportRoot,[StringComparison]::OrdinalIgnoreCase)){throw 'Output must stay inside this Beta 7 report folder'}
New-Item -ItemType Directory -Force (Split-Path $outputPath -Parent)|Out-Null
if(!(('HoshizoraBeta7Counters' -as [type]))){
 Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class HoshizoraBeta7Counters {
 [DllImport("user32.dll", SetLastError=true)] public static extern uint GetGuiResources(IntPtr hProcess, uint uiFlags);
 [DllImport("kernel32.dll")] public static extern void SetLastError(uint error);
}
'@
}
function Percentile($values){$sorted=@($values|Sort-Object);return [double]$sorted[[Math]::Ceiling($sorted.Count*.95)-1]}
$process=Get-Process -Id $ProcessId -ErrorAction Stop
if(![String]::Equals([IO.Path]::GetFullPath($process.Path),$expected,[StringComparison]::OrdinalIgnoreCase)){throw 'PID does not match expected executable path'}
$hash=(Get-FileHash -LiteralPath $expected -Algorithm SHA256).Hash
$creation=$process.StartTime.ToUniversalTime().ToString('o')
$clock=[Diagnostics.Stopwatch]::StartNew()
$cores=[Environment]::ProcessorCount
$samples=[Collections.Generic.List[object]]::new()
function Read-Sample {
 $process.Refresh()
 if($process.HasExited -or $process.StartTime.ToUniversalTime().ToString('o') -ne $creation){throw 'Measured process ended or identity changed'}
 if($null -eq $process.TotalProcessorTime){throw 'CPU counter unavailable; refusing zero substitution'}
 [HoshizoraBeta7Counters]::SetLastError(0)
 $gdi=[HoshizoraBeta7Counters]::GetGuiResources($process.Handle,0)
 if(!$gdi -and [Runtime.InteropServices.Marshal]::GetLastWin32Error()){throw 'GDI counter unavailable'}
 [HoshizoraBeta7Counters]::SetLastError(0)
 $user=[HoshizoraBeta7Counters]::GetGuiResources($process.Handle,1)
 if(!$user -and [Runtime.InteropServices.Marshal]::GetLastWin32Error()){throw 'USER counter unavailable'}
 return [ordered]@{elapsedMs=$clock.Elapsed.TotalMilliseconds;cpuMs=$process.TotalProcessorTime.TotalMilliseconds;privateBytes=$process.PrivateMemorySize64;workingSetBytes=$process.WorkingSet64;handles=$process.HandleCount;threads=$process.Threads.Count;gdiObjects=$gdi;userObjects=$user}
}
$started=[datetime]::UtcNow.ToString('o');$before=Read-Sample;$previous=$before;$failure=$null
try{
 while($clock.Elapsed.TotalSeconds -lt $Seconds){
  Start-Sleep -Milliseconds $IntervalMs
  $sample=Read-Sample;$wall=$sample.elapsedMs-$previous.elapsedMs;$cpu=$sample.cpuMs-$previous.cpuMs
  if($wall -le 0 -or $cpu -lt 0){throw 'Invalid elapsed/CPU counter delta'}
  $sample.cpuOneCorePercent=$cpu/$wall*100
  $sample.cpuWholeMachinePercent=$sample.cpuOneCorePercent/$cores
  $samples.Add([pscustomobject]$sample);$previous=$sample
 }
 if((Get-FileHash -LiteralPath $expected -Algorithm SHA256).Hash -ne $hash){throw 'Executable changed during measurement'}
}catch{$failure=$_.Exception.Message}
$summary=$null
if($samples.Count){
 $last=$samples[$samples.Count-1];$elapsed=$last.elapsedMs-$before.elapsedMs
 $summary=[ordered]@{durationMs=$elapsed;cpuMs=$last.cpuMs-$before.cpuMs;cpuAveragePercentOneCore=($last.cpuMs-$before.cpuMs)/$elapsed*100;cpuP95PercentOneCore=Percentile $samples.cpuOneCorePercent;privateBytesAverage=($samples.privateBytes|Measure-Object -Average).Average;privateBytesMax=($samples.privateBytes|Measure-Object -Maximum).Maximum;workingSetBytesAverage=($samples.workingSetBytes|Measure-Object -Average).Average;last=$last}
}
[ordered]@{schema=1;status=$(if($failure){'FAIL'}else{'MEASURED'});failure=$failure;scenario=$Scenario;scenarioEvidence='Scenario label supplied by operator; correlate with GUI screenshot. Sampler does not verify active page or visibility.';startedUtc=$started;finishedUtc=[datetime]::UtcNow.ToString('o');processId=$ProcessId;processStartUtc=$creation;executable=$expected;executableSha256=$hash;samplerSha256=(Get-FileHash -LiteralPath $PSCommandPath).Hash;logicalProcessors=$cores;sampleIntervalTargetMs=$IntervalMs;requestedSeconds=$Seconds;counterSource='Process.TotalProcessorTime, PrivateMemorySize64, WorkingSet64, HandleCount, Threads.Count; GetGuiResources; Stopwatch';before=$before;summary=$summary;samples=@($samples.ToArray());limitations=@('Main host background workload uncontrolled. No outliers removed.','CPU P95 is nearest-rank of measured intervals; zero CPU is below counter resolution, not proof of zero work.','Read-only observation of this exact process only. Child processes and system-wide effect are not included.','Scenario label is not physical adapter readiness or optical evidence. No hardware commands or service mutations are performed by this sampler.')}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $outputPath -Encoding UTF8
$process.Dispose()
Write-Output $outputPath
if($failure){throw $failure}
