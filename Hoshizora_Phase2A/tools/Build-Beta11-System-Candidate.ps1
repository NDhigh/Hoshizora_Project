param(
    [ValidateSet('Release','Debug')][string]$Configuration='Release',
    [string]$RuntimeDirectoryName='release-candidate-system-service-strimer-audio'
)
$ErrorActionPreference='Stop'
$projectRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$packageRoot=[IO.Path]::GetFullPath((Split-Path -Parent $projectRoot))
$runtime=[IO.Path]::GetFullPath((Join-Path $packageRoot $RuntimeDirectoryName))
if(!$runtime.StartsWith($packageRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'RuntimeDirectoryName must stay inside the Beta 11 package folder.'}
if(Test-Path -LiteralPath $runtime){throw "Candidate folder already exists; choose a new name to avoid overwriting: $runtime"}
$sourceVendor=Join-Path $packageRoot 'release-candidate-audio-fix/vendor'
if(!(Test-Path -LiteralPath (Join-Path $sourceVendor 'iGameAPI/iGameGCard.dll') -PathType Leaf)){throw "Pinned local vendor runtime missing: $sourceVendor"}
$generated=Join-Path $projectRoot '.generated\beta11-system-candidate'
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
if(!(Test-Path -LiteralPath $zig -PathType Leaf)){throw "Pinned Zig toolchain not found: $zig"}
New-Item -ItemType Directory -Force -Path $runtime,$generated | Out-Null
Copy-Item -LiteralPath $sourceVendor -Destination (Join-Path $runtime 'vendor') -Recurse
$apiDir=Join-Path $runtime 'vendor/iGameAPI'
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $generated 'zig-local'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $generated 'zig-global'
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-municode','-Wall','-Wextra','-Wno-cast-function-type-mismatch')
if($Configuration -eq 'Release'){$flags+=@('-O2','-s')}else{$flags+=@('-O0','-g')}
Push-Location $projectRoot
try {
    & $zig c++ -target x86_64-windows-gnu -std=c++17 -DNOMINMAX -O2 -s -shared 'src/frame_bridge.cpp' '-o' (Join-Path $apiDir 'iGameSpaceCalc.dll')
    if($LASTEXITCODE -ne 0){throw 'Project-owned frame bridge compilation failed.'}
    $bridgeImport=Join-Path $apiDir 'frame_bridge.lib'
    if(Test-Path -LiteralPath $bridgeImport){Move-Item -LiteralPath $bridgeImport -Destination (Join-Path $generated 'frame_bridge.lib') -Force}
    Push-Location 'assets'
    try {
        & $zig rc /fo (Join-Path $generated 'HoshizoraService.res') 'HoshizoraService.rc'
        if($LASTEXITCODE -ne 0){throw 'Service resources failed.'}
        & $zig rc /fo (Join-Path $generated 'HoshizoraSession.res') 'HoshizoraSession.rc'
        if($LASTEXITCODE -ne 0){throw 'Session resources failed.'}
        & $zig rc /fo (Join-Path $generated 'Hoshizora.res') 'Hoshizora.rc'
        if($LASTEXITCODE -ne 0){throw 'GUI resources failed.'}
    } finally {Pop-Location}
    & $zig @flags 'src/service.cpp' (Join-Path $generated 'HoshizoraService.res') 'src/vendor_backend.cpp' 'src/motherboard_backend.cpp' 'src/mooncenter_backend.cpp' 'src/mooncenter_import.cpp' 'src/lianli_strimer_backend.cpp' '-o' (Join-Path $runtime 'HoshizoraService.exe') '-ladvapi32' '-lshell32' '-lole32' '-luser32' '-lpsapi' '-lwtsapi32' '-luserenv' '-luuid' '-lws2_32' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if($LASTEXITCODE -ne 0){throw 'System-service candidate service compilation failed.'}
    & $zig @flags 'src/ui.cpp' (Join-Path $generated 'Hoshizora.res') '-o' (Join-Path $runtime 'Hoshizora.exe') '-Wl,--subsystem,windows' '-lcomctl32' '-lcomdlg32' '-lgdi32' '-lgdiplus' '-ldwmapi' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if($LASTEXITCODE -ne 0){throw 'System-service candidate GUI compilation failed.'}
    & $zig @flags 'src/startup_helper.cpp' '-o' (Join-Path $runtime 'HoshizoraStartup.exe') '-Wl,--subsystem,windows' '-ladvapi32'
    if($LASTEXITCODE -ne 0){throw 'Startup helper compilation failed.'}
    & $zig @flags 'src/session_helper.cpp' (Join-Path $generated 'HoshizoraSession.res') '-o' (Join-Path $runtime 'HoshizoraSession.exe') '-Wl,--subsystem,windows' '-lws2_32' '-lshell32' '-lgdi32' '-luser32'
    if($LASTEXITCODE -ne 0){throw 'Session helper compilation failed.'}
} finally {Pop-Location}
$manifest=@(
    '# Hoshizora Beta 11 system-service candidate',
    '',
    'This folder contains a separately built candidate. The build compiled binaries only; it did not run application tests, enumerate hardware, install a Windows service, or send LED commands.',
    '',
    'The service uses the isolated SCM identity `HoshizoraBeta11Service`, protected runtime directory `C:\Program Files\HoshizoraBeta11`, and protected profile/log directory `C:\ProgramData\HoshizoraBeta11`. It does not migrate or overwrite the legacy Luma profile in `C:\ProgramData\LedRamGpu`.',
    '',
    'The service is created for manual start. Running `HoshizoraService.exe --install` from an elevated shell copies the service runtime to Program Files and registers it; it does not start it. With the isolated profile directory empty, starting the service does not enumerate devices or restore lighting. A deliberate Rescan initializes the local vendor SDK and enumerates hardware. Do not use installation/start/rescan until that hardware action is explicitly approved.',
    '',
    'For the Strimer Studio New Start effect, the optional audio gate freezes the meteor at its last position during silence. On sound return, motion ramps up over about 0.42 seconds. The control is saved separately in Strimer settings. The Lian Li channel group still sends six ports sequentially through its worker; this gate changes the rendered frame clock, not the USB protocol.',
    '',
    'For Music effects, Peak brightness is an output ceiling. Audio gain/sensitivity controls the audio envelope. The current saved profiles were observed at Beta 11 sensitivity 10 and Luma sensitivity 40; brightness is 100% in both.'
)
$manifest | Set-Content -LiteralPath (Join-Path $runtime 'CANDIDATE_NOTES.md') -Encoding UTF8
Write-Host "Hoshizora Beta 11 system-service candidate compiled. No tests, hardware commands, service installation, or LED writes were run. Runtime: $runtime"
