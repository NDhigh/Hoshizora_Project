// UI consumes adapter identity/capability data and a transport proxy only.
// No vendor SDK, controller initialization or lighting HID write runs in GUI.
constexpr UINT PilotResultMessage=WM_APP+20;
bool hardwareView=false,pilotBusy=false;int pilotDevice=0,pilotZone=6;
bool pilotConfirmed=false;UINT_PTR pilotGeneration=0;
rgb::Profile pilotProfile=[](){rgb::Profile p;p.effect=1;p.red=255;p.green=p.blue=0;p.brightness=20;return p;}();
std::vector<hoshizora::pilot::Candidate> pilotCandidates;
std::wstring pilotStatus=L"No device discovery yet. Hardware authorization is never persisted.";
hoshizora::pilot::Reply pilotReply{};
hoshizora::runtime::RouteResult pilotRoute{};
std::thread pilotThread;std::mutex pilotMutex;hoshizora::pilot::Client pilotClient;
std::atomic<bool> pilotCancel{false};
struct PilotCompletion {bool done=false;UINT_PTR generation=0;HWND owner{};std::wstring message;hoshizora::pilot::Reply reply{};hoshizora::runtime::RouteResult route{};std::vector<hoshizora::pilot::Candidate> found;bool discovery=false;};
PilotCompletion pilotCompletion;
bool BuildStrimerCapacityRequest(const hoshizora::pilot::Candidate&candidate,uint64_t correlation,uint64_t now,hoshizora::pilot::Request&q){
 using namespace hoshizora;using namespace hoshizora::pilot;
 if(candidate.record.adapterId!="hoshizora.lianli.strimer.static"||!candidate.record.identityVerified||!strimer::ExactIdentity(candidate.identity))return false;
 q=Request{};q.operation=Operation::OpenSession;q.correlation=correlation?correlation:1;q.session=q.epoch=(now<<16)^q.correlation^GetCurrentProcessId();if(!q.session)q.session=1;
 q.deadline=now+60000;q.zone=0;q.allowWrite=0;q.output.kind=OutputKind::RgbFrame;q.output.count=3;q.output.bytes[0]=q.output.bytes[1]=q.output.bytes[2]=0;
 SetIdentity(q,candidate.identity);strncpy_s(q.adapter,candidate.record.adapterId.c_str(),_TRUNCATE);return true;
}
bool QueryStrimerCapacity(const hoshizora::pilot::Candidate&candidate,hoshizora::pilot::Reply&reply,std::wstring&message){
 using namespace hoshizora::pilot;Request q;if(!BuildStrimerCapacityRequest(candidate,GetTickCount64(),GetTickCount64(),q)){message=L"Capacity query rejected: target is not the exact verified Strimer interface.";return false;}
 Client client;std::wstring why;if(!client.Open(false,why,true)){message=why.empty()?L"Could not start the isolated production-runtime query worker.":why;return false;}
 Reply opened{};if(!client.Exchange(q,opened)){client.Close();message=L"Production-runtime query channel failed; no readiness or capacity inferred.";return false;}
 if(!opened.ok||!opened.owns||!(opened.available&1u)){Reply released{};client.Close(&released);reply=opened;reply.available=0;reply.owns=false;message=opened.detail[0]?opened.detail:L"Strimer did not return the required Channel 1 port capacity.";return false;}
 Reply released{};const bool releaseOk=client.Close(&released);reply=releaseOk?released:opened;reply.available=releaseOk?opened.available:0;reply.owns=false;reply.released=releaseOk;reply.releaseAcknowledged=releaseOk;reply.workerExited=releaseOk&&released.workerExited;reply.ok=releaseOk;reply.evidence=releaseOk?Evidence::ConfigurationRead:Evidence::Unknown;
 if(!releaseOk){message=L"Capacity was read, but runtime Release was not acknowledged; available ports remain disabled.";return false;}
 unsigned channel1=0,channel2=0;for(unsigned z=0;z<6;z++)channel1+=(opened.available>>z)&1u;for(unsigned z=6;z<12;z++)channel2+=(opened.available>>z)&1u;
 message=L"Read-only Strimer capacity: Channel 1 "+std::to_wstring(channel1)+L" ports, Channel 2 "+std::to_wstring(channel2)+L" ports; "+std::to_wstring(channel1+channel2)+L" logical ports total. HID handle released; physical cable/strip attachment is not detected.";return true;
}
void ManageHardwareRefresh();void HardwareCancel();void HardwareRun(int action,bool mock=false);bool HardwareAction(int id);void HardwareClose();void HardwarePanel(Canvas&g);
void PilotClose(){++pilotGeneration;pilotConfirmed=false;pilotCancel=true;if(pilotBusy){HardwareCancel();pilotClient.Abort();}if(pilotThread.joinable())pilotThread.join();pilotClient.Close();HardwareClose();pilotBusy=false;}
void PilotPublish(PilotCompletion value){auto generation=value.generation;auto owner=value.owner;{std::lock_guard<std::mutex> lock(pilotMutex);pilotCompletion=std::move(value);}if(owner)PostMessageW(owner,PilotResultMessage,generation,0);}
void PilotRun(int action){
 if(pilotBusy)return;if(pilotThread.joinable())pilotThread.join();pilotCancel=false;pilotBusy=true;pilotStatus=L"Working…";auto owner=window;
 if((action==1303||action==1304||action==1316)&&(!pilotConfirmed||selfTest||launchSafePreview)){pilotBusy=false;pilotStatus=L"No scoped hardware confirmation for this request.";return;}pilotConfirmed=false;const auto generation=++pilotGeneration;UpdateEdits();
 if(action==1304){pilotBusy=false;HardwareRun(action);return;}
 const auto selected=pilotCandidates.empty()?hoshizora::pilot::Candidate{}:pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)];const auto profile=pilotProfile;const auto zone=pilotZone;
 try{pilotThread=std::thread([action,selected,profile,zone,owner,generation]{
  using namespace hoshizora;using namespace hoshizora::pilot;PilotCompletion result;result.done=true;result.generation=generation;result.owner=owner;
  try{
  if(action==1301){result.discovery=true;result.found=DiscoverCandidates(result.message);if(result.message.empty())result.message=L"Hardware candidates and unbound adapter previews listed separately. Not detected/ready merely because a provider is installed. No ownership claimed.";PilotPublish(std::move(result));return;}
  if(action==1316){std::wstring message;QueryStrimerCapacity(selected,result.reply,message);result.message=std::move(message);PilotPublish(std::move(result));return;}
  std::wstring error;
  if(pilotCancel||!pilotClient.Open(action!=1303||selfTest,error)){result.message=error.empty()?L"Cancelled before dispatch.":error;PilotPublish(std::move(result));return;}
  Request q;SetIdentity(q,selected.identity);strncpy_s(q.adapter,selected.record.adapterId.c_str(),_TRUNCATE);q.zone=(uint32_t)zone;q.deadline=GetTickCount64()+60000;
  if(pilotCancel){pilotClient.Close();result.message=L"Cancelled before dispatch.";PilotPublish(std::move(result));return;}
  if(action==1303){q.operation=Operation::Probe;q.correlation=GetTickCount64();bool ok=pilotClient.Exchange(q,result.reply);result.message=ok?result.reply.detail:L"Acceptance worker communication failed; no readiness inferred.";}
  else {
   q.operation=Operation::Preview;auto record=selected.record;AdapterProxy preview(pilotClient,q);result.route=mockRuntime.Route(profile,record,preview,false);result.reply=preview.reply;
   if(action==1304&&result.reply.ok&&result.route.generated&&!pilotCancel){
    q.operation=Operation::StaticTrial;q.output=result.route.output;q.correlation=result.route.correlationId;pilotClient.Close();
    if(pilotClient.Open(false,error)&&!pilotCancel&&pilotClient.Exchange(q,result.reply)&&result.reply.ok&&result.reply.owns){
     record.connection=ConnectionState::Available;record.ownsLighting=true;
     q.operation=Operation::SubmitStatic;AdapterProxy submit(pilotClient,q);
     if(!pilotCancel){result.route=mockRuntime.Route(profile,record,submit,true);result.reply=submit.reply;}
    }else if(!error.empty()){result.reply.ok=false;wcsncpy_s(result.reply.detail,error.c_str(),_TRUNCATE);}
   }
   result.message=result.reply.detail[0]?result.reply.detail:hoshi::FromUtf8(result.route.detail);
   if(action==1304&&result.reply.ok&&result.reply.evidence==Evidence::TransportAccepted){auto first=result;first.done=false;PilotPublish(first);Reply finalReply;if(pilotClient.AwaitRestoration(finalReply,q.holdMs)){result.reply=finalReply;result.message=finalReply.detail;}else{result.reply.ok=false;result.reply.evidence=Evidence::Unknown;result.message=L"Restoration response unavailable. Physical state unknown; no retry is issued.";}}
  }
  pilotClient.Close();PilotPublish(std::move(result));
  }catch(...){pilotClient.Close();result.message=L"Adapter operation failed unexpectedly. Session closed; physical state is not confirmed.";result.reply={};result.reply.evidence=Evidence::Unknown;PilotPublish(std::move(result));}
 });}catch(...){pilotBusy=false;pilotStatus=L"Could not start adapter request worker. No request was sent.";}InvalidateRect(window,nullptr,FALSE);
}
std::string PilotEvidenceJson(){
 std::vector<hoshizora::DeviceRecord> records;for(const auto&c:pilotCandidates)records.push_back(c.record);
 std::string report="{\"compatibility\":"+hoshizora::CompatibilityReport(records)+",\"session\":{\"correlation\":"+std::to_string(pilotReply.correlation)+",\"firmware\":"+hoshizora::JsonText(pilotReply.firmware)+",\"evidenceStage\":"+std::to_string((unsigned)pilotReply.evidence)+",\"ok\":"+(pilotReply.ok?"true":"false")+",\"lightingSubmitted\":"+(pilotReply.submitted?"true":"false")+",\"lightingTransportAccepted\":"+(pilotReply.transportAccepted?"true":"false")+",\"restoreAttempted\":"+(pilotReply.restoreAttempted?"true":"false")+",\"ownershipHeld\":"+(pilotReply.owns?"true":"false")+",\"nativeZoneMask\":"+std::to_string(pilotReply.available)+",\"requestedNativeZone\":"+std::to_string(pilotZone)+",\"reportedLEDCounts\":[";
 for(unsigned i=0;i<12;i++){if(i)report+=",";report+=std::to_string(pilotReply.counts[i]);}
 report+="],\"outputKind\":"+std::to_string((unsigned)pilotRoute.output.kind)+",\"outputCount\":"+std::to_string(pilotRoute.output.count)+",\"logicalRGB\":[";for(unsigned i=0;i<pilotRoute.output.count;i++){if(i)report+=",";report+=std::to_string(pilotRoute.output.bytes[i]);}report+="],\"opticalConfirmation\":false,\"message\":"+hoshizora::JsonText(hoshi::ToUtf8(pilotStatus))+"},\"trace\":[";
 for(size_t i=0;i<pilotRoute.trace.size();i++){if(i)report+=",";const auto&t=pilotRoute.trace[i];report+="{\"correlation\":"+std::to_string(t.correlationId)+",\"timeMs\":"+std::to_string(t.timeMs)+",\"stage\":"+hoshizora::JsonText(t.stage)+"}";}
 report+="],\"controllerConfiguration\":{\"queried\":"+std::string(pilotReply.controllerMetadataRead?"true":"false")+",\"product\":"+hoshizora::JsonText(pilotReply.controllerProduct)+",\"portRows\":"+std::to_string(pilotReply.portRows)+",\"portsWithConfiguredLEDs\":"+std::to_string(pilotReply.portsWithConfiguredLEDs)+",\"physicalConnectivityVerified\":false,\"ports\":[";
 for(unsigned i=0;i<std::min(pilotReply.portRows,10u);i++){if(i)report+=",";report+="{\"physicalPortIndex\":"+std::to_string(i)+",\"configuredLEDCount\":"+std::to_string(pilotReply.portLEDs[i])+",\"orderIndex\":"+std::to_string(pilotReply.portOrder[i])+",\"direction\":"+std::to_string(pilotReply.portDirection[i])+",\"multiplier\":"+std::to_string(pilotReply.portMultiplier[i])+",\"type\":"+std::to_string(pilotReply.portType[i])+"}";}
 report+="]},\"performance\":{\"workerPid\":"+std::to_string(pilotReply.processId)+",\"samplerReadyBeforeWrite\":"+(pilotReply.samplerReady?"true":"false")+",\"sampleCount\":"+std::to_string(pilotReply.sampleCount)+",\"samples\":[";
 for(unsigned i=0;i<std::min(pilotReply.sampleCount,80u);i++){const auto&s=pilotReply.samples[i];if(i)report+=",";report+="{\"timeMs\":"+std::to_string(s.timeMs)+",\"phase\":"+std::to_string(s.phase)+",\"valid\":"+(s.valid?"true":"false")+",\"cpu100ns\":"+std::to_string(s.cpu100ns)+",\"privateBytes\":"+std::to_string(s.privateBytes)+",\"workingSetBytes\":"+std::to_string(s.workingSetBytes)+",\"handles\":"+std::to_string(s.handles)+",\"threads\":"+std::to_string(s.threads)+",\"gdi\":"+std::to_string(s.gdi)+",\"user\":"+std::to_string(s.user)+"}";}
 report+="]}}\n";return report;
}
void SavePilotEvidence(){
 if(selfTest)return;const auto report=PilotEvidenceJson();
 auto root=appearanceStore.Root();if(root.empty())return;DWORD a=GetFileAttributesW(root.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT)||!(a&FILE_ATTRIBUTE_DIRECTORY))return;
 auto temporary=root+L"\\adapter-session-"+std::to_wstring(GetCurrentProcessId())+L".tmp";
 if(hoshi::detail::WriteFileFlushed(temporary,report.data(),report.size())){if(!MoveFileExW(temporary.c_str(),(root+L"\\last-adapter-session.json").c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))DeleteFileW(temporary.c_str());}
}
void PilotConsume(UINT_PTR generation){if(generation!=pilotGeneration)return;PilotCompletion value;{std::lock_guard<std::mutex> lock(pilotMutex);value=pilotCompletion;}if(value.generation!=generation)return;pilotStatus=value.message;pilotReply=value.reply;pilotRoute=value.route;if(value.discovery){pilotCandidates=std::move(value.found);pilotDevice=0;if(!pilotCandidates.empty())pilotZone=pilotCandidates[0].defaultRegion;}
 if(value.done){if(pilotThread.joinable())pilotThread.join();pilotBusy=false;}UpdateEdits();ManageHardwareRefresh();SavePilotEvidence();InvalidateRect(window,nullptr,FALSE);}
[[maybe_unused]] void PilotPanel(Canvas&g){
 Text(g,L"Lighting studio · adapter acceptance",268,113,980+extraX,38,25,ink,true);
 Text(g,L"Physical device metadata / experimental adapter · scoped authorization · no production service activation",270,151,980+extraX,24,11,cyan);
 Round(g,RectF(268,176,988+extraX,332+extraY),14,panel,line);
 Button(g,1301,RectF(288,195,220,34),L"Discover (metadata only)",false,false,!pilotBusy);
 Button(g,1306,RectF(520,195,230,34),L"Export compatibility report",false,false,!pilotBusy);
 Button(g,1307,RectF(764,195,210+extraX,34),L"Target: "+std::to_wstring(pilotDevice+1)+L"  ▾",false,false,!pilotBusy&&!pilotCandidates.empty());
 if(pilotCandidates.empty()){Text(g,L"No candidate selected",290,250,900+extraX,32,19,ink,true);Text(g,pilotStatus,290,298,920+extraX,100,13,muted);return;}
 const auto&c=pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)];
 Text(g,hoshi::FromUtf8(c.record.name),290,250,900+extraX,32,19,ink,true);
 Text(g,hoshi::FromUtf8(hoshizora::SupportLabel(c.record.support))+L" · "+hoshi::FromUtf8(c.record.protocolFamily)+L" · adapter "+hoshi::FromUtf8(c.record.adapterVersion),290,290,920+extraX,25,12,cyan);
 Text(g,L"Identity: "+c.identity.instance,290,322,920+extraX,40,11,muted);
 Text(g,L"Capability source: legacy implementation. Static color only; 0 Hz after apply. No optical verification.",290,363,920+extraX,38,12,muted);
 Button(g,1308,RectF(290,421+extraY,225,32),(pilotZone<(int)c.regionNames.size()?c.regionNames[pilotZone]:L"Region "+std::to_wstring(pilotZone))+L"  ▾",false,false,!pilotBusy&&pilotReply.available!=0);
 Text(g,pilotReply.available?L"Zone choices came from an authorized configuration query.":L"Zone availability unknown. Configuration query requires approval.",530,421+extraY,700+extraX,42,11,muted);
}
bool PilotAction(int id){
 if(HardwareAction(id))return true;
 if(id==1300){MotionStartStageTransition(hardwareView?-1.f:1.f,true);hardwareView=!hardwareView;if(hardwareView)mockRuntimeView=false;page=2;moonPage=false;Layout();UpdateEdits();InvalidateRect(window,nullptr,FALSE);return true;}
 if(!hardwareView||page!=2||id<1301||id>1308)return false;
 if(id==1305){pilotCancel=true;pilotClient.Stop();pilotStatus=L"Stop requested; waiting for worker result / approved baseline OFF.";InvalidateRect(window,nullptr,FALSE);return true;}
 if(pilotBusy)return true;
 if(id==1301){PilotRun(id);return true;}
 if(id==1306){std::vector<hoshizora::DeviceRecord> records;for(const auto&c:pilotCandidates)records.push_back(c.record);wchar_t file[MAX_PATH]=L"Hoshizora-compatibility.json";OPENFILENAMEW dialog{};dialog.lStructSize=sizeof dialog;dialog.hwndOwner=window;dialog.lpstrFile=file;dialog.nMaxFile=MAX_PATH;dialog.lpstrFilter=L"JSON report\0*.json\0";dialog.lpstrDefExt=L"json";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;if(GetSaveFileNameW(&dialog)){auto json=hoshizora::CompatibilityReport(records);FILE*f=_wfopen(file,L"wb");if(f){fwrite(json.data(),1,json.size(),f);fclose(f);pilotStatus=L"Local compatibility report saved; raw identities and serials omitted. Nothing uploaded.";}else pilotStatus=L"Could not save compatibility report.";}InvalidateRect(window,nullptr,FALSE);return true;}
 if(pilotCandidates.empty())return true;
 if(id==1307||id==1308){OpenDropdownFor(id);return true;}
 if(id==1302){PilotRun(id);return true;}
 if(id==1303||id==1304){if(selfTest||launchSafePreview){pilotStatus=L"This launch mode cannot authorize physical operations.";InvalidateRect(window,nullptr,FALSE);return true;}
  const auto&c=pilotCandidates[pilotDevice];if(!c.record.identityVerified||(id==1304&&!hoshizora::pilot::RegionAvailable(c.record.adapterId.c_str(),pilotReply.available,pilotZone)))return true;
  std::wstring prompt=L"Device: "+c.identity.instance+L"\r\n\r\n"+(id==1303?c.readScope:c.trialScope);
  if(id==1304){const auto zoneName=pilotZone>=0&&static_cast<size_t>(pilotZone)<c.regionNames.size()?c.regionNames[static_cast<size_t>(pilotZone)]:L"Region "+std::to_wstring(pilotZone);prompt+=L"\r\n\r\nSelected region: "+zoneName+L". Requested RGB: "+std::to_wstring(pilotProfile.red)+L", "+std::to_wstring(pilotProfile.green)+L", "+std::to_wstring(pilotProfile.blue)+L" at "+std::to_wstring(pilotProfile.brightness)+L"% Hoshizora brightness. Hold: 15 seconds. Then send black/OFF to the same port or group. Previous effect is not restored.";}
  prompt+=L"\r\n\r\nAuthorize only this operation now? Permission is not saved.";
  if(MessageBoxW(window,prompt.c_str(),L"Scoped hardware acceptance",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)==IDOK){pilotConfirmed=true;PilotRun(id);}return true;
 }return true;
}
#include "ui_hardware_session.h"
