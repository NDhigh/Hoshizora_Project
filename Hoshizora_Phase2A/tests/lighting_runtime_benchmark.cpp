#include "../src/lighting_runtime.h"
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <vector>

// Windows process resource observation around the production mock runtime.
// No service, driver, vendor library, USB/HID handle or physical output is used.
namespace {
using namespace hoshizora::runtime;
struct Counters {uint64_t wall=0,cpu100ns=0,workingSet=0,privateBytes=0;DWORD handles=0,gdi=0,user=0;bool valid=false;};
uint64_t Ticks(FILETIME f){ULARGE_INTEGER u;u.LowPart=f.dwLowDateTime;u.HighPart=f.dwHighDateTime;return u.QuadPart;}
Counters Read(){Counters c;c.wall=NowMs();FILETIME created{},exit{},kernel{},user{};PROCESS_MEMORY_COUNTERS_EX m{};m.cb=sizeof m;
 c.valid=GetProcessTimes(GetCurrentProcess(),&created,&exit,&kernel,&user)&&GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof m)&&GetProcessHandleCount(GetCurrentProcess(),&c.handles);
 c.cpu100ns=Ticks(kernel)+Ticks(user);c.workingSet=m.WorkingSetSize;c.privateBytes=m.PrivateUsage;c.gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);c.user=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);return c;}
unsigned Threads(){unsigned count=0;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snapshot==INVALID_HANDLE_VALUE)return 0;THREADENTRY32 item{};item.dwSize=sizeof item;if(Thread32First(snapshot,&item))do{if(item.th32OwnerProcessID==GetCurrentProcessId())++count;}while(Thread32Next(snapshot,&item));CloseHandle(snapshot);return count;}
void Pause(unsigned ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms));}
rgb::Profile Profile(int effect){rgb::Profile p;p.effect=effect;p.red=255;p.green=255;p.blue=255;p.brightness=100;p.speed=5;p.musicRainbow=0;return p;}
struct Result {std::string name;double durationMs=0,cpuOneCorePct=0,averageWsMiB=0,averagePrivateMiB=0,maxPrivateMiB=0,commandsPerSecond=0;uint64_t commands=0,frames=0,suppressed=0;std::array<uint64_t,5> perDevice{};unsigned beginThreads=0,endThreads=0;DWORD beginHandles=0,endHandles=0,gdi=0,user=0;size_t peakTrace=0,peakBacklog=0;bool countersValid=true,workerAtEnd=false;};
Result Measure(const char* name,LightingRuntime& runtime,unsigned seconds,std::ofstream& samples){
 Result result;result.name=name;result.beginThreads=Threads();auto base=Read(),previous=base;result.beginHandles=base.handles;auto start=runtime.Inspect();unsigned n=0;
 const auto end=base.wall+seconds*1000;while(NowMs()<end){Pause(500);auto counter=Read();auto snap=runtime.Inspect();++n;
  result.countersValid&=counter.valid&&counter.wall>previous.wall&&counter.cpu100ns>=previous.cpu100ns;
  double cpu=counter.wall>previous.wall?(counter.cpu100ns-previous.cpu100ns)/10000.0/(counter.wall-previous.wall)*100:0;
  result.averageWsMiB+=counter.workingSet/1048576.0;result.averagePrivateMiB+=counter.privateBytes/1048576.0;result.maxPrivateMiB=std::max(result.maxPrivateMiB,counter.privateBytes/1048576.0);result.peakTrace=std::max(result.peakTrace,snap.traceCount);result.peakBacklog=std::max(result.peakBacklog,snap.queueBacklog);
  samples<<"{\"scenario\":\""<<name<<"\",\"elapsedMs\":"<<counter.wall-base.wall<<",\"cpuOneCorePercent\":"<<cpu<<",\"workingSetBytes\":"<<counter.workingSet<<",\"privateBytes\":"<<counter.privateBytes<<",\"handles\":"<<counter.handles<<",\"gdi\":"<<counter.gdi<<",\"user\":"<<counter.user<<",\"commands\":"<<snap.acceptedCommands-start.acceptedCommands<<",\"frames\":"<<snap.renderedFrames-start.renderedFrames<<",\"suppressed\":"<<snap.suppressedCommands-start.suppressedCommands<<",\"traceCount\":"<<snap.traceCount<<",\"queueBacklog\":"<<snap.queueBacklog<<",\"workerActive\":"<<(snap.workerActive?"true":"false")<<",\"counterValid\":"<<(counter.valid?"true":"false")<<"}\n";samples.flush();previous=counter;
 }
 auto finish=Read();auto snap=runtime.Inspect();result.endThreads=Threads();result.endHandles=finish.handles;result.gdi=finish.gdi;result.user=finish.user;result.durationMs=finish.wall-base.wall;result.cpuOneCorePct=result.durationMs?(finish.cpu100ns-base.cpu100ns)/10000.0/result.durationMs*100:0;result.averageWsMiB/=n;result.averagePrivateMiB/=n;result.commands=snap.acceptedCommands-start.acceptedCommands;result.commandsPerSecond=result.commands/(result.durationMs/1000.0);result.frames=snap.renderedFrames-start.renderedFrames;result.suppressed=snap.suppressedCommands-start.suppressedCommands;result.workerAtEnd=snap.workerActive;
 for(size_t i=0;i<5;i++)result.perDevice[i]=snap.devices[i].commands-start.devices[i].commands;
 std::cout<<name<<": "<<result.durationMs<<" ms; one-core CPU "<<result.cpuOneCorePct<<"%; commands "<<result.commands<<"\n";return result;
}
void WriteResult(std::ofstream& out,const Result&r){out<<"{\"scenario\":\""<<r.name<<"\",\"durationMs\":"<<r.durationMs<<",\"cpuOneCorePercent\":"<<r.cpuOneCorePct<<",\"averageWorkingSetMiB\":"<<r.averageWsMiB<<",\"averagePrivateMiB\":"<<r.averagePrivateMiB<<",\"maxPrivateMiB\":"<<r.maxPrivateMiB<<",\"frames\":"<<r.frames<<",\"acceptedCommands\":"<<r.commands<<",\"suppressedCommands\":"<<r.suppressed<<",\"acceptedCommandsPerSecond\":"<<r.commandsPerSecond<<",\"perDeviceCommands\":[";for(size_t i=0;i<5;i++){if(i)out<<',';out<<r.perDevice[i];}out<<"],\"threadsBefore\":"<<r.beginThreads<<",\"threadsAfter\":"<<r.endThreads<<",\"handlesBefore\":"<<r.beginHandles<<",\"handlesAfter\":"<<r.endHandles<<",\"gdiAfter\":"<<r.gdi<<",\"userAfter\":"<<r.user<<",\"peakTraceCount\":"<<r.peakTrace<<",\"peakQueueBacklog\":"<<r.peakBacklog<<",\"workerAtEnd\":"<<(r.workerAtEnd?"true":"false")<<",\"countersValid\":"<<(r.countersValid?"true":"false")<<"}";}
}
int wmain(int argc,wchar_t**argv){
 if(argc!=3)return 2;unsigned seconds=static_cast<unsigned>(_wtoi(argv[2]));if(seconds<2||seconds>3600)return 2;
 std::filesystem::path root(argv[1]);std::filesystem::create_directories(root);std::ofstream samples(root/L"samples.jsonl"),summary(root/L"summary.json");if(!samples||!summary)return 3;samples<<std::fixed<<std::setprecision(6);summary<<std::fixed<<std::setprecision(6);
 LightingRuntime runtime;std::vector<Result> results;int checks=0,failures=0;std::ofstream checkLog(root/L"checks.jsonl");
 auto check=[&](bool pass,const char*name){++checks;if(!pass)++failures;checkLog<<"{\"result\":\""<<(pass?"PASS":"FAIL")<<"\",\"check\":\""<<name<<"\"}\n";};
 results.push_back(Measure("idle_no_request",runtime,seconds,samples));check(!results.back().workerAtEnd&&!results.back().commands&&!results.back().frames,"idle starts no worker or rendering");
 runtime.Start(Profile(1),7,true);results.push_back(Measure("static_three_sinks",runtime,seconds,samples));check(!results.back().workerAtEnd&&!results.back().commands,"Static emits initial command then no idle resubmission");runtime.Stop();
 runtime.Start(Profile(4),1,true);results.push_back(Measure("rainbow_one_rgb",runtime,seconds,samples));check(results.back().commands&&results.back().commandsPerSecond<=30.1,"one RGB sink stays under30Hz average");runtime.Stop();
 runtime.Start(Profile(2),31,true);results.push_back(Measure("breath_three_sinks_two_blocked",runtime,seconds,samples));auto multi=results.back();check(multi.perDevice[0]&&multi.perDevice[1]&&multi.perDevice[2]&&!multi.perDevice[3]&&!multi.perDevice[4],"multi-target Breath writes only compatible available devices");check(multi.perDevice[1]/(multi.durationMs/1000.0)<=10.1,"brightness-only writes under10Hz average");runtime.Stop();
 // End-to-end lifecycle checks use returned counters and synchronous barriers.
 auto lifecycleBefore=Read();unsigned threadsBefore=Threads();double maxStopMs=0;auto sequence=NowMs();
 for(unsigned i=0;i<20;i++){runtime.Start(Profile(hoshizora::Effects[i%16].legacyV7),7,true);Pause(60);auto began=NowMs();runtime.Stop();maxStopMs=std::max(maxStopMs,static_cast<double>(NowMs()-began));auto stopped=runtime.Inspect();Pause(10);check(!stopped.workerActive&&runtime.Inspect().acceptedCommands==stopped.acceptedCommands,"effect switch and Stop leaves no pending writes");}
 auto lifecycleAfter=Read();unsigned threadsAfter=Threads();check(threadsBefore==threadsAfter&&lifecycleAfter.handles==lifecycleBefore.handles,"20StartStop cycles retain thread and handle baseline");
 runtime.SetConflict(4,false);runtime.Start(Profile(4),16,true);Pause(120);runtime.SetConnected(4,false);auto disconnected=runtime.Inspect().devices[4].commands;Pause(140);check(disconnected==runtime.Inspect().devices[4].commands,"disconnect is a synchronous output barrier");runtime.SetConnected(4,true);Pause(140);check(disconnected==runtime.Inspect().devices[4].commands,"reconnect without Start emits no new output");auto recover=NowMs();runtime.Start(Profile(4),16,true);while(runtime.Inspect().devices[4].commands==disconnected&&NowMs()-recover<1000)Pause(5);double reconnectMs=NowMs()-recover;check(runtime.Inspect().devices[4].commands>disconnected,"explicit restart recovers output after reconnect");runtime.Stop();
 auto beforeIdle=runtime.Inspect().acceptedCommands;results.push_back(Measure("idle_after_stop",runtime,seconds,samples));check(!results.back().workerAtEnd&&runtime.Inspect().acceptedCommands==beforeIdle,"post-Stop long idle contains no writes");
 for(const auto&r:results){check(r.countersValid,"Windows process counters valid");check(r.peakTrace<=192&&!r.peakBacklog,"trace bounded192 and no queued output");}
 summary<<"{\"schema\":1,\"scope\":\"Windows host process benchmark of production in-memory mock lighting runtime; no GUI or physical hardware\",\"samplingIntervalMs\":500,\"secondsRequestedPerScenario\":"<<seconds<<",\"measurementOverhead\":\"Counter queries and Inspect snapshot copying are included in CPU and memory totals. No production service or GUI measured here.\",\"queueMeaning\":\"Runtime has no asynchronous output queue; latest frame is directly submitted, queueBacklog remains structural zero. Suppression combines rate limiting and duplicate payload suppression; not separately instrumented.\",\"scenarios\":[";for(size_t i=0;i<results.size();i++){if(i)summary<<',';WriteResult(summary,results[i]);}summary<<"],\"lifecycle\":{\"cycles\":20,\"elapsedMs\":"<<NowMs()-sequence<<",\"maxStopJoinMs\":"<<maxStopMs<<",\"reconnectExplicitStartMs\":"<<reconnectMs<<",\"threadsBefore\":"<<threadsBefore<<",\"threadsAfter\":"<<threadsAfter<<",\"handlesBefore\":"<<lifecycleBefore.handles<<",\"handlesAfter\":"<<lifecycleAfter.handles<<"},\"checks\":"<<checks<<",\"failures\":"<<failures<<"}\n";
 std::cout<<checks<<" benchmark checks, "<<failures<<" failures\n";return failures?1:0;
}
