from pathlib import Path
import pymupdf as fitz,json,re,collections
from PIL import Image,ImageDraw
R=Path(__file__).resolve().parents[1]
P=R.parent/'Report_Audit'/'Smart_Flood_QNX_Final_Verified.pdf'
O=P.parent/'final_verified_pages';O.mkdir(exist_ok=True)
d=fitz.open(P);meta=json.loads((R/'analysis/document-readback.json').read_text())
def norm(s):return re.sub(r'\s+',' ',s.replace('\u200b','')).strip()
texts=[norm(p.get_text()) for p in d];toc_pages={i for i,p in enumerate(d) if p.get_text().startswith('Table of Contents')}
toc=[]
for line in meta['toc']:
 name,num=line.rsplit('\t',1);n=int(num)
 found=[i+1 for i,t in enumerate(texts) if i not in toc_pages and norm(name) in t]
 toc.append({'heading':name,'reported_page':n,'found_pages':found,'matches':n in found})
overflow=[];captions=[];footers=[];fonts=collections.Counter();thumbs=[]
for i,p in enumerate(d):
 info=p.get_text('dict');spans=[s for b in info['blocks'] if 'lines'in b for l in b['lines'] for s in l['spans']]
 for s in spans:
  fonts[(s['font'],round(s['size'],2))]+=len(s['text'])
  x0,y0,x1,y1=s['bbox']
  if x0<0 or y0<0 or x1>p.rect.width+.5 or y1>p.rect.height+.5:overflow.append({'page':i+1,'text':s['text'],'bbox':s['bbox']})
 footers.append({'page':i+1,'spans':[{'text':s['text'],'font':s['font'],'size':s['size']} for s in spans if s['bbox'][1]>780]})
 figures=re.findall(r'Figure\s+(?:\d+|[A-Z])\.\d+\.',p.get_text())
 if figures:captions.append({'page':i+1,'captions':figures,'images':len(p.get_images())})
 pix=p.get_pixmap(matrix=fitz.Matrix(1.3,1.3));pix.save(O/f'page-{i+1:02}.png')
 thumb=Image.open(O/f'page-{i+1:02}.png').convert('RGB');thumb.thumbnail((360,510));thumbs.append(thumb)
for k in range(0,len(thumbs),6):
 im=Image.new('RGB',(1140,1100),'#cccccc');draw=ImageDraw.Draw(im)
 for j,t in enumerate(thumbs[k:k+6]):
  x=(j%3)*380+10;y=(j//3)*550+25;im.paste(t,(x,y));draw.text((x,y-18),f'Page {k+j+1}',fill='black')
 im.save(O/f'contact-{k//6+1}.png')
app=next(i+1 for i,p in enumerate(d) if p.get_text().startswith('Appendices'))
audit={'pages':len(d),'pages_before_appendices':app-1,'appendix_start':app,'toc_entries':toc,'toc_mismatches':[t for t in toc if not t['matches']],'overflow':overflow,'figure_pages':captions,'footers':footers,'font_character_counts':[{'font':f,'size':s,'characters':n} for (f,s),n in fonts.most_common()]}
(R/'analysis/pdf-layout-audit.json').write_text(json.dumps(audit,indent=2))
print(json.dumps({'pages':len(d),'before_appendices':app-1,'toc_mismatches':audit['toc_mismatches'],'overflow':overflow,'figure_pages_without_images':[x for x in captions if not x['images']],'footer_fonts':list({(s['font'],s['size']) for p in footers for s in p['spans']})}))
