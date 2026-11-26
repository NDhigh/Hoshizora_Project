param(
 [Parameter(Mandatory=$true)]
 [ValidateSet('PreInstall','PostInstall','PostCancel','PreUninstall','PostUninstall')]
 [string]$Phase,
 [string]$InstallRoot
)
$ErrorActionPreference='Stop'
# Reads only the Beta 5 installation namespace. The only writes are new JSON
# evidence files under this beta's report directory. Never launches Setup or
# Uninstall, stops a process/service, changes a shortcut, or edits registration.
$betaRoot=Split-Path $PSScriptRoot -Parent
$key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\HoshizoraBeta5'
$registered=Test-Path -LiteralPath $key
$registration=$null
if($registered){
 $item=Get-ItemProperty -LiteralPath $key
 $registration=[ordered]@{}
 foreach($name in @('DisplayName','DisplayVersion','InstallLocation','DisplayIcon','UninstallString','Publisher','NoModify','NoRepair')){
  $registration[$name]=$item.$name
 }
}
if(-not $InstallRoot){
 $InstallRoot=if($registered){$registration.InstallLocation}else{Join-Path $env:LOCALAPPDATA 'Programs\Hoshizora'}
}
if($InstallRoot -notmatch '^[A-Za-z]:[\\/]') {throw 'InstallRoot must be an absolute local Windows path.'}
$InstallRoot=[IO.Path]::GetFullPath($InstallRoot).TrimEnd('\','/')
if($InstallRoot.Length -le 3){throw 'InstallRoot must be a dedicated application folder, not a drive root.'}
if($registered -and $InstallRoot -ne [IO.Path]::GetFullPath($registration.InstallLocation).TrimEnd('\','/')){
 throw 'InstallRoot differs from the registered Beta 5 folder. No snapshot was written.'
}
$programs=Join-Path ([Environment]::GetFolderPath('Programs')) 'Hoshizora Beta 5'
$desktop=Join-Path ([Environment]::GetFolderPath('Desktop')) 'Hoshizora Beta 5.lnk'
$preferences=Join-Path $env:LOCALAPPDATA 'Hoshizora Beta 5'
function Read-FileEvidence([string]$Path){
 if(-not (Test-Path -LiteralPath $Path)){return [ordered]@{path=$Path;exists=$false}}
 $item=Get-Item -LiteralPath $Path -Force
 $reparse=($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0
 $result=[ordered]@{path=$Path;exists=$true;directory=[bool]$item.PSIsContainer;attributes=$item.Attributes.ToString();lastWriteUtc=$item.LastWriteTimeUtc.ToString('o')}
 if(-not $item.PSIsContainer -and -not $reparse){
  $result.bytes=$item.Length
  try{$result.sha256=(Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()}
  catch{$result.readError=$_.Exception.Message}
 }
 if($reparse){$result.warning='Reparse point recorded; contents not followed.'}
 return $result
}
$files=@()
foreach($name in @('Hoshizora.exe','HoshizoraService.exe','HoshizoraSession.exe','Uninstall.exe','THIRD_PARTY_NOTICES.md','DEPLOYMENT.txt','installation.manifest','installation.log')){
 $files+=Read-FileEvidence (Join-Path $InstallRoot $name)
}
$directories=@()
foreach($path in @($InstallRoot,(Join-Path $InstallRoot '.staging'),(Join-Path $InstallRoot '.rollback'),(Join-Path $InstallRoot '.recovery'),$preferences)){
 $entry=Read-FileEvidence $path
 if($entry.exists -and $entry.directory -and -not $entry.warning){
  $entry.children=@(Get-ChildItem -LiteralPath $path -Force | ForEach-Object {Read-FileEvidence $_.FullName})
 }
 $directories+=$entry
}
$shell=New-Object -ComObject WScript.Shell
try{
 $shortcuts=@()
 foreach($path in @((Join-Path $programs 'Hoshizora.lnk'),(Join-Path $programs 'Uninstall Hoshizora.lnk'),$desktop)){
  $entry=Read-FileEvidence $path
  if($entry.exists -and -not $entry.warning){
   # CreateShortcut opens an existing .lnk; Save is deliberately never called.
   $link=$shell.CreateShortcut($path)
   $entry.target=$link.TargetPath;$entry.arguments=$link.Arguments;$entry.workingDirectory=$link.WorkingDirectory
   [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($link)
  }
  $shortcuts+=$entry
 }
}finally{[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($shell)}
$processes=@()
$processReadError=$null
try{
 $prefix=$InstallRoot+'\'
 $processes=@(Get-CimInstance Win32_Process -Filter "Name='Hoshizora.exe' OR Name='HoshizoraService.exe' OR Name='HoshizoraSession.exe' OR Name='Uninstall.exe'" |
  Where-Object {$_.ExecutablePath -and $_.ExecutablePath.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)} |
  Select-Object ProcessId,ParentProcessId,Name,ExecutablePath,CreationDate)
}catch{$processReadError=$_.Exception.Message}
$logPath=Join-Path $InstallRoot 'installation.log'
$logTail=@()
if(Test-Path -LiteralPath $logPath -PathType Leaf){$logTail=@(Get-Content -LiteralPath $logPath -Tail 40)}
$snapshot=[ordered]@{
 schema='hoshizora.beta5.installation-evidence.v1';phase=$Phase;capturedUtc=[DateTime]::UtcNow.ToString('o')
 evidenceClass='HOST_READ_ONLY_SNAPSHOT';operationResult='NOT_INFERRED_FROM_SNAPSHOT';installRoot=$InstallRoot
 registrationKey=$key;registrationPresent=$registered;registration=$registration
 managedFiles=$files;directories=$directories;shortcuts=$shortcuts;installedProcesses=$processes;processReadError=$processReadError
 installationLogTail=$logTail
 scope='Beta 5 paths and registration only. No service, RGB, firmware, PWM, topology, launch, uninstall or activation commands.'
 limits='Cannot prove what was clicked, hardware behavior, power loss recovery, or helper completion. Correlate timestamps with owner GUI notes/screenshots. An absent registration alone is not a PASS.'
}
$evidenceDir=Join-Path $betaRoot 'report\logs\manual-installation'
[void](New-Item -ItemType Directory -Path $evidenceDir -Force)
$filename=('{0}-{1}-{2}.json' -f $Phase,[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ'),[guid]::NewGuid().ToString('N').Substring(0,8))
$output=Join-Path $evidenceDir $filename
$snapshot | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $output -Encoding utf8
Write-Output "Read-only Beta 5 snapshot saved: $output"
