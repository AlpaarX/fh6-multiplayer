"""Bounded read-only export of the supported native Autoshow, never a client import API."""
import sys,os,struct,json,argparse,hashlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
sys.path.insert(0,str(Path(__file__).resolve().parent))
from watch_spawn_loading import Reader,BASE
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--pid',type=int,required=True)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
r=Reader(args.pid);r.validate();q=r.q

def vec(at,limit):
 a,b,c=struct.unpack('<QQQ',r.read(at,24));assert a<=b<=c and (b-a)%8==0 and (c-a)//8<=limit*4 and (b-a)//8<=limit
 return [q(i) for i in range(a,b,8)]
try:
 service=q(q(BASE+0xA882A18)+8);reg=q(service+0x148);events=vec(reg+0x90,8192);buckets=vec(reg+0x68,131072);mask=q(reg+0x80);head=q(reg+0x58);key=q(BASE+0x706D100)
 first,node=buckets[(key&mask)*2:(key&mask)*2+2];event=0
 for _ in range(128):
  if node==head:break
  if q(node+0x10)==key:event=events[q(node+0x18)&0xffffffff];break
  if node==first:break
  node=q(node+8)
 pages=set()
 for group in vec(event+0x50,512):
  if not group:continue
  for value in vec(group+0x38,512):
   for _ in range(6):
    if not value:break
    vt=q(value)-BASE
    if vt==0x707CEA8:
     p=q(value+8)
     if q(p)==BASE+0x703EF20 and r.read(p+0x3e1,1)==b'\1':
      owner,control=q(p+0x470),q(p+0x478)
      assert owner==control+0x10 and q(owner)==BASE+0x6c16b58 and q(control)==BASE+0x6c174b0 and q(owner+8)==service
      pages.add(p)
     break
    offset={0x6e19140:0x40,0x6e19a80:0x40,0x6c178a0:0x78,0x6c17868:0x78}.get(vt)
    if offset is None:break
    value=q(value+offset)
 assert len(pages)==1,pages
 p=pages.pop();row=q(p+0x4c0);assert q(row)==BASE+0x6e25248
 source=q(row+0x60);table=q(source+0xb8);assert q(table)==BASE+0x6c94a30
 a,b=struct.unpack('<QQ',r.read(table+8,16));assert 0<b-a<=512*40 and (b-a)%40==0
 columns=[]
 for at in range(a,b,40):
  raw=r.read(at,32);length,capacity=struct.unpack_from('<QQ',raw,16);assert length<=capacity<=65536 and length<=128
  text=r.read(q(at),length) if capacity>15 else raw[:length]
  columns.append(text.decode('utf8'))
 rows,rows_end=struct.unpack('<QQ',r.read(table+0x20,16));assert 0<rows_end-rows<=16384*8 and (rows_end-rows)%8==0
 result={'page':p,'row':row,'source':source,'source_vt':hex(q(source)-BASE),'table':table,'rows':rows,'row_count':(rows_end-rows)//8,'columns':columns,'price_slots':{hex(s):hex(q(BASE+0x6e25248+s)-BASE) for s in [0x108,0x110]}}
 assert result['row_count']==498,'Partial or changed Autoshow source; export refused'
 assert r.q(source)==BASE+0x6e4a060
 required=['Id','ModelId','BaseCost','CarValue','NotAvailableInAutoshow','IsDrivable','IsInstalled','IsUnicorn','VisibleOnlyIfOwned']
 assert all(columns.count(n)==1 for n in required)
 models=[];observed=[]
 for i in range(result['row_count']):
  record=q(rows+i*8);values={}
  for name in required:
   address=record+columns.index(name)*16;raw=r.read(address,16)
   assert raw[0]==2,('Unexpected native cell type',name)
   values[name]=struct.unpack_from('<Q',raw,8)[0];observed.append((address,raw))
  assert values['Id']==values['ModelId']
  assert values['NotAvailableInAutoshow']==values['IsUnicorn']==values['VisibleOnlyIfOwned']==0
  assert values['IsDrivable']==values['IsInstalled']==1
  assert values['BaseCost']==values['CarValue'] and 0<values['BaseCost']<=999999999
  models.append({'model':values['ModelId'],'price':values['BaseCost']})
 assert len({item['model'] for item in models})==len(models)
 assert q(p)==BASE+0x703EF20 and r.read(p+0x3e1,1)==b'\1' and q(row+0x60)==source and q(source+0xb8)==table
 assert all(r.read(address,len(raw))==raw for address,raw in observed),'Source changed during export'
 r.validate()
 document={'schema':1,'game_sha256':'b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5','source_kind':'native-autoshow','models':sorted(models,key=lambda item:item['model'])}
 from server.services.catalogue import validate_catalogue
 validate_catalogue(document)
 args.output.parent.mkdir(parents=True,exist_ok=True)
 with args.output.open('x') as output:json.dump(document,output,indent=2);output.write('\n')
 print(json.dumps({'models':len(models),'min_price':min(x['price'] for x in models),'max_price':max(x['price'] for x in models),'output':str(args.output),'read_only':True,'native_calls':False}))
finally:os.close(r.fd)
