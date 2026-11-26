param([ValidateSet('Release','Debug')][string]$Configuration = 'Release')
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
if (!$zig) { throw 'Zig 0.15.2 toolchain not found.' }

$outRoot = Join-Path $projectRoot '.generated\parity-tests'
$logRoot = Join-Path $projectRoot 'report\logs\parity'
New-Item -ItemType Directory -Force -Path $outRoot,$logRoot | Out-Null
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $outRoot 'zig-local'
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $outRoot 'zig-global'

$baseFlags = @('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX')
if ($Configuration -eq 'Release') { $baseFlags += @('-O2','-s') } else { $baseFlags += @('-O0','-g') }

function Invoke-ParityCheck {
    param([string]$Name, [string]$ExePath, [string[]]$Arguments = @())
    Write-Host "=== Running $Name ==="
    $log = Join-Path $logRoot "$Name.log"
    & $ExePath @Arguments *> $log
    $code = $LASTEXITCODE
    Get-Content -LiteralPath $log
    if ($code -ne 0) { throw "$Name failed with exit code $code" }
}

Push-Location $projectRoot
try {
    # 1. Coolmoon adapter + HID transient timeout resilience
    $coolExe = Join-Path $outRoot 'CoolmoonAdapterTests.exe'
    & $zig @baseFlags 'tests/coolmoon_adapter_tests.cpp' '-o' $coolExe '-lhid' '-lsetupapi' '-lcfgmgr32'
    if ($LASTEXITCODE -ne 0) { throw 'CoolmoonAdapterTests build failed' }
    Invoke-ParityCheck -Name 'CoolmoonAdapterTests' -ExePath $coolExe

    # 2. Vendor adapter (GPU + Lexar two-DIMM identity + keep-alive parity)
    $vendorExe = Join-Path $outRoot 'VendorAdapterTests.exe'
    & $zig @baseFlags 'tests/vendor_adapter_tests.cpp' '-o' $vendorExe '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lws2_32'
    if ($LASTEXITCODE -ne 0) { throw 'VendorAdapterTests build failed' }
    Invoke-ParityCheck -Name 'VendorAdapterTests' -ExePath $vendorExe

    # 3. FoundationTests WITHOUT BetaSafe
    $foundExe = Join-Path $outRoot 'FoundationTests_LiveMode.exe'
    $foundData = Join-Path $outRoot ('foundation-' + [guid]::NewGuid().ToString('N'))
    & $zig @baseFlags '-municode' 'tests/foundation_tests.cpp' '-o' $foundExe '-ladvapi32' '-lshell32' '-lole32' '-luuid'
    if ($LASTEXITCODE -ne 0) { throw 'FoundationTests_LiveMode build failed' }
    Invoke-ParityCheck -Name 'FoundationTests_LiveMode' -ExePath $foundExe -Arguments @($foundData)

    # 4. GUI / Auto-Connect & Discovery Parity Test against non-BetaSafe mock HoshizoraService
    $parityExe = Join-Path $outRoot 'Beta13ParityTests.exe'
    & $zig @baseFlags '-municode' '-Wall' '-Wextra' 'tests/beta13_parity_tests.cpp' '-o' $parityExe '-lcomctl32' '-lcomdlg32' '-lgdi32' '-lgdiplus' '-ldwmapi' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if ($LASTEXITCODE -ne 0) { throw 'Beta13ParityTests build failed' }

    # 5. GuiIpcIntegration WITHOUT BetaSafe
    $guiIpcExe = Join-Path $outRoot 'GuiIpcIntegration_LiveMode.exe'
    & $zig @baseFlags '-municode' 'tests/gui_ipc_integration.cpp' '-o' $guiIpcExe '-lcomctl32' '-lcomdlg32' '-lgdi32' '-lgdiplus' '-ldwmapi' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if ($LASTEXITCODE -ne 0) { throw 'GuiIpcIntegration_LiveMode build failed' }

    $mockServiceSrc = Join-Path $projectRoot 'dist-system\HoshizoraService.exe'
    if (!(Test-Path -LiteralPath $mockServiceSrc -PathType Leaf)) { throw "Runnable dist-system service missing: $mockServiceSrc" }

    $mockRun1 = Join-Path $outRoot ('mock-parity-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force -Path $mockRun1 | Out-Null
    Copy-Item -LiteralPath $mockServiceSrc -Destination (Join-Path $mockRun1 'HoshizoraService.exe') -Force
    $srv1 = Start-Process -FilePath (Join-Path $mockRun1 'HoshizoraService.exe') -ArgumentList '--mock' -WorkingDirectory $mockRun1 -WindowStyle Hidden -PassThru
    try {
        Start-Sleep -Milliseconds 350
        Invoke-ParityCheck -Name 'Beta13ParityTests_ColdMock' -ExePath $parityExe -Arguments @('--cold-mock')
    } finally {
        if (!$srv1.HasExited) { Stop-Process -Id $srv1.Id -Force }
    }
    Start-Sleep -Milliseconds 200
    Invoke-ParityCheck -Name 'Beta13ParityTests_ReadyLive' -ExePath $parityExe

    $mockRun2 = Join-Path $outRoot ('mock-gui-ipc-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force -Path $mockRun2 | Out-Null
    Copy-Item -LiteralPath $mockServiceSrc -Destination (Join-Path $mockRun2 'HoshizoraService.exe') -Force
    $shotPath = Join-Path $outRoot 'gui-ipc-livemode.png'
    $srv2 = Start-Process -FilePath (Join-Path $mockRun2 'HoshizoraService.exe') -ArgumentList '--mock' -WorkingDirectory $mockRun2 -WindowStyle Hidden -PassThru
    try {
        Start-Sleep -Milliseconds 350
        Invoke-ParityCheck -Name 'GuiIpcIntegration_LiveMode' -ExePath $guiIpcExe -Arguments @($shotPath)
        if (!$srv2.WaitForExit(5000)) { throw 'Mock service 2 did not exit' }
        if ($srv2.ExitCode -ne 0) { throw "Mock service 2 exited with $($srv2.ExitCode)" }
    } finally {
        if (!$srv2.HasExited) { Stop-Process -Id $srv2.Id -Force }
    }

    # 6. Built runnable GUI self-tests (zero hardware access)
    $portableDist = if (Test-Path -LiteralPath (Join-Path $projectRoot 'dist-portable-staged\Hoshizora.exe') -PathType Leaf) { 'dist-portable-staged' } else { 'dist-portable' }
    foreach ($distName in @('dist-system',$portableDist)) {
        $guiExe = Join-Path $projectRoot "$distName\Hoshizora.exe"
        $selfReport = Join-Path $logRoot "$distName-self-test.txt"
        $rtReport = Join-Path $logRoot "$distName-runtime-self-test.txt"
        Write-Host "=== Running $distName GUI --self-test and --runtime-self-test ==="
        $p1 = Start-Process -FilePath $guiExe -ArgumentList @('--self-test',$selfReport) -Wait -PassThru -WindowStyle Hidden
        if ($p1.ExitCode -ne 0) { throw "$distName --self-test failed: $($p1.ExitCode)" }
        Get-Content -LiteralPath $selfReport
        $p2 = Start-Process -FilePath $guiExe -ArgumentList @('--runtime-self-test',$rtReport) -Wait -PassThru -WindowStyle Hidden
        if ($p2.ExitCode -ne 0) { throw "$distName --runtime-self-test failed: $($p2.ExitCode)" }
        Get-Content -LiteralPath $rtReport
    }
} finally { Pop-Location }

Write-Host 'ALL BETA 13 PARITY AND COOLMOON RESILIENCE CHECKS PASSED.'
