$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$relative='releases/HOSHIZORA-0.1.0-native-windows-x64'
$packageRoot=Join-Path $projectRoot $relative
if(Test-Path -LiteralPath $packageRoot){throw 'Release folder already exists; use a new version rather than replacing a published candidate.'}
New-Item -ItemType Directory -Path $packageRoot | Out-Null
New-Item -ItemType Directory -Path (Join-Path $packageRoot 'vendor/iGameAPI'),(Join-Path $packageRoot 'docs') | Out-Null
foreach($name in @('LedRgbCenter.exe','LedRgbService.exe','LedRgbSession.exe')){Copy-Item -LiteralPath (Join-Path $projectRoot ('dist/'+$name)) -Destination (Join-Path $packageRoot $name)}
# This DLL is our source-built bridge, not the proprietary vendor DLL of the same name.
Copy-Item -LiteralPath (Join-Path $projectRoot 'dist/vendor/iGameAPI/iGameSpaceCalc.dll') -Destination (Join-Path $packageRoot 'vendor/iGameAPI/iGameSpaceCalc.dll')
foreach($name in @('HOSHIZORA_DESIGN_SYSTEM.md','HOSHIZORA_APPEARANCE_SPEC.md','HOSHIZORA_KNOWN_LIMITATIONS.md','HOSHIZORA_ROLLBACK.md')){Copy-Item -LiteralPath (Join-Path $projectRoot ('docs/'+$name)) -Destination (Join-Path $packageRoot ('docs/'+$name))}
Copy-Item -LiteralPath (Join-Path $projectRoot 'THIRD_PARTY_NOTICES.md') -Destination $packageRoot
@'
@echo off
start "" "%~dp0LedRgbCenter.exe" --offline
'@ | Set-Content -LiteralPath (Join-Path $packageRoot 'Preview HOSHIZORA.cmd') -Encoding ascii
@'
# HOSHIZORA / 星空 0.1.0

Built native Windows x64 release candidate. Run `Preview HOSHIZORA.cmd` for an offline GUI with all hardware IPC disabled. `LedRgbCenter.exe` without `--offline` reads status from the existing protocol-v7 service. Settings / Personal Universe persists per-user appearance separately from RGB.

This package does not install, replace or start the RGB service automatically. Service/session binaries are staged artifacts only. No installer, firmware, driver, proprietary vendor SDK, personal profile, wallpaper, toolchain or reverse-engineering report is bundled. Existing local licensed vendor dependencies are required for a future approved service installation. The frame bridge DLL is built from this project's own source.

New hardware/PWM/topology/boot/sleep tests were not performed in this UI release. Read `docs/HOSHIZORA_KNOWN_LIMITATIONS.md` and `docs/HOSHIZORA_ROLLBACK.md` before using live controls. Binaries are unsigned. All listed files are hashed in `manifest.json`; it intentionally does not hash itself.
'@ | Set-Content -LiteralPath (Join-Path $packageRoot 'README.md') -Encoding utf8
$files=@(Get-ChildItem -LiteralPath $packageRoot -File -Recurse | ForEach-Object {[pscustomobject]@{path=$_.FullName.Substring($packageRoot.Length+1).Replace('\','/');bytes=$_.Length;sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}})
$manifest=[ordered]@{schema=1;product='HOSHIZORA / 星空';version='0.1.0';architecture='Windows x64';configuration='Release';builtUtc=[DateTime]::UtcNow.ToString('o');status='built/offline-tested/proposed-not-installed';protocol=7;hardwareProfileSchema=7;appearanceSchema=1;vendorRedistribution='Excluded; no redistribution rights assumed';files=$files}
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $packageRoot 'manifest.json') -Encoding utf8
foreach($f in $files){$p=Join-Path $packageRoot $f.path;if((Get-Item -LiteralPath $p).Length -ne $f.bytes -or (Get-FileHash -LiteralPath $p).Hash -ne $f.sha256){throw "Manifest mismatch: $($f.path)"}}
$zip=$packageRoot+'.zip'
Compress-Archive -LiteralPath $packageRoot -DestinationPath $zip -CompressionLevel Optimal
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive=[IO.Compression.ZipFile]::OpenRead($zip)
try {foreach($entry in $archive.Entries){if($entry.FullName -match '\.generated|zig-x86|analysis/|profile\.bin|\.pdb$|iGameSpaceCalc.vendor'){throw "Excluded artifact in archive: $($entry.FullName)"}}}finally{$archive.Dispose()}
$manifest['archive']=[ordered]@{path=$relative+'.zip';bytes=(Get-Item -LiteralPath $zip).Length;sha256=(Get-FileHash -LiteralPath $zip).Hash}
$manifest['payloadManifestSha256']=(Get-FileHash -LiteralPath (Join-Path $packageRoot 'manifest.json')).Hash
$manifest['verification']='Every payload file hash and size checked after packaging; archive exclusions checked.'
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $projectRoot 'reports/HOSHIZORA_RELEASE_MANIFEST.json') -Encoding utf8
Write-Output "Verified $($files.Count) payload files. Package: $zip"
