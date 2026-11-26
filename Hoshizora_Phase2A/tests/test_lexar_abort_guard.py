"""Only self-authored fixture processes/DLLs; never loads vendor SDK or hardware."""
from pathlib import Path
import ctypes,datetime,hashlib,json,struct,subprocess,time
B=Path(__file__).resolve().parents[1]
G=B/'.generated'
G.mkdir(exist_ok=True)
out=G/('lexar-guard-fixtures-'+datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ'))
out.mkdir()
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
zig=(B/'../../../tools/zig-x86_64-windows-0.15.2/zig.exe').resolve()
if not zig.is_file():
 zig=Path(r'E:\Led_RGB_ControlCenter_For_PC\LED_Ram__GPU\tools\zig-x86_64-windows-0.15.2\zig.exe')
guard_src=B/'tools'/'lexar_abort_guard.cpp'
host_src=B/'tests'/'lexar_guard_fixture_host.cpp'
dll_src=B/'tests'/'lexar_guard_fixture.cpp'
guard=G/'LexarAbortGuard.exe';host=G/'LexarGuardFixtureHost.exe';dll=G/'LexarGuardFixture.dll'
subprocess.run([str(zig),'c++','-std=c++20','-O2','-municode','-DUNICODE','-D_UNICODE',str(guard_src),'-o',str(guard),'-lbcrypt'],check=True)
subprocess.run([str(zig),'c++','-std=c++20','-O2','-municode','-DUNICODE','-D_UNICODE',str(host_src),'-o',str(host)],check=True)
subprocess.run([str(zig),'c++','-std=c++20','-O2','-shared','-DUNICODE','-D_UNICODE',str(dll_src),'-o',str(dll)],check=True)
def export(path,name):
 d=path.read_bytes()
 u16=lambda p:struct.unpack_from('<H',d,p)[0]
 u32=lambda p:struct.unpack_from('<I',d,p)[0]
 pe=u32(0x3c);optional=pe+24;sections=optional+u16(pe+20)
 def off(rva):
  for i in range(u16(pe+6)):
   p=sections+i*40;start=u32(p+12);size=max(u32(p+8),u32(p+16))
   if start<=rva<start+size:return u32(p+20)+rva-start
  raise ValueError('RVA outside file')
 exp=off(u32(optional+112));names=off(u32(exp+32));ordinals=off(u32(exp+36));functions=off(u32(exp+28))
 for i in range(u32(exp+24)):
  p=off(u32(names+4*i));end=d.index(b'\0',p)
  if d[p:end].decode()==name:
   rva=u32(functions+u16(ordinals+2*i)*4)
   return rva,d[off(rva):off(rva)+8].hex()
 raise ValueError(name)
rva,original=export(dll,'MutationSentinel')
systems=[Path('C:/Windows/System32')/n for n in ['ntdll.dll','kernel32.dll','KernelBase.dll','apphelp.dll','msvcrt.dll','ucrtbase.dll','kernel.appcore.dll','sechost.dll','RPCRT4.dll','bcryptPrimitives.dll']]
def policy(name, *,points=True,expected=None,bytes_=None,timeout=5000,required=True,extras=()):
 lines=['LEXAR_ABORT_GUARD_V1',f'TIMEOUT\t{timeout}',f'EXE\t{sha(host)}\trequired\t{host}',
        f'MOD\t{expected or sha(dll)}\t{"required" if required else "optional"}\t{dll}']
 lines += [f'MOD\t{sha(p)}\toptional\t{p}' for p in systems+list(extras)]
 if points:lines.append(f'GUARD\t{expected or sha(dll)}\t{rva:x}\t{bytes_ or original}\tfixture_mutation')
 p=out/(name+'.policy.tsv');p.write_text('\n'.join(lines)+'\n',encoding='utf-8');return p
rows=[]
def run(name,phase,**opts):
 p=policy(name,**opts);log=out/(name+'.jsonl');sentinel=out/(name+'.sentinel')
 args=[str(guard),'--run',str(p),str(log),str(host),str(dll),phase,str(sentinel)]
 started=datetime.datetime.now(datetime.timezone.utc).isoformat()
 result=subprocess.run(args,capture_output=True,timeout=15)
 events=[json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []
 row=dict(name=name,startedUtc=started,command=args,exitCode=result.returncode,stdout=result.stdout.decode(errors='replace'),stderr=result.stderr.decode(errors='replace'),sentinelExists=sentinel.exists(),events=events)
 rows.append(row);return row
safe=run('safe','safe')
if safe['exitCode']!=0:
 (out/'results.json').write_text(json.dumps(dict(status='INCOMPLETE_INITIAL_FIXTURE_FAILURE',rows=rows),indent=2),encoding='utf-8')
 print(json.dumps(safe,indent=2));raise SystemExit(1)
for phase in ['dllmain','tls','thread','shutdown','direct']:
 row=run(phase,phase)
 row['passed']=row['exitCode']==80 and not row['sentinelExists'] and any(e['event']=='GUARD_HIT' for e in row['events'])
control=run('unguarded-control','direct',points=False)
control['passed']=control['exitCode']==0 and control['sentinelExists'] and (out/'unguarded-control.sentinel').read_bytes()==b'SENTINEL_MUTATION_EXECUTED'
mismatch=run('hash-mismatch','dllmain',expected='0'*64)
mismatch['passed']=mismatch['exitCode']==80 and not mismatch['sentinelExists'] and any(e['event']=='MODULE_REJECTED' for e in mismatch['events'])
badbytes=run('original-bytes-mismatch','dllmain',bytes_='00000000')
badbytes['passed']=badbytes['exitCode']==80 and not badbytes['sentinelExists'] and any(e['event']=='ORIGINAL_BYTES_REJECTED' for e in badbytes['events'])
p=policy('timeout',timeout=500,required=False);log=out/'timeout.jsonl'
result=subprocess.run([str(guard),'--run',str(p),str(log),str(host),'--sleep'],capture_output=True,timeout=12)
events=[json.loads(line) for line in log.read_text().splitlines()]
rows.append(dict(name='timeout',exitCode=result.returncode,events=events,passed=result.returncode==80 and any(e['event']=='ABORT' and e['detail']=='TIMEOUT' for e in events) and any(e['event']=='END' and 'exited=1' in e['detail'] for e in events)))
p=policy('descendant',required=False);log=out/'descendant.jsonl'
result=subprocess.run([str(guard),'--run',str(p),str(log),str(host),'--spawn'],capture_output=True,timeout=12)
events=[json.loads(line) for line in log.read_text().splitlines()]
rows.append(dict(name='descendant',exitCode=result.returncode,events=events,passed=result.returncode==80 and any(e['event']=='DESCENDANT_TERMINATION_REQUEST' and 'accepted=1' in e['detail'] for e in events) and any(e['event']=='END' and 'exited=1' in e['detail'] for e in events)))
# Crash-like debugger exit: hold a process handle to the exact fixture PID.
p=policy('debugger-exit',timeout=10000,required=False);log=out/'debugger-exit.jsonl'
proc=subprocess.Popen([str(guard),'--run',str(p),str(log),str(host),'--sleep'],stdout=subprocess.PIPE,stderr=subprocess.PIPE)
events=[];pid=None;limit=time.monotonic()+5
while time.monotonic()<limit and proc.poll() is None:
 if log.exists():
  try:events=[json.loads(line) for line in log.read_text().splitlines()]
  except json.JSONDecodeError:pass
  for e in events:
   if e['event']=='CHILD_CREATED':pid=int(e['detail'].split('=')[1])
  if pid and any(e['event']=='INITIAL_WINDOWS_BREAKPOINT' for e in events):break
 time.sleep(.02)
k=ctypes.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=[ctypes.c_uint32,ctypes.c_int,ctypes.c_uint32];k.OpenProcess.restype=ctypes.c_void_p
k.WaitForSingleObject.argtypes=[ctypes.c_void_p,ctypes.c_uint32];k.WaitForSingleObject.restype=ctypes.c_uint32
k.CloseHandle.argtypes=[ctypes.c_void_p];k.CloseHandle.restype=ctypes.c_int
handle=k.OpenProcess(0x00100000,False,pid) if pid else None
running=bool(handle) and k.WaitForSingleObject(handle,0)==258
if proc.poll() is None:proc.terminate()
proc.wait(timeout=5)
child_exited=bool(handle) and k.WaitForSingleObject(handle,3000)==0
if handle:k.CloseHandle(handle)
rows.append(dict(name='debugger-exit',pid=pid,childWasRunning=running,guardExitCode=proc.returncode,exitCode=proc.returncode,childExited=child_exited,events=events,passed=running and child_exited))
safe['passed']=True
summary=dict(status='PASS' if all(r.get('passed') for r in rows) else 'FAIL',scope='No hardware; only fixture host/DLL; no SDK/vendor execution',guardSha256=sha(guard),hostSha256=sha(host),fixtureDllSha256=sha(dll),sourceSha256=sha(guard_src),guardRva=hex(rva),originalBytes=original,rows=rows)
(out/'results.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps(dict(path=str(out/'results.json'),status=summary['status'],checks=[dict(name=r['name'],passed=r.get('passed'),exitCode=r['exitCode']) for r in rows]),indent=2))
raise SystemExit(0 if summary['status']=='PASS' else 1)
