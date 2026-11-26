param([ValidateRange(5,300)][int]$Seconds=15,[switch]$BuildOnly,[switch]$RunOnly)
$ErrorActionPreference='Stop'
$beta=Split-Path $PSScriptRoot -Parent
$zig=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../tools/zig-x86_64-windows-0.15.2/zig.exe'))
$build=Join-Path $beta '.generated/beta7-performance'
$logs=Join-Path $beta 'report/logs'
New-Item -ItemType Directory -Force $build,$logs|Out-Null
$worker=Join-Path $build 'HoshizoraService.exe'
$sourceWorker=Join-Path $beta 'dist/HoshizoraService.exe'
$provenanceFile=Join-Path $build 'build-provenance.json'
if(!$RunOnly){
 $inputs=@(Get-ChildItem -LiteralPath (Join-Path $beta 'src') -File -Recurse|Sort-Object FullName|ForEach-Object{[ordered]@{path=$_.FullName;sha256=(Get-FileHash -LiteralPath $_.FullName).Hash}})
 $fixtures=@(@{name='Worker';source='tests/beta6_performance_worker.cpp';libs=@('-lpsapi','-ladvapi32','-lole32','-luuid','-lshell32')},@{name='Runtime';source='tests/lighting_runtime_benchmark.cpp';libs=@('-lpsapi','-luser32')})
 $buildRecords=@()
 foreach($fixture in $fixtures){
  $source=Join-Path $beta $fixture.source;$exe=Join-Path $build ($fixture.name+'.exe');$libs=$fixture.libs
  & $zig c++ -target x86_64-windows-gnu -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -DHOSHIZORA_BETA_SAFE -municode -O2 -s -Wall -Wextra $source -o $exe @libs *> (Join-Path $logs ('beta7-performance-'+$fixture.name+'-build.log'))
  if($LASTEXITCODE -ne 0){throw "Performance fixture compile failed: $($fixture.name)"}
  $buildRecords+=[ordered]@{name=$fixture.name;source=$source;sourceSha256=(Get-FileHash -LiteralPath $source).Hash;executable=$exe;executableSha256=(Get-FileHash -LiteralPath $exe).Hash}
 }
 foreach($input in $inputs){if((Get-FileHash -LiteralPath $input.path).Hash -ne $input.sha256){throw 'Source changed during fixture builds'}}
 Copy-Item -LiteralPath $sourceWorker -Destination $worker -Force
 [ordered]@{builtUtc=[datetime]::UtcNow.ToString('o');compilerSha256=(Get-FileHash -LiteralPath $zig).Hash;workerSha256=(Get-FileHash -LiteralPath $worker).Hash;sourceFiles=$inputs;fixtures=$buildRecords}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $provenanceFile -Encoding UTF8
}
if($BuildOnly){Write-Output $build;return}
$provenance=Get-Content -LiteralPath $provenanceFile -Raw|ConvertFrom-Json
if((Get-FileHash -LiteralPath $sourceWorker).Hash -ne $provenance.workerSha256 -or (Get-FileHash -LiteralPath $worker).Hash -ne $provenance.workerSha256){throw 'Current/copy worker hash differs from fixture build provenance; rebuild fixtures with final worker'}
foreach($input in $provenance.sourceFiles){if((Get-FileHash -LiteralPath $input.path).Hash -ne $input.sha256){throw 'Source changed after fixture build'}}
foreach($fixture in $provenance.fixtures){if((Get-FileHash -LiteralPath $fixture.source).Hash -ne $fixture.sourceSha256 -or (Get-FileHash -LiteralPath $fixture.executable).Hash -ne $fixture.executableSha256){throw 'Fixture source or binary hash changed'}}
$folder=Join-Path $beta ('report/performance-runtime-'+[datetime]::UtcNow.ToString('yyyyMMddTHHmmssZ'))
New-Item -ItemType Directory $folder|Out-Null
Copy-Item -LiteralPath $provenanceFile -Destination (Join-Path $folder 'build-provenance.json')
$results=@()
foreach($fixture in $provenance.fixtures){
 $out=if($fixture.name -eq 'Worker'){Join-Path $folder 'worker.json'}else{Join-Path $folder 'mock-runtime'}
 $duration=if($fixture.name -eq 'Worker'){[Math]::Min($Seconds,20)}else{$Seconds}
 $stdout=Join-Path $folder ($fixture.name+'-stdout.log');$stderr=Join-Path $folder ($fixture.name+'-stderr.log')
 $started=[datetime]::UtcNow
 $p=Start-Process -FilePath $fixture.executable -ArgumentList @(('"'+$out+'"'),$duration) -WindowStyle Hidden -RedirectStandardOutput $stdout -RedirectStandardError $stderr -Wait -PassThru
 $exitCode=$p.ExitCode;$p.Dispose()
 $results+=[ordered]@{name=$fixture.name;scope=$(if($fixture.name -eq 'Worker'){'Exact shipping preview worker, no backend initialization'}else{'Embedded source runtime with in-memory mock adapters, not shipping GUI/service runtime'});executableSha256=$fixture.executableSha256;shippingWorkerSha256=$(if($fixture.name -eq 'Worker'){$provenance.workerSha256}else{$null});exitCode=$exitCode;startedUtc=$started.ToString('o');finishedUtc=[datetime]::UtcNow.ToString('o')}
 [ordered]@{schema=1;results=$results;windows=Get-CimInstance Win32_OperatingSystem|Select-Object Caption,Version,BuildNumber;processor=Get-CimInstance Win32_Processor|Select-Object Name,NumberOfCores,NumberOfLogicalProcessors;ramBytes=(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory;powerPlan=(& powercfg /getactivescheme|Out-String).Trim();scope='Windows host, offline fixtures only. No hardware, service mutation or optical acceptance.'}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $folder 'run-manifest.json') -Encoding UTF8
 if($exitCode -ne 0){throw "Performance fixture failed: $($fixture.name); evidence retained at $folder"}
}
Write-Output "Evidence: $folder"
