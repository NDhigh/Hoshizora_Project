$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
function Find-ZigExecutable([string]$StartDir){$d=[IO.Path]::GetFullPath($StartDir);while($d){$c=Join-Path $d 'tools\zig-x86_64-windows-0.15.2\zig.exe';if(Test-Path -LiteralPath $c -PathType Leaf){return $c};$p=Split-Path -Parent $d;if(!$p -or $p -eq $d){break};$d=$p};return $null}
$zig=Find-ZigExecutable -StartDir $PSScriptRoot
if(!$zig){throw 'Pinned Zig 0.15.2 toolchain not found above workspace.'}
$generated=Join-Path $beta '.generated/setup'
$exe=Join-Path $generated 'InstallerUiTests.exe'
New-Item -ItemType Directory -Force $generated,(Join-Path $beta 'report/logs') | Out-Null
# The HWND fixture supplies its own fake payload; it must not depend on a
# stale shipping-generated header or silently imply shipping payload coverage.
$fixtureIncludes=Join-Path $generated 'ui-fixture-includes'
New-Item -ItemType Directory -Force $fixtureIncludes | Out-Null
'#pragma once
struct EmbeddedPayload { int resource; const wchar_t* name; const char* sha256; };
static const EmbeddedPayload EmbeddedPayloads[]={{0,L"fixture-unused",""}};' | Set-Content -LiteralPath (Join-Path $fixtureIncludes 'payload_generated.h') -Encoding utf8
$prevEap=$ErrorActionPreference;$ErrorActionPreference='Continue'
& $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -municode -O2 -s -Wall -Wextra "-I$fixtureIncludes" (Join-Path $beta 'tests/installer_ui_tests.cpp') -o $exe -lshell32 -lole32 -luuid -ladvapi32 -lbcrypt -lgdi32 -lcomctl32 *> (Join-Path $beta 'report/logs/installer-ui-build.log')
$buildCode=$LASTEXITCODE;$ErrorActionPreference=$prevEap
if($buildCode -ne 0){throw 'Installer UI fixture compilation failed'}
$root=Join-Path $generated ('ui-'+[guid]::NewGuid().ToString('N'))
$binaryHash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
$started=[datetime]::UtcNow.ToString('o')
& $exe $root *> (Join-Path $beta 'report/logs/installer-ui-tests.log')
$code=$LASTEXITCODE
@{exitCode=$code;isolatedRoot=$root;startedUtc=$started;timestampUtc=[datetime]::UtcNow.ToString('o');executable=$exe;executableHash=$binaryHash;binaryUnchanged=($binaryHash -eq (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant());logHash=(Get-FileHash -LiteralPath (Join-Path $beta 'report/logs/installer-ui-tests.log') -Algorithm SHA256).Hash.ToLowerInvariant();scope='Production Win32 handlers; MessageBox response stub; no owner installation changes. Source fixture, not shipping Setup/Uninstall binary acceptance.'}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $beta 'report/logs/installer-ui-run.json') -Encoding utf8
Get-Content -LiteralPath (Join-Path $beta 'report/logs/installer-ui-tests.log')
if($code -ne 0){throw 'Installer GUI lifecycle fixture failed'}
