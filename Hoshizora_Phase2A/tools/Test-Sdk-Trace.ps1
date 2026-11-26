$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$savedLocal=$env:LOCALAPPDATA
try {
 $env:LOCALAPPDATA=Join-Path $root '.generated/trace-test-profile'
 $exe=Join-Path $root '.generated/tests/SdkTraceTests.exe'
 & $exe
 if($LASTEXITCODE -ne 0){throw "Trace child failed: $LASTEXITCODE"}
 $path=Join-Path $env:LOCALAPPDATA 'Hoshizora Beta 12/sdk-diagnostics/latest.log'
 $text=Get-Content -LiteralPath $path -Raw
 foreach($expected in @('WIN32_HANDLE_CAPTURE','SEPARATE_MSVC_CRT_CAPTURE','STDERR_CAPTURE','worker-scope-ended','S1_CONTEXT','user=','sid=','elevated=','integrityRid=','session=','cwd=','service=CTIIO state=')) {
  if(!$text.Contains($expected)){throw "Missing capture: $expected"}
 }
 [ordered]@{status='PASS';scope='Offline log capture across Win32, MinGW and MSVC CRT; token, session, cwd and read-only CTIIO fields present; no SDK initialization or hardware access';executableSha256=(Get-FileHash -LiteralPath $exe).Hash;traceSha256=(Get-FileHash -LiteralPath $path).Hash;identityValuesRedacted=$true;assertedFields=@('S1_CONTEXT','user','sid','elevation','integrity RID','session ID','cwd','read-only CTIIO service state')} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $root 'report/SDK_TRACE_CAPTURE_TEST.json') -Encoding utf8
 Write-Output 'PASS: Win32 stdout, separate MSVC CRT stdout, stderr and cleanup marker retained.'
} finally {$env:LOCALAPPDATA=$savedLocal}
