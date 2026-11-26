param([switch]$Test,[string]$PayloadDir='dist',[string]$OutDir='dist')
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
function Find-ZigExecutable([string]$StartDir){$d=[IO.Path]::GetFullPath($StartDir);while($d){$c=Join-Path $d 'tools\zig-x86_64-windows-0.15.2\zig.exe';if(Test-Path -LiteralPath $c -PathType Leaf){return $c};$p=Split-Path -Parent $d;if(!$p -or $p -eq $d){break};$d=$p};return $null}
$zig=Find-ZigExecutable -StartDir $PSScriptRoot
if(!$zig){throw 'Pinned Zig 0.15.2 toolchain not found above workspace.'}
$generated=Join-Path $beta '.generated/setup'
$outRoot=if([IO.Path]::IsPathRooted($OutDir)){$OutDir}else{Join-Path $beta $OutDir}
$payloadRoot=if([IO.Path]::IsPathRooted($PayloadDir)){$PayloadDir}else{Join-Path $beta $PayloadDir}
New-Item -ItemType Directory -Force $generated,$outRoot | Out-Null
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-municode','-O2','-s','-Wall','-Wextra')
$libs=@('-lshell32','-lole32','-luuid','-ladvapi32','-lbcrypt','-lgdi32','-lcomctl32')
Push-Location $beta
try {
 $asset=(Join-Path $beta 'assets').Replace('\','/')
 $base="#include <windows.h>`n101 ICON `"$asset/Hoshizora.ico`"`n1 RT_MANIFEST `"$asset/Hoshizora.manifest`"`n"
 $version=@'
1 VERSIONINFO
 FILEVERSION 0,2,0,10
 PRODUCTVERSION 0,2,0,10
 FILEFLAGSMASK 0x3fL
 FILEFLAGS 0x2L
 FILEOS 0x40004L
 FILETYPE 0x1L
BEGIN
 BLOCK "StringFileInfo"
 BEGIN
  BLOCK "040904B0"
  BEGIN
   VALUE "FileDescription", "HOSHIZORA Setup - Foundation Beta\0"
   VALUE "FileVersion", "0.2.0-beta.10\0"
   VALUE "ProductName", "HOSHIZORA RGB Control Center\0"
   VALUE "ProductVersion", "0.2.0-beta.10\0"
  END
 END
 BLOCK "VarFileInfo"
 BEGIN
  VALUE "Translation", 0x409, 1200
 END
END
'@
 $base+=$version
 $base | Set-Content -LiteralPath "$generated/uninstall.rc" -Encoding utf8
 & $zig rc /fo "$generated/uninstall.res" "$generated/uninstall.rc"
 if($LASTEXITCODE -ne 0){throw 'Uninstaller resources failed'}
 $outUninstall=Join-Path $outRoot 'Uninstall.exe'
 $outSetup=Join-Path $outRoot 'HoshizoraSetup-x64.exe'
 & $zig @flags '-DHOSHI_UNINSTALL' 'installer/setup.cpp' "$generated/uninstall.res" '-o' $outUninstall '-Wl,--subsystem,windows' @libs
 if($LASTEXITCODE -ne 0){throw 'Uninstaller build failed'}
 $items=@(
  @{name='Hoshizora.exe';path=(Join-Path $payloadRoot 'Hoshizora.exe')},
  @{name='HoshizoraService.exe';path=(Join-Path $payloadRoot 'HoshizoraService.exe')},
  @{name='HoshizoraSession.exe';path=(Join-Path $payloadRoot 'HoshizoraSession.exe')},
  @{name='Uninstall.exe';path=$outUninstall},
  @{name='THIRD_PARTY_NOTICES.md';path=(Join-Path $beta 'THIRD_PARTY_NOTICES.md')},
  @{name='DEPLOYMENT.txt';path=(Join-Path $beta 'installer/DEPLOYMENT.txt')}
 )
 $startupExe=Join-Path $payloadRoot 'HoshizoraStartup.exe'
 if(Test-Path -LiteralPath $startupExe){
  $items+=@{name='HoshizoraStartup.exe';path=$startupExe}
 }
 foreach($pawnFile in @('SmbusI801.bin','COPYING.LGPL-2.1')){
  $pf=Join-Path $payloadRoot $pawnFile
  if(Test-Path -LiteralPath $pf){
   $items+=@{name=$pawnFile;path=$pf}
  }
 }
 $header="#pragma once`nstruct EmbeddedPayload { int resource; const wchar_t* name; const char* sha256; };`nstatic const EmbeddedPayload EmbeddedPayloads[]={"; $resource=$base+"`n"; $id=200
 $payloadAssociation=@()
 foreach($item in $items){
  $path=$item.path.Replace('\','/'); $hash=(Get-FileHash -LiteralPath $item.path -Algorithm SHA256).Hash.ToLowerInvariant()
  $header+="`n {$id,L`"$($item.name)`",`"$hash`"},"
  $payloadAssociation+=@{name=$item.name;resourceId=$id;source=$path;sha256=$hash}
  $resource+="$id RCDATA `"$path`"`n"; $id++
 }
 $header+="`n};`n"; $header|Set-Content -LiteralPath "$generated/payload_generated.h" -Encoding utf8
 $resource|Set-Content -LiteralPath "$generated/setup.rc" -Encoding utf8
 & $zig rc /fo "$generated/setup.res" "$generated/setup.rc"
 if($LASTEXITCODE -ne 0){throw 'Setup payload resources failed'}
 & $zig @flags "-I$generated" 'installer/setup.cpp' "$generated/setup.res" '-o' $outSetup '-Wl,--subsystem,windows' @libs
 if($LASTEXITCODE -ne 0){throw 'Setup build failed'}
 foreach($entry in $payloadAssociation){if((Get-FileHash -LiteralPath $entry.source -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.sha256){throw "Payload changed during Setup build: $($entry.name)"}}
 @{version='0.2.0-beta.10';timestampUtc=[datetime]::UtcNow.ToString('o');payloadDir=$payloadRoot;outDir=$outRoot;setupSha256=(Get-FileHash -LiteralPath $outSetup -Algorithm SHA256).Hash.ToLowerInvariant();uninstallSha256=(Get-FileHash -LiteralPath $outUninstall -Algorithm SHA256).Hash.ToLowerInvariant();payload=$payloadAssociation;scope='Build association; source payload hashes rechecked after resource link. Shipping UI acceptance is separate.'}|ConvertTo-Json -Depth 5|Set-Content -LiteralPath "$generated/INSTALLER_PAYLOAD_BUILD.json" -Encoding utf8
 if($Test){
  & $zig @flags 'tests/installer_tests.cpp' '-o' '.generated/setup/InstallerTests.exe' @libs
  if($LASTEXITCODE -ne 0){throw 'Installer tests build failed'}
  $sandbox=Join-Path $generated ('sandbox-'+[guid]::NewGuid().ToString('N'))
  & '.generated/setup/InstallerTests.exe' $sandbox
  if($LASTEXITCODE -ne 0){throw 'Installer tests failed'}
 }
 Write-Output 'PASS: native setup + uninstaller built. No production install/service action performed.'
} finally {Pop-Location}
