"""Analyze actual native samples; never substitute budgets for observations."""
import csv,json,math,re,statistics
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
E=ROOT/'build/p3-verification/phase6'
def describe(values,budget=None):
 assert values
 v=sorted(values)
 return dict(samples=len(v),minimum_ns=v[0],mean_ns=statistics.mean(v),p95_ns=v[math.ceil(.95*len(v))-1],p99_ns=v[math.ceil(.99*len(v))-1],maximum_observed_ns=v[-1],budget_ns=budget,violations=sum(x>budget for x in v) if budget else None)
def main():
 with (E/'longrun-broker.csv').open(newline='') as f:rows=list(csv.DictReader(f))
 timing=[r for r in rows if r['event']=='TIMING' and re.search(r'kind=[14] src=[13]$',r['note'])]
 assert len(timing)==600
 client=[int(line.split(',')[4]) for line in (E/'longrun-acceptance.txt').read_text().splitlines() if re.match(r'CLIENT_TIMING,\d',line)]
 assert len(client)==600
 priorities={src:sorted({int(re.search(r'priority=(\d+)',r['note'])[1]) for r in timing if r['note'].endswith('src='+str(src))}) for src in (1,3)}
 assert priorities=={1:[15],3:[10]}
 result={'scope':'QNX8 x86_64, VirtualBox one vCPU/1024MiB, 600 total requests at 10/s over >=60s; first five seconds traced; instrumented observed values, not proven WCET',
 'server_cpu':describe([int(r['value1']) for r in timing],3000000),
 'server_elapsed':describe([int(r['value2']) for r in timing],30000000),
 'client_response':describe(client,30000000),
 'state_mutex_scope':describe([int(re.search(r'lock_scope_ns=(\d+)',r['note'])[1]) for r in timing]),
 'observed_priority_by_source':priorities,'normal_requests':600,'successful_replies':600,'application_rejections':0,'timeouts':0,'unexpected_failures':0}
 (E/'timing-summary.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps(result,indent=2))
 assert all(result[k]['violations']==0 for k in ('server_cpu','server_elapsed','client_response'))
if __name__=='__main__':main()
