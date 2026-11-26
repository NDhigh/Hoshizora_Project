$ErrorActionPreference = 'Stop'
$cloneRoot = Split-Path -Parent $PSScriptRoot
$exePath = Join-Path $cloneRoot '.generated\channel1-group-runtime\Hoshizora.exe'
$configRoot = Join-Path $cloneRoot '.generated\channel1-group-runtime\user-config'

if (-not (Test-Path -LiteralPath $exePath -PathType Leaf)) {
    throw "Hoshizora executable not found: $exePath"
}

New-Item -ItemType Directory -Force -Path $configRoot | Out-Null
$configRoot = (Resolve-Path -LiteralPath $configRoot).Path
Start-Process -FilePath $exePath `
    -WorkingDirectory (Split-Path -Parent $exePath) `
    -ArgumentList @('--config-root', $configRoot, '--maximized')
