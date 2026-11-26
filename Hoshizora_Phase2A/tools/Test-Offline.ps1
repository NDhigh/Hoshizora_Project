$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$testRoot=Join-Path $projectRoot '.generated\tests'
$mockRuntime=Join-Path $testRoot 'mock-runtime'
New-Item -ItemType Directory -Force $mockRuntime | Out-Null
Push-Location $projectRoot
try {
    & $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -municode -O2 -s tests/ipc_tests.cpp -o .generated/tests/IpcTests.exe
    if ($LASTEXITCODE -ne 0) { throw 'IPC tests failed to build' }
    # --mock stores simulation-data beside its executable; keep it outside dist.
    $mockService=Join-Path $mockRuntime 'HoshizoraService.exe'
    Copy-Item -LiteralPath (Join-Path $projectRoot 'dist\HoshizoraService.exe') -Destination $mockService -Force
    $server=Start-Process -FilePath $mockService -ArgumentList '--mock' -WorkingDirectory $mockRuntime -WindowStyle Hidden -PassThru
    try {
        Start-Sleep -Milliseconds 300
        & './.generated/tests/IpcTests.exe'
        if ($LASTEXITCODE -ne 0) { throw 'IPC integration failed' }
        if (!$server.WaitForExit(5000)) { throw 'Simulation service did not stop' }
        if ($server.ExitCode -ne 0) { throw "Simulation exit: $($server.ExitCode)" }
    } finally { if (!$server.HasExited) { Stop-Process -Id $server.Id -Force } }
} finally { Pop-Location }
