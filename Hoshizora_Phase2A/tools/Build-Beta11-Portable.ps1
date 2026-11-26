param([ValidateSet('Release','Debug')][string]$Configuration='Release',[string]$RuntimeDirectoryName='release-candidate')
$ErrorActionPreference='Stop'
$projectRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$packageRoot=Split-Path -Parent $projectRoot
$packageRoot=[IO.Path]::GetFullPath($packageRoot)
$runtime=[IO.Path]::GetFullPath((Join-Path $packageRoot $RuntimeDirectoryName))
if(!$runtime.StartsWith($packageRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'RuntimeDirectoryName must stay inside the Beta 11 package folder.'}
$generated=Join-Path $projectRoot '.generated\beta11-build'
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
if(!(Test-Path -LiteralPath $zig -PathType Leaf)){throw "Pinned Zig toolchain not found: $zig"}
if(!(Test-Path -LiteralPath (Join-Path $runtime 'vendor\iGameAPI\iGameGCard.dll') -PathType Leaf)){throw 'Package the local vendor runtime into release-candidate/vendor before building Beta 11.'}
New-Item -ItemType Directory -Force -Path $runtime,(Join-Path $runtime 'vendor\iGameAPI'),$generated | Out-Null
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $generated 'zig-local'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $generated 'zig-global'
$flags=@('c++','-target','x86_64-windows-gnu','-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-municode','-Wall','-Wextra','-Wno-cast-function-type-mismatch')
if($Configuration -eq 'Release'){$flags+=@('-O2','-s')}else{$flags+=@('-O0','-g')}
Push-Location $projectRoot
try {
    & $zig c++ -target x86_64-windows-gnu -std=c++17 -DNOMINMAX -O2 -s -shared 'src/frame_bridge.cpp' '-o' (Join-Path $runtime 'vendor/iGameAPI/iGameSpaceCalc.dll')
    if($LASTEXITCODE -ne 0){throw 'Project-owned frame bridge compilation failed.'}
    $bridgeImport=Join-Path $runtime 'vendor/iGameAPI/frame_bridge.lib'
    if(Test-Path -LiteralPath $bridgeImport){Move-Item -LiteralPath $bridgeImport -Destination (Join-Path $generated 'frame_bridge.lib') -Force}
    Push-Location 'assets'
    try {
        & $zig rc /fo (Join-Path $generated 'HoshizoraService.res') 'HoshizoraService.rc'
        if($LASTEXITCODE -ne 0){throw 'Service version resource compilation failed.'}
        & $zig rc /fo (Join-Path $generated 'HoshizoraSession.res') 'HoshizoraSession.rc'
        if($LASTEXITCODE -ne 0){throw 'Session version resource compilation failed.'}
        & $zig rc /fo (Join-Path $generated 'Hoshizora.res') 'Hoshizora.rc'
        if($LASTEXITCODE -ne 0){throw 'GUI version resource compilation failed.'}
    } finally {Pop-Location}
    & $zig @flags '-DHOSHIZORA_PORTABLE_RUNTIME' 'src/service.cpp' (Join-Path $generated 'HoshizoraService.res') 'src/vendor_backend.cpp' 'src/motherboard_backend.cpp' 'src/mooncenter_backend.cpp' 'src/mooncenter_import.cpp' 'src/lianli_strimer_backend.cpp' '-o' (Join-Path $runtime 'HoshizoraService.exe') '-ladvapi32' '-lshell32' '-lole32' '-luser32' '-lpsapi' '-lwtsapi32' '-luserenv' '-luuid' '-lws2_32' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if($LASTEXITCODE -ne 0){throw 'Beta 11 portable service compilation failed.'}
    $uiFlags=@($flags);$uiFlags+=@('-DHOSHIZORA_PORTABLE_RUNTIME')
    & $zig @uiFlags 'src/ui.cpp' (Join-Path $generated 'Hoshizora.res') '-o' (Join-Path $runtime 'Hoshizora.exe') '-Wl,--subsystem,windows' '-lcomctl32' '-lcomdlg32' '-lgdi32' '-lgdiplus' '-ldwmapi' '-ladvapi32' '-lshell32' '-lole32' '-luuid' '-lhid' '-lsetupapi' '-lcfgmgr32'
    if($LASTEXITCODE -ne 0){throw 'Beta 11 portable GUI compilation failed.'}
    & $zig @flags 'src/startup_helper.cpp' '-o' (Join-Path $runtime 'HoshizoraStartup.exe') '-Wl,--subsystem,windows' '-ladvapi32'
    if($LASTEXITCODE -ne 0){throw 'Beta 11 hidden startup helper compilation failed.'}
    & $zig @flags 'src/session_helper.cpp' (Join-Path $generated 'HoshizoraSession.res') '-o' (Join-Path $runtime 'HoshizoraSession.exe') '-Wl,--subsystem,windows' '-lws2_32' '-lshell32' '-lgdi32' '-luser32'
    if($LASTEXITCODE -ne 0){throw 'Beta 11 session helper compilation failed.'}
} finally {Pop-Location}
Write-Host "Beta 11 $Configuration GUI/service/session and project-owned frame bridge compiled. No tests or hardware commands were run. Runtime: $runtime"
