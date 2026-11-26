param(
    [string]$LogPath = '',
    [switch]$Live,
    [int]$LiveSeconds = 15,
    [int]$TailRows = 600,
    [string]$Note = '',
    [switch]$OpenHtml
)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))

function Resolve-TelemetryCsv {
    param([string]$Explicit)
    if ($Explicit -and (Test-Path -LiteralPath $Explicit -PathType Leaf)) {
        return [IO.Path]::GetFullPath($Explicit)
    }
    $candidates = @(@(
        (Join-Path $projectRoot 'dist-portable\user-data\service\strimer_telemetry.csv'),
        (Join-Path $env:ProgramData 'HoshizoraBeta12\strimer_telemetry.csv')
    ) | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Sort-Object { (Get-Item -LiteralPath $_).LastWriteTimeUtc } -Descending)
    if ($candidates.Count -gt 0) { return $candidates[0] }
    return (Join-Path $projectRoot 'dist-portable\user-data\service\strimer_telemetry.csv')
}

$csvPath = Resolve-TelemetryCsv -Explicit $LogPath
if (!(Test-Path -LiteralPath $csvPath -PathType Leaf)) {
    Write-Warning "Chua tim thay file log tai: $csvPath`nHay mo HOSHIZORA -> Apply Strimer (Follow Center hoac Strimer Studio) vai giay de dich vu ghi du lieu."
    exit 1
}

function Format-Bar {
    param([double]$Value, [int]$Width = 18)
    $v = [Math]::Max(0.0, [Math]::Min(1.0, $Value))
    $fill = [int][Math]::Round($v * $Width)
    return ('#' * $fill) + ('-' * ($Width - $fill))
}

if ($Live) {
    Write-Host "=== HOSHIZORA STRIMER LIVE TELEMETRY WATCH ($LiveSeconds giay) ===" -ForegroundColor Cyan
    Write-Host "Log: $csvPath"
    $lastCount = 0
    $deadline = (Get-Date).AddSeconds($LiveSeconds)
    while ((Get-Date) -lt $deadline) {
        try {
            $lines = [IO.File]::ReadAllLines($csvPath)
            if ($lines.Count -gt 1 -and $lines.Count -gt $lastCount) {
                $start = [Math]::Max(1, $lastCount)
                $batch = $lines[$start..($lines.Count - 1)]
                $last = $batch[-1].Split(',')
                if ($last.Count -ge 15) {
                    $peak = [double]$last[5]
                    $envV = [double]$last[6]
                    $pulse = [double]$last[8]
                    $dirty = [int]$last[9]
                    $hidMs = [int]$last[10]
                    $gapMs = [int]$last[11]
                    $qSig = [int]$last[12]
                    $drops = [int]$last[13]
                    $skips = [int]$last[14]
                    $peakBar = Format-Bar $peak 16
                    $envBar = Format-Bar $envV 16
                    Write-Host ("t={0,8}ms | Peak [{1}] {2,4:F2} | Env [{3}] {4,4:F2} | Pulse={5,4:F2} | Ports={6,2} | HID={7,2}ms | Gap={8,2}ms | Q={9} Stars={10,2} | Skips={11}" -f `
                        $last[0], $peakBar, $peak, $envBar, $envV, $pulse, $dirty, $hidMs, $gapMs, $qSig, $drops, $skips)
                }
                $lastCount = $lines.Count
            }
        } catch {}
        Start-Sleep -Milliseconds 120
    }
}

$rawLines = [IO.File]::ReadAllLines($csvPath)
if ($rawLines.Count -lt 3) {
    Write-Warning "File log con it mau ($($rawLines.Count - 1) dong). Hay de Strimer chay 3-10 giay roi phan tich lai."
    exit 0
}
$allRows = New-Object System.Collections.Generic.List[object]
$startIdx = [Math]::Max(1, $rawLines.Count - $TailRows)
for ($i = $startIdx; $i -lt $rawLines.Count; $i++) {
    $c = $rawLines[$i].Split(',')
    if ($c.Count -lt 15) { continue }
    $allRows.Add([pscustomobject]@{
        tMs = [int64]$c[0]; mode = [int]$c[1]; effect = [int]$c[2]; matrix = [int]$c[3];
        rms = [double]$c[4]; peak = [double]$c[5]; env = [double]$c[6]; drive = [double]$c[7];
        pulse = [double]$c[8]; dirty = [int]$c[9]; hidMs = [int]$c[10]; gapMs = [int]$c[11];
        queued = [int]$c[12]; drops = [int]$c[13]; skips = [int]$c[14]
    })
}
# Keep only the latest contiguous monotonic session so restarts never skew FPS or charts.
$rows = New-Object System.Collections.Generic.List[object]
if ($allRows.Count -gt 0) {
    $segStart = $allRows.Count - 1
    while ($segStart -gt 0) {
        $prevT = $allRows[$segStart - 1].tMs
        $curT  = $allRows[$segStart].tMs
        if ($curT -lt $prevT -or ($curT - $prevT) -gt 5000) { break }
        $segStart--
    }
    for ($k = $segStart; $k -lt $allRows.Count; $k++) { $rows.Add($allRows[$k]) }
}

$n = $rows.Count
if ($n -lt 2) { Write-Warning 'Khong du mau hop le.'; exit 0 }

$spanSec = [Math]::Max(0.001, ($rows[$n-1].tMs - $rows[0].tMs) / 1000.0)
$fps = $n / $spanSec
$hidSorted = @($rows | Select-Object -ExpandProperty hidMs | Sort-Object)
$gapSorted = @(($rows | Where-Object { $_.gapMs -gt 0 }) | Select-Object -ExpandProperty gapMs | Sort-Object)
$p50Hid = $hidSorted[[int]($hidSorted.Count * 0.50)]
$p95Hid = $hidSorted[[Math]::Min($hidSorted.Count - 1, [int]($hidSorted.Count * 0.95))]
$maxHid = $hidSorted[-1]
$avgHid = ($hidSorted | Measure-Object -Average).Average
$avgPorts = ($rows | Measure-Object -Property dirty -Average).Average
$maxQueue = ($rows | Measure-Object -Property queued -Maximum).Maximum
$maxDrops = ($rows | Measure-Object -Property drops -Maximum).Maximum
$totalSkips = ($rows | Measure-Object -Property skips -Sum).Sum
$p50Gap = if ($gapSorted.Count -gt 0) { $gapSorted[[int]($gapSorted.Count * 0.50)] } else { 0 }
$p95Gap = if ($gapSorted.Count -gt 0) { $gapSorted[[Math]::Min($gapSorted.Count - 1, [int]($gapSorted.Count * 0.95))] } else { 0 }
$sub33Pct = if ($gapSorted.Count -gt 0) { 100.0 * @($gapSorted | Where-Object { $_ -lt 33 }).Count / $gapSorted.Count } else { 0.0 }

# Estimate audio onset -> Strimer reaction latency
$latencies = New-Object System.Collections.Generic.List[double]
for ($i = 1; $i -lt $n; $i++) {
    if ($rows[$i-1].peak -lt 0.08 -and $rows[$i].peak -ge 0.12) {
        $onsetT = $rows[$i].tMs
        for ($j = $i; $j -lt [Math]::Min($n, $i + 10); $j++) {
            if ($rows[$j].env -ge 0.10 -or $rows[$j].drops -gt $rows[$i-1].drops -or $rows[$j].dirty -gt 0) {
                $latencies.Add([double]($rows[$j].tMs - $onsetT + $rows[$j].hidMs))
                break
            }
        }
    }
}
$avgReactionMs = if ($latencies.Count -gt 0) { ($latencies | Measure-Object -Average).Average } else { $avgHid }

Write-Host ""
Write-Host "=== PHAN TICH PHAN UNG STRIMER ($n khung hinh trong $([Math]::Round($spanSec,1))s) ===" -ForegroundColor Green
Write-Host ("Nguon log      : {0}" -f $csvPath)
Write-Host ("Che do cuoi    : mode={0} studioEffect={1} matrix={2}" -f $rows[-1].mode, $rows[-1].effect, $rows[-1].matrix)
Write-Host ("Tan so thuc te : {0:F1} FPS (Gap P50={1} ms | P95={2} ms | <33ms={3:F1}%)" -f $fps, $p50Gap, $p95Gap, $sub33Pct)
Write-Host ("HID Send Latency: Avg={0:F1} ms | P50={1} ms | P95={2} ms | Max={3} ms" -f $avgHid, $p50Hid, $p95Hid, $maxHid)
Write-Host ("Bang thong USB : Trung binh {0:F1} / 12 ports moi frame | Busy Skips={1}" -f $avgPorts, $totalSkips)
Write-Host ("Hang cho Matrix: Queue max={0} tin hieu | Sao dang bay max={1}" -f $maxQueue, $maxDrops)
Write-Host ("Do tre am->LED : ~{0:F1} ms (tu dinh am thanh toi khi HID commit xong)" -f $avgReactionMs)

# Build standalone SVG visual HTML report
$reportDir = Join-Path $projectRoot 'report\live-trial'
New-Item -ItemType Directory -Force -Path $reportDir | Out-Null
$htmlPath = Join-Path $reportDir 'strimer_telemetry_report.html'

$w = 1100; $h1 = 220; $h2 = 180
$tStart = $rows[0].tMs
$tRange = [Math]::Max(1, $rows[-1].tMs - $tStart)
$maxHidScale = [Math]::Max(40.0, [double]$maxHid)

function Polyline {
    param($Points, [string]$Color, [double]$StrokeWidth = 2.0)
    $pts = ($Points -join ' ')
    return "<polyline fill='none' stroke='$Color' stroke-width='$StrokeWidth' points='$pts'/>"
}

$ptsPeak = @(); $ptsEnv = @(); $ptsHid = @(); $ptsDrops = @(); $ptsQueue = @()
foreach ($r in $rows) {
    $x = [Math]::Round((($r.tMs - $tStart) / $tRange) * ($w - 60) + 45, 1)
    $yPeak = [Math]::Round(($h1 - 22) - ([Math]::Min(1.0, $r.peak) * ($h1 - 45)), 1)
    $yEnv = [Math]::Round(($h1 - 22) - ([Math]::Min(1.0, $r.env) * ($h1 - 45)), 1)
    $yHid = [Math]::Round(($h2 - 22) - ([Math]::Min(1.0, $r.hidMs / $maxHidScale) * ($h2 - 42)), 1)
    $yDrop = [Math]::Round(($h2 - 22) - ([Math]::Min(1.0, $r.drops / 12.0) * ($h2 - 42)), 1)
    $yQ = [Math]::Round(($h2 - 22) - ([Math]::Min(1.0, $r.queued / 8.0) * ($h2 - 42)), 1)
    $ptsPeak += "$x,$yPeak"
    $ptsEnv += "$x,$yEnv"
    $ptsHid += "$x,$yHid"
    $ptsDrops += "$x,$yDrop"
    $ptsQueue += "$x,$yQ"
}

$escapedNote = [System.Net.WebUtility]::HtmlEncode($(if ($Note) { $Note } else { 'Chua nhap ghi chu quan sat' }))
$html = @"
<!doctype html>
<html lang="vi"><head><meta charset="utf-8"><title>HOSHIZORA Strimer Telemetry</title>
<style>
body{background:#0b1020;color:#e6edf7;font-family:'Segoe UI',sans-serif;margin:24px;}
.grid{display:grid;grid-template-columns:repeat(4,1fr);gap:12px;margin-bottom:18px;}
.card{background:#141b30;border:1px solid #253152;border-radius:10px;padding:12px 14px;}
.lbl{color:#8a99b8;font-size:12px;text-transform:uppercase;margin-bottom:4px;}
.val{font-size:22px;font-weight:700;color:#5eead4;}
svg{background:#11172a;border:1px solid #253152;border-radius:10px;display:block;margin-bottom:16px;}
.note{background:#141b30;border-left:4px solid #a855f7;padding:10px 14px;border-radius:6px;margin-bottom:18px;}
</style></head><body>
<h2>HOSHIZORA &bull; Bao cao phan ung &amp; luong HID Strimer Plus V2</h2>
<div class="note"><strong>Ghi chu quan sat:</strong> $escapedNote &nbsp;|&nbsp; <strong>Log:</strong> $([System.Net.WebUtility]::HtmlEncode($csvPath))</div>
<div class="grid">
 <div class="card"><div class="lbl">Tan so thuc te</div><div class="val">$([Math]::Round($fps,1)) FPS</div></div>
 <div class="card"><div class="lbl">USB HID Send (Avg / P95)</div><div class="val">$([Math]::Round($avgHid,1)) / $p95Hid ms</div></div>
 <div class="card"><div class="lbl">Port thay doi TB / Skip</div><div class="val">$([Math]::Round($avgPorts,1)) / 12 &bull; $totalSkips</div></div>
 <div class="card"><div class="lbl">Do tre Am thanh -> LED</div><div class="val">~$([Math]::Round($avgReactionMs,1)) ms</div></div>
</div>
<svg width="$w" height="$h1" viewBox="0 0 $w $h1">
 <text x="15" y="18" fill="#9fb0d0" font-size="12">Audio Peak (Cyan) vs Strimer Fast Envelope (Violet)</text>
 $(Polyline $ptsPeak '#38bdf8' 1.8)
 $(Polyline $ptsEnv '#c084fc' 2.2)
</svg>
<svg width="$w" height="$h2" viewBox="0 0 $w $h2">
 <text x="15" y="18" fill="#9fb0d0" font-size="12">USB HID Latency ms (Amber, max=$([int]$maxHidScale)ms) &bull; Active Meteors (Emerald) &bull; Queued (Rose)</text>
 $(Polyline $ptsHid '#fbbf24' 1.8)
 $(Polyline $ptsDrops '#34d399' 2.0)
 $(Polyline $ptsQueue '#fb7185' 1.8)
</svg>
</body></html>
"@
[IO.File]::WriteAllText($htmlPath, $html, [System.Text.Encoding]::UTF8)
Write-Host ("Bieu do SVG HTML: {0}" -f $htmlPath) -ForegroundColor Cyan
if ($OpenHtml) { Start-Process $htmlPath }
