param(
    [ValidateSet('Release','Debug')][string]$Configuration = 'Release',
    [string]$VendorSource = '',
    [switch]$StageVendor = $false,
    [string]$SystemDirName = 'dist-system',
    [string]$PortableDirName = ''
)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))

function Find-ZigExecutable {
    param([string]$StartDir)
    $dir = [IO.Path]::GetFullPath($StartDir)
    while ($dir) {
        $candidate = Join-Path $dir 'tools\zig-x86_64-windows-0.15.2\zig.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { return $candidate }
        $parent = Split-Path -Parent $dir
        if (!$parent -or $parent -eq $dir) { break }
        $dir = $parent
    }
    return $null
}

$zig = Find-ZigExecutable -StartDir $PSScriptRoot
if (!$zig) { throw 'Pinned Zig 0.15.2 toolchain not found above workspace.' }

$resolvedVendor = $null
if ($StageVendor) {
    $candidates = @()
    if (![string]::IsNullOrWhiteSpace($VendorSource)) { $candidates += $VendorSource }
    if (![string]::IsNullOrWhiteSpace($env:HOSHIZORA_VENDOR_ROOT)) { $candidates += $env:HOSHIZORA_VENDOR_ROOT }
    $candidates += @(
        (Join-Path $projectRoot 'vendor'),
        (Join-Path $projectRoot '..\..\Beta\beta_version_11\release-candidate-audio-fix\vendor'),
        (Join-Path $projectRoot '..\..\..\Beta\beta_version_11\release-candidate-audio-fix\vendor')
    )
    foreach ($cand in $candidates) {
        if ([string]::IsNullOrWhiteSpace($cand)) { continue }
        $full = [IO.Path]::GetFullPath($cand)
        if (Test-Path -LiteralPath (Join-Path $full 'iGameAPI\iGameGCard.dll') -PathType Leaf) {
            $resolvedVendor = $full
            break
        }
    }
}

$generated = Join-Path $projectRoot '.generated\runnable'
New-Item -ItemType Directory -Force -Path $generated | Out-Null
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $generated 'zig-local'
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $generated 'zig-global'

$flags = @('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-municode','-Wall','-Wextra','-Wno-cast-function-type-mismatch')
if ($Configuration -eq 'Release') { $flags += @('-O2','-s') } else { $flags += @('-O0','-g') }

Push-Location $projectRoot
try {
    Push-Location 'assets'
    try {
        & $zig rc /fo (Join-Path $generated 'HoshizoraService.res') 'HoshizoraService.rc'
        if ($LASTEXITCODE -ne 0) { throw 'Service resource compilation failed.' }
        & $zig rc /fo (Join-Path $generated 'HoshizoraSession.res') 'HoshizoraSession.rc'
        if ($LASTEXITCODE -ne 0) { throw 'Session resource compilation failed.' }
        & $zig rc /fo (Join-Path $generated 'Hoshizora.res') 'Hoshizora.rc'
        if ($LASTEXITCODE -ne 0) { throw 'GUI resource compilation failed.' }
    } finally { Pop-Location }

    function Test-FileLocked {
        param([string]$Path)
        if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { return $false }
        try {
            $stream = [IO.File]::Open($Path, 'Open', 'ReadWrite', 'None')
            $stream.Close()
            return $false
        } catch {
            return $true
        }
    }
    $portableLocked = @(
        'dist-portable\Hoshizora.exe',
        'dist-portable\HoshizoraService.exe',
        'dist-portable\vendor\iGameAPI\iGameAPI.NVAPI.dll',
        'dist-portable\vendor\iGameAPI\iGameDRAM.dll',
        'dist-portable\vendor\iGameAPI\iGameSpaceCalc.dll'
    ) | Where-Object { Test-FileLocked -Path (Join-Path $projectRoot $_) }
    if ([string]::IsNullOrWhiteSpace($PortableDirName)) {
        $PortableDirName = if ($portableLocked) { 'dist-portable-staged' } else { 'dist-portable' }
    }

    $targets = @(
        @{ Name = $SystemDirName; Portable = $false },
        @{ Name = $PortableDirName; Portable = $true }
    )

    foreach ($t in $targets) {
        $runtime = Join-Path $projectRoot $t.Name
        New-Item -ItemType Directory -Force -Path $runtime | Out-Null
        $pawnSrc = Join-Path $projectRoot 'third_party\pawnio'
        foreach ($pFile in @('SmbusI801.bin','COPYING.LGPL-2.1')) {
            $srcFile = Join-Path $pawnSrc $pFile
            if (!(Test-Path -LiteralPath $srcFile -PathType Leaf)) { throw "Missing PawnIO module file: $srcFile" }
            Copy-Item -LiteralPath $srcFile -Destination (Join-Path $runtime $pFile) -Force
        }
        $existingVendor = Join-Path $runtime 'vendor'
        if ($resolvedVendor) {
            $apiDir = Join-Path $runtime 'vendor\iGameAPI'
            New-Item -ItemType Directory -Force -Path $apiDir | Out-Null
            Get-ChildItem -LiteralPath $resolvedVendor -Recurse -File | ForEach-Object {
                $rel = $_.FullName.Substring($resolvedVendor.Length + 1)
                $dst = Join-Path $existingVendor $rel
                New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dst) | Out-Null
                Copy-Item -LiteralPath $_.FullName -Destination $dst -Force
            }
            & $zig c++ -target x86_64-windows-gnu -std=c++17 -DNOMINMAX -O2 -s -shared 'src/frame_bridge.cpp' '-o' (Join-Path $apiDir 'iGameSpaceCalc.dll')
            if ($LASTEXITCODE -ne 0) { throw "Frame bridge build failed for $($t.Name)" }
            $bridgeLib = Join-Path $apiDir 'frame_bridge.lib'
            if (Test-Path -LiteralPath $bridgeLib) { Move-Item -LiteralPath $bridgeLib -Destination (Join-Path $generated 'frame_bridge.lib') -Force }
        } elseif (Test-Path -LiteralPath $existingVendor -PathType Container) {
            Remove-Item -LiteralPath $existingVendor -Recurse -Force -ErrorAction SilentlyContinue
        }

        $targetFlags = @($flags)
        if ($t.Portable) { $targetFlags += '-DHOSHIZORA_PORTABLE_RUNTIME' }

        & $zig @targetFlags 'src/service.cpp' (Join-Path $generated 'HoshizoraService.res') 'src/vendor_backend.cpp' 'src/motherboard_backend.cpp' 'src/mooncenter_backend.cpp' 'src/mooncenter_import.cpp' 'src/lianli_strimer_backend.cpp' '-o' (Join-Path $runtime 'HoshizoraService.exe') '-ladvapi32' '-lbcrypt' '-lshell32' '-lole32' '-luser32' '-lpsapi' '-lwtsapi32' '-luserenv' '-luuid' '-lws2_32' '-lhid' '-lsetupapi' '-lcfgmgr32' '-lwinmm'
        if ($LASTEXITCODE -ne 0) { throw "HoshizoraService build failed for $($t.Name)" }

        & $zig @targetFlags 'src/ui.cpp' (Join-Path $generated 'Hoshizora.res') '-o' (Join-Path $runtime 'Hoshizora.exe') '-Wl,--subsystem,windows' '-lcomctl32' '-lcomdlg32' '-lgdi32' '-lgdiplus' '-ldwmapi' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lhid' '-lsetupapi' '-lcfgmgr32'
        if ($LASTEXITCODE -ne 0) { throw "Hoshizora GUI build failed for $($t.Name)" }

        & $zig @flags 'src/startup_helper.cpp' '-o' (Join-Path $runtime 'HoshizoraStartup.exe') '-Wl,--subsystem,windows' '-ladvapi32'
        if ($LASTEXITCODE -ne 0) { throw "HoshizoraStartup build failed for $($t.Name)" }

        & $zig @flags 'src/session_helper.cpp' (Join-Path $generated 'HoshizoraSession.res') '-o' (Join-Path $runtime 'HoshizoraSession.exe') '-Wl,--subsystem,windows' '-lws2_32' '-lshell32' '-lgdi32' '-luser32'
        if ($LASTEXITCODE -ne 0) { throw "HoshizoraSession build failed for $($t.Name)" }
    }
} finally { Pop-Location }

Write-Host "Built runnable zero-vendor-DLL targets under $projectRoot\$SystemDirName and $projectRoot\$PortableDirName"
if ($resolvedVendor) {
    Write-Host "Staged optional legacy vendor runtime DLLs (read-only copy) from: $resolvedVendor"
} else {
    Write-Host 'Zero vendor DLLs staged (Direct NVAPI GPU + PawnIO SmbusI801 RAM + native HID active).'
}
