// Exact shipping worker, --pilot-preview only. No device enumeration or backend
// initialization. Synthetic identity is used only by the preview protocol branch.
#include "../src/pilot_channel.h"
#include <psapi.h>
#include <algorithm>
#include <cstdio>
#include <stdexcept>

using namespace hoshizora::pilot;
struct Resource {uint64_t cpu=0;SIZE_T privateBytes=0,workingSet=0;DWORD handles=0,threads=0;};
double Clock(){LARGE_INTEGER q{},f{};if(!QueryPerformanceCounter(&q)||!QueryPerformanceFrequency(&f))throw std::runtime_error("clock unavailable");return q.QuadPart*1000.0/f.QuadPart;}
uint64_t Ticks(FILETIME f){ULARGE_INTEGER u{};u.LowPart=f.dwLowDateTime;u.HighPart=f.dwHighDateTime;return u.QuadPart;}
Resource Sample(HANDLE process,DWORD pid){
 Resource r;FILETIME c{},e{},k{},u{};PROCESS_MEMORY_COUNTERS_EX m{};m.cb=sizeof m;
 if(!GetProcessTimes(process,&c,&e,&k,&u)||!GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof m)||!GetProcessHandleCount(process,&r.handles))throw std::runtime_error("process counters unavailable");
 r.cpu=Ticks(k)+Ticks(u);r.privateBytes=m.PrivateUsage;r.workingSet=m.WorkingSetSize;
 HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snap==INVALID_HANDLE_VALUE)throw std::runtime_error("thread snapshot unavailable");THREADENTRY32 entry{};entry.dwSize=sizeof entry;
 if(!Thread32First(snap,&entry)){CloseHandle(snap);throw std::runtime_error("thread enumeration failed");}
 do{if(entry.th32OwnerProcessID==pid)++r.threads;}while(Thread32Next(snap,&entry));CloseHandle(snap);if(!r.threads)throw std::runtime_error("no threads found");return r;
}
void Print(FILE*f,const Resource&r){fprintf(f,"{\"cpu100ns\":%llu,\"privateBytes\":%llu,\"workingSetBytes\":%llu,\"handles\":%lu,\"threads\":%lu}",(unsigned long long)r.cpu,(unsigned long long)r.privateBytes,(unsigned long long)r.workingSet,(unsigned long)r.handles,(unsigned long)r.threads);}
std::vector<DWORD> Children(){
 std::vector<DWORD> result;HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snap==INVALID_HANDLE_VALUE)throw std::runtime_error("process enumeration failed");PROCESSENTRY32W e{};e.dwSize=sizeof e;
 if(!Process32FirstW(snap,&e)){CloseHandle(snap);throw std::runtime_error("process enumeration failed");}
 do{if(e.th32ParentProcessID==GetCurrentProcessId()&&!_wcsicmp(e.szExeFile,L"HoshizoraService.exe"))result.push_back(e.th32ProcessID);}while(Process32NextW(snap,&e));CloseHandle(snap);return result;
}
HANDLE OpenChild(DWORD&pid){auto ids=Children();if(ids.size()!=1)throw std::runtime_error("expected one owned child");pid=ids[0];HANDLE child=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,pid);if(!child)throw std::runtime_error("child query handle failed");wchar_t name[32768]{};DWORD size=32768;if(!QueryFullProcessImageNameW(child,0,name,&size)||_wcsicmp(name,(rgb::ExeDir()+L"\\HoshizoraService.exe").c_str())){CloseHandle(child);throw std::runtime_error("child path mismatch");}return child;}
bool Preview(Client&client,unsigned sequence){
 Request q;q.correlation=sequence;q.operation=Operation::Preview;q.output.kind=hoshizora::OutputKind::RgbFrame;q.output.count=3;q.output.bytes[0]=51;
 Identity synthetic;synthetic.vid=sequence%2?0x26ce:0x1a86;synthetic.pid=sequence%2?0x01a2:0xfe05;synthetic.usagePage=sequence%2?1:0xff00;synthetic.path=L"fixture:no-device";synthetic.instance=L"fixture";synthetic.parent=L"fixture";SetIdentity(q,synthetic);
 if(sequence%2==0){strcpy_s(q.adapter,"hoshizora.coolmoon.static");q.zone=0;}
 Reply r;return client.Exchange(q,r)&&r.ok&&r.evidence==Evidence::Generated&&!r.submitted&&!r.transportAccepted&&!r.owns;
}
int Run(int argc,wchar_t**argv){
 if(argc!=3)return 2;const int seconds=_wtoi(argv[2]);if(seconds<5||seconds>20)return 2;FILE*f=_wfopen(argv[1],L"wb");if(!f)return 3;
 unsigned failures=0;auto check=[&](bool ok){if(!ok)++failures;return ok;};
 Client client;std::wstring why;if(!client.Open(true,why)){fclose(f);return 4;}DWORD childPid=0;HANDLE child=OpenChild(childPid);Sleep(100);
 auto before=Sample(child,childPid);auto previous=before;double start=Clock(),last=start;std::vector<double> cpuSamples;
 fprintf(f,"{\"schema\":1,\"scope\":\"Shipping --pilot-preview worker; synthetic identity; no hardware discovery, adapter init, HID writes, service registration or live pipe\",\"idle\":{\"before\":");Print(f,before);fputs(",\"samples\":[",f);
 for(int i=0;i<seconds*2;i++){Sleep(500);auto now=Sample(child,childPid);double elapsed=Clock();double used=(now.cpu-previous.cpu)/10000.0;double cpu=used/(elapsed-last)*100;cpuSamples.push_back(cpu);fprintf(f,"%s{\"elapsedMs\":%.3f,\"cpuOneCorePercent\":%.6f,\"resources\":",i?",":"",elapsed-start,cpu);Print(f,now);fputc('}',f);previous=now;last=elapsed;}
 auto after=Sample(child,childPid);std::sort(cpuSamples.begin(),cpuSamples.end());fprintf(f,"],\"durationMs\":%.3f,\"cpuAverageOneCorePercent\":%.6f,\"cpuP95OneCorePercent\":%.6f,\"after\":",last-start,(after.cpu-before.cpu)/10000.0/(last-start)*100,cpuSamples[(cpuSamples.size()*95+99)/100-1]);Print(f,after);
 double previewAt=Clock();bool previewOk=Preview(client,1);double previewMs=Clock()-previewAt;client.Close();bool exited=WaitForSingleObject(child,3000)==WAIT_OBJECT_0;DWORD code=99;if(exited)GetExitCodeProcess(child,&code);CloseHandle(child);check(previewOk&&exited&&code==0);
 fprintf(f,"},\"idleSessionClose\":{\"previewGeneratedOnly\":%s,\"previewIpcMs\":%.3f,\"workerExited\":%s,\"exitCode\":%lu},\"cycles\":[",previewOk?"true":"false",previewMs,exited?"true":"false",(unsigned long)code);
 auto baseline=Sample(GetCurrentProcess(),GetCurrentProcessId());double maxCycleMs=0;
 for(unsigned i=0;i<20;i++){
  const double began=Clock();bool opened=client.Open(true,why);bool result=false,ended=false;DWORD exitCode=99;HANDLE process=nullptr;DWORD pid=0;
  if(opened){process=OpenChild(pid);result=Preview(client,i+2);client.Close();ended=WaitForSingleObject(process,3000)==WAIT_OBJECT_0;if(ended)GetExitCodeProcess(process,&exitCode);CloseHandle(process);}
  const double duration=Clock()-began;maxCycleMs=std::max(maxCycleMs,duration);const bool noChild=Children().empty();check(opened&&result&&ended&&exitCode==0&&noChild);
  fprintf(f,"%s{\"index\":%u,\"durationMs\":%.3f,\"previewGeneratedOnly\":%s,\"workerExited\":%s,\"exitCode\":%lu,\"noChildRemaining\":%s}",i?",":"",i,duration,result?"true":"false",ended?"true":"false",(unsigned long)exitCode,noChild?"true":"false");fflush(f);
 }
 auto recovered=Sample(GetCurrentProcess(),GetCurrentProcessId());check(recovered.handles==baseline.handles&&recovered.threads==baseline.threads);
 fprintf(f,"],\"recovery\":{\"parentBefore\":");Print(f,baseline);fputs(",\"parentAfter\":",f);Print(f,recovered);fprintf(f,",\"maxCycleMs\":%.3f},\"failures\":%u,\"limitations\":[\"Idle worker waits for a preview request with no adapter initialized; this is not hardware-initialized idle.\",\"Twenty preview worker process cycles are not production service restart or hardware recovery.\",\"Main host background load uncontrolled; 500ms CPU accounting can report zero below resolution.\",\"No optical, physical command rate, restoration, vendor SDK overhead or USB timing is measured.\"]}\n",maxCycleMs,failures);fclose(f);printf("Worker benchmark: %u failures; 20 preview-only process cycles.\n",failures);return failures?1:0;
}
int wmain(int argc,wchar_t**argv){try{return Run(argc,argv);}catch(const std::exception&e){fprintf(stderr,"Worker benchmark error: %s. Retain incomplete evidence; no PASS inferred.\n",e.what());return 10;}}
