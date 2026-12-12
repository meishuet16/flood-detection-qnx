from pathlib import Path
import csv,json,re,statistics,math
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
R=Path(__file__).resolve().parents[1]; D=R/'supplementary-timing'
budgets={'sampler':(5,50),'fusion':(4,20),'uplink':(3,100),'watchdog':(1,None),'actuator':(2,20),'aggregator':(50,500),'bridge':(None,None)}
def stat(a,limit=None):
 a=sorted(a); n=len(a)
 if not n:return {'n':0}
 def q(p):
  x=(n-1)*p;i=math.floor(x);return a[i]+(a[min(i+1,n-1)]-a[i])*(x-i)
 return dict(n=n,min=min(a),mean=statistics.mean(a),p95=q(.95),p99=q(.99),max=max(a),limit=limit,violations=sum(v>limit for v in a) if limit is not None else None,violation_rate=sum(v>limit for v in a)/n if limit is not None else None)
allrows=[]; runs={}; intervals=[]; host={}
broker_rows=[];publish_bounds={}
for folder in sorted(D.glob('supp_*_r*')):
 if not folder.is_dir():continue
 meta=dict(line.split('=',1) for line in (folder/'run_info.txt').read_text().splitlines() if '=' in line)
 epoch=int(meta['epoch_ns']);lo=epoch+10_000_000_000;hi=epoch+70_000_000_000
 rows=[]
 for f in (folder/'timing').glob('*.csv'):
  for raw in csv.DictReader(f.open()):
   row={k:int(v) if k!='metric' else v for k,v in raw.items()};row['run']=folder.name
   if row['start_ns']>=lo and row['end_ns']<=hi and row['release_ns']>=lo: rows.append(row)
 allrows+=rows
 with (folder/'raw'/'sensor.csv').open() as f:sensor=list(csv.DictReader(f))
 samples=[int(x['ts_ns']) for x in sensor if x['event']=='SAMPLE' and lo<=int(x['ts_ns'])<=hi]
 sample_ts={int(x['seq']):int(x['ts_ns']) for x in sensor if x['event']=='SAMPLE'}
 for x in rows:
  if x['metric']=='sampler':publish_bounds[(folder.name,x['seq'])]=(sample_ts[x['seq']],x['end_ns'])
 with (folder/'raw'/'broker.csv').open() as f:
  for x in csv.DictReader(f):
   if x['event']=='TIMING' and lo<=int(x['ts_ns'])<=hi:broker_rows.append(x)
 ints=[(b-a)/1e6 for a,b in zip(samples,samples[1:])];intervals+=ints
 runs[folder.name]={'metadata':meta,'window_ns':[lo,hi],'measurements':len(rows),'sampling_interval_ms':stat(ints),'absolute_interval_error_ms':stat([abs(x-100) for x in ints]),'exit_status':(folder/'exit_status.txt').read_text().strip()}
 if folder.name=='supp_flood_rise_r1':
  events=(D/'host-events.txt').read_text();start=int(re.search(r'HOST_STOP_CONFIRMED ns=(\d+)',events)[1]);end=int(re.search(r'HOST_RESTART ns=(\d+)',events)[1])
  outputs=[x for x in sensor if x['event']=='OUTPUT' and start<=int(x['ts_ns'])<end]
  bridges=[x for x in rows if x['metric']=='bridge' and start<=x['end_ns']<end]
  host={'host_stop_confirmed_ns':start,'host_restart_ns':end,'host_absent_s':(end-start)/1e9,'local_outputs':outputs,'bridge_completions_while_host_absent':len(bridges),'dashboard_recovered': 'sensor=CURRENT DATA' in (D/'dashboard-supp_flood_rise_r1-recovery.stdout.log').read_text(),'exit_status':runs[folder.name]['exit_status']}
metrics={}
for metric in sorted({x['metric'] for x in allrows}):
 rows=[x for x in allrows if x['metric']==metric]; c,d=budgets.get(metric,(None,None))
 metrics[metric]={'cpu_ms':stat([x['cpu_ns']/1e6 for x in rows],c) if metric in budgets or metric=='actuator_degraded' else None,'elapsed_ms':stat([(x['end_ns']-x['start_ns'])/1e6 for x in rows]),'response_ms':stat([(x['end_ns']-x['release_ns'])/1e6 for x in rows],d)}
result={'source_revision':'f99d2d0696ddbf4e90e086d4b3f9949e1e9f32ae','instrumentation_commit':'6ad4358','statistics':'pooled raw samples; linear interpolation (n-1)*p; common [epoch+10s,epoch+70s] interval, complete jobs only','runs':runs,'metrics':metrics,'sampling_interval_ms':stat(intervals),'host_down':host}
result['broker']={'cpu_ms':stat([int(x['value1'])/1e6 for x in broker_rows],3),'elapsed_ms':stat([int(x['value2'])/1e6 for x in broker_rows])}
result['uplink_availability_bounds']={'explanation':'Record becomes available between original acquisition and completion of sampler job; lower bound may be loose because consumers can preempt sampler after publication. Bounds do not locate the exact publication instruction.','minimum_response_ms':stat([max(0,x['end_ns']-publish_bounds[(x['run'],x['seq'])][1])/1e6 for x in allrows if x['metric']=='uplink' and (x['run'],x['seq']) in publish_bounds],100)}
(R/'analysis'/'supplementary-timing-summary.json').write_text(json.dumps(result,indent=2))
with (R/'analysis'/'supplementary-timing-summary.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow(['metric','scope','n','min_ms','mean_ms','p95_ms','p99_ms','max_ms','budget_or_deadline_ms','violations','violation_rate'])
 for m,scopes in metrics.items():
  for scope,s in scopes.items():
   if s:w.writerow([m,scope]+[s.get(k) for k in ['n','min','mean','p95','p99','max','limit','violations','violation_rate']])
with (R/'analysis'/'measured-samples.csv').open('w',newline='') as f:
 w=csv.DictWriter(f,fieldnames=['run','metric','seq','start_ns','end_ns','cpu_ns','release_ns']);w.writeheader();w.writerows(allrows)
(R/'charts').mkdir(exist_ok=True)
names=[k for k in budgets if k in metrics];fig,ax=plt.subplots(figsize=(9,4.2))
ys=range(len(names));ax.barh(ys,[metrics[k]['cpu_ms']['max'] for k in names],color='white',edgecolor='black',label='Maximum observed CPU')
ax.scatter([budgets[k][0] for k in names if budgets[k][0] is not None],[i for i,k in enumerate(names) if budgets[k][0] is not None],marker='|',s=160,color='black',label='Allocated CPU budget')
ax.set_yticks(list(ys),[k+f" (n={metrics[k]['cpu_ms']['n']})" for k in names]);ax.set_xscale('log');ax.set_xlabel('Thread CPU execution per job (ms, logarithmic scale)');ax.legend(loc='lower right');ax.grid(axis='x',alpha=.2);fig.tight_layout();fig.savefig(R/'charts'/'supplementary-cpu.png',dpi=240);plt.close(fig)
text=['# Supplementary timing results','',result['statistics'],'']
for m,s in metrics.items():text.append(f"- {m}: n={s['elapsed_ms']['n']}; CPU max={s['cpu_ms']['max'] if s['cpu_ms'] else 'N/A'} ms; elapsed max={s['elapsed_ms']['max']:.6f} ms; defined response max={s['response_ms']['max']:.6f} ms.")
text+=['', 'Host-down: '+json.dumps(host), '', 'All values are observed measurements, not WCET guarantees. Queue scope includes enqueue-lock acquisition and waiting until pop; alarm-lock scope includes waiting and protected copy. Fusion/uplink response starts at original sample acquisition, not pure record availability. Aggregator timer response uses the pre-arm timestamp as a conservative release estimate.']
(R/'analysis'/'supplementary-results.md').write_text('\n'.join(text))
print('\n'.join(text[:16]))
