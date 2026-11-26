#pragma once
#include "pilot_channel.h"
#include "acceptance_adapters.h"

namespace hoshizora::pilot {
inline DeviceRecord Record(const Identity&id,AcceptanceAdapter&adapter){DeviceRecord d;d.deviceId=Narrow(id.Id());d.physicalId=d.deviceId;d.adapterId=adapter.AdapterId();d.name="Physical lighting acceptance target";d.capabilitySource=CapabilitySource::BackendImplementation;d.support=SupportClass::Experimental;d.identityVerified=id.descriptorVerified;d.lighting=adapter.Capabilities();d.connection=ConnectionState::DetectedUnsupported;return d;}
inline int ServeChannel(HANDLE pipe,DWORD parentPid,bool previewOnly){
 HANDLE parent=nullptr;if(!ParentMatches(pipe,parentPid,parent,previewOnly)){CloseHandle(pipe);return ERROR_ACCESS_DENIED;}
 Request q;Reply r;
 auto send=[&]{return Transfer(pipe,true,&r,sizeof r,1000);};
 auto detail=[&](const std::wstring&s){wcsncpy_s(r.detail,s.c_str(),_TRUNCATE);};
 auto sample=[&](unsigned phase){if(r.sampleCount<80)r.samples[r.sampleCount++]=SampleProcess(phase);};
 if(!Transfer(pipe,false,&q,sizeof q,30000,parent)||!Valid(q)){CloseHandle(parent);CloseHandle(pipe);return ERROR_INVALID_DATA;}
 r.correlation=q.correlation;const auto identity=RequestIdentity(q);auto adapter=CreateAcceptanceAdapter(q.adapter);
 if(!adapter||!adapter->IdentityMatches(identity)){detail(L"Adapter not installed in this acceptance worker.");send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 auto record=Record(identity,*adapter);
 if(q.operation==Operation::Preview){std::string why;r.ok=adapter->Preview(record,q.output,why);r.evidence=r.ok?Evidence::Generated:Evidence::Refused;detail(r.ok?L"COMMAND GENERATED at real adapter boundary; no backend initialization, ownership claim or HID write.":L"Adapter rejected the command preview; no backend initialization or HID write.");send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 if(previewOnly||!q.deadline||q.deadline<=GetTickCount64()||q.deadline-GetTickCount64()>60000||(q.operation!=Operation::Probe&&q.operation!=Operation::StaticTrial)||q.restoreOff!=1){detail(L"Hardware acceptance scope missing, expired or outside the permitted operations.");send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 std::wstring error;auto found=Discover(error,identity.vid,identity.pid,identity.usagePage);bool exact=std::count_if(found.begin(),found.end(),[&](const Identity&x){return SameIdentity(identity,x);})==1;
 if(!exact||!OwnershipPreflight(error,q.adapter,q.vendorMask)){detail(error.empty()?L"Exact physical identity is absent or ambiguous.":error);send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 if(!adapter->Open(identity,r,error)){detail(error);send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 if(q.operation==Operation::Probe){adapter->Close();r.ok=true;r.evidence=Evidence::ConfigurationRead;detail((error.empty()?std::wstring(L"Adapter configuration read."):error)+L" No RGB command. Exclusive handle released; ownership is no longer held.");send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 DWORD waiting=0;bool connected=PeekNamedPipe(pipe,nullptr,0,nullptr,&waiting,nullptr)!=FALSE;
 if(!connected||waiting||WaitForSingleObject(parent,0)!=WAIT_TIMEOUT||!RegionAvailable(q.adapter,r.available,q.zone)||q.output.kind!=OutputKind::RgbFrame||q.output.count!=3||q.deadline<=GetTickCount64()||!OwnershipPreflight(error,q.adapter,q.vendorMask)){detail(error.empty()?L"Trial cancelled, parent disconnected, or selected output no longer eligible.":error);adapter->Close();send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 // Establish real exclusive ownership before the GUI registry can mark this
 // binding ready. The following command must match the approved color exactly.
 r.ok=true;r.owns=true;r.evidence=Evidence::ConfigurationRead;detail(L"Scoped exclusive ownership and zone availability established; no RGB command submitted yet.");
 r.processId=GetCurrentProcessId();sample(0);bool baselineWindow=WaitForSingleObject(parent,100)==WAIT_TIMEOUT;sample(0);r.samplerReady=baselineWindow&&r.sampleCount==2&&r.samples[0].valid&&r.samples[1].valid;
 if(!r.samplerReady){r.ok=false;r.owns=false;detail(L"Performance baseline unavailable. Trial aborted before lighting write.");adapter->Close();send();CloseHandle(parent);CloseHandle(pipe);return 0;}
 if(!send()){adapter->Close();CloseHandle(parent);CloseHandle(pipe);return 0;}
 Request command;
 if(!Transfer(pipe,false,&command,sizeof command,5000,parent)||!Valid(command)||command.operation!=Operation::SubmitStatic||!(command.output==q.output)||q.deadline<=GetTickCount64()||!OwnershipPreflight(error,q.adapter,q.vendorMask)){
  r.ok=false;r.owns=false;r.evidence=Evidence::Refused;detail(L"Trial cancelled or command differs from the approved scope. No RGB command sent.");adapter->Close();send();CloseHandle(parent);CloseHandle(pipe);return 0;
 }
 r.correlation=command.correlation;
 // Configuration validates availability; RGB semantics remain backend-derived.
 record.connection=ConnectionState::Available;record.ownsLighting=true;adapter->Arm(record.physicalId,q.zone);
 sample(1);auto result=adapter->Submit(record,command.output);sample(2);r.ok=result==SubmitResult::Accepted;r.submitted=true;r.transportAccepted=r.ok;r.owns=r.ok;r.evidence=r.ok?Evidence::TransportAccepted:Evidence::Unknown;
 detail(r.ok?L"Scoped static lighting operation accepted by transport. No documented device ACK; optical confirmation is required.":L"Static write failed; device state is unknown. No automatic retry or restore write is attempted.");send();
 if(r.ok){
  const auto end=GetTickCount64()+q.holdMs;
  while(GetTickCount64()<end){DWORD bytes=0;if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&bytes,nullptr)||bytes||WaitForSingleObject(parent,250)!=WAIT_TIMEOUT)break;sample(3);}
  r.restoreAttempted=true;r.owns=false;r.ok=false;
  if(OwnershipPreflight(error,q.adapter,q.vendorMask)){r.ok=adapter->BaselineOff(q.zone,error);}
  sample(4);r.evidence=r.ok?Evidence::RestoreTransportAccepted:Evidence::Unknown;detail(r.ok?L"Approved baseline OFF submitted; handle released. Optical baseline confirmation still required. Original live effect was not readable.":L"Baseline OFF could not be confirmed by transport. Handle released; no further commands will be retried.");adapter->Close();sample(5);send();
 }
 adapter->Close();CloseHandle(parent);CloseHandle(pipe);return 0;
}
}
