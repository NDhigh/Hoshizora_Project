param([ValidateSet('BEFORE','AFTER')][string]$Phase='AFTER',[switch]$InvestigatePid)
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$service=Get-CimInstance Win32_Service -Filter "Name='LedRamGpuService'" | Select-Object Name,State,StartMode,ProcessId,PathName
$process=$null
if($service.ProcessId){$process=Get-CimInstance Win32_Process -Filter "ProcessId=$($service.ProcessId)" | Select-Object ProcessId,ParentProcessId,CreationDate,ExecutablePath}
$files=@('C:\Program Files\LumaRgb\LedRgbService.exe','C:\ProgramData\LedRamGpu\profile.bin') | ForEach-Object {
 if(Test-Path -LiteralPath $_){[pscustomobject]@{path=$_;size=(Get-Item -LiteralPath $_).Length;sha256=(Get-FileHash -LiteralPath $_).Hash}}
}
[ordered]@{observedUtc=[DateTime]::UtcNow.ToString('o');service=$service;process=$process;files=@($files);scope='Read-only CIM and hashes; no service start/stop/configuration, hardware access or profile modification'} | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $beta "report/SAFETY_$Phase.json") -Encoding UTF8
if($InvestigatePid){
 $start=[datetime]'2026-10-29T16:00:00Z';$end=[datetime]'2026-10-29T22:05:00Z'
 $queries=@(@{log='System';ids=@(7031,7034,7035,7036,7040,7045)},@{log='Application';ids=@(1000,1001)},@{log='Security';ids=@(4688,4689)})
 $results=@()
 foreach($query in $queries){
  try {
   $events=@(Get-WinEvent -FilterHashtable @{LogName=$query.log;Id=$query.ids;StartTime=$start;EndTime=$end} -ErrorAction Stop | Where-Object {$_.Message -match 'LedRamGpu|LedRgbService|LumaRgb' -or $_.ToXml() -match 'LedRamGpu|LedRgbService|LumaRgb'})
   $results+=@{log=$query.log;status='QUERY SUCCEEDED';matchingEvents=@($events | ForEach-Object {@{timeUtc=$_.TimeCreated.ToUniversalTime().ToString('o');recordId=$_.RecordId;eventId=$_.Id;provider=$_.ProviderName;message=$_.Message;xml=$_.ToXml()}})}
  }catch{$results+=@{log=$query.log;status='NO EVENTS OR QUERY UNAVAILABLE';error=$_.Exception.Message;matchingEvents=@()}}
 }
 [ordered]@{queriedUtc=[DateTime]::UtcNow.ToString('o');rangeStartUtc=$start.ToUniversalTime().ToString('o');rangeEndUtc=$end.ToUniversalTime().ToString('o');target='2284 -> 16288';queries=$results;currentProcess=$process;conclusion='CAUSE UNDETERMINED; event matches require human causal assessment, absence is not proof of no restart.'} | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $beta 'report/PID_INVESTIGATION.json') -Encoding UTF8
}
