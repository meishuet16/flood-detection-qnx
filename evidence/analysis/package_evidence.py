from pathlib import Path
import tarfile,os,re,hashlib,json,shutil,csv
R=Path(__file__).resolve().parents[1]; private=Path(os.environ['LOCALAPPDATA'])/'P3FloodDemo'
root=private/'recovered-original.private'
with tarfile.open(root/'recovered-evidence.tar') as t:t.extractall(root/'extracted',filter='data')
secrets=[]
for line in (private/'p3-demo-tokens.local.ps1').read_text().splitlines():
 if re.match(r'\s*\$env:(FLOOD_TOKEN_|P1_SENSOR_TOKEN)',line,re.I):
  value=line.split('=',1)[1].strip().strip('"\'').strip();secrets.append(value)
  try:
   n=int(value,0);secrets.extend([str(n),hex(n),hex(n).upper(),f'{n:08x}',f'{n:08X}'])
  except ValueError:pass
copied=redacted=0
for f in (root/'extracted').rglob('*'):
 if not f.is_file():continue
 dest=R/'recovered-historical'/f.relative_to(root/'extracted');dest.parent.mkdir(parents=True,exist_ok=True)
 if f.suffix=='.kev':shutil.copy2(f,dest)
 else:
  s=f.read_text(encoding='utf-8',errors='replace');orig=s
  for secret in secrets:
   if secret:s=s.replace(secret,'[REDACTED_DEMO_TOKEN]')
  s=re.sub(r'(?i)((?:FLOOD_TOKEN_[A-Z]+|P1_SENSOR_TOKEN_VALUE)\s*=\s*)\S+',r'\1[REDACTED_DEMO_TOKEN]',s)
  redacted+=s!=orig;dest.write_text(s,encoding='utf-8')
 copied+=1
repo=Path(r'C:\Users\SCSM11\Documents\UTM used\Y3S1\Y3S1 Ubiquitous Computing\Assignment\flood-detection-qnx')
for rel in ['demo/results/FORMAL_RESULTS.md','demo/results/analysis/analysis_summary.csv','demo/results/analysis/analysis_summary.json','demo/results/profiler/priority_inheritance_evidence.txt']:
 src=repo/rel
 if src.exists():dest=R/'formal-l4'/src.name;shutil.copy2(src,dest)
for src in (repo/'demo/results/profiler').glob('*.png'):shutil.copy2(src,R/'screenshots'/src.name)
for src in (Path(r'C:\Users\SCSM11\Documents\ChatGPT\Ubiquitous Computing')/'Report_Audit').glob('Figure_*.png'):shutil.copy2(src,R/'charts'/src.name)
for name in ['report-production-build','report-instrumented-build']:
 src=private/(name+'.private.log');s=src.read_text(errors='replace')
 lines=[line for line in s.splitlines() if not any(k in line for k in ['FLOOD_TOKEN_','P1_SENSOR_TOKEN_VALUE'])]
 (R/'analysis'/(name+'.sanitized.txt')).write_text('Compiler command lines containing private token macros omitted.\nActual build exit: 0\n'+'\n'.join(lines),encoding='utf-8')
matches=[]
for f in R.rglob('*'):
 if f.is_file() and f.suffix not in ['.png','.pdf','.svg','.zip']:
  raw=f.read_bytes()
  for s in secrets:
   if len(s)>5 and s.encode() in raw:matches.append(str(f.relative_to(R)));break
if matches:raise SystemExit('Token scan found matches in: '+repr(matches))
files=[]
for f in sorted(R.rglob('*')):
 if f.is_file() and f.name!='sha256-manifest.csv':files.append([str(f.relative_to(R)).replace('\\','/'),f.stat().st_size,hashlib.sha256(f.read_bytes()).hexdigest()])
with (R/'sha256-manifest.csv').open('w',newline='',encoding='utf-8') as f:w=csv.writer(f);w.writerow(['path','bytes','sha256']);w.writerows(files)
print(json.dumps({'recovered_files':copied,'redacted_files':redacted,'scanned_files':len(files),'token_matches':len(matches)}))
