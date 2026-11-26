#pragma once
#include "acceptance_adapters.h"
#include "sdk_trace.h"
#include "ram_diagnostic_policy.h"

namespace hoshizora::pilot {
inline bool BindVendorControllers(rgb::Backend&sdk,Reply&r){
 rgb::Response info;sdk.Describe(info);r.controllerCount=std::min<uint32_t>(info.deviceCount,32);
 for(int kind:{1,2}){const auto e=sdk.DescribeLightingEnumeration(kind);r.sdkRawCount[kind-1]=e.rawCount;r.sdkAcceptedCount[kind-1]=e.acceptedCount;r.sdkZeroChannelCount[kind-1]=e.zeroChannelCount;r.sdkInitMs[kind-1]=e.initElapsedMs;}
 for(unsigned i=0;i<r.controllerCount;i++)r.controllers[i]=info.devices[i];
 return info.deviceCount<=32&&ValidateVendorControllerSet(r.controllers,r.controllerCount);
}
inline rgb::RamDiagnosticMode RequestedRamDiagnosticMode(const Request&open,bool vendor,bool mock){
 wchar_t mode[16]{};DWORD n=GetEnvironmentVariableW(L"HOSHIZORA_RAM_DIAGNOSTIC_MODE",mode,static_cast<DWORD>(std::size(mode)));
 rgb::RamDiagnosticMode requested=rgb::RamDiagnosticMode::Disabled;
 if(n==2&&!_wcsicmp(mode,L"R1"))requested=rgb::RamDiagnosticMode::R1KeepAlive;
 else if(n==2&&!_wcsicmp(mode,L"R2"))requested=rgb::RamDiagnosticMode::R2Breathing;
 else if(n==2&&!_wcsicmp(mode,L"R3"))requested=rgb::RamDiagnosticMode::R3KeepAliveWithGpuInit;
 if(!rgb::CanEnableRamDiagnostic(mock,vendor,open.vendorMask,open.targetKind,open.allowWrite==1,open.captureMetrics==1,requested))return rgb::RamDiagnosticMode::Disabled;
 return requested;
}
inline SubmitResult SubmitVendorTarget(rgb::Backend&sdk,const Reply&r,unsigned vendorMask,unsigned targetKind,const LightingOutput&output,std::wstring&why){
 return SubmitVendorControllers(sdk,r.controllers,r.controllerCount,vendorMask,targetKind,output,why);
}
inline int ServeRuntime(HANDLE pipe,DWORD parentPid,bool mock){
 HANDLE parent=nullptr;if(!ParentMatches(pipe,parentPid,parent,mock)){CloseHandle(pipe);return ERROR_ACCESS_DENIED;}
 Request open;Reply r;r.mock=mock;r.processId=GetCurrentProcessId();
 auto detail=[&](const wchar_t*s){wcsncpy_s(r.detail,s,_TRUNCATE);};
 auto sample=[&](unsigned phase){if(r.sampleCount==80){for(unsigned i=4;i<79;i++)r.samples[i]=r.samples[i+1];r.sampleCount=79;}r.samples[r.sampleCount++]=SampleProcess(phase);};
 auto send=[&]{return Transfer(pipe,true,&r,sizeof r,1000,parent);};
 if(!Transfer(pipe,false,&open,sizeof open,6000,parent)||!Valid(open)||open.operation!=Operation::OpenSession||!open.session||!open.epoch){CloseHandle(parent);CloseHandle(pipe);return ERROR_INVALID_DATA;}
 r.correlation=open.correlation;r.session=open.session;r.epoch=open.epoch;
 r.controllerStateReadRequested=open.readControllerState==1;
 AppendRuntimeEvent(r,RuntimeEventKind::RequestReceived,open.correlation,open.targetKind,open.zone);
  const bool vendor=open.vendorMask!=0;bool active=false;std::wstring why;rgb::RamDiagnosticMode ramDiagnosticMode=rgb::RamDiagnosticMode::Disabled;
 struct Apartment {bool enabled;HRESULT status;Apartment(bool use):enabled(use),status(use?CoInitializeEx(nullptr,COINIT_MULTITHREADED):S_OK){}~Apartment(){if(enabled&&SUCCEEDED(status))CoUninitialize();}} apartment(vendor&&!mock);
 r.comResult=(uint32_t)apartment.status;
 HANDLE token=nullptr;TOKEN_ELEVATION elevation{};DWORD size=0;if(OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)){if(GetTokenInformation(token,TokenElevation,&elevation,sizeof elevation,&size))r.elevated=elevation.TokenIsElevated!=0;CloseHandle(token);}
 sdk::Trace trace(open.session,vendor&&!mock);
 std::unique_ptr<AcceptanceAdapter> adapter;rgb::Backend sdk;
 auto refreshDiagnostics=[&]{if(adapter&&!r.released)adapter->RefreshDiagnostics(r);};
  auto close=[&]{trace.Step("SESSION_CLEANUP_BEGIN");refreshDiagnostics();if(adapter)adapter->Close();if(vendor&&!mock){trace.SdkLibraries(open.vendorRoot,"before-shutdown");trace.CtiioSnapshot("S1_CTIIO_BEFORE_SHUTDOWN");sdk.Shutdown();trace.CtiioSnapshot("S1_CTIIO_AFTER_SHUTDOWN");}r.owns=false;r.released=true;AppendRuntimeEvent(r,RuntimeEventKind::ResourcesReleased,r.correlation,0,open.zone,0);sample(5);trace.Step("SESSION_RESOURCES_RELEASED");};
 bool allowed=open.deadline>GetTickCount64()&&open.deadline-GetTickCount64()<=300000;
 bool rgbOutput=open.output.kind==OutputKind::RgbFrame&&open.output.count==3;
 if(!mock)allowed=allowed&&rgbOutput&&!open.fixtureFault&&OwnershipPreflight(why,open.adapter,open.vendorMask);
 if(!allowed){detail(why.empty()?L"Missing/expired session scope. No hardware initialization.":why.c_str());send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 if(mock){
  r.available=1;r.counts[0]=1;strcpy_s(r.firmware,"mock");detail(L"Explicit mock worker; no discovery, SDK or hardware initialization.");
 }else if(vendor){
  if(FAILED(apartment.status)){detail(L"COM apartment initialization failed; SDK was not initialized.");send();close();CloseHandle(parent);CloseHandle(pipe);return 0;}
  trace.Step("outer-COM-result",std::to_wstring(r.comResult));trace.Step("SDK-initialize-begin",open.vendorRoot);trace.CtiioSnapshot("S1_CTIIO_BEFORE_INIT");
  const bool sdkInitialized=sdk.InitializeLightingTargets(open.vendorRoot,open.vendorMask,why);
  trace.SdkLibraries(open.vendorRoot,"after-init");trace.CtiioSnapshot("S1_CTIIO_AFTER_INIT");
  if(!sdkInitialized){trace.Step("SDK-initialize-failed",why);detail(why.c_str());send();close();CloseHandle(parent);CloseHandle(pipe);return 0;}
  ramDiagnosticMode=RequestedRamDiagnosticMode(open,vendor,mock);sdk.SetRamDiagnosticMode(ramDiagnosticMode);
  trace.Step("RAM-diagnostic-mode",std::to_wstring(static_cast<unsigned>(ramDiagnosticMode)));
  trace.Step("SDK-initialize-returned",why);
  const bool idsValid=BindVendorControllers(sdk,r);
  for(int kind:{1,2})trace.Step("controller-enumeration",L"kind="+std::to_wstring(kind)+L" raw="+std::to_wstring(r.sdkRawCount[kind-1])+L" accepted="+std::to_wstring(r.sdkAcceptedCount[kind-1])+L" initMs="+std::to_wstring(r.sdkInitMs[kind-1]));
  if(!idsValid){detail(L"SDK enumeration returned no usable/unique RGB controller identities. No color command.");send();close();CloseHandle(parent);CloseHandle(pipe);return 0;}
  r.available=1;strcpy_s(r.firmware,"SDK:readback-unavailable");detail(L"SDK controller IDs enumerated in isolated process; no static color submitted. RAM is one grouped target, not independently qualified DIMMs.");
 }else{
  auto identity=RequestIdentity(open);auto found=Discover(why,identity.vid,identity.pid,identity.usagePage);
  if(std::count_if(found.begin(),found.end(),[&](const Identity&x){return SameIdentity(identity,x);})!=1){detail(L"Exact HID interface is absent/ambiguous.");send();close();CloseHandle(parent);CloseHandle(pipe);return 0;}
  adapter=CreateAcceptanceAdapter(open.adapter);
  const bool opened=adapter&&adapter->IdentityMatches(identity)&&adapter->Open(identity,r,why);refreshDiagnostics();
  if(!opened||!RegionAvailable(open.adapter,r.available,open.zone)){detail(why.empty()?L"Adapter/selected region unavailable.":why.c_str());send();close();CloseHandle(parent);CloseHandle(pipe);return 0;}
  detail(L"Exact HID controller opened; configuration queried. Original light state unavailable; Release will not restore it.");
 }
  sample(0);WaitForSingleObject(parent,100);sample(0);
  const bool ramDiagnosticTelemetry=vendor&&!mock&&open.targetKind==2&&open.captureMetrics==1&&ramDiagnosticMode!=rgb::RamDiagnosticMode::Disabled;
  if(ramDiagnosticTelemetry)trace.SampleSdk(sdk.Diagnostics(),"lease-ready");
 r.samplerReady=r.samples[0].valid&&r.samples[1].valid;
 if(!r.samplerReady){detail(L"Sampler baseline invalid; no color submitted.");send();close();CloseHandle(parent);CloseHandle(pipe);return 0;}
 r.ok=r.owns=active=true;r.evidence=Evidence::ConfigurationRead;AppendRuntimeEvent(r,RuntimeEventKind::SessionAccepted,open.correlation,open.targetKind,open.zone,0);trace.Step("ready-binding-no-color");if(!send()){close();CloseHandle(parent);CloseHandle(pipe);return 0;}
  uint64_t lastSample=GetTickCount64(),lastSdkSample=lastSample,leaseClosedAt=0;bool modulesAfterFrame=false,modulesAfterOff=false;
 while(WaitForSingleObject(parent,0)==WAIT_TIMEOUT){
  const auto now=GetTickCount64();
  if(now>=open.deadline&&!leaseClosedAt){trace.Step("SESSION_LEASE_EXPIRED");active=false;close();r.leaseExpired=true;leaseClosedAt=GetTickCount64();}
  // Teardown first, then a bounded tombstone window accepts a correlated
  // Release. An expired lease never resumes or silently sends OFF.
  if(leaseClosedAt&&GetTickCount64()-leaseClosedAt>=3000)break;
  Request q;
   DWORD waitMs=ramDiagnosticTelemetry?250:500;if(ramDiagnosticMode==rgb::RamDiagnosticMode::R2Breathing)waitMs=33;
   if(!Transfer(pipe,false,&q,sizeof q,waitMs,parent)){
   DWORD available=0;if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr))break;
   if(!leaseClosedAt&&vendor&&!mock)sdk.Tick();
   if(open.captureMetrics&&GetTickCount64()-lastSample>=500){sample(3);lastSample=GetTickCount64();}
    if(ramDiagnosticTelemetry&&GetTickCount64()-lastSdkSample>=250){trace.SampleSdk(sdk.Diagnostics(),"lease");lastSdkSample=GetTickCount64();}
   continue;
  }
  if(!Valid(q))break;
  // The blocking pipe read may cross the lease boundary. Recheck before
  // accepting a command; otherwise a late Frame can execute after expiry.
  if(!leaseClosedAt&&GetTickCount64()>=open.deadline){active=false;close();r.leaseExpired=true;leaseClosedAt=GetTickCount64();}
  r.correlation=q.correlation;r.submitted=r.transportAccepted=false;r.requestAcceptedMs=GetTickCount64();
  if(q.operation==Operation::Frame||q.operation==Operation::Release)AppendRuntimeEvent(r,RuntimeEventKind::RequestReceived,q.correlation,q.targetKind,open.zone,-1,r.requestAcceptedMs);
  if(q.session!=open.session||q.epoch!=open.epoch){r.ok=false;detail(L"Stale session/epoch rejected.");send();continue;}
   if(q.operation==Operation::Release){r.releaseRequestedMs=GetTickCount64();trace.Step("SESSION_RELEASE_REQUEST",L"tick="+std::to_wstring(r.releaseRequestedMs)+L" correlation="+std::to_wstring(q.correlation));AppendRuntimeEvent(r,RuntimeEventKind::ReleaseRequested,q.correlation,0,open.zone,-1,r.releaseRequestedMs);if(!r.released)close();r.releaseCompletedMs=GetTickCount64();trace.Step("SESSION_RELEASE_ACK",L"tick="+std::to_wstring(r.releaseCompletedMs));r.ok=true;r.evidence=Evidence::Unknown;detail(L"Ownership release acknowledged after adapter close; no OFF/restore command. Physical lighting state remains unknown.");send();break;}
  if(leaseClosedAt){r.ok=q.operation==Operation::Inspect;detail(L"Ownership lease expired; resources closed, lighting state UNKNOWN. No OFF/restore occurred. Only Inspect/Release accepted.");send();continue;}
  if(q.operation==Operation::Stop){trace.Step("SESSION_STOP",L"tick="+std::to_wstring(GetTickCount64()));active=false;if(vendor&&!mock){trace.Step("SDK_STOP_PARK_BEGIN");sdk.StopLightingWriters();trace.Step("SDK_STOP_PARK_END");}r.ok=true;sample(4);detail(L"Effect stopped; SDK writers parked. No OFF or restore command; ownership retained.");send();continue;}
  if(q.operation==Operation::Resume){trace.Step("SESSION_RESUME",L"tick="+std::to_wstring(GetTickCount64()));active=true;r.ok=true;detail(L"Explicit session resume; no color submitted.");send();continue;}
  if(q.operation==Operation::Inspect){sample(3);r.ok=true;send();continue;}
  if(q.operation!=Operation::Frame||!active||open.allowWrite!=1){r.ok=false;detail(L"Operation is not enabled in this session (binding-only scope has no write permission).");send();continue;}
  const bool black=q.output.kind==OutputKind::RgbFrame&&q.output.count==3&&!q.output.bytes[0]&&!q.output.bytes[1]&&!q.output.bytes[2];
  if(!mock&&(!(q.output==open.output)&&!black)){r.ok=false;detail(L"Output differs from approved static color/OFF scope.");send();continue;}
  if(!mock&&!OwnershipPreflight(why,open.adapter,open.vendorMask)){r.ok=false;active=false;r.evidence=Evidence::Unknown;detail(why.c_str());send();continue;}
  if(mock&&open.fixtureFault==1){Sleep(INFINITE);} // Only explicit mock child; exercises a truly hung process.
  if(mock&&open.fixtureFault==2){++r.epoch;send();break;}
   sample(1);r.adapterDispatchMs=GetTickCount64();SubmitResult result=SubmitResult::Failed;
   if(ramDiagnosticTelemetry)trace.SampleSdk(sdk.Diagnostics(),black?"before-off":"before-frame");
  AppendRuntimeEvent(r,black?RuntimeEventKind::OffDispatchStarted:RuntimeEventKind::AdapterDispatchStarted,q.correlation,q.targetKind,open.zone,-1,r.adapterDispatchMs);
  // API invocation boundary in this worker, not an optical timestamp or a
  // documented controller ACK. SDK/HID internals may add their own delay.
  AppendRuntimeEvent(r,black?RuntimeEventKind::OffCommandSubmitted:RuntimeEventKind::LightingCommandSubmitted,q.correlation,q.targetKind,open.zone);
  if(vendor&&!mock)trace.Step(black?"SDK_OFF_SUBMIT_BEGIN":"SDK_SUBMIT_BEGIN",L"tick="+std::to_wstring(r.adapterDispatchMs)+L" correlation="+std::to_wstring(q.correlation)+L" targetKind="+std::to_wstring(q.targetKind)+L" color="+std::to_wstring(q.output.bytes[0])+L","+std::to_wstring(q.output.bytes[1])+L","+std::to_wstring(q.output.bytes[2]));
  if(mock){result=q.output.count&&q.output.count<=300?SubmitResult::Accepted:SubmitResult::Unsupported;}
  else if(vendor){
   result=SubmitVendorTarget(sdk,r,open.vendorMask,q.targetKind,q.output,why);
  }else{
   auto d=Record(RequestIdentity(open),*adapter);d.connection=ConnectionState::Available;d.ownsLighting=true;
   adapter->Arm(d.physicalId,open.zone);result=adapter->Submit(d,q.output);refreshDiagnostics();
  }
   r.transportCompletedMs=GetTickCount64();AppendRuntimeEvent(r,black?RuntimeEventKind::OffTransportCompleted:RuntimeEventKind::TransportCompleted,q.correlation,q.targetKind,open.zone,(int32_t)result,r.transportCompletedMs);sample(2);r.ok=result==SubmitResult::Accepted;r.submitted=true;r.transportAccepted=r.ok;r.evidence=r.ok?Evidence::TransportAccepted:Evidence::Unknown;
   if(vendor&&!mock)trace.Step(black?"SDK_OFF_RESULT":"SDK_SUBMIT_RESULT",L"tick="+std::to_wstring(r.transportCompletedMs)+L" accepted="+(r.ok?L"true":L"false")+L" color="+std::to_wstring(q.output.bytes[0])+L","+std::to_wstring(q.output.bytes[1])+L","+std::to_wstring(q.output.bytes[2])+L" detail="+why);
   if(ramDiagnosticTelemetry)trace.SampleSdk(sdk.Diagnostics(),black?"after-off":"after-frame");
  if(r.ok){++r.logicalCommands;detail(mock?L"Explicit mock output accepted by the production dispatcher path.":L"Static command transport accepted. No documented LED-state ACK. Owner optical observation is separate.");}
  else{active=false;if(result==SubmitResult::Failed&&!strcmp(open.adapter,StrimerAdapterId)&&open.zone==strimer::Channel1GroupRegion)detail(L"Strimer Channel 1 group transfer failed; one bounded OFF cleanup pass was attempted across all six authorized ports. Color was not retried; physical state is unknown.");else detail(why.empty()?L"Adapter failed; state unknown, no retry.":why.c_str());}
  // Record the accepted Lighting transport boundary BEFORE the optional read.
  // The query changes neither that timestamp nor the command result/ledger.
  if(adapter&&ShouldReadControllerState(open,r,black,mock)){
   auto&s=r.controllerStateReads[r.controllerStateReadCount];s.afterOff=r.controllerStateReadCount==1;
   s.correlation=q.correlation;s.transportCompletedMs=r.transportCompletedMs;s.firstHidTransfer=r.hidTransferCount;s.attempted=true;s.startedMs=GetTickCount64();
   std::wstring queryWhy;s.succeeded=adapter->ReadControllerState(open.zone,queryWhy);s.completedMs=GetTickCount64();
   refreshDiagnostics();s.hidTransferCount=r.hidTransferCount-s.firstHidTransfer;wcsncpy_s(s.detail,queryWhy.c_str(),_TRUNCATE);++r.controllerStateReadCount;
   const std::wstring summary=std::wstring(r.detail)+(s.succeeded?L" Stored-zone query succeeded; controller settings only, not optical readback.":L" Stored-zone query failed; Lighting transport remains accepted; no retry.");detail(summary.c_str());
  }
  const bool replySent=send();
  if(vendor&&!mock&&!modulesAfterFrame){trace.SdkLibraries(open.vendorRoot,"after-first-frame");modulesAfterFrame=true;}
  if(vendor&&!mock&&black&&!modulesAfterOff){trace.SdkLibraries(open.vendorRoot,"after-off");modulesAfterOff=true;}
  if(!replySent)break;
 }
 if(!r.released)close();CloseHandle(parent);CloseHandle(pipe);return 0;
}
}
