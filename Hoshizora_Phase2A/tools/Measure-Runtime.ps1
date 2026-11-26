param([ValidateRange(2,300)][int]$Seconds=10,[string]$Label='Static', [string]$Output='', [int]$ProcessId=0)
$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
if(!$ProcessId) {
    $service=Get-CimInstance Win32_Service -Filter "Name='LedRamGpuService'"
    if($service.State -eq 'Running') { $ProcessId=[int]$service.ProcessId }
    else {
        $candidates=@(Get-Process -Name LedRgbService -ErrorAction Stop)
        if($candidates.Count -ne 1) { throw 'Specify -ProcessId when multiple controllers are running.' }
        $ProcessId=$candidates[0].Id
    }
}
# Get-Process.TotalProcessorTime can be null for a SYSTEM process from a
# non-elevated shell. Raw performance counters expose actual 100 ns CPU time;
# never coerce an inaccessible/null counter to zero.
function Read-Counters {
    $value=Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$ProcessId"
    if(!$value -or $null -eq $value.PercentProcessorTime -or $null -eq $value.Timestamp_Sys100NS) {
        throw 'Process performance counters are unavailable.'
    }
    return $value
}
$initial=Read-Counters
$samples=@()
for($i=0;$i -lt $Seconds*2;$i++) {
    Start-Sleep -Milliseconds 500
    $last=Read-Counters
    $samples+=[pscustomobject]@{WorkingSetMiB=$last.WorkingSet/1MB;PrivateMiB=$last.PrivateBytes/1MB;PrivateWorkingSetMiB=$last.WorkingSetPrivate/1MB}
}
$elapsed=([decimal]$last.Timestamp_Sys100NS-[decimal]$initial.Timestamp_Sys100NS)/10000
$cpu=([decimal]$last.PercentProcessorTime-[decimal]$initial.PercentProcessorTime)/10000
if($elapsed -le 0 -or $cpu -lt 0 -or $last.ElapsedTime -ne $initial.ElapsedTime) { throw 'Process restarted or performance counters did not advance.' }
$logicalCores=(Get-CimInstance Win32_ComputerSystem).NumberOfLogicalProcessors
$result=[pscustomobject]@{
    Label=$Label;ProcessId=$ProcessId;CounterSource='Win32_PerfRawData_PerfProc_Process';CpuMeasurementValid=$true
    DurationMs=[Math]::Round($elapsed,3);CpuMs=[Math]::Round($cpu,3)
    OneCoreCpuPercent=[Math]::Round($cpu/$elapsed*100,4)
    SystemCpuPercent=[Math]::Round($cpu/$elapsed*100/$logicalCores,4)
    LogicalCores=$logicalCores
    WorkingSetMiB=[Math]::Round(($samples.WorkingSetMiB|Measure-Object -Average).Average,2)
    PrivateMiB=[Math]::Round(($samples.PrivateMiB|Measure-Object -Average).Average,2)
    PrivateWorkingSetMiB=[Math]::Round(($samples.PrivateWorkingSetMiB|Measure-Object -Average).Average,2)
    Threads=$last.ThreadCount;Handles=$last.HandleCount
}
if(!$Output){$Output=Join-Path $projectRoot 'reports\runtime-memory.json'}
$result|ConvertTo-Json|Set-Content -LiteralPath $Output -Encoding utf8
$result
