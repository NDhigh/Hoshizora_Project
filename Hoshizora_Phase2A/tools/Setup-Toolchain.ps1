$ErrorActionPreference='Stop'
$release=Invoke-RestMethod 'https://ziglang.org/download/index.json'
$package=$release.'0.15.2'.'x86_64-windows'
$zip=Join-Path $PSScriptRoot 'zig.zip'
if (!(Test-Path -LiteralPath $zip)) { Invoke-WebRequest -Uri $package.tarball -OutFile $zip }
if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne $package.shasum) { throw 'Zig checksum mismatch' }
Expand-Archive -LiteralPath $zip -DestinationPath $PSScriptRoot -Force
