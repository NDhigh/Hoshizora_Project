#pragma once
#include "pilot_identity.h"
#include "hoshizora_registry.h"
#include "pilot_metrics.h"
#include "lianli_strimer_protocol.h"
#include <shellapi.h>
#include <sddl.h>
#include <atomic>
#include <mutex>

namespace hoshizora::pilot {
enum class Operation:uint32_t { Preview=1,Probe=2,StaticTrial=3,Stop=4,SubmitStatic=5,OpenSession=6,Frame=7,Inspect=8,Release=9,Resume=10 };
enum class Evidence:uint32_t { Refused,Generated,ConfigurationRead,TransportAccepted,RestoreTransportAccepted,Unknown };
// Private GUI/worker ABI; both shipped executables must be rebuilt together.
constexpr uint32_t ChannelVersion=12;
constexpr char StrimerAdapterId[]="hoshizora.lianli.strimer.static";
// Private, bounded HID evidence only. TX bytes describe the submitted buffer;
// RX bytes describe only a confirmed completed span, never an inferred ACK.
struct HidTransferRecord {
 uint64_t startedMs=0,completedMs=0;
 uint32_t requestedBytes=65,transferredBytes=0,payloadBytes=0,win32Error=0,resultError=0;
 bool write=false,apiInvoked=false,transferredKnown=false,success=false,timedOut=false;
 uint8_t bytes[65]{};
};
enum class RuntimeEventKind:uint32_t {RequestReceived=1,SessionAccepted,AdapterDispatchStarted,LightingCommandSubmitted,TransportCompleted,OffDispatchStarted,OffCommandSubmitted,OffTransportCompleted,ReleaseRequested,ResourcesReleased,ReleaseAcknowledged,WorkerExited};
struct RuntimeEvent {uint64_t timestampMs=0,correlation=0;RuntimeEventKind kind=RuntimeEventKind::RequestReceived;uint32_t targetKind=0,zone=0;int32_t result=-1;};
inline const char* RuntimeEventName(RuntimeEventKind e){switch(e){
 case RuntimeEventKind::RequestReceived:return "REQUEST_RECEIVED";case RuntimeEventKind::SessionAccepted:return "SESSION_ACCEPTED";
 case RuntimeEventKind::AdapterDispatchStarted:return "ADAPTER_DISPATCH_STARTED";case RuntimeEventKind::LightingCommandSubmitted:return "LIGHTING_COMMAND_SUBMITTED";
 case RuntimeEventKind::TransportCompleted:return "TRANSPORT_COMPLETED";case RuntimeEventKind::OffDispatchStarted:return "OFF_DISPATCH_STARTED";
 case RuntimeEventKind::OffCommandSubmitted:return "OFF_COMMAND_SUBMITTED";case RuntimeEventKind::OffTransportCompleted:return "OFF_TRANSPORT_COMPLETED";
 case RuntimeEventKind::ReleaseRequested:return "RELEASE_REQUESTED";case RuntimeEventKind::ResourcesReleased:return "RESOURCES_RELEASED";
 case RuntimeEventKind::ReleaseAcknowledged:return "RELEASE_ACKNOWLEDGED";case RuntimeEventKind::WorkerExited:return "WORKER_EXITED";}return "UNKNOWN";
}
struct Request {
 uint32_t magic=0x364C4950,version=ChannelVersion;Operation operation=Operation::Preview;uint64_t correlation=0,deadline=0;
 wchar_t path[512]{},instance[256]{},parent[256]{};uint32_t usagePage=0,usage=0,inputBytes=65,outputBytes=65,featureBytes=0,zone=6,holdMs=15000,vid=0x26ce,pid=0x01a2;
 char adapter[64]="hoshizora.asrock.static";LightingOutput output{};uint32_t restoreOff=1;
 uint64_t session=0,epoch=0;uint32_t vendorMask=0,targetKind=0,targetIndex=0;
 char controllerId[128]{};wchar_t vendorRoot[512]{};uint32_t fixtureFault=0;
 uint32_t allowWrite=0;
 uint32_t captureMetrics=0;
 // Explicit ASRock Start scope only; Bind/Inspect/other adapters never add I/O.
 uint32_t readControllerState=0;
};
struct ControllerStateRead {
 uint64_t correlation=0,transportCompletedMs=0,startedMs=0,completedMs=0;
 uint32_t firstHidTransfer=0,hidTransferCount=0;
 bool afterOff=false,attempted=false,succeeded=false;
 wchar_t detail[256]{};
};
struct Reply {
 bool hidDiagnosticsAvailable=false;uint32_t hidTransferCount=0,hidTransfersDropped=0;HidTransferRecord hidTransfers[16]{};
 bool controllerStateReadRequested=false;uint32_t controllerStateReadCount=0;ControllerStateRead controllerStateReads[2]{};
 uint32_t eventCount=0,eventDropped=0;RuntimeEvent events[64]{};
 uint32_t magic=0x36525050,version=ChannelVersion;uint64_t correlation=0;Evidence evidence=Evidence::Refused;
 uint32_t available=0,counts[12]{};bool ok=false,owns=false,submitted=false,transportAccepted=false,restoreAttempted=false;
 wchar_t detail[512]{};
 char firmware[32]{};
 // Configuration, not a connected-device count or an optical topology map.
 // This is private acceptance telemetry; generic LightingAdapter stays vendor-independent.
 bool controllerMetadataRead=false;char controllerProduct[64]{};
 uint32_t portRows=0,portsWithConfiguredLEDs=0;
 uint32_t portLEDs[10]{},portOrder[10]{},portDirection[10]{},portMultiplier[10]{},portType[10]{};
 uint32_t processId=0,sampleCount=0;bool samplerReady=false;ProcessSample samples[80]{};
 uint64_t session=0,epoch=0;uint32_t controllerCount=0;rgb::Device controllers[32]{};
 uint32_t logicalCommands=0;bool released=false,mock=false;
 uint32_t comResult=0;bool elevated=false;
 int32_t sdkRawCount[2]{-1,-1};uint32_t sdkAcceptedCount[2]{},sdkZeroChannelCount[2]{};uint64_t sdkInitMs[2]{};
 bool leaseExpired=false,releaseAcknowledged=false,workerExited=false,forcedCleanup=false;
 uint64_t requestAcceptedMs=0,adapterDispatchMs=0,transportCompletedMs=0,releaseRequestedMs=0,releaseCompletedMs=0,workerExitedMs=0;
};
// Keep a bounded history. Dropped records are explicit and prevent a false claim
// of a complete trace; Inspect/metrics polling does not generate event records.
inline void AppendRuntimeEvent(Reply&r,RuntimeEventKind kind,uint64_t correlation,uint32_t targetKind=0,uint32_t zone=0,int32_t result=-1,uint64_t now=GetTickCount64()){
 if(r.eventCount==64){for(unsigned i=1;i<64;i++)r.events[i-1]=r.events[i];--r.eventCount;++r.eventDropped;}
 r.events[r.eventCount++]={now,correlation,kind,targetKind,zone,result};
}
inline void CopyQueriedHubMetadata(Reply&r,const rgb::MoonStatus&s){
 r.controllerMetadataRead=true;strncpy_s(r.controllerProduct,s.product,_TRUNCATE);strncpy_s(r.firmware,s.firmware,_TRUNCATE);
 r.portRows=10;r.portsWithConfiguredLEDs=s.portCount;
 for(unsigned i=0;i<10;i++){r.portLEDs[i]=s.leds[i];r.portOrder[i]=s.order[i];r.portDirection[i]=s.direction[i];r.portMultiplier[i]=s.multiplier[i];r.portType[i]=s.type[i];}
 // Serial, RF pairing, owner paths and PWM fields are intentionally not copied.
}
inline bool ValidReply(const Reply&r){if(r.magic!=0x36525050||r.version!=ChannelVersion||r.detail[511]||r.firmware[31]||r.controllerProduct[63]||r.portRows>10||r.portsWithConfiguredLEDs>10||r.sampleCount>80||r.controllerCount>32||r.eventCount>64||r.hidTransferCount>16||r.controllerStateReadCount>2)return false;
 for(unsigned i=0;i<r.controllerCount;i++)if(r.controllers[i].id[127]||r.controllers[i].name[127])return false;
 if(!r.hidDiagnosticsAvailable&&(r.hidTransferCount||r.hidTransfersDropped))return false;
 for(unsigned i=0;i<r.hidTransferCount;i++){const auto&d=r.hidTransfers[i];if(d.requestedBytes!=65||d.transferredBytes>65||d.payloadBytes>65||d.completedMs<d.startedMs)return false;
  if(d.payloadBytes!=(d.write?(d.apiInvoked?65u:0u):(d.transferredKnown?d.transferredBytes:0u)))return false;
  for(unsigned n=d.payloadBytes;n<65;n++)if(d.bytes[n])return false;
 }
 if(!r.controllerStateReadRequested&&r.controllerStateReadCount)return false;
 for(unsigned i=0;i<r.controllerStateReadCount;i++){const auto&s=r.controllerStateReads[i];
  if(!s.correlation||!s.attempted||s.detail[255]||s.startedMs<s.transportCompletedMs||s.completedMs<s.startedMs||s.firstHidTransfer>r.hidTransferCount||s.hidTransferCount>r.hidTransferCount-s.firstHidTransfer||s.hidTransferCount>2||s.afterOff!=(i==1))return false;
 }return true;}
inline Identity RequestIdentity(const Request&q){Identity x;x.path=q.path;x.instance=q.instance;x.parent=q.parent;x.vid=q.vid;x.pid=q.pid;x.inputBytes=q.inputBytes;x.outputBytes=q.outputBytes;x.featureBytes=q.featureBytes;x.usagePage=q.usagePage;x.usage=q.usage;x.descriptorVerified=!x.path.empty()&&!x.instance.empty()&&!x.parent.empty();return x;}
inline void SetIdentity(Request&q,const Identity&x){wcsncpy_s(q.path,x.path.c_str(),_TRUNCATE);wcsncpy_s(q.instance,x.instance.c_str(),_TRUNCATE);wcsncpy_s(q.parent,x.parent.c_str(),_TRUNCATE);q.usagePage=x.usagePage;q.usage=x.usage;q.inputBytes=x.inputBytes;q.outputBytes=x.outputBytes;q.featureBytes=x.featureBytes;q.vid=x.vid;q.pid=x.pid;}
inline std::string Narrow(const std::wstring&w){int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr);std::string s(n,' ');WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),s.data(),n,nullptr,nullptr);return s;}
inline bool ControllerStateReadScope(const Request&q){return q.readControllerState==1&&q.allowWrite==1&&!q.vendorMask&&!q.targetKind&&q.zone==6&&q.vid==0x26ce&&q.pid==0x01a2&&!strcmp(q.adapter,"hoshizora.asrock.static");}
inline bool RegionAvailable(const char*adapter,uint32_t available,unsigned zone){
 if(zone==strimer::Channel1GroupRegion)return adapter&&!strcmp(adapter,StrimerAdapterId)&&strimer::RegionAvailable(available,zone);
 return zone<strimer::PortCount&&(available&(1u<<zone))!=0;
}
inline bool Valid(const Request&q){
 if(q.adapter[63]!=0)return false;
 const bool zoneValid=q.zone<strimer::PortCount||(q.zone==strimer::Channel1GroupRegion&&!strcmp(q.adapter,StrimerAdapterId));
 return q.magic==0x364C4950&&q.version==ChannelVersion&&q.path[511]==0&&q.instance[255]==0&&q.parent[255]==0&&q.vendorRoot[511]==0&&q.controllerId[127]==0&&q.vendorMask<=3&&q.targetKind<=2&&q.targetIndex<32&&zoneValid&&q.holdMs==15000&&q.output.count<=300&&q.vid<=65535&&q.pid<=65535&&q.inputBytes<=255&&q.outputBytes<=255&&q.featureBytes<=255&&q.readControllerState<=1&&(!q.readControllerState||ControllerStateReadScope(q));
}
// At most one read after the first accepted command and one after its first
// accepted black/OFF. Replays, Inspect, Bind and mock paths cannot add queries.
inline bool ShouldReadControllerState(const Request&open,const Reply&r,bool black,bool mock){
 if(mock||!ControllerStateReadScope(open)||!r.ok||!r.submitted||!r.transportAccepted)return false;
 return (r.logicalCommands==1&&r.controllerStateReadCount==0)||
  (r.logicalCommands>1&&black&&r.controllerStateReadCount==1&&!r.controllerStateReads[0].afterOff);
}
inline bool Transfer(HANDLE pipe,bool writing,void*data,DWORD size,DWORD timeout,HANDLE parent=nullptr){
 HANDLE event=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!event)return false;OVERLAPPED ov{};ov.hEvent=event;DWORD count=0;
 BOOL ok=writing?WriteFile(pipe,data,size,&count,&ov):ReadFile(pipe,data,size,&count,&ov);
 if(!ok&&GetLastError()==ERROR_IO_PENDING){HANDLE wait[]{event,parent};DWORD result=WaitForMultipleObjects(parent?2:1,wait,FALSE,timeout);
  if(result==WAIT_OBJECT_0)ok=GetOverlappedResult(pipe,&ov,&count,FALSE);
  else {CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&count,TRUE);ok=FALSE;}}
 CloseHandle(event);return ok&&count==size;
}
inline bool ParentMatches(HANDLE server,DWORD parentPid,HANDLE&parent,bool previewOnly){
 ULONG client=0;DWORD flags=0;if(!GetNamedPipeInfo(server,&flags,nullptr,nullptr,nullptr)||!(flags&PIPE_SERVER_END)||!GetNamedPipeClientProcessId(server,&client)||client!=parentPid)return false;
 parent=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,parentPid);if(!parent)return false;
 wchar_t name[32768]{};DWORD n=32768;bool ok=WaitForSingleObject(parent,0)==WAIT_TIMEOUT&&QueryFullProcessImageNameW(parent,0,name,&n);
 if(ok&&!previewOnly)ok=!_wcsicmp(name,(rgb::ExeDir()+L"\\Hoshizora.exe").c_str());
 if(!ok){CloseHandle(parent);parent=nullptr;}return ok;
}
// This is a child mode of the existing executable, not a Windows service.
// Only a pipe inherited from the GUI can reach live acceptance operations.
class Client {
 HANDLE pipe_=INVALID_HANDLE_VALUE,process_=nullptr,job_=nullptr;std::recursive_mutex writeMutex_;std::mutex cancelMutex_;uint64_t expectedCorrelation_=0;bool persistent_=false;
  uint64_t session_=0,epoch_=0,lastCorrelation_=0;DWORD workerPid_=0;bool bound_=false,terminalAvailable_=false,releaseAcknowledged_=false;
  Reply terminalReply_{};
 bool Send(Request&q){std::lock_guard<std::recursive_mutex> lock(writeMutex_);return pipe_!=INVALID_HANDLE_VALUE&&Transfer(pipe_,true,&q,sizeof q,1000);}
public:
 ~Client(){Close();}Client()=default;Client(const Client&)=delete;Client&operator=(const Client&)=delete;
 void Stop(){Request q;q.operation=Operation::Stop;Send(q);}
 void Abort(){std::lock_guard<std::mutex> lock(cancelMutex_);if(pipe_!=INVALID_HANDLE_VALUE)CancelIoEx(pipe_,nullptr);if(job_)TerminateJobObject(job_,ERROR_TIMEOUT);}
  // Shared vendor targets use one Client. The first close owns the Release
  // exchange; subsequent closes return its cached terminal evidence.
  bool TerminalReply(Reply&reply){std::lock_guard<std::recursive_mutex> serial(writeMutex_);if(!terminalAvailable_)return false;reply=terminalReply_;return true;}
  bool Close(Reply*releaseReply=nullptr){std::lock_guard<std::recursive_mutex> serial(writeMutex_);
   if(persistent_&&bound_&&pipe_!=INVALID_HANDLE_VALUE){
    Request q;q.operation=Operation::Release;q.session=session_;q.epoch=epoch_;q.correlation=lastCorrelation_+1;
    const auto releaseStart=GetTickCount64();Reply reply;releaseAcknowledged_=Exchange(q,reply)&&reply.ok&&reply.released&&!reply.owns;
    terminalReply_={};terminalReply_.session=session_;terminalReply_.epoch=epoch_;terminalReply_.correlation=q.correlation;terminalReply_.processId=workerPid_;
    if(releaseAcknowledged_)terminalReply_=reply;
    else{terminalReply_.evidence=Evidence::Unknown;wcscpy_s(terminalReply_.detail,L"Ownership release was not acknowledged; isolated process cleanup requested. Physical state and restoration are unknown.");}
    if(releaseAcknowledged_)AppendRuntimeEvent(terminalReply_,RuntimeEventKind::ReleaseAcknowledged,q.correlation,0,0,0);
    terminalReply_.releaseRequestedMs=releaseStart;terminalReply_.releaseCompletedMs=GetTickCount64();terminalReply_.releaseAcknowledged=releaseAcknowledged_;
    terminalAvailable_=true;bound_=false;
   }else if(!persistent_)Stop();
  {std::lock_guard<std::mutex> lock(cancelMutex_);if(pipe_!=INVALID_HANDLE_VALUE){CloseHandle(pipe_);pipe_=INVALID_HANDLE_VALUE;}}
  if(process_){if(WaitForSingleObject(process_,persistent_?400:2500)==WAIT_TIMEOUT){terminalReply_.forcedCleanup=true;Abort();}
   terminalReply_.workerExited=WaitForSingleObject(process_,1000)==WAIT_OBJECT_0;
   if(terminalReply_.workerExited){terminalReply_.workerExitedMs=GetTickCount64();AppendRuntimeEvent(terminalReply_,RuntimeEventKind::WorkerExited,terminalReply_.correlation,0,0,terminalReply_.forcedCleanup?1:0,terminalReply_.workerExitedMs);}CloseHandle(process_);process_=nullptr;}
  {std::lock_guard<std::mutex> lock(cancelMutex_);if(job_){CloseHandle(job_);job_=nullptr;}}
   if(releaseReply)*releaseReply=terminalAvailable_?terminalReply_:Reply{};
   return persistent_&&releaseAcknowledged_;
 }
 bool Open(bool previewOnly,std::wstring&why,bool persistent=false){
  std::lock_guard<std::recursive_mutex> lock(writeMutex_);
   Close();persistent_=persistent;session_=epoch_=lastCorrelation_=0;workerPid_=0;bound_=terminalAvailable_=releaseAcknowledged_=false;terminalReply_={};GUID guid{};if(FAILED(CoCreateGuid(&guid))){why=L"Cannot allocate a private channel identity.";return false;}wchar_t id[64]{};StringFromGUID2(guid,id,64);auto name=L"\\\\.\\pipe\\Hoshizora.Pilot."+std::wstring(id);
  PSECURITY_DESCRIPTOR sd=nullptr;if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;OW)(A;;GA;;;SY)",SDDL_REVISION_1,&sd,nullptr)){why=L"Private IPC security descriptor failed.";return false;}
  SECURITY_ATTRIBUTES sa{sizeof sa,sd,TRUE};HANDLE server=CreateNamedPipeW(name.c_str(),PIPE_ACCESS_DUPLEX|FILE_FLAG_OVERLAPPED|FILE_FLAG_FIRST_PIPE_INSTANCE,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,sizeof(Reply),sizeof(Request),1000,&sa);LocalFree(sd);
  if(server==INVALID_HANDLE_VALUE){why=L"Cannot create private pilot channel.";return false;}
  pipe_=CreateFileW(name.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
  if(pipe_==INVALID_HANDLE_VALUE){CloseHandle(server);why=L"Cannot open private pilot channel.";return false;}
  OVERLAPPED connect{};connect.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);BOOL connected=ConnectNamedPipe(server,&connect);DWORD failure=GetLastError();bool joined=connected||failure==ERROR_PIPE_CONNECTED;
  if(!joined&&failure==ERROR_IO_PENDING){joined=WaitForSingleObject(connect.hEvent,1000)==WAIT_OBJECT_0;if(!joined){CancelIoEx(server,&connect);DWORD n;GetOverlappedResult(server,&connect,&n,TRUE);}}CloseHandle(connect.hEvent);
  if(!joined){CloseHandle(server);Close();why=L"Private channel connection failed.";return false;}
  DWORD mode=PIPE_READMODE_MESSAGE;SetNamedPipeHandleState(pipe_,&mode,nullptr,nullptr);
  SIZE_T bytes=0;InitializeProcThreadAttributeList(nullptr,1,0,&bytes);std::vector<BYTE> attributes(bytes);STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof si;si.StartupInfo.dwFlags=STARTF_USESHOWWINDOW;si.StartupInfo.wShowWindow=SW_HIDE;si.lpAttributeList=(PPROC_THREAD_ATTRIBUTE_LIST)attributes.data();
  bool initialized=InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes)!=FALSE;bool prepared=initialized&&UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,&server,sizeof server,nullptr,nullptr);
  std::wstring exe=rgb::ExeDir()+L"\\HoshizoraService.exe",cmd=L"\""+exe+L"\" "+(persistent?(previewOnly?L"--runtime-mock ":L"--runtime-channel "):(previewOnly?L"--pilot-preview ":L"--pilot-channel "))+std::to_wstring((uintptr_t)server)+L" "+std::to_wstring(GetCurrentProcessId());PROCESS_INFORMATION pi{};
  {std::lock_guard<std::mutex> lock(cancelMutex_);job_=CreateJobObjectW(nullptr,nullptr);}
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  prepared=prepared&&job_&&SetInformationJobObject(job_,JobObjectExtendedLimitInformation,&limits,sizeof limits);
  bool ok=prepared&&CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_SUSPENDED|CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,rgb::ExeDir().c_str(),&si.StartupInfo,&pi);
  if(initialized)DeleteProcThreadAttributeList(si.lpAttributeList);CloseHandle(server);
  if(!ok){Close();why=L"Cannot launch the private acceptance worker.";return false;}
  process_=pi.hProcess;if(!AssignProcessToJobObject(job_,pi.hProcess)||ResumeThread(pi.hThread)==(DWORD)-1){TerminateProcess(pi.hProcess,ERROR_ACCESS_DENIED);CloseHandle(pi.hThread);Close();why=L"Cannot isolate the adapter process; initialization refused.";return false;}
  CloseHandle(pi.hThread);return true;
 }
  bool Exchange(Request q,Reply&r){std::lock_guard<std::recursive_mutex> lock(writeMutex_);
   // Transport IDs are shared across all adapters using this worker; a target's
   // independent ledger correlation must never reuse a prior IPC ID.
   if(persistent_&&q.correlation<=lastCorrelation_)q.correlation=lastCorrelation_+1;
   expectedCorrelation_=q.correlation;lastCorrelation_=std::max(lastCorrelation_,q.correlation);bool ok=Send(q)&&Transfer(pipe_,false,&r,sizeof r,q.operation==Operation::OpenSession?6000:2000);
   ok=ok&&ValidReply(r)&&r.correlation==q.correlation;if(persistent_)ok=ok&&r.session==q.session&&r.epoch==q.epoch;
   if(ok&&persistent_&&q.operation==Operation::OpenSession&&r.ok&&r.owns&&!r.released){session_=q.session;epoch_=q.epoch;workerPid_=r.processId;bound_=true;}
   if(!ok&&persistent_)Abort();return ok;}
 bool AwaitRestoration(Reply&r,unsigned hold){bool ok=Transfer(pipe_,false,&r,sizeof r,hold+6000);return ok&&ValidReply(r)&&r.correlation==expectedCorrelation_;}
};
}
