param(
    [string]$Source = 'E:\Led_RGB_ControlCenter_For_PC\iGameCenter',
    [string]$Destination = (Join-Path $PSScriptRoot '..\dist\vendor')
)
$ErrorActionPreference = 'Stop'
$Source = (Resolve-Path -LiteralPath $Source).Path
$Destination = [IO.Path]::GetFullPath($Destination)
# Verified x64 import closure plus dynamically loaded SpaceCalc and the desktop helper.
# All files remain unmodified. No driver installer, kernel driver, COM registration,
# firmware or overclocking command is executed by this packaging script.
$relativeFiles = @(
    'iGameAPI\iGameGCard.dll',
    'iGameAPI\iGameDRAM.dll',
    'iGameAPI\iGameRGBDevice.dll',
    'iGameAPI\iGameEasyCalc.dll',
    'iGameAPI\iGameSpaceCalc.dll',
    'iGameAPI\iGameAPI.NVAPI.dll',
    'iGameAPI\msvcp140.dll',
    'iGameAPI\vcruntime140.dll',
    'iGameAPI\vcruntime140_1.dll',
    'iGameAPI\iGameAPI.LED.Immersive.exe',
    'License.txt'
)
foreach ($relative in $relativeFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $Source $relative) -PathType Leaf)) {
        throw "Missing required vendor file: $relative"
    }
}
New-Item -ItemType Directory -Path (Join-Path $Destination 'iGameAPI') -Force | Out-Null
$manifest = foreach ($relative in $relativeFiles) {
    $sourceFile = Join-Path $Source $relative
    $packageRelative = if ($relative -eq 'iGameAPI\iGameSpaceCalc.dll') { 'iGameAPI\iGameSpaceCalc.vendor.dll' } else { $relative }
    $targetFile = Join-Path $Destination $packageRelative
    if ([IO.Path]::GetFullPath($sourceFile) -eq [IO.Path]::GetFullPath($targetFile)) {
        throw 'Source and destination must differ.'
    }
    Copy-Item -LiteralPath $sourceFile -Destination $targetFile -Force
    $hash = (Get-FileHash -LiteralPath $sourceFile -Algorithm SHA256).Hash
    if ((Get-FileHash -LiteralPath $targetFile -Algorithm SHA256).Hash -ne $hash) {
        throw "Copy verification failed: $relative"
    }
    $item = Get-Item -LiteralPath $targetFile
    [PSCustomObject]@{Path=$packageRelative; Bytes=$item.Length; SHA256=$hash; Source=$sourceFile; FileVersion=$item.VersionInfo.FileVersion}
}
$manifest | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $Destination 'manifest.json') -Encoding utf8
$providerKey = 'Registry::HKEY_CLASSES_ROOT\CLSID\{84D8717B-4E1F-4607-9C1A-14E1BDB7B675}\InprocServer32'
$providerPath = $null
if (Test-Path -LiteralPath $providerKey) { $providerPath = (Get-Item -LiteralPath $providerKey).GetValue('') }
[PSCustomObject]@{
    RamProviderCLSID='{84D8717B-4E1F-4607-9C1A-14E1BDB7B675}'
    RamProviderPath=$providerPath
    RamProviderFileExists=[bool]($providerPath -and (Test-Path -LiteralPath $providerPath -PathType Leaf))
    ExcludedRazerDependency='RzChromaBroadcastAPI64.dll'
    RazerBundled=$false
    NvidiaDependency='NVIDIA display driver / nvapi64.dll installed in Windows'
    Note='Vendor files are copied from the local installation for interoperability. These binaries remain proprietary; this script grants no redistribution rights.'
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Destination 'external-dependencies.json') -Encoding utf8
Write-Host "Packaged $($manifest.Count) verified files ($([Math]::Round((($manifest | Measure-Object Bytes -Sum).Sum)/1MB,2)) MiB) to $Destination"
