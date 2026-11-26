param(
    [Parameter(Mandatory=$true)][string]$Path,
    [ValidateSet('Unknown','R1','R2','R3','R4')][string]$Stage='Unknown',
    [ValidateSet('UNKNOWN','PASS','FAIL')][string]$OpticalResult='UNKNOWN',
    [ValidateSet('NOT_RUN','PASS','FAIL')][string]$R1Result='NOT_RUN',
    [ValidateSet('NOT_RUN','PASS','FAIL')][string]$R2Result='NOT_RUN',
    [ValidateSet('NOT_RUN','PASS','FAIL')][string]$R3Result='NOT_RUN',
    [ValidateSet('NOT_RUN','PASS','FAIL')][string]$R4Result='NOT_RUN'
)
$ErrorActionPreference='Stop'
$resolved=Resolve-Path -LiteralPath $Path
$lines=[IO.File]::ReadAllLines($resolved.Path)
$session='UNAVAILABLE';$process='UNAVAILABLE';$readyTick=$null
$samples=New-Object 'System.Collections.Generic.List[object]'
$submits=New-Object 'System.Collections.Generic.List[object]'
$lifecycles=New-Object 'System.Collections.Generic.List[object]'
$initCycles=New-Object 'System.Collections.Generic.List[object]'
$modules=New-Object 'System.Collections.Generic.List[object]'
$ctiio=New-Object 'System.Collections.Generic.List[object]'
$releases=New-Object 'System.Collections.Generic.List[object]'
$moduleScanPhases=New-Object 'System.Collections.Generic.List[string]';$moduleScanTruncated=$false

foreach($line in $lines){
    if($line -match '^SESSION\s+(\d+)\s+process=(\d+)'){$session=$Matches[1];$process=$Matches[2]}
    if($line -match '^TRACE\s+(\d+)\s+ready-binding-no-color\b'){$readyTick=[long]$Matches[1]}
    if($line -match '^SDK_SAMPLE\s+(\d+)\s+.*?event=([^\s]+).*?writerReads=(\d+)'){
        $sampleTick=[long]$Matches[1];$sampleEvent=$Matches[2];$sampleReads=[long]$Matches[3]
        $pixel=[ordered]@{}
        foreach($name in @('p00','p01','p10','p11','p991')){
            if($line -match ('(?:^|\s)'+$name+'=(\d+),(\d+),(\d+)')){$pixel[$name]=('{0},{1},{2}' -f $Matches[1],$Matches[2],$Matches[3])}
        }
        $energy='UNAVAILABLE';if($line -match '(?:^|\s)frameEnergy\s+GPU=\d+\s+RAM=(\d+)'){$energy=$Matches[1]}
        $samples.Add([pscustomobject]@{tick=$sampleTick;event=$sampleEvent;readCount=$sampleReads;frameEnergyRam=$energy;pixels=$pixel;raw=$line})
    }
    if($line -match '^TRACE\s+(\d+)\s+(SDK_SUBMIT_BEGIN|SDK_OFF_SUBMIT_BEGIN|SDK_SUBMIT_RESULT|SDK_OFF_RESULT)\s+(.*)$'){
        $eventTick=[long]$Matches[1];$eventName=$Matches[2];$eventDetail=$Matches[3]
        $tag=if($eventName.StartsWith('SDK_OFF_')){'OFF '+$eventName.Substring(8).Replace('_',' ').ToLowerInvariant()}else{$eventName.Replace('SDK_','').Replace('_',' ').ToLowerInvariant()}
        $submits.Add([pscustomobject]@{tick=$eventTick;event=$tag;detail=$eventDetail})
    }elseif($line -match '^SDK_SUBMIT_BEGIN\s+(\d+)\s+(.*)$' -or $line -match '^SDK_OFF_SUBMIT_BEGIN\s+(\d+)\s+(.*)$'){
        $eventTick=[long]$Matches[1];$eventDetail=$Matches[2];$tag=if($line.StartsWith('SDK_OFF_')){'OFF submit begin'}else{'submit begin'}
        $submits.Add([pscustomobject]@{tick=$eventTick;event=$tag;detail=$eventDetail})
    }elseif($line -match '^SDK_SUBMIT_RESULT\s+(\d+)\s+(.*)$' -or $line -match '^SDK_OFF_RESULT\s+(\d+)\s+(.*)$'){
        $eventTick=[long]$Matches[1];$eventDetail=$Matches[2];$tag=if($line.StartsWith('SDK_OFF_')){'OFF result'}else{'submit result'}
        $submits.Add([pscustomobject]@{tick=$eventTick;event=$tag;detail=$eventDetail})
    }elseif($line -match '^SDK_SUBMIT\s+(\d+)\s+(.*)$'){
        $submits.Add([pscustomobject]@{tick=[long]$Matches[1];event='per-controller SDK call';detail=$Matches[2]})
    }
    if($line -match '^SDK_LIFECYCLE\s+(\d+)\s+(.*)$'){$lifecycles.Add([pscustomobject]@{tick=[long]$Matches[1];detail=$Matches[2]})}
    if($line -match '^TRACE\s+(\d+)\s+(SESSION_STOP|SESSION_RESUME|SDK_STOP_PARK_BEGIN|SDK_STOP_PARK_END)\b(.*)$'){$lifecycles.Add([pscustomobject]@{tick=[long]$Matches[1];detail=($Matches[2]+' '+$Matches[3]).Trim()})}
    if($line -match '^SDK_CONTROLLER\s+(\d+)\s+kind=RAM\s+stage=(pre-init-uninit-begin|init-begin|init-returned|enumeration-complete)(.*)$'){
        $initCycles.Add([pscustomobject]@{tick=[long]$Matches[1];stage=$Matches[2];detail=$Matches[3]})
    }
    if($line -match '^S1_LIBRARY\s+(\d+)\s+phase=([^\s]+)\s+path=(.*?)\s+sha256=([^\s]+)$'){
        $modules.Add([pscustomobject]@{tick=[long]$Matches[1];phase=$Matches[2];path=$Matches[3];sha256=$Matches[4]})
    }elseif($line -match '^S1_LIBRARY\s+(\d+)\s+path=(.*?)\s+sha256=([^\s]+)$'){
        $modules.Add([pscustomobject]@{tick=[long]$Matches[1];phase='unspecified';path=$Matches[2];sha256=$Matches[3]})
    }elseif($line -match '^SDK_LIBRARY\s+(\d+)\s+requested=(.*?)\s+loaded=(.*?)\s+win32='){
        $modules.Add([pscustomobject]@{tick=[long]$Matches[1];phase='Beta11 loader record';path=$Matches[3];sha256='UNAVAILABLE (trace did not hash modules)'})
    }
    if($line -match '^TRACE\s+(\d+)\s+(S1_LIBRARIES_COMPLETE)\s+(.*)$'){
        $scanDetail=$Matches[3]
        if($scanDetail -match '(?:^|\s)phase=([^\s]+)'){$moduleScanPhases.Add($Matches[1])}
        if($scanDetail -match '(?:^|\s)moduleListTruncated=true'){$moduleScanTruncated=$true}
    }
    if($line -match '^TRACE\s+(\d+)\s+(S1_CTIIO_[A-Z_]+|before-sdk)\s+(.*)$'){
        $ctiioTick=[long]$Matches[1];$ctiioStage=$Matches[2];$ctiioDetail=$Matches[3]
        $state='UNAVAILABLE';$startType='UNAVAILABLE'
        if($ctiioDetail -match '(?:^|\s)state=([^\s]+)'){$state=$Matches[1]}
        if($ctiioDetail -match '(?:^|\s)startType=([^\s]+)'){$startType=$Matches[1]}
        $ctiio.Add([pscustomobject]@{tick=$ctiioTick;stage=$ctiioStage;state=$state;startType=$startType;detail=$ctiioDetail})
    }
    if($line -match '^TRACE\s+(\d+)\s+(SESSION_RELEASE_REQUEST|SESSION_RELEASE_ACK|SESSION_CLEANUP_BEGIN|SESSION_RESOURCES_RELEASED|SESSION_LEASE_EXPIRED|cleanup-begin|cleanup-returned)\b(.*)$'){
        $releases.Add([pscustomobject]@{tick=[long]$Matches[1];event=$Matches[2];detail=$Matches[3]})
    }
    if($line -match '^TRACE\s+(\d+)\s+(SDK_CONTROLLER|SDK_STAGE|SDK_SUBMIT|SDK_LIFECYCLE)\b'){
        # These project-owned stdout markers are preserved in the same trace file.
    }
}

$readText='UNAVAILABLE';$lastRead=$null
if($samples.Count){$lastRead=$samples[$samples.Count-1];$readText=[string]$lastRead.readCount}
$r1=$R1Result;$r2=$R2Result;$r3=$R3Result;$r4=$R4Result
if($Stage -eq 'R1' -and $OpticalResult -ne 'UNKNOWN'){$r1=$OpticalResult}
if($Stage -eq 'R2' -and $OpticalResult -ne 'UNKNOWN'){$r2=$OpticalResult}
if($Stage -eq 'R3' -and $OpticalResult -ne 'UNKNOWN'){$r3=$OpticalResult}
if($Stage -eq 'R4' -and $OpticalResult -ne 'UNKNOWN'){$r4=$OpticalResult}

$decision='§5.3: chưa đủ kết quả để chọn nhánh sửa.'
if($r1 -eq 'PASS'){
    $decision='R1 PASS: H1 được hỗ trợ theo tiêu chí owner quan sát; chỉ xem xét lặp nghiệm thu 20% sau approval riêng.'
}elseif($r1 -eq 'FAIL'){
    if($readText -eq 'UNAVAILABLE'){$decision='R1 optical FAIL nhưng readCount không có trong log; không thể áp nhánh readCount=0. Bổ sung trace S2/S3 trước khi phân loại.'}
    elseif([long]$readText -eq 0){$decision='R1 FAIL với readCount=0: §5.3 chọn nhánh H2 (bridge identity/read path); không tự sửa khi chưa có phân tích bằng chứng.'}
    elseif($r2 -eq 'PASS'){$decision='R1 FAIL, reads>0, R2 PASS: §5.3 cho thấy cần frame thay đổi; báo owner và thiết kế bước riêng.'}
    elseif($r2 -eq 'FAIL' -and $r3 -eq 'PASS'){$decision='R1–R2 FAIL, R3 PASS: §5.3 chỉ ra khác biệt init scope H5; cần đánh giá side effect GPU init.'}
    elseif($r1 -eq 'FAIL' -and $r2 -eq 'FAIL' -and $r3 -eq 'FAIL' -and $r4 -eq 'PASS'){$decision='R1–R3 FAIL, R4 PASS: §5.3 chỉ ra khác biệt Hoshizora; cần báo owner bằng chứng process/token/threading.'}
    elseif($r2 -eq 'FAIL' -and $r3 -eq 'FAIL' -and $r4 -eq 'FAIL'){$decision='R1–R4 FAIL: §5.3 quy kết hướng môi trường/phần cứng hiện tại khác thời Luma; không gọi đây là regression Hoshizora.'}
    elseif($readText -ne 'UNAVAILABLE' -and [long]$readText -gt 0){$decision='R1 FAIL với reads>0: §5.3 cần kết quả R2 trước khi chọn nhánh sửa.'}
}

Write-Output 'HOSHIZORA RAM PARITY TRACE — OFFLINE READ ONLY'
Write-Output ('File: {0}' -f $resolved.Path)
Write-Output ('Session / process: {0} / {1}' -f $session,$process)
Write-Output ('Stage / owner optical input: {0} / {1}' -f $Stage,$OpticalResult)
Write-Output ('RAM init markers: {0}' -f $initCycles.Count)
if($initCycles.Count){foreach($event in $initCycles){Write-Output ('  {0} ms  {1} {2}' -f $event.tick,$event.stage,$event.detail.Trim())}}
if($null -ne $readyTick){$nextInit=@($initCycles | Where-Object {$_.stage -eq 'pre-init-uninit-begin' -and $_.tick -gt $readyTick} | Select-Object -First 1);if($nextInit.Count){Write-Output ('ready-binding-no-color → next RAM pre-init-uninit delta: {0} ms' -f ($nextInit[0].tick-$readyTick))}}
if($samples.Count){Write-Output ('readCount (first/latest writerReads): {0}/{1}' -f $samples[0].readCount,$readText)}else{Write-Output 'readCount (writerReads): UNAVAILABLE'}
Write-Output ('SDK_SAMPLE count: {0}' -f $samples.Count)
if($lastRead){Write-Output ('Latest sample: tick={0} event={1} frameEnergy.RAM={2}' -f $lastRead.tick,$lastRead.event,$lastRead.frameEnergyRam)}
if($samples.Count){$pixelSamples=@($samples | Where-Object {$_.pixels.Count -gt 0});if($pixelSamples.Count){Write-Output 'Pixel samples:';foreach($sample in $pixelSamples){Write-Output ('  tick={0} event={1} frameEnergy.RAM={2} {3}' -f $sample.tick,$sample.event,$sample.frameEnergyRam,(($sample.pixels.GetEnumerator() | ForEach-Object { '{0}=[{1}]' -f $_.Key,$_.Value }) -join '; '))}}else{Write-Output 'Pixel samples: UNAVAILABLE in SDK_SAMPLE records'}}else{Write-Output 'Pixel samples: UNAVAILABLE (no SDK_SAMPLE record)'}
Write-Output ('Submit / OFF timestamps: {0}' -f $submits.Count)
if($submits.Count){foreach($event in $submits){Write-Output ('  {0} ms  {1} {2}' -f $event.tick,$event.event,$event.detail.Trim())}}
else{Write-Output '  UNAVAILABLE (no submit marker)'}
Write-Output ('Park / resume lifecycle markers: {0}' -f $lifecycles.Count)
if($lifecycles.Count){foreach($event in $lifecycles){Write-Output ('  {0} ms  {1}' -f $event.tick,$event.detail.Trim())}}
else{Write-Output '  UNAVAILABLE (no lifecycle marker)'}
Write-Output ('Release / cleanup timestamps: {0}' -f $releases.Count)
if($releases.Count){foreach($event in $releases){Write-Output ('  {0} ms  {1} {2}' -f $event.tick,$event.event,$event.detail.Trim())}}
else{Write-Output '  UNAVAILABLE (no release marker)'}
Write-Output ('Loaded SDK/project module hashes: {0}' -f $modules.Count)
if($modules.Count){foreach($module in $modules){Write-Output ('  {0} phase={1} {2} sha256={3}' -f $module.tick,$module.phase,$module.path,$module.sha256)}}
else{Write-Output '  UNAVAILABLE (no module hash record)'}
$vendorVariant=@($modules | Where-Object {[IO.Path]::GetFileName($_.path) -ieq 'iGameSpaceCalc.vendor.dll'})
if($moduleScanPhases.Count){Write-Output ('S1 module scan phases: {0}; truncated={1}' -f ($moduleScanPhases -join ', '),$moduleScanTruncated)}else{Write-Output 'S1 module scan phases: UNAVAILABLE'}
if($vendorVariant.Count){Write-Output 'iGameSpaceCalc.vendor.dll: OBSERVED loaded; see path/hash above.'}
elseif($moduleScanPhases.Count -and !$moduleScanTruncated){Write-Output 'iGameSpaceCalc.vendor.dll: not observed in completed nontruncated S1 snapshots (dynamic loads between snapshots remain unobserved).'}
else{Write-Output 'iGameSpaceCalc.vendor.dll: UNKNOWN; old trace/module snapshots cannot establish whether it loaded.'}
Write-Output ('CTIIO snapshots: {0}' -f $ctiio.Count)
if($ctiio.Count){foreach($event in $ctiio){Write-Output ('  {0} ms  {1} state={2} startType={3}' -f $event.tick,$event.stage,$event.state,$event.startType)}}
else{Write-Output '  UNAVAILABLE (no CTIIO snapshot)'}
Write-Output ('§5.3 classification: {0}' -f $decision)
Write-Output 'Optical status is owner input only; transport acceptance and bridge reads are not optical PASS.'
