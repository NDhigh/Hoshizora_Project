$ErrorActionPreference = 'Stop'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Stopping portable service and restarting LedRamGpuService requires an elevated Administrator PowerShell session.'
}

$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$serviceExe = Join-Path $projectRoot 'dist-portable\HoshizoraService.exe'

Get-Process -Name 'Hoshizora' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue

if (Test-Path -LiteralPath $serviceExe -PathType Leaf) {
    & $serviceExe --stop 2>$null | Out-Null
    Start-Sleep -Milliseconds 800
}

Get-Process -Name 'HoshizoraService' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 300

$luma = Get-Service -Name 'LedRamGpuService' -ErrorAction SilentlyContinue
if ($luma -and $luma.Status -ne 'Running') {
    Write-Host 'Restarting LedRamGpuService...'
    Start-Service -Name 'LedRamGpuService'
    $luma.WaitForStatus('Running', [TimeSpan]::FromSeconds(15))
}

Get-Service -Name 'LedRamGpuService' | Select-Object Name,Status,StartType | Format-Table -AutoSize
