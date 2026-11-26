param([ValidateSet('PREFLIGHT','POSTFLIGHT')][string]$Phase='PREFLIGHT')
$ErrorActionPreference='Stop'
$betaRoot=Split-Path $PSScriptRoot -Parent
$reportRoot=Join-Path $betaRoot 'report'
$output=Join-Path $reportRoot "HOST_$Phase.json"
if($Phase -eq 'PREFLIGHT' -and (Test-Path -LiteralPath $output)){throw 'HOST_PREFLIGHT.json already exists; refusing to overwrite baseline evidence.'}
function FileEvidence([string]$Path){
 if(!(Test-Path -LiteralPath $Path -PathType Leaf)){return [ordered]@{path=$Path;exists=$false}}
 $item=Get-Item -LiteralPath $Path
 return [ordered]@{path=$item.FullName;exists=$true;bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash;lastWriteUtc=$item.LastWriteTimeUtc.ToString('o')}
}
$registrations=@()
foreach($parent in @('HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall','HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall','HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall')){
 if(Test-Path -LiteralPath $parent){foreach($key in Get-ChildItem -LiteralPath $parent){
  $r=Get-ItemProperty -LiteralPath $key.PSPath -ErrorAction SilentlyContinue
  if($r.DisplayName -match 'HOSHIZORA|Luma RGB|LumaRgb' -or $key.PSChildName -match '^Hoshizora|^LumaRgb'){
   $registrations+=[ordered]@{registryPath=$key.Name;displayName=$r.DisplayName;displayVersion=$r.DisplayVersion;installLocation=$r.InstallLocation;uninstallString=$r.UninstallString}
  }
 }}
}
$services=@(Get-CimInstance Win32_Service | Where-Object {$_.Name -match '^(LedRamGpuService|Hoshizora.*|LumaRgb.*)$' -or $_.PathName -match '\\LumaRgb\\|\\Hoshizora[^\\]*\\'} | Select-Object Name,State,StartMode,ProcessId,PathName)
$protectedPaths=@('C:\Program Files\LumaRgb\LedRgbService.exe','C:\ProgramData\LedRamGpu\profile.bin','C:\ProgramData\LedRamGpu\profile.bin.bak')
$protectedFiles=@($protectedPaths | ForEach-Object {FileEvidence $_})
$roots=@($registrations | ForEach-Object {$_.installLocation} | Where-Object {$_} | Sort-Object -Unique)
$installations=@()
foreach($root in $roots){
 $files=@();foreach($name in @('Hoshizora.exe','HoshizoraService.exe','HoshizoraSession.exe','Uninstall.exe','installation.manifest','installation.log','.rollback\installation.manifest','.rollback\Hoshizora.exe','review-preserve.txt')){$files+=FileEvidence (Join-Path $root $name)}
 $installations+=[ordered]@{root=$root;exists=(Test-Path -LiteralPath $root);files=$files}
}
$shortcuts=@();$programs=Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs';$desktop=[Environment]::GetFolderPath('Desktop')
foreach($folder in @('Hoshizora Beta','Hoshizora Beta 5')){foreach($name in @('Hoshizora.lnk','Uninstall Hoshizora.lnk')){$shortcuts+=FileEvidence (Join-Path (Join-Path $programs $folder) $name)}}
foreach($name in @('Hoshizora Beta.lnk','Hoshizora Beta 5.lnk')){$shortcuts+=FileEvidence (Join-Path $desktop $name)}
$config=@();foreach($folder in @('Hoshizora','HoshizoraBeta5','Hoshizora Beta 5')){
 $path=Join-Path $env:LOCALAPPDATA $folder
 if(Test-Path -LiteralPath $path){$config+=@(Get-ChildItem -LiteralPath $path -File | ForEach-Object {FileEvidence $_.FullName})}
}
$record=[ordered]@{schema=1;observedUtc=[DateTime]::UtcNow.ToString('o');phase=$Phase;method='Read-only CIM, registry and hashes of task-related files; no SCM mutation, IPC request, vendor SDK load or hardware handle opened';registrations=$registrations;installations=$installations;services=$services;protectedFiles=$protectedFiles;shortcuts=$shortcuts;userConfiguration=$config;relevantProcesses=@(Get-CimInstance Win32_Process | Where-Object {$_.Name -match '^(Hoshizora.*|LedRgb.*|iGameCenter.*|MoonCenter|Sync_light|AsrPolychromeRGB|PolychromeRGB)\.exe$'} | Select-Object Name,ProcessId,ExecutablePath);limitations='Snapshots are observations, not continuous monitoring. PID/state changes alone do not establish cause. No profile contents, unrelated applications or personal device serials collected.'}
$record | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $output -Encoding utf8
if($Phase -eq 'POSTFLIGHT'){
 $before=Get-Content -LiteralPath (Join-Path $reportRoot 'HOST_PREFLIGHT.json') -Raw | ConvertFrom-Json
 $comparisons=@();foreach($file in $record.protectedFiles){$old=@($before.protectedFiles | Where-Object {$_.path -eq $file.path});$comparisons+=@{path=$file.path;existsBefore=$old[0].exists;existsAfter=$file.exists;hashUnchanged=($old[0].exists -eq $file.exists -and $old[0].sha256 -eq $file.sha256)}}
 $baselineFiles=@($before.installations | ForEach-Object {$_.files})+@($before.shortcuts)+@($before.userConfiguration)
 $preserved=@();foreach($file in $baselineFiles | Where-Object {$_.exists}){$current=FileEvidence $file.path;$preserved+=@{path=$file.path;existsAfter=$current.exists;hashUnchanged=($current.sha256 -eq $file.sha256)}}
 $registrationChecks=@();foreach($old in $before.registrations){$current=@($record.registrations | Where-Object {$_.registryPath -eq $old.registryPath});$same=$current.Count -eq 1;if($same){foreach($key in @('displayName','displayVersion','installLocation','uninstallString')){if($current[0][$key] -ne $old.$key){$same=$false}}};$registrationChecks+=@{registryPath=$old.registryPath;unchanged=$same}}
 [ordered]@{comparedUtc=[DateTime]::UtcNow.ToString('o');protectedFiles=$comparisons;baselineFiles=$preserved;baselineRegistrations=$registrationChecks;servicesBefore=$before.services;servicesAfter=$record.services;causality='No causality inferred from snapshots. Review operation logs for actual mutation evidence.'} | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath (Join-Path $reportRoot 'HOST_SAFETY_COMPARISON.json') -Encoding utf8
}
Write-Output "Saved read-only $Phase snapshot: $output"
