param([int]$Count=50)
$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot -Parent
$exe=Join-Path $projectRoot 'dist/Hoshizora.exe'
$outputRoot=Join-Path $projectRoot '.generated/hoshizora-process-stress'
New-Item -ItemType Directory -Force $outputRoot | Out-Null
$capture=Join-Path $outputRoot 'last-frame.png'
$items=@()
for($i=0;$i -lt $Count;$i++) {
    $timer=[Diagnostics.Stopwatch]::StartNew()
    $process=Start-Process -FilePath $exe -ArgumentList @('--offline','--capture-hidden','--page',($i%6),'--theme',($i%4),'--screenshot',('"'+$capture+'"')) -WindowStyle Hidden -PassThru
    try {
        if(!$process.WaitForExit(10000)){throw "Offline process $i timed out"}
        $timer.Stop()
        $items += [pscustomobject]@{iteration=$i+1;exitCode=$process.ExitCode;milliseconds=$timer.Elapsed.TotalMilliseconds}
        if($process.ExitCode -ne 0){throw "Offline process $i failed with $($process.ExitCode)"}
    } finally {if(!$process.HasExited){Stop-Process -Id $process.Id -Force}}
}
[pscustomobject]@{schema=1;count=$Count;passed=@($items | Where-Object {$_.exitCode -eq 0}).Count;method='Separate GUI processes, hidden real Win32 window, offline, screenshot then clean exit. Timing includes deliberate 500 ms screenshot timer; not startup latency.';iterations=$items} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $projectRoot 'report/HOSHIZORA_PROCESS_STRESS.json') -Encoding utf8
Write-Output "$Count separate GUI processes exited successfully; no live IPC."
