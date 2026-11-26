"""Read-only diagnostic for the exact audited DRAM DLL; never activates COM."""
import json,struct,uuid,winreg,hashlib,datetime,argparse
from pathlib import Path
parser=argparse.ArgumentParser();parser.add_argument('--root',required=True);args=parser.parse_args()
p=Path(args.root)/'iGameAPI/iGameDRAM.dll';data=p.read_bytes()
digest=hashlib.sha256(data).hexdigest()
if digest!='d6bb7076bcc8f4e8cdbb57ad66dfa5ce40290d6bf79d878756376f0db1c4a783':
    raise SystemExit('Unreviewed SDK bytes: do not reuse known-build offsets.')
u16=lambda n:struct.unpack_from('<H',data,n)[0];u32=lambda n:struct.unpack_from('<I',data,n)[0]
pe=u32(0x3c);sections=pe+24+u16(pe+20)
def off(rva):
    for i in range(u16(pe+6)):
        pos=sections+40*i;start=u32(pos+12);size=max(u32(pos+8),u32(pos+16))
        if start<=rva<start+size:return u32(pos+20)+rva-start
    raise ValueError(rva)
pos=off(0x8933);assert data[pos:pos+3]==bytes.fromhex('488d0d')
clsidRva=0x893a+struct.unpack_from('<i',data,pos+3)[0]
clsid='{'+str(uuid.UUID(bytes_le=data[off(clsidRva):off(clsidRva)+16])).upper()+'}'
rows=[]
for hive,label in [(winreg.HKEY_CLASSES_ROOT,'HKCR'),(winreg.HKEY_LOCAL_MACHINE,'HKLM'),(winreg.HKEY_CURRENT_USER,'HKCU')]:
    for view,name in [(winreg.KEY_WOW64_64KEY,'64'),(winreg.KEY_WOW64_32KEY,'32')]:
        path=('' if label=='HKCR' else 'Software\\Classes\\')+'CLSID\\'+clsid+'\\InprocServer32'
        row=dict(hive=label,view=name,path=path)
        try:
            with winreg.OpenKey(hive,path,0,winreg.KEY_READ|view) as k:
                row['server']=winreg.QueryValueEx(k,None)[0]
                try:row['threadingModel']=winreg.QueryValueEx(k,'ThreadingModel')[0]
                except OSError:pass
                row['serverExists']=Path(row['server']).is_file()
        except OSError as e:row['winError']=e.winerror
        rows.append(row)
record=dict(observedUtc=datetime.datetime.now(datetime.timezone.utc).isoformat(),dll=str(p),sha256=digest,method='Read-only verified instruction and GUID bytes plus registry; no COM object created.',clsid=clsid,clsidRva=hex(clsidRva),registration=rows)
target=Path(__file__).resolve().parents[1]/'report/ENE_COM_REGISTRATION.json'
target.write_text(json.dumps(record,indent=2),encoding='utf-8');print(json.dumps(record,indent=2))
