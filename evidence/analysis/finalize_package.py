from pathlib import Path
import os,re,shutil,json,csv,hashlib,zipfile,struct
import pymupdf
R=Path(__file__).resolve().parents[1]
shutil.copy2(R.parent/'Report_Audit/Smart_Flood_QNX_Final_Verified.pdf',R/'Smart_Flood_QNX_Final_Verified.pdf')
private=Path(os.environ['LOCALAPPDATA'])/'P3FloodDemo/p3-demo-tokens.local.ps1'
secrets=[]; nums=[]
for line in private.read_text().splitlines():
 if re.match(r'\s*\$env:(FLOOD_TOKEN_|P1_SENSOR_TOKEN)',line,re.I):
  value=line.split('=',1)[1].strip().strip('"\'').strip()
  secrets.append(value)
  try:
   n=int(value,0);nums.append(n);secrets.extend([str(n),hex(n),hex(n).upper(),f'{n:08x}',f'{n:08X}'])
  except ValueError:pass
matches=[];files=[]
for p in sorted(R.rglob('*')):
 if not p.is_file() or p.name=='sha256-manifest.csv':continue
 raw=p.read_bytes();rel=p.relative_to(R).as_posix()
 if p.suffix.lower()=='.pdf':raw+= '\n'.join(page.get_text() for page in pymupdf.open(p)).encode()
 if any(len(s)>5 and s.encode() in raw for s in secrets):matches.append(rel)
 if p.suffix.lower()=='.kev' and any(struct.pack(e+'I',n) in raw for n in nums for e in ['<','>']):matches.append(rel+':binary-token')
 if p.suffix.lower() in ['.exe','.dll','.env','.ps1'] and p.name!='run_rising.ps1':
  raise SystemExit('Unexpected potentially private/binary file: '+rel)
 files.append([rel,p.stat().st_size,hashlib.sha256(p.read_bytes()).hexdigest()])
if matches:raise SystemExit('Private value scan failed: '+repr(matches))
with (R/'sha256-manifest.csv').open('w',newline='',encoding='utf-8') as f:
 w=csv.writer(f);w.writerow(['path','bytes','sha256']);w.writerows(files)
out=R.parent/'Smart_Flood_QNX_Final_Evidence.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
 for p in sorted(R.rglob('*')):
  if p.is_file():z.write(p,Path(R.name)/p.relative_to(R))
with zipfile.ZipFile(out) as z:
 bad=z.testzip();count=len(z.infolist())
if bad:raise SystemExit('ZIP CRC failure: '+bad)
print(json.dumps({'files':count,'bytes':out.stat().st_size,'token_matches':0,'zip_crc':'PASS','sha256':hashlib.sha256(out.read_bytes()).hexdigest()}))
