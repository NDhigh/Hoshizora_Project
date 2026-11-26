param(
    [switch]$LaunchGui = $true
)
$ErrorActionPreference = 'Stop'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'This live hardware trial requires an elevated Administrator PowerShell session (needed to stop LedRamGpuService and access CTIIO for Lexar RAM).'
}

$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$distPortable = Join-Path $projectRoot 'dist-portable'
$stagedPortable = Join-Path $projectRoot 'dist-portable-staged'
$serviceExe = Join-Path $distPortable 'HoshizoraService.exe'
$guiExe = Join-Path $distPortable 'Hoshizora.exe'
$logDir = Join-Path $projectRoot 'report\live-trial'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null

# Stop any prior portable trial processes before updating binaries.
Get-Process -Name 'Hoshizora' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
if (Test-Path -LiteralPath $serviceExe -PathType Leaf) {
    & $serviceExe --stop 2>$null | Out-Null
    Start-Sleep -Milliseconds 600
}
Get-Process -Name 'HoshizoraService' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 300

if (Test-Path -LiteralPath $stagedPortable -PathType Container) {
    Write-Host 'Applying newly compiled portable binaries from dist-portable-staged -> dist-portable...'
    $stagedHasVendor = Test-Path -LiteralPath (Join-Path $stagedPortable 'vendor') -PathType Container
    Get-ChildItem -LiteralPath $stagedPortable -Recurse -File | ForEach-Object {
        $rel = $_.FullName.Substring($stagedPortable.Length + 1)
        $dst = Join-Path $distPortable $rel
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dst) | Out-Null
        Copy-Item -LiteralPath $_.FullName -Destination $dst -Force
    }
    if (-not $stagedHasVendor) {
        $oldVendor = Join-Path $distPortable 'vendor'
        if (Test-Path -LiteralPath $oldVendor -PathType Container) {
            Remove-Item -LiteralPath $oldVendor -Recurse -Force
            Write-Host 'Removed legacy vendor DLL folder from dist-portable (now 0 vendor DLLs).'
        }
    }
    Remove-Item -LiteralPath $stagedPortable -Recurse -Force
}

foreach ($required in @($serviceExe, $guiExe, (Join-Path $distPortable 'SmbusI801.bin'))) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Required portable runtime file is missing: $required"
    }
}

$luma = Get-Service -Name 'LedRamGpuService' -ErrorAction SilentlyContinue
if ($luma -and $luma.Status -ne 'Stopped') {
    Write-Host 'Stopping LedRamGpuService temporarily...'
    Stop-Service -Name 'LedRamGpuService' -Force
    $luma.WaitForStatus('Stopped', [TimeSpan]::FromSeconds(15))
}

$conflictProcs = Get-Process | Where-Object { $_.ProcessName -match '^(MoonCenter|Sync_light)$' }
if ($conflictProcs) {
    Write-Warning ('Detected Coolmoon-conflicting process(es): ' + (($conflictProcs | Select-Object -ExpandProperty ProcessName) -join ', '))
}

Write-Host 'Running offline-safe elevated --probe to verify GPU + 2x Lexar RAM + ASRock PCB enumeration...'
$probeLog = Join-Path $logDir 'probe.txt'
& $serviceExe --probe $probeLog | Tee-Object -Variable probeOut | Out-Null
$probeCode = $LASTEXITCODE
if (Test-Path -LiteralPath $probeLog -PathType Leaf) { Get-Content -LiteralPath $probeLog }
if ($probeCode -ne 0) {
    Write-Warning "HoshizoraService --probe exited with code $probeCode"
}

Write-Host 'Starting HoshizoraService.exe --console (elevated portable runtime)...'
$svcProc = Start-Process -FilePath $serviceExe -ArgumentList '--console' -WorkingDirectory $distPortable -WindowStyle Hidden -PassThru

$pipeReady = $false
for ($i = 0; $i -lt 30; $i++) {
    if ($svcProc.HasExited) { throw "HoshizoraService.exe exited prematurely with code $($svcProc.ExitCode)" }
    & $serviceExe --status (Join-Path $logDir 'status-initial.txt') | Out-Null
    if ($LASTEXITCODE -eq 0) { $pipeReady = $true; break }
    Start-Sleep -Milliseconds 200
}
if (-not $pipeReady) { throw 'Timed out waiting for HoshizoraService IPC pipe.' }

Write-Host 'Triggering initial --rescan on running portable service...'
& $serviceExe --rescan | Tee-Object -FilePath (Join-Path $logDir 'rescan.txt')
& $serviceExe --status (Join-Path $logDir 'status-after-rescan.txt')
Get-Content -LiteralPath (Join-Path $logDir 'status-after-rescan.txt')
& $serviceExe --diagnostics | Tee-Object -FilePath (Join-Path $logDir 'diagnostics.txt')

if ($LaunchGui) {
    Write-Host "Launching portable GUI: $guiExe"
    Start-Process -FilePath $guiExe -WorkingDirectory $distPortable
}
Write-Host "Live portable trial active. Logs saved under: $logDir"
Write-Host 'To restore LumaRGB (LedRamGpuService) afterward, run tools\Restore-LumaRgb-Service.ps1 as Administrator.'
