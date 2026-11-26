"""Read PE bytes/export tables only; never load or initialize a vendor DLL."""
from pathlib import Path
import json,struct,hashlib,datetime,os
root=Path(os.environ.get('ProgramFiles',r'C:\Program Files'))/'LumaRgb/vendor/iGameAPI'
def exports(path):
 data=path.read_bytes();u16=lambda n:struct.unpack_from('<H',data,n)[0];u32=lambda n:struct.unpack_from('<I',data,n)[0]
 pe=u32(0x3c);optional=pe+24
 assert data[:2]==b'MZ' and data[pe:pe+4]==b'PE\0\0' and u16(optional)==0x20b
 sections=optional+u16(pe+20)
 def offset(rva):
  for i in range(u16(pe+6)):
   p=sections+i*40;start=u32(p+12);size=max(u32(p+8),u32(p+16))
   if start<=rva<start+size:return u32(p+20)+rva-start
  raise ValueError('Invalid RVA')
 rva=u32(optional+112)
 if not rva:return []
 directory=offset(rva);count=u32(directory+24);assert count<=100000
 names=offset(u32(directory+32));result=[]
 for i in range(count):
  start=offset(u32(names+i*4));end=data.index(b'\0',start);result.append(data[start:end].decode('ascii'))
 return result
rows=[]
for name in ('iGameGCard.dll','iGameDRAM.dll','iGameRGBDevice.dll','iGameEasyCalc.dll','iGameSpaceCalc.dll','iGameAPI.NVAPI.dll','msvcp140.dll','vcruntime140.dll','vcruntime140_1.dll'):
 p=root/name
 rows.append(dict(name=name,path=str(p),exists=p.is_file(),bytes=p.stat().st_size if p.is_file() else None,sha256=hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else None,exports=exports(p) if p.is_file() else []))
out=dict(observedUtc=datetime.datetime.now(datetime.timezone.utc).isoformat(),method='Read-only PE32+ byte parsing, SHA256 and export names; no LoadLibrary/COM/SDK initialization.',files=rows,redistribution='Existing local dependencies used only after approved binding; no proprietary DLL copied into package.',limitations='Export presence is ABI entry-point evidence, not behavioral compatibility or LED output verification.')
target=Path(__file__).resolve().parents[1]/'report/VENDOR_DEPENDENCY_INVENTORY.json'
target.write_text(json.dumps(out,indent=2)+'\n',encoding='utf-8')
print(json.dumps(dict(files=len(rows),missing=[r['name'] for r in rows if not r['exists']])))
