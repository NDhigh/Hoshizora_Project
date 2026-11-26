param([ValidateSet('Release','Debug')][string]$Configuration='Release',[string]$GuiOutputPath='dist/Hoshizora.exe')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$guiOutputFull=[IO.Path]::GetFullPath((Join-Path $projectRoot $GuiOutputPath))
if(!$guiOutputFull.StartsWith($projectRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'GuiOutputPath must remain inside the clone.'}
$guiOutputDirectory=Split-Path -Parent $guiOutputFull
New-Item -ItemType Directory -Force -Path $guiOutputDirectory | Out-Null
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
if (!(Test-Path -LiteralPath $zig)) { throw 'Run tools/Setup-Toolchain.ps1 first.' }
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $projectRoot '.generated/zig-local'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $projectRoot '.generated/zig-global'
New-Item -ItemType Directory -Force (Join-Path $projectRoot 'dist') | Out-Null
New-Item -ItemType Directory -Force (Join-Path $projectRoot '.generated\tests') | Out-Null
$fixtureLogRoot=Join-Path $projectRoot ('report/logs/final-build-'+$Configuration)
New-Item -ItemType Directory -Force $fixtureLogRoot | Out-Null
function Invoke-RecordedFixture {
    param([string]$Executable,[object[]]$Arguments=@())
    $full=[IO.Path]::GetFullPath((Join-Path $projectRoot $Executable))
    $name=[IO.Path]::GetFileNameWithoutExtension($full)
    $hash=(Get-FileHash -LiteralPath $full).Hash
    $started=[datetime]::UtcNow.ToString('o')
    $log=Join-Path $fixtureLogRoot ($name+'.log')
    & $full @Arguments *> $log
    $code=$LASTEXITCODE
    Get-Content -LiteralPath $log
    [ordered]@{name=$name;startedUtc=$started;finishedUtc=[datetime]::UtcNow.ToString('o');exitCode=$code;configuration=$Configuration;executable=$full;sha256=$hash;logSha256=(Get-FileHash -LiteralPath $log).Hash;scope='Compiled fixture: no physical hardware writes. Not execution of the shipping GUI/service.';frameBridgeSha256=(Get-FileHash -LiteralPath (Join-Path $projectRoot 'dist/vendor/iGameAPI/iGameSpaceCalc.dll')).Hash} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $fixtureLogRoot ($name+'.json')) -Encoding utf8
    if($code -ne 0){throw "Fixture failed: $name ($code)"}
}
Push-Location $projectRoot
try {
    $flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-DHOSHIZORA_BETA_SAFE','-municode','-Wall','-Wextra','-Wno-cast-function-type-mismatch')
    if ($Configuration -eq 'Release') { $flags+=@('-O2','-s') } else { $flags+=@('-O0','-g') }
    New-Item -ItemType Directory -Force 'dist/vendor/iGameAPI' | Out-Null
    & $zig c++ -target x86_64-windows-gnu -std=c++17 -DNOMINMAX -O2 -s -shared 'src/frame_bridge.cpp' '-o' 'dist/vendor/iGameAPI/iGameSpaceCalc.dll'
    if ($LASTEXITCODE -ne 0) { throw 'Frame bridge build failed' }
    # Zig also emits an import library; it is a build artifact, not runtime.
    if (Test-Path -LiteralPath 'dist/vendor/iGameAPI/frame_bridge.lib') {
        Move-Item -LiteralPath 'dist/vendor/iGameAPI/frame_bridge.lib' -Destination '.generated/tests/frame_bridge.lib' -Force
    }
    Push-Location assets
    try {
        & $zig rc /fo ../.generated/HoshizoraService.res HoshizoraService.rc
        if ($LASTEXITCODE -ne 0) { throw 'Service resources failed' }
        & $zig rc /fo ../.generated/HoshizoraSession.res HoshizoraSession.rc
        if ($LASTEXITCODE -ne 0) { throw 'Session resources failed' }
    } finally { Pop-Location }
    & $zig @flags 'src/service.cpp' '.generated/HoshizoraService.res' 'src/vendor_backend.cpp' 'src/motherboard_backend.cpp' 'src/mooncenter_backend.cpp' 'src/mooncenter_import.cpp' 'src/lianli_strimer_backend.cpp' '-o' 'dist/HoshizoraService.exe' '-ladvapi32' '-lbcrypt' '-lshell32' '-lole32' '-luser32' '-lpsapi' '-lwtsapi32' '-luserenv' '-luuid' '-lws2_32' '-lhid' '-lsetupapi' '-lcfgmgr32' '-lwinmm'
    if ($LASTEXITCODE -ne 0) { throw 'Service build failed' }
    Push-Location assets
    try { & $zig rc /fo ../.generated/Hoshizora.res Hoshizora.rc; if ($LASTEXITCODE -ne 0) { throw 'PE resources failed' } } finally { Pop-Location }
    $uiFlags=@($flags);$uiFlags+=@('-DHOSHIZORA_LUNA_TESTING')
    & $zig @uiFlags 'src/ui.cpp' '.generated/Hoshizora.res' '-o' $guiOutputFull '-Wl,--subsystem,windows' '-lcomctl32' '-lcomdlg32' '-lgdi32' '-lgdiplus' '-ldwmapi' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if ($LASTEXITCODE -ne 0) { throw 'GUI build failed' }
    & $zig @flags 'src/session_helper.cpp' '.generated/HoshizoraSession.res' '-o' 'dist/HoshizoraSession.exe' '-Wl,--subsystem,windows' '-lws2_32' '-lshell32' '-lgdi32' '-luser32'
    if ($LASTEXITCODE -ne 0) { throw 'Session helper build failed' }
    if($guiOutputDirectory -ne (Join-Path $projectRoot 'dist')){
        Copy-Item -LiteralPath (Join-Path $projectRoot 'dist/HoshizoraService.exe') -Destination (Join-Path $guiOutputDirectory 'HoshizoraService.exe') -Force
        Copy-Item -LiteralPath (Join-Path $projectRoot 'dist/HoshizoraSession.exe') -Destination (Join-Path $guiOutputDirectory 'HoshizoraSession.exe') -Force
    }
    & $zig @flags 'tests/protocol_tests.cpp' '-o' '.generated/tests/ProtocolTests.exe' '-ladvapi32'
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
    Invoke-RecordedFixture './.generated/tests/ProtocolTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Protocol tests failed' }
    $testFlags=@('c++','-DHOSHIZORA_BETA_SAFE','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX')
    if($Configuration -eq 'Release'){$testFlags+=@('-O2','-s')}else{$testFlags+=@('-O0','-g')}
    & $zig @testFlags 'tests/lianli_strimer_protocol_tests.cpp' 'src/lianli_strimer_backend.cpp' '-o' '.generated/tests/LianLiStrimerProtocolTests.exe' '-lhid' '-lsetupapi'
    if ($LASTEXITCODE -ne 0) { throw 'Strimer protocol tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/LianLiStrimerProtocolTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Strimer protocol tests failed' }
    & $zig @testFlags 'tests/frame_bridge_tests.cpp' '-o' '.generated/tests/FrameBridgeTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Bridge tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/FrameBridgeTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Bridge ABI tests failed' }
    & $zig @testFlags '-municode' 'tests/vendor_bridge_routing_tests.cpp' '-o' '.generated/tests/VendorBridgeRoutingTests.exe' '-ladvapi32' '-lbcrypt' '-lpsapi'
    if ($LASTEXITCODE -ne 0) { throw 'Vendor bridge routing tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/VendorBridgeRoutingTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Vendor bridge routing tests failed' }
    & $zig @testFlags '-municode' 'tests/sdk_trace_tests.cpp' '-o' '.generated/tests/SdkTraceTests.exe' '-ladvapi32' '-lbcrypt' '-lpsapi'
    if ($LASTEXITCODE -ne 0) { throw 'SDK trace fixture failed to build' }
    $powershellExe=[Diagnostics.Process]::GetCurrentProcess().MainModule.FileName
    & $powershellExe -NoProfile -ExecutionPolicy Bypass -File 'tools/Test-Sdk-Trace.ps1' *> (Join-Path $fixtureLogRoot 'SdkTraceTests.log')
    if ($LASTEXITCODE -ne 0) { throw 'SDK trace fixture failed' }
    Get-Content -LiteralPath (Join-Path $fixtureLogRoot 'SdkTraceTests.log')
    [ordered]@{name='SdkTraceTests';startedUtc=[datetime]::UtcNow.ToString('o');exitCode=0;configuration=$Configuration;executable=(Join-Path $projectRoot '.generated/tests/SdkTraceTests.exe');sha256=(Get-FileHash -LiteralPath '.generated/tests/SdkTraceTests.exe').Hash;logSha256=(Get-FileHash -LiteralPath (Join-Path $fixtureLogRoot 'SdkTraceTests.log')).Hash;scope='Offline S1 trace capture only; read-only CTIIO query; no SDK initialization or hardware writes.'} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $fixtureLogRoot 'SdkTraceTests.json') -Encoding utf8
    & $zig @testFlags 'tests/backend_tests.cpp' '-o' '.generated/tests/BackendTests.exe' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lws2_32'
    if ($LASTEXITCODE -ne 0) { throw 'Backend tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/BackendTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Backend tests failed' }
    & $zig @testFlags '-municode' 'tests/immersive_transport_tests.cpp' '-o' '.generated/tests/ImmersiveTests.exe' '-lws2_32' '-lshell32' '-lgdi32' '-luser32'
    if ($LASTEXITCODE -ne 0) { throw 'Immerse tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/ImmersiveTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Immerse tests failed' }
    & $zig @testFlags 'tests/motherboard_tests.cpp' '-o' '.generated/tests/MotherboardTests.exe' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if ($LASTEXITCODE -ne 0) { throw 'Motherboard tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/MotherboardTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Motherboard tests failed' }
    & $zig @testFlags 'tests/mooncenter_protocol_tests.cpp' '-o' '.generated/tests/MooncenterProtocolTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter packet tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/MooncenterProtocolTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter packet tests failed' }
    & $zig @testFlags 'tests/mooncenter_retirement_tests.cpp' 'src/vendor_backend.cpp' 'src/motherboard_backend.cpp' 'src/mooncenter_backend.cpp' 'src/mooncenter_import.cpp' 'src/lianli_strimer_backend.cpp' '-o' '.generated/tests/MooncenterRetirementTests.exe' '-ladvapi32' '-lbcrypt' '-lshell32' '-lole32' '-luser32' '-lpsapi' '-lwtsapi32' '-luserenv' '-luuid' '-lws2_32' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter retirement tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/MooncenterRetirementTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter retirement tests failed' }
    & $zig @testFlags 'tests/mooncenter_import_tests.cpp' 'src/mooncenter_import.cpp' '-o' '.generated/tests/MooncenterImportTests.exe' '-lshell32' '-lole32' '-luuid'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter import tests failed to build' }
    Invoke-RecordedFixture './.generated/tests/MooncenterImportTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter import tests failed' }
    & $zig @testFlags '-municode' 'tests/appearance_tests.cpp' '-o' '.generated/tests/AppearanceTests.exe' '-lgdiplus' '-lgdi32' '-luser32' '-lshell32' '-lole32' '-luuid'
    if ($LASTEXITCODE -ne 0) { throw 'Appearance tests build failed' }
    Invoke-RecordedFixture './.generated/tests/AppearanceTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Appearance tests failed' }
    & $zig @testFlags '-municode' 'tests/hoshizora_transport_fault_tests.cpp' '-o' '.generated/tests/HoshizoraTransportFaultTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Transport fault tests build failed' }
    Invoke-RecordedFixture './.generated/tests/HoshizoraTransportFaultTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Transport fault tests failed' }
    & $zig @testFlags '-municode' 'tests/foundation_tests.cpp' '-o' '.generated/tests/FoundationTests.exe' '-ladvapi32' '-lshell32' '-lole32' '-luuid'
    if ($LASTEXITCODE -ne 0) { throw 'Foundation tests build failed' }
    Invoke-RecordedFixture './.generated/tests/FoundationTests.exe' -Arguments @((Join-Path $projectRoot ('.generated/foundation-'+[guid]::NewGuid().ToString('N'))))
    if ($LASTEXITCODE -ne 0) { throw 'Foundation tests failed' }
    & $zig @testFlags '-municode' 'tests/startup_profile_tests.cpp' '-o' '.generated/tests/StartupProfileTests.exe' '-ladvapi32'
    if ($LASTEXITCODE -ne 0) { throw 'Startup/profile tests build failed' }
    Invoke-RecordedFixture './.generated/tests/StartupProfileTests.exe' -Arguments @((Join-Path $projectRoot ('.generated/profile-'+[guid]::NewGuid().ToString('N'))))
    if ($LASTEXITCODE -ne 0) { throw 'Startup/profile tests failed' }
    & $zig @testFlags 'tests/effect_capability_tests.cpp' '-o' '.generated/tests/EffectCapabilityTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Effect capability tests build failed' }
    Invoke-RecordedFixture './.generated/tests/EffectCapabilityTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Effect capability tests failed' }
    & $zig @testFlags 'tests/native_direct_tests.cpp' '-o' '.generated/tests/NativeDirectTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Native direct protocol tests build failed' }
    Invoke-RecordedFixture './.generated/tests/NativeDirectTests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Native direct protocol tests failed' }
    # Build opt-in integration diagnostics, but never run hardware writes here.
    & $zig @flags 'tests/hardware_smoke.cpp' '-o' '.generated/tests/HardwareSmoke.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Hardware diagnostic build failed' }
    & $zig @flags 'tests/state_snapshot.cpp' '-o' '.generated/tests/StateSnapshot.exe'
    if ($LASTEXITCODE -ne 0) { throw 'State diagnostic build failed' }
    & $zig @flags 'tests/mooncenter_retirement_live.cpp' '-o' '.generated/tests/MooncenterRetirementLive.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Retirement diagnostic build failed' }
    & $zig @flags 'tests/link_startup_regression.cpp' '-o' '.generated/tests/LinkStartupRegression.exe' '-ladvapi32'
    if ($LASTEXITCODE -ne 0) { throw 'Link/startup diagnostic build failed' }
    & $zig @flags 'tests/mooncenter_smoke.cpp' '-o' '.generated/tests/MooncenterSmoke.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter diagnostic build failed' }
    & $zig @flags 'tests/mooncenter_v5_live.cpp' '-o' '.generated/tests/MooncenterV5Live.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Mooncenter extended diagnostic build failed' }
    # Debug symbols are local build evidence, never runtime distribution files.
    $symbolRoot=Join-Path $projectRoot '.generated/debug-symbols'
    New-Item -ItemType Directory -Force $symbolRoot | Out-Null
    Get-ChildItem -LiteralPath (Join-Path $projectRoot 'dist') -File -Filter '*.pdb' | ForEach-Object {
        $source=[IO.Path]::GetFullPath($_.FullName)
        $target=[IO.Path]::GetFullPath((Join-Path $symbolRoot $_.Name))
        if(!$source.StartsWith($projectRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)-or !$target.StartsWith($symbolRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Debug symbol path escaped workspace'}
        Move-Item -LiteralPath $source -Destination $target -Force
    }
} finally { Pop-Location }
