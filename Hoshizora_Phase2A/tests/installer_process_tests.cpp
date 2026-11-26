#define HOSHI_INSTALLER_TESTING
#include "../installer/uninstall_handoff.h"
#include <cstdio>
#include <psapi.h>
#include <tlhelp32.h>
using namespace hoshizora::setup;
namespace {
fs::path trace;
std::string crashAt;
void Record(const std::string&line){std::vector<unsigned char>b;Read(trace,b);b.insert(b.end(),line.begin(),line.end());b.push_back('\n');Write(trace,b);}
void CheckpointTest(const char*name){Record(name);if(crashAt==name)ExitProcess(73);}
Context Isolated(const fs::path&base,const std::wstring&key){Context c;c.root=base/L"Ứng dụng"/L"Custom Folder";c.programs=base/L"start-menu";c.desktop=base/L"desktop";c.registryKey=key;c.desktopShortcut=true;return c;}
fs::path Module(){wchar_t p[32768]{};GetModuleFileNameW(nullptr,p,32768);return p;}
std::vector<Payload> Payloads(unsigned char v,bool executable=false){std::vector<Payload> out;for(auto name:{L"Hoshizora.exe",L"Uninstall.exe",L"DEPLOYMENT.txt"}){std::vector<unsigned char>b(64,v);if(executable&&std::wstring(name)==L"Uninstall.exe")Read(Module(),b);out.push_back({name,b,Hash(b)});}return out;}
struct ProcessMetric {DWORD pid=0,exitCode=0,gdi=0,user=0,handles=0,threads=0;SIZE_T privateBytes=0,workingSet=0;double wallMs=0,cpuMs=0,cpuP95=0;size_t samples=0;};
std::vector<ProcessMetric> metrics;
uint64_t Cpu(HANDLE h){FILETIME c{},e{},k{},u{};if(!GetProcessTimes(h,&c,&e,&k,&u))return 0;ULARGE_INTEGER a{},b{};a.LowPart=k.dwLowDateTime;a.HighPart=k.dwHighDateTime;b.LowPart=u.dwLowDateTime;b.HighPart=u.dwHighDateTime;return a.QuadPart+b.QuadPart;}
void SampleProcess(HANDLE process,ProcessMetric&m){PROCESS_MEMORY_COUNTERS_EX p{};p.cb=sizeof(p);if(GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&p),sizeof(p))){m.privateBytes=std::max(m.privateBytes,p.PrivateUsage);m.workingSet=std::max(m.workingSet,p.WorkingSetSize);}DWORD count=0;if(GetProcessHandleCount(process,&count))m.handles=std::max(m.handles,count);m.gdi=std::max(m.gdi,GetGuiResources(process,GR_GDIOBJECTS));m.user=std::max(m.user,GetGuiResources(process,GR_USEROBJECTS));HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);THREADENTRY32 entry{};entry.dwSize=sizeof(entry);DWORD threads=0;if(snap!=INVALID_HANDLE_VALUE){if(Thread32First(snap,&entry))do{if(entry.th32OwnerProcessID==m.pid)++threads;}while(Thread32Next(snap,&entry));CloseHandle(snap);}m.threads=std::max(m.threads,threads);}
DWORD Child(const fs::path&exe,std::wstring args,DWORD timeout=15000){std::wstring command=L"\""+exe.wstring()+L"\" "+args;STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;PROCESS_INFORMATION pi{};ULONGLONG begin=GetTickCount64();if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,exe.parent_path().c_str(),&si,&pi))return 900;CloseHandle(pi.hThread);ProcessMetric m;m.pid=pi.dwProcessId;std::vector<double> cpuSamples;auto previous=Cpu(pi.hProcess);ULONGLONG tick=GetTickCount64();DWORD wait=WAIT_TIMEOUT;
 while((wait=WaitForSingleObject(pi.hProcess,20))==WAIT_TIMEOUT&&GetTickCount64()-begin<timeout){ULONGLONG now=GetTickCount64();auto used=Cpu(pi.hProcess);if(now>tick)cpuSamples.push_back((used-previous)/10000.0/(now-tick)*100.0);tick=now;previous=used;SampleProcess(pi.hProcess,m);}
 DWORD result=901;if(wait==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&result);else{TerminateProcess(pi.hProcess,902);WaitForSingleObject(pi.hProcess,1000);}m.wallMs=double(GetTickCount64()-begin);m.cpuMs=Cpu(pi.hProcess)/10000.0;m.exitCode=result;m.samples=cpuSamples.size();if(!cpuSamples.empty()){std::sort(cpuSamples.begin(),cpuSamples.end());m.cpuP95=cpuSamples[(cpuSamples.size()*95+99)/100-1];}metrics.push_back(m);CloseHandle(pi.hProcess);return result;}

std::wstring Args(const wchar_t*mode,const fs::path&base,const std::wstring&key,const std::wstring&extra=L""){return std::wstring(mode)+L" \""+base.wstring()+L"\" \""+key+L"\" "+extra;}
bool JoinFixtureHelper(const fs::path&base){
 std::vector<unsigned char> raw,path;if(!Read(base/L"helper-pid.txt",raw)||!Read(base/L"helper-path.txt",path))return false;
 std::string value(raw.begin(),raw.end()),expected(path.begin(),path.end());char*end=nullptr;unsigned long pid=strtoul(value.c_str(),&end,10);if(!pid||!end||*end)return false;
 HANDLE child=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!child)return GetLastError()==ERROR_INVALID_PARAMETER;
 // A terminated process object can remain queryable after its image is gone.
 if(WaitForSingleObject(child,0)==WAIT_OBJECT_0){CloseHandle(child);return true;}
 wchar_t module[32768]{};DWORD n=32768;bool queried=QueryFullProcessImageNameW(child,0,module,&n)!=FALSE;
 DWORD error=queried?0:GetLastError();
 // The helper can exit between the first wait and image query. Retain the
 // opened process handle and observe termination; never infer exit from a PID.
 bool exited=(!queried||Utf8(module)==expected)&&WaitForSingleObject(child,5000)==WAIT_OBJECT_0;
 if(!queried)printf("HELPER image query unavailable error=%lu; retained handle exit observed=%d\n",(unsigned long)error,exited?1:0);
 if(queried&&Utf8(module)!=expected)printf("HELPER identity mismatch; refusing unrelated process\n");
 CloseHandle(child);return exited;
}
}
int wmain(int argc,wchar_t**argv){
 SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);setvbuf(stdout,nullptr,_IONBF,0);
 if(argc>=5&&!wcscmp(argv[1],L"--remove-after")){
  if(argc!=11||wcscmp(argv[3],L"--ready")||wcscmp(argv[5],L"--install-root")||wcscmp(argv[7],L"--fixture"))return 2;
  fs::path base=argv[8];Context c=Isolated(base,argv[9]);if(!SamePath(c.root,argv[6]))return 2;trace=base/L"helper-trace.txt";crashAt=Utf8(argv[10]);
  if(crashAt=="before-ready")ExitProcess(74);std::wstring why;Record("helper-start");
  bool ready=WaitForRemovalParent(c,Module(),wcstoul(argv[2],nullptr,10),argv[4],why,1500);Record(ready?"parent-exited":"parent-not-exited");
  if(!ready){WriteText(base/L"helper-result.txt","parent-timeout");return 3;}
  if(crashAt=="after-ready")ExitProcess(75);c.checkpoint=CheckpointTest;auto r=Uninstall(c);Record(r.ok?"removal-complete":"removal-blocked");WriteText(base/L"helper-result.txt",r.ok?"PASS":"BLOCKED");return r.ok?0:1;
 }
 if(argc>=5&&!wcscmp(argv[1],L"--parent")){
  fs::path base=argv[2];Context c=Isolated(base,argv[3]);std::wstring mode=argv[4];trace=base/L"parent-trace.txt";RemovalHandoff handoff;std::wstring why;
  bool ok=LaunchRemovalHelper(c,Module(),handoff,why,L" --fixture \""+base.wstring()+L"\" \""+c.registryKey+L"\" \""+mode+L"\"");
  Record(ok?"helper-ready":"helper-rejected");if(ok){WriteText(base/L"helper-path.txt",Utf8(handoff.helper.wstring()));WriteText(base/L"helper-pid.txt",std::to_string(handoff.processId));if(mode==L"parent-timeout")Sleep(2200);}Record("parent-exit");return ok?0:4;
 }
 if(argc>=6&&!wcscmp(argv[1],L"--crash")){
  fs::path base=argv[2];Context c=Isolated(base,argv[3]);trace=base/L"transaction-trace.txt";crashAt=Utf8(argv[5]);c.checkpoint=CheckpointTest;
  auto r=std::wstring(argv[4])==L"uninstall"?Uninstall(c):(std::wstring(argv[4])==L"accept"?AcceptUpgrade(c):(std::wstring(argv[4])==L"rollback"?Rollback(c):Install(c,Payloads(0x42))));return r.ok?0:1;
 }
 if(argc==3&&!wcscmp(argv[1],L"--probe-lock")){Context c;c.root=argv[2];TransactionLock lock(c);return lock?0:1;}
 if(argc!=2)return 2;fs::path sandbox=argv[1];if(!SafeExistingPath(sandbox)||Exists(sandbox))return 2;MakeDirectory(sandbox);
 int count=0,failed=0;auto check=[&](bool pass,const std::string&label){++count;failed+=!pass;printf("%s %s\n",pass?"PASS":"FAIL",label.c_str());};
 unsigned serial=0;auto next=[&](const std::wstring&label){auto base=sandbox/(std::to_wstring(++serial)+L"-"+label);MakeDirectory(base);return Isolated(base,L"Software\\HoshizoraBeta3LifecycleTest-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(serial));};
 auto baseOf=[](const Context&c){return c.root.parent_path().parent_path();};
 for(auto operation:{L"fresh",L"upgrade",L"uninstall"}){
  std::vector<std::wstring>points={L"journal-snapshot-written",L"journal-ready",L"transaction-committed"};
  if(std::wstring(operation)==L"uninstall"){points.push_back(L"uninstall-registration");points.push_back(L"uninstall-file");}else{points.push_back(L"install-file");points.push_back(L"install-manifest");points.push_back(L"install-registration");}
  for(auto point:points){auto c=next(operation);auto base=baseOf(c);auto old=Payloads(0x41);bool prior=std::wstring(operation)!=L"fresh";if(prior&&!Install(c,old).ok)return 5;
   if(prior){HKEY k{};RegOpenKeyExW(HKEY_CURRENT_USER,c.registryKey.c_str(),0,KEY_SET_VALUE,&k);RegistryString(k,L"OwnerAnnotation",L"preserve this existing value");RegCloseKey(k);}
   WriteText(base/L"user-profile.bin","profile-preserved");auto profile=FileHash(base/L"user-profile.bin");
   auto code=Child(Module(),Args(L"--crash",base,c.registryKey,std::wstring(operation)+L" "+point));check(code==73,"actual process exits at "+Utf8(operation)+" / "+Utf8(point));
   auto recovered=RecoverTransaction(c);if(!recovered.ok)printf("RECOVERY DETAIL %s\n",Utf8(recovered.detail).c_str());check(recovered.ok,"separate process recovery "+Utf8(operation)+" / "+Utf8(point));
   bool committed=point==L"transaction-committed",shouldExist=committed?std::wstring(operation)!=L"uninstall":prior,present=false;
   bool state=RegisteredOwner(c,present)&&present==shouldExist;
   if(shouldExist)state=state&&FileHash(c.root/L"Hoshizora.exe")==Payloads(committed?0x42:0x41)[0].sha256;else state=state&&!Exists(c.root/L"Hoshizora.exe");
   check(state&&!Exists(JournalDir(c)),"runtime / registry consistent after interruption");
   if(prior&&shouldExist){WindowsSnapshot w;CaptureWindows(c,w);bool kept=false;for(auto&v:w.values)kept|=v.name==L"OwnerAnnotation";check(kept,"previous unowned registration value preserved by recovery");}check(FileHash(base/L"user-profile.bin")==profile,"unowned profile preserved after recovery");
   check(RecoverTransaction(c).ok,"recovery idempotent");if(shouldExist)check(Uninstall(c).ok,"recovered fixture clean uninstall");
  }
 }
 for(auto point:{L"rollback-file",L"rollback-manifest",L"rollback-registration",L"rollback-backup-removed",L"transaction-committed"}){
  auto c=next(L"rollback");auto base=baseOf(c);check(Install(c,Payloads(0x41)).ok,"cross-version rollback baseline installed");
  auto manifest=Manifest(Payloads(0x41));auto version=Utf8(Version);manifest.replace(manifest.find(version),version.size(),"0.2.0-beta.1");WriteText(c.root/MarkerName,manifest);Register(c,nullptr,L"0.2.0-beta.1");
  check(Install(c,Payloads(0x42)).ok,"cross-version rollback upgrade installed");
  check(Child(Module(),Args(L"--crash",base,c.registryKey,std::wstring(L"rollback ")+point))==73,"actual process exits at rollback / "+Utf8(point));
  auto recovered=RecoverTransaction(c);check(recovered.ok,"cross-version interrupted rollback recovers / "+Utf8(point));
  const bool committed=std::wstring(point)==L"transaction-committed";std::wstring actual;ManifestVersion(c.root,actual);
  check(FileHash(c.root/L"Hoshizora.exe")==Payloads(committed?0x41:0x42)[0].sha256&&actual==(committed?L"0.2.0-beta.1":Version),"rollback recovery preserves correct payload and original manifest version");
  check(recovered.ok&&Uninstall(c).ok,"cross-version rollback fixture clean uninstall");
 }
 {auto c=next(L"case-lock");auto variant=c.root.wstring();std::transform(variant.begin(),variant.end(),variant.begin(),[](wchar_t ch){return static_cast<wchar_t>(towupper(ch));});TransactionLock held(c);check(held&&Child(Module(),L"--probe-lock \""+variant+L"\"")==1,"case-variant path cannot acquire a second transaction lock");}
 for(auto mode:{L"success",L"unregistered",L"before-ready",L"after-ready",L"parent-timeout",L"locked",L"uninstall-registration",L"uninstall-file"}){
  auto c=next(mode);auto base=baseOf(c);auto payload=Payloads(0x41,true);check(Install(c,payload).ok,"prepare real installed parent binary "+Utf8(mode));WriteText(c.root/L"private-profile.bin","keep profile");auto preserved=FileHash(c.root/L"private-profile.bin");
  if(std::wstring(mode)==L"unregistered")check(Unregister(c),"remove only fixture registration before orphan uninstall");
  HANDLE held=INVALID_HANDLE_VALUE;if(std::wstring(mode)==L"locked")held=CreateFileW((c.root/L"Hoshizora.exe").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
  DWORD code=Child(c.root/L"Uninstall.exe",Args(L"--parent",base,c.registryKey,mode));if(held!=INVALID_HANDLE_VALUE){Sleep(300);CloseHandle(held);}
  ULONGLONG deadline=GetTickCount64()+2500;while(!Exists(base/L"helper-result.txt")&&GetTickCount64()<deadline&&std::wstring(mode)!=L"before-ready")Sleep(20);
  if(std::wstring(mode)!=L"before-ready")check(JoinFixtureHelper(base),"helper process exits before validation or retry "+Utf8(mode));
  check(code==(std::wstring(mode)==L"before-ready"?4u:0u),"parent / helper verified ready handshake "+Utf8(mode));
  bool present=false;bool successful=std::wstring(mode)==L"success"||std::wstring(mode)==L"unregistered";bool interrupted=std::wstring(mode).rfind(L"uninstall-",0)==0;
  if(interrupted){check(Exists(JournalDir(c))&&RecoverTransaction(c).ok,"helper crash recovery restores partial uninstall");}
  check(RegisteredOwner(c,present)&&present!=successful&&Exists(c.root/L"Hoshizora.exe")!=successful,"actual helper lifecycle leaves coherent files and registration "+Utf8(mode));
  check(FileHash(c.root/L"private-profile.bin")==preserved,"helper never deletes unowned profile");
  if(!successful){auto retry=Uninstall(c);if(!retry.ok)printf("RETRY DETAIL %s\n",Utf8(retry.detail).c_str());check(retry.ok,"retry removal after helper error");}
  std::vector<unsigned char>path;if(Read(base/L"helper-path.txt",path)){std::string raw(path.begin(),path.end());int n=MultiByteToWideChar(CP_UTF8,0,raw.data(),(int)raw.size(),nullptr,0);std::wstring wide(n,L'\0');MultiByteToWideChar(CP_UTF8,0,raw.data(),(int)raw.size(),wide.data(),n);RemoveOwnedFile(wide);}
 }
 auto accepted=next(L"accept");check(Install(accepted,Payloads(0x41)).ok&&Install(accepted,Payloads(0x42)).ok,"prepare upgrade backup acceptance fixture");
 check(Child(Module(),Args(L"--crash",baseOf(accepted),accepted.registryKey,L"accept accept-backup-removed"))==73,"actual process exits after accepted backup removal before commit");
 check(RecoverTransaction(accepted).ok&&FileHash(accepted.root/L"Hoshizora.exe")==Payloads(0x42)[0].sha256&&FileHash(accepted.root/L".rollback"/L"Hoshizora.exe")==Payloads(0x41)[0].sha256,"interrupted acceptance preserves current runtime and restores backup");
 check(AcceptUpgrade(accepted).ok&&!Exists(accepted.root/L".rollback")&&Uninstall(accepted).ok,"accepted backup cleanup can retry and complete");
 auto c=next(L"pins");check(Install(c,Payloads(0x41)).ok,"pin fixture installed");{DirectoryPins pins;check(pins.Pin(c.root,false),"pin complete directory ancestry");check(!MoveFileExW(c.root.parent_path().c_str(),(c.root.parent_path().wstring()+L"-moved").c_str(),0),"ancestor rename blocked during pinned transaction");}
 check(Uninstall(c).ok,"fixture removable after pins release");
 c=next(L"journal-corruption");auto base=baseOf(c);check(Install(c,Payloads(0x41)).ok,"journal corruption fixture installed");check(Child(Module(),Args(L"--crash",base,c.registryKey,L"upgrade journal-ready"))==73,"leave actual interrupted journal");std::vector<unsigned char>snapshot;Read(JournalDir(c)/L"snapshot.bin",snapshot);auto hash=FileHash(c.root/L"Hoshizora.exe");WriteText(JournalDir(c)/L"ready","wrong");check(!RecoverTransaction(c).ok&&FileHash(c.root/L"Hoshizora.exe")==hash,"corrupt journal blocks without replacing runtime");WriteText(JournalDir(c)/L"ready",Hash(snapshot));check(RecoverTransaction(c).ok&&Uninstall(c).ok,"valid journal can recover after inspection");
 std::string csv="index,pid,exit_code,wall_ms,cpu_ms,cpu_average_one_core_percent,cpu_p95_one_core_percent,samples,peak_sampled_private_bytes,peak_sampled_working_set,gdi,user,threads,handles\n";
 for(size_t i=0;i<metrics.size();++i){auto&m=metrics[i];char row[512]{};snprintf(row,sizeof(row),"%llu,%lu,%lu,%.3f,%.3f,%.5f,%.5f,%llu,%llu,%llu,%lu,%lu,%lu,%lu\n",(unsigned long long)i+1,(unsigned long)m.pid,(unsigned long)m.exitCode,m.wallMs,m.cpuMs,m.wallMs>0?m.cpuMs/m.wallMs*100:0,m.cpuP95,(unsigned long long)m.samples,(unsigned long long)m.privateBytes,(unsigned long long)m.workingSet,(unsigned long)m.gdi,(unsigned long)m.user,(unsigned long)m.threads,(unsigned long)m.handles);if(m.samples==0){snprintf(row,sizeof(row),"%llu,%lu,%lu,%.3f,%.3f,%.5f,NA,0,NA,NA,NA,NA,NA,NA\n",(unsigned long long)i+1,(unsigned long)m.pid,(unsigned long)m.exitCode,m.wallMs,m.cpuMs,m.wallMs>0?m.cpuMs/m.wallMs*100:0);}csv+=row;}WriteText(sandbox/L"process-resources.csv",csv);
 printf("Installer process lifecycle: %d checks, %d failures. Real child processes / files / isolated HKCU; no shipping GUI automation, SCM or hardware.\n",count,failed);CoUninitialize();return failed?1:0;
}
