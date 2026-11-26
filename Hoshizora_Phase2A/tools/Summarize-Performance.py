"""Aggregate fresh measurements without discarding slow runs or claiming hardware latency."""
import hashlib
import json
import math
import statistics
import sys
from pathlib import Path

root = Path(sys.argv[1]).resolve()
manifest = json.loads((root / 'run-manifest.json').read_text(encoding='utf-8-sig'))

def stats(values):
    values = sorted(values)
    return dict(n=len(values), mean=statistics.mean(values), p95=values[math.ceil(.95*len(values))-1],
                minimum=values[0], maximum=values[-1], sample_stdev=statistics.stdev(values) if len(values)>1 else 0)

summary = {'schema': 1, 'raw_directory': str(root), 'percentile_method': 'Nearest rank, no outlier exclusion', 'variants': {}}
for variant in ('Beta4', 'Beta5'):
    records = [r for r in manifest['runs'] if r['variant'] == variant]
    assert len(records) == manifest['rounds_per_variant'], 'Incomplete run series'
    runs = []
    for record in records:
        path = root / record['file']
        assert hashlib.sha256(path.read_bytes()).hexdigest().lower() == record['sha256'].lower()
        run = json.loads(path.read_text(encoding='utf-8-sig'))
        assert run['paint_count'] == 120 and run['idle_cpu_sample_count'] == 10
        runs.append(run)
    result = {}
    for key in ('first_window_and_paint_ms','paint_mean_ms','paint_p95_ms','idle_cpu_percent_one_core','minimize_notification_cpu_percent_one_core'):
        result[key] = stats([r[key] for r in runs])
    result['pooled_paint_ms'] = stats([v for r in runs for v in r['paint_samples_ms']])
    result['pooled_idle_cpu_percent_one_core'] = stats([v for r in runs for v in r['idle_cpu_samples_percent_one_core']])
    for phase in ('after_idle','minimize_notification','after_resize','first_closed','final_closed'):
        result[phase] = {key:stats([r[phase][key] for r in runs]) for key in runs[0][phase]}
    result['within_process_close_delta'] = {key:stats([r['final_closed'][key]-r['first_closed'][key] for r in runs]) for key in runs[0]['first_closed']}
    summary['variants'][variant] = result
(root.parent / 'PERFORMANCE_MULTIRUN_SUMMARY.json').write_text(json.dumps(summary,indent=2)+'\n',encoding='utf-8')
print(json.dumps({v:{k:data[k] for k in ('first_window_and_paint_ms','pooled_paint_ms','paint_p95_ms')} for v,data in summary['variants'].items()},indent=2))
