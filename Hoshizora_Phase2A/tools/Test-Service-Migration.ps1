param()
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$generated=Join-Path $beta '.generated/migration'
$logs=Join-Path $beta 'report/logs'
New-Item -ItemType Directory -Force $generated,$logs | Out-Null
& $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -municode -O2 -s -Wall -Wextra (Join-Path $beta 'tests/service_migration_tests.cpp') -o (Join-Path $generated 'ServiceMigrationTests.exe') -lbcrypt *> (Join-Path $logs 'service-migration-build.log')
if($LASTEXITCODE -ne 0){throw 'Migration test build failed'}
$sandbox=Join-Path $generated ('sandbox-'+[guid]::NewGuid().ToString('N'))
& (Join-Path $generated 'ServiceMigrationTests.exe') $sandbox *> (Join-Path $logs 'service-migration-tests.log')
if($LASTEXITCODE -ne 0){throw 'Migration tests failed'}
Get-Content -LiteralPath (Join-Path $logs 'service-migration-tests.log') -Tail 1
