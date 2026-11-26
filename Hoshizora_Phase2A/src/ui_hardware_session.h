// Called from Lighting Studio; all bind/dispatch/lifecycle work runs on its
// asynchronous control thread. The window consumes completed snapshots only.
uint32_t hardwareSelection=0;bool hardwareBound=false;uint64_t hardwareSessionId=0;
bool hardwareCanWrite=false,hardwareMeasure=false;
std::vector<std::string> hardwareBindingErrors;
bool hardwareRuntimeSelfTest=false;std::wstring hardwareRuntimeTestReport;
std::mutex hardwareMutex;
std::shared_ptr<hoshizora::runtime::LightingSession> hardwareRuntime;
struct HardwareTarget {int candidate=-1;hoshizora::DeviceRecord record;hoshizora::pilot::Request request;std::shared_ptr<hoshizora::runtime::WorkerAdapter> adapter;};
std::vector<HardwareTarget> hardwareTargets;
std::vector<std::shared_ptr<hoshizora::pilot::Client>> hardwareClients;
std::string hardwareEvidence;
rgb::Profile hardwareApprovedProfile{};
rgb::Profile StrimerChannel1TestProfile(){auto p=pilotProfile;p.effect=1;p.red=255;p.green=0;p.blue=0;p.brightness=20;return p;}

void ManageHardwareRefresh(){if(!window)return;if(!selfTest&&hardwareBound)SetTimer(window,45,2000,nullptr);else KillTimer(window,45);}
void HardwareCancel(){
 std::shared_ptr<hoshizora::runtime::LightingSession> session;std::vector<std::shared_ptr<hoshizora::pilot::Client>> clients;
 {std::lock_guard<std::mutex> lock(hardwareMutex);session=hardwareRuntime;clients=hardwareClients;}
 if(session)session->Cancel();for(auto&client:clients)client->Abort();
}
void HardwareClose(){
 std::shared_ptr<hoshizora::runtime::LightingSession> session;std::vector<std::shared_ptr<hoshizora::pilot::Client>> clients;
 {std::lock_guard<std::mutex> lock(hardwareMutex);session=std::move(hardwareRuntime);clients=std::move(hardwareClients);}
 if(session)session->Release();for(auto&client:clients)client->Close();hardwareTargets.clear();hardwareBound=false;hardwareCanWrite=false;
}
// Worker API invocation timestamps are retained across OFF/Release. They are
// not raw USB bus timing, a documented controller ACK, or optical timing.
std::string HardwareEventsJson(const hoshizora::pilot::Reply&r,const std::string&physicalId,unsigned targetKind){
 using namespace hoshizora;using namespace hoshizora::pilot;std::string json="[";bool comma=false;
 for(unsigned i=0;i<r.eventCount;i++){const auto&e=r.events[i];if(e.targetKind&&e.targetKind!=targetKind)continue;
  if(comma)json+=",";comma=true;
  json+="{\"event\":"+JsonText(RuntimeEventName(e.kind))+",\"session\":"+std::to_string(r.session)+",\"correlation\":"+std::to_string(e.correlation)+",\"physicalId\":"+JsonText(physicalId)+",\"ownershipEpoch\":"+std::to_string(r.epoch)+",\"timestampMs\":"+std::to_string(e.timestampMs)+",\"targetKind\":"+std::to_string(e.targetKind)+",\"nativeZone\":"+std::to_string(e.zone)+",\"resultCode\":"+std::to_string(e.result)+"}";
 }return json+"]";
}
std::string HardwareHidDiagnosticsJson(const hoshizora::pilot::Reply&r){
 using namespace hoshizora;std::string json="{\"available\":"+std::string(r.hidDiagnosticsAvailable?"true":"false")+",\"count\":"+std::to_string(r.hidTransferCount)+",\"dropped\":"+std::to_string(r.hidTransfersDropped)+",\"clock\":\"GetTickCount64 milliseconds\",\"semantics\":\"TX hex is submitted buffer, not accepted-byte proof; RX hex is confirmed completed span only; no device ACK or firmware inference\",\"records\":[";
 static constexpr char hex[]="0123456789abcdef";
 for(unsigned i=0;i<r.hidTransferCount&&i<16;i++){const auto&d=r.hidTransfers[i];std::string bytes;bytes.reserve(d.payloadBytes*2);
  for(unsigned n=0;n<d.payloadBytes&&n<65;n++){bytes+=hex[d.bytes[n]>>4];bytes+=hex[d.bytes[n]&15];}
  if(i)json+=",";json+="{\"direction\":"+JsonText(d.write?"TX":"RX")+",\"startedMs\":"+std::to_string(d.startedMs)+",\"completedMs\":"+std::to_string(d.completedMs)+",\"requestedBytes\":"+std::to_string(d.requestedBytes)+",\"reportedBytes\":"+std::to_string(d.transferredBytes)+",\"transferredBytes\":"+(d.transferredKnown?std::to_string(d.transferredBytes):"null")+",\"payloadBytes\":"+std::to_string(d.payloadBytes)+",\"win32Error\":"+std::to_string(d.win32Error)+",\"resultError\":"+std::to_string(d.resultError)+",\"apiInvoked\":"+(d.apiInvoked?"true":"false")+",\"transferredKnown\":"+(d.transferredKnown?"true":"false")+",\"success\":"+(d.success?"true":"false")+",\"timedOut\":"+(d.timedOut?"true":"false")+",\"hex\":"+JsonText(bytes)+"}";
 }return json+"]}";
}
std::string HardwareControllerStateJson(const hoshizora::pilot::Reply&r){
 using namespace hoshizora;std::string json="{\"requested\":"+std::string(r.controllerStateReadRequested?"true":"false")+",\"count\":"+std::to_string(r.controllerStateReadCount)+",\"scope\":\"At most two approved GetZone 0x11 reads for native zone 6 after accepted initial/static and black/OFF transport; stored controller settings, not optical readback or restoration\",\"records\":[";
 for(unsigned i=0;i<r.controllerStateReadCount&&i<2;i++){const auto&s=r.controllerStateReads[i];if(i)json+=",";
  json+="{\"phase\":"+JsonText(s.afterOff?"after-off":"after-initial")+",\"correlation\":"+std::to_string(s.correlation)+",\"transportCompletedMs\":"+std::to_string(s.transportCompletedMs)+",\"startedMs\":"+std::to_string(s.startedMs)+",\"completedMs\":"+std::to_string(s.completedMs)+",\"attempted\":"+(s.attempted?"true":"false")+",\"succeeded\":"+(s.succeeded?"true":"false")+",\"firstHidTransfer\":"+std::to_string(s.firstHidTransfer)+",\"hidTransferCount\":"+std::to_string(s.hidTransferCount)+",\"detail\":"+JsonText(hoshi::ToUtf8(s.detail))+"}";
 }return json+"]}";
}
std::string HardwareJson(const std::shared_ptr<hoshizora::runtime::LightingSession>& session,const char*operation){
 using namespace hoshizora;std::string json="{\"version\":\"0.3.0-beta.12\",\"session\":"+std::to_string(hardwareSessionId)+",\"operation\":"+JsonText(operation)+",\"targets\":[";
 for(size_t i=0;i<hardwareTargets.size();i++){
  const auto&t=hardwareTargets[i];auto view=session->Inspect(i);auto reply=t.adapter->Inspect(session->Timing().durationMs==0);
  if(!reply.ok&&!reply.owns){session->OwnershipLost(i);view=session->Inspect(i);}
  if(i)json+=",";json+="{\"physicalId\":"+JsonText(t.record.physicalId)+",\"adapter\":"+JsonText(t.record.adapterId)+",\"name\":"+JsonText(t.record.name)+",\"mock\":"+(reply.mock?"true":"false")+",\"attempts\":"+std::to_string(view.attempts)+",\"accepted\":"+std::to_string(view.accepted)+",\"errors\":"+std::to_string(view.errors)+",\"queued\":"+(view.queued?"true":"false")+",\"inFlight\":"+(view.inFlight?"true":"false")+",\"owns\":"+(view.state.ownsLighting?"true":"false")+",\"unknown\":"+(view.state.unknown?"true":"false")+",\"requested\":"+std::to_string(view.state.requested.correlation)+",\"planned\":"+std::to_string(view.state.planned.correlation)+",\"submitted\":"+std::to_string(view.state.submitted.correlation)+",\"confirmed\":"+(view.state.confirmed.present?"true":"false")+",\"restoreAvailable\":"+(view.restoreAvailable?"true":"false")+",\"comResult\":"+std::to_string(reply.comResult)+",\"elevated\":"+(reply.elevated?"true":"false")+",\"workerPid\":"+std::to_string(reply.processId)+",\"workerSession\":"+std::to_string(reply.session)+",\"epoch\":"+std::to_string(reply.epoch)+",\"logicalCommands\":"+std::to_string(reply.logicalCommands)+",\"samplerReadyBeforeWrite\":"+(reply.samplerReady?"true":"false")+",\"message\":"+JsonText(hoshi::ToUtf8(reply.detail))+",\"controllers\":[";
  for(unsigned n=0;n<reply.controllerCount;n++){if(n)json+=",";const auto&d=reply.controllers[n];json+="{\"kind\":"+std::to_string(d.kind)+",\"index\":"+std::to_string(d.index)+",\"id\":"+JsonText(d.id)+",\"name\":"+JsonText(d.name)+",\"leds\":"+std::to_string(d.leds)+"}";}
  json+="],\"workerReleased\":"+std::string(reply.released?"true":"false")+",\"workerOwns\":"+(reply.owns?"true":"false")+",\"restorationResult\":"+std::to_string((int)view.state.restoration)+",\"requestedAtMs\":"+std::to_string(view.state.requested.timestampMs)+",\"plannedAtMs\":"+std::to_string(view.state.planned.timestampMs)+",\"submittedAtMs\":"+std::to_string(view.state.submitted.timestampMs)+",\"firmware\":"+JsonText(reply.firmware)+",\"nativeZone\":"+std::to_string(t.request.zone)+",\"coalesced\":"+std::to_string(view.coalesced)+",\"samples\":[";
  for(unsigned n=0;n<reply.sampleCount;n++){if(n)json+=",";const auto&s=reply.samples[n];json+="{\"timeMs\":"+std::to_string(s.timeMs)+",\"phase\":"+std::to_string(s.phase)+",\"valid\":"+(s.valid?"true":"false")+",\"cpu100ns\":"+std::to_string(s.cpu100ns)+",\"privateBytes\":"+std::to_string(s.privateBytes)+",\"workingSetBytes\":"+std::to_string(s.workingSetBytes)+",\"handles\":"+std::to_string(s.handles)+",\"threads\":"+std::to_string(s.threads)+",\"gdi\":"+std::to_string(s.gdi)+",\"user\":"+std::to_string(s.user)+"}";}
  json+="],\"hidDiagnostics\":"+HardwareHidDiagnosticsJson(reply)+",\"controllerStateReads\":"+HardwareControllerStateJson(reply)+",\"workerEventsDropped\":"+std::to_string(reply.eventDropped)+",\"workerEventClock\":\"GetTickCount64 milliseconds; IPC correlation; resultCode=SubmitResult for transport events, -1=pending; API boundary, not optical or bus timing\",\"workerEvents\":"+HardwareEventsJson(reply,t.record.physicalId,t.request.targetKind)+",\"sdkEnumeration\":[";for(unsigned n=0;n<2;n++){if(n)json+=",";json+="{\"kind\":"+std::to_string(n+1)+",\"rawCount\":"+std::to_string(reply.sdkRawCount[n])+",\"acceptedCount\":"+std::to_string(reply.sdkAcceptedCount[n])+",\"zeroChannelCount\":"+std::to_string(reply.sdkZeroChannelCount[n])+",\"initMs\":"+std::to_string(reply.sdkInitMs[n])+"}";}json+="]}";
 }auto timing=session->Timing();
 json+="],\"timing\":{\"clock\":\"GetTickCount64 monotonic milliseconds; not optical time\",\"phase\":"+JsonText(runtime::PhaseName(timing.phase))+
 ",\"durationMs\":"+std::to_string(timing.durationMs)+",\"toleranceMs\":"+std::to_string(timing.toleranceMs)+
 ",\"requestAcceptedMs\":"+std::to_string(timing.requestAcceptedMs)+",\"dispatchMs\":"+std::to_string(timing.firstDispatchMs)+
 ",\"transportCompletedMs\":"+std::to_string(timing.transportCompletedMs)+",\"deadlineMs\":"+std::to_string(timing.deadlineMs)+
 ",\"deadlineArmedMs\":"+std::to_string(timing.deadlineArmedMs)+",\"deadlineReachedMs\":"+std::to_string(timing.deadlineReachedMs)+
 ",\"stopRequestedMs\":"+std::to_string(timing.stopRequestedMs)+",\"offSubmittedMs\":"+std::to_string(timing.offSubmittedMs)+
 ",\"offCompletedMs\":"+std::to_string(timing.offCompletedMs)+",\"releaseRequestedMs\":"+std::to_string(timing.releaseRequestedMs)+
 ",\"releaseCompletedMs\":"+std::to_string(timing.releaseCompletedMs)+",\"automatic\":"+(timing.automatic?"true":"false")+
 ",\"offAccepted\":"+(timing.offAccepted?"true":"false")+",\"deadlineMet\":"+(timing.deadlineMet?"true":"false")+
 ",\"releaseAcknowledged\":"+(timing.releaseAcknowledged?"true":"false")+",\"resourcesReleased\":"+(timing.resourcesReleased?"true":"false")+
 ",\"workerExited\":"+(timing.workerExited?"true":"false")+",\"terminal\":"+(timing.terminal?"true":"false")+"},\"bindingErrors\":[";
 for(size_t i=0;i<hardwareBindingErrors.size();i++){if(i)json+=",";json+=JsonText(hardwareBindingErrors[i]);}return json+"]}\n";
}
bool SaveHardwareJson(const std::string&json){
 if(selfTest)return true;auto root=appearanceStore.Root();if(root.empty())return false;auto path=root+L"\\last-production-session.json";
 bool ok=hoshi::detail::ReplaceFileFlushed(path,json.data(),json.size());
 // Bound diagnostic history independently of effect lifetime. Keep one
 // previous segment; report exports preserve selected evidence separately.
 auto log=root+L"\\production-session-history.jsonl";WIN32_FILE_ATTRIBUTE_DATA info{};
 if(GetFileAttributesExW(log.c_str(),GetFileExInfoStandard,&info)&&(info.nFileSizeHigh||info.nFileSizeLow>8*1024*1024)){
  if(!MoveFileExW(log.c_str(),(log+L".previous").c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
 }
 FILE*f=_wfopen(log.c_str(),L"ab");if(!f)return false;bool appended=fwrite(json.data(),1,json.size(),f)==json.size();bool closed=fclose(f)==0;return ok&&appended&&closed;
}
void HardwareRun(int action,bool mock){
 if(pilotBusy)return;if(!mock&&(selfTest||launchSafePreview))return;
 if(pilotThread.joinable())pilotThread.join();pilotBusy=true;pilotCancel=false;const auto generation=++pilotGeneration;auto owner=window;const auto profile=action==1317?StrimerChannel1TestProfile():pilotProfile;
 auto candidates=pilotCandidates;uint32_t selected=hardwareSelection;const int selectedZone=pilotZone;
 pilotThread=std::thread([action,mock,generation,owner,profile,candidates,selected,selectedZone]{
  using namespace hoshizora;using namespace hoshizora::pilot;PilotCompletion result;result.done=true;result.generation=generation;result.owner=owner;
  try{
   std::shared_ptr<runtime::LightingSession> session;{std::lock_guard<std::mutex> lock(hardwareMutex);session=hardwareRuntime;}
   const bool startsLighting=action==1304||action==1317;
   bool newBinding=action==1303||(startsLighting&&(!session||!hardwareCanWrite));
   if(newBinding){
    HardwareClose();hardwareSessionId=(GetTickCount64()<<16)^GetCurrentProcessId()^generation;
    session=std::make_shared<runtime::LightingSession>();{std::lock_guard<std::mutex> lock(hardwareMutex);hardwareRuntime=session;}
    hardwareBindingErrors.clear();hardwareApprovedProfile=profile;hardwareCanWrite=startsLighting;EffectRenderer renderer;rgb::Settings settings;settings.global=settings.gpu=settings.ram=settings.pcb=profile;settings.enabled=1;settings.synchronized=1;settings.targetMask=7;RenderInputs inputs;
    if(!renderer.Render(settings,inputs))throw std::runtime_error("Effect requires unavailable inputs or has invalid profile.");
    LightingOutput approved;LightingCapabilities staticCaps;staticCaps.flags=OnOff|Rgb|SingleColor|BrightnessContinuous;staticCaps.zones=1;
    auto plan=PlanEffect(EffectId::Lighting,staticCaps,0);
    if(profile.effect!=1||!TranslateFrame(renderer.Strip(0),staticCaps,plan,approved))throw std::runtime_error("Physical binding is static-only; dynamic capability/rate has not been qualified.");
    unsigned vendorMask=0;for(size_t i=0;i<candidates.size();i++)if(selected&(1u<<i)){if(candidates[i].record.adapterId=="hoshizora.colorful.static")vendorMask|=1;if(candidates[i].record.adapterId=="hoshizora.lexar.static")vendorMask|=2;}
    std::shared_ptr<Client> vendorClient;Reply vendorReply;Request vendorRequest;
    for(size_t i=0;i<candidates.size()&&i<32;i++){
     if(!(selected&(1u<<i))||pilotCancel)continue;auto c=candidates[i];
     unsigned kind=c.record.adapterId=="hoshizora.colorful.static"?1:c.record.adapterId=="hoshizora.lexar.static"?2:0;
     auto client=kind?vendorClient:std::shared_ptr<Client>{};Request q;Reply reply;std::wstring why;
     q.operation=Operation::OpenSession;q.correlation=1;q.session=hardwareSessionId;q.epoch=hardwareSessionId;q.deadline=GetTickCount64()+300000;q.output=approved;q.allowWrite=hardwareCanWrite?1:0;q.captureMetrics=hardwareMeasure?1:0;
     q.zone=c.record.adapterId=="hoshizora.lianli.strimer.static"?static_cast<uint32_t>(selectedZone):c.defaultRegion;SetIdentity(q,c.identity);strncpy_s(q.adapter,c.record.adapterId.c_str(),_TRUNCATE);
     q.readControllerState=!mock&&hardwareCanWrite&&q.zone==6&&c.record.adapterId=="hoshizora.asrock.static"?1:0;
     if(kind){q.vendorMask=vendorMask;q.targetKind=kind;auto root=sdk::Locate(rgb::ExeDir());
      if(root.size()>=std::size(q.vendorRoot)){hardwareBindingErrors.push_back(c.record.adapterId+": SDK path exceeds IPC capacity");continue;}
      wcscpy_s(q.vendorRoot,root.c_str());}
     if(!client){client=std::make_shared<Client>();{std::lock_guard<std::mutex> lock(hardwareMutex);hardwareClients.push_back(client);}
      if(pilotCancel||!client->Open(mock,why,true)||pilotCancel||!client->Exchange(q,reply)||!reply.ok||!reply.owns){if(!why.empty())result.message+=why+L" ";else result.message+=reply.detail[0]?std::wstring(reply.detail)+L" ":L"Worker binding failed/timeout. ";hardwareBindingErrors.push_back(c.record.adapterId+": "+hoshi::ToUtf8(result.message));client->Close();continue;}
      if(kind){vendorClient=client;vendorReply=reply;vendorRequest=q;}
     }else{q=vendorRequest;q.targetKind=kind;strncpy_s(q.adapter,c.record.adapterId.c_str(),_TRUNCATE);reply=vendorReply;}
     auto d=c.record;d.connection=ConnectionState::Available;d.ownsLighting=true;d.adapterVersion="0.2.0";d.identityVerified=true;
     if(kind&&!mock){
      std::string identity="sdk:"+std::to_string(kind);unsigned found=0;
      for(unsigned n=0;n<reply.controllerCount;n++)if((unsigned)reply.controllers[n].kind==kind){identity+=":"+std::string(reply.controllers[n].id);++found;}
      if(!found){auto error=c.record.adapterId+": no usable RGB controller; SDK raw count="+std::to_string(reply.sdkRawCount[kind-1])+", zero-channel filtered="+std::to_string(reply.sdkZeroChannelCount[kind-1])+". ENE internal HRESULT is unavailable (outer COM result is not ENE activation evidence)";hardwareBindingErrors.push_back(error);result.message+=hoshi::FromUtf8(error)+L". ";continue;}
      d.deviceId=d.physicalId=identity;d.name=kind==1?"Colorful SDK GPU group":"Lexar SDK RAM group ("+std::to_string(found)+" RGB controllers; DIMM mapping unverified)";
     }
     if(mock){d.physicalId="mock-runtime:"+std::to_string(i);d.deviceId=d.physicalId;d.capabilitySource=CapabilitySource::MockProfile;d.evidence=EvidenceLevel::MockVerified;}
     auto adapter=std::make_shared<runtime::WorkerAdapter>(client,q);StateBinding binding{d.physicalId,d.adapterId,d.adapterVersion,reply.firmware,hardwareSessionId};
     if(!session->Bind(d,adapter,binding)){result.message+=L"Registry rejected duplicate ownership/binding. ";continue;}
     hardwareTargets.push_back({(int)i,d,q,adapter});result.reply=reply;
    }
    if(pilotCancel||!session->Open()){HardwareClose();throw std::runtime_error("No authorized controller session could be opened.");}
    hardwareBound=true;
   }
   if(!session)throw std::runtime_error("No bound session. Select targets and Bind/Start first.");
   uint32_t mask=0;for(size_t i=0;i<hardwareTargets.size();i++)if(selected&(1u<<hardwareTargets[i].candidate))mask|=1u<<i;
   const char*operation="Bind";
   if(action==1304||action==1317){operation=action==1317?"StrimerChannel1GroupTest":"Start";if(profile.red!=hardwareApprovedProfile.red||profile.green!=hardwareApprovedProfile.green||profile.blue!=hardwareApprovedProfile.blue||profile.brightness!=hardwareApprovedProfile.brightness||profile.effect!=1)throw std::runtime_error("Profile differs from approved session. Release and authorize a new static session.");
    if(!session->Start(profile,mask,mock?0:15000)||!session->WaitIdle())throw std::runtime_error("Start rejected or dispatch did not complete.");}
   if(action==1305){operation="Stop";session->Stop();}
   if(action==1309||action==1310){operation=action==1309?"OFF":"RestoreHostCache";if(!session->Explicit(mask,action==1310))throw std::runtime_error("No eligible output; previous host state may be unavailable.");session->WaitIdle();}
   if(action==1312)operation="Inspect";
   if(action==1311){operation="Release";session->Release();std::vector<std::shared_ptr<Client>> clients;{std::lock_guard<std::mutex> lock(hardwareMutex);clients=hardwareClients;}for(auto&client:clients){Reply released;if(!client->Close(&released))result.message+=L"Release ACK unavailable; physical state unknown. ";}}
   const bool timedComplete=session->Timing().durationMs&&session->Timing().terminal;
   if(timedComplete)operation=action==1317?"StrimerChannel1GroupTest-AutomaticTermination":"AutomaticTermination";
   hardwareEvidence=HardwareJson(session,operation);if((action!=1312||hardwareMeasure||timedComplete)&&!SaveHardwareJson(hardwareEvidence))result.message+=L"Diagnostic snapshot could not be saved; do not use a previous file as this session's result. ";
   size_t accepted=0,errors=0;for(size_t i=0;i<hardwareTargets.size();i++){auto view=session->Inspect(i);accepted+=view.accepted;errors+=view.errors;}
   result.message+=L"Session "+std::to_wstring(hardwareSessionId)+L": "+std::to_wstring(hardwareTargets.size())+L" bound targets, "+std::to_wstring(accepted)+L" transport accepted, "+std::to_wstring(errors)+L" errors. "+hoshi::FromUtf8(operation)+L". Physical state unconfirmed; original restore unavailable.";
   if(action==1317)result.message+=L" Channel 1 group: ports 1–6 / 12 LED strips, stage red #FF0000 at 20% per port then activate with one multi-port enable report; group OFF after the 15-second hold; Channel 2 untouched.";
   result.message+=L" Runtime: "+hoshi::FromUtf8(runtime::PhaseName(session->Timing().phase))+L".";
   if(action==1311||timedComplete)HardwareClose();
  }catch(const std::exception&e){result.message+=hoshi::FromUtf8(e.what());}catch(...){HardwareCancel();result.message=L"Runtime operation failed; session invalidated, no automatic retry.";}
  PilotPublish(std::move(result));
 });
 InvalidateRect(window,nullptr,FALSE);
}
bool HardwareAction(int id){
 if(!hardwareView||page!=2)return false;
 if(id==1316){
  if(pilotBusy||hardwareBound||pilotCandidates.empty())return true;
  const auto&c=pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)];
  if(c.record.adapterId!="hoshizora.lianli.strimer.static"||hardwareSelection!=(1u<<pilotDevice)||!c.record.identityVerified){pilotStatus=L"Select only the exact Strimer target before querying its available ports.";InvalidateRect(window,nullptr,FALSE);return true;}
  if(selfTest||launchSafePreview){pilotStatus=L"This launch mode cannot open a live Strimer query.";InvalidateRect(window,nullptr,FALSE);return true;}
  const std::wstring scope=L"Read the channel-2 port-capacity feature report from this exact Strimer HID interface, return the supported logical-port mask, then release the HID handle. No RGB, port-setting, firmware, fan, PWM or topology report will be sent. The capacity result does not detect which ports have physical cables attached.\r\n\r\nDevice: "+hoshi::FromUtf8(c.record.name)+L"\r\nIdentity: "+c.identity.instance+L"\r\n\r\nRun this read-only query now?";
  if(MessageBoxW(window,scope.c_str(),L"Strimer port-capacity query",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)==IDOK){pilotConfirmed=true;PilotRun(1316);}
  return true;
 }
 if(id==1317){
  if(pilotBusy||hardwareBound||selfTest||launchSafePreview||pilotCandidates.empty())return true;
  const auto&c=pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)];
  const bool exactSingleTarget=hardwareSelection==(1u<<pilotDevice);
  if(c.record.adapterId!=hoshizora::pilot::StrimerAdapterId||!c.record.identityVerified||!exactSingleTarget||pilotZone!=hoshizora::pilot::strimer::Channel1GroupRegion||!hoshizora::pilot::RegionAvailable(c.record.adapterId.c_str(),pilotReply.available,pilotZone)){
   pilotStatus=L"Select the exact Strimer target, query capacity, and choose Channel 1 all six ports. No RGB command sent.";InvalidateRect(window,nullptr,FALSE);return true;
  }
  const std::wstring scope=L"Device: "+c.identity.instance+L"\r\n\r\nTest scope: Hoshizora's independent Strimer adapter opens this exact HID interface. It stages static red #FF0000 at 20% on Channel 1 ports 1–6 (12 LED strips total), then sends one native multi-port enable report (command 0x2C, mask 0x003F) to activate the six ports together. The 15-second hold starts after that group-enable report is accepted. It then stages native black/OFF for the same six ports, sends one group-enable report, and releases the handle. Channel 2 and the GPU outputs are not included.\r\n\r\nThe per-port setting and color frames are still sent sequentially before the grouped activation. If any red staging write fails, Hoshizora will not send the red group-enable report and will make one bounded OFF staging/enable attempt; it will not retry red. The original lighting effect cannot be restored; the LEDs may remain OFF. Optical output must be observed by you.\r\n\r\nClose L-Connect 3 before continuing so its service does not own the controller. Run this bounded Channel 1 test now?";
  if(MessageBoxW(window,scope.c_str(),L"Strimer Channel 1 group test",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)==IDOK)HardwareRun(1317);
  return true;
 }
 if(id==1315){if(!pilotBusy&&!hardwareBound){hardwareSelection=pilotCandidates.size()>=32?0xffffffffu:(1u<<pilotCandidates.size())-1u;}InvalidateRect(window,nullptr,FALSE);return true;}
 if(id==1314){if(!pilotBusy&&!hardwareBound)hardwareMeasure=!hardwareMeasure;InvalidateRect(window,nullptr,FALSE);return true;}
 if(id==1313){if(!pilotBusy&&!pilotCandidates.empty())hardwareSelection^=1u<<pilotDevice;InvalidateRect(window,nullptr,FALSE);return true;}
 if(id==1305||id==1309||id==1310||id==1311||id==1312){if(!pilotBusy)HardwareRun(id,hardwareRuntimeSelfTest);return true;}
 if(id!=1303&&id!=1304)return false;
 if(hardwareRuntimeSelfTest){if(!pilotBusy)HardwareRun(id,true);return true;}
 if(pilotBusy||selfTest||launchSafePreview||pilotCandidates.empty())return true;
 if(!hardwareSelection){pilotStatus=L"Select at least one target first.";InvalidateRect(window,nullptr,FALSE);return true;}
 if(id==1304){unsigned selectedCount=0;bool strimerSelected=false;for(size_t i=0;i<pilotCandidates.size()&&i<32;i++)if(hardwareSelection&(1u<<i)){++selectedCount;strimerSelected|=pilotCandidates[i].record.adapterId=="hoshizora.lianli.strimer.static";}
  if(strimerSelected&&(selectedCount!=1||hardwareSelection!=(1u<<pilotDevice))){pilotStatus=L"A Strimer port trial requires only the selected Strimer target; deselect all other targets.";InvalidateRect(window,nullptr,FALSE);return true;}
   if(strimerSelected&&(pilotZone<0||!hoshizora::pilot::RegionAvailable(pilotCandidates[pilotDevice].record.adapterId.c_str(),pilotReply.available,pilotZone))){pilotStatus=L"Query Strimer port capacity first and choose only a returned available port/group. No RGB command sent.";InvalidateRect(window,nullptr,FALSE);return true;}
 }
 if(hardwareBound&&hardwareCanWrite&&id==1304){HardwareRun(id);return true;}
 auto sdkRoot=hoshizora::sdk::Locate(rgb::ExeDir());
 std::wstring scope=L"Start selected static RGB at "+std::to_wstring(pilotProfile.brightness)+L"%. Runtime automatically submits OFF 15 seconds after accepted transport completion, then releases ownership. OFF dispatch tolerance: 250 ms. No optical readback; a blocked adapter can leave lighting UNKNOWN.\r\n\r\nStop stops effect generation but retains timed OFF. Manual OFF ends early. Manual Release cancels the deadline without OFF. Original firmware effect cannot be restored; host replay is disabled for timed sessions.\r\n\r\nSDK: "+sdkRoot+L". GPU/RAM share one SDK owner when both selected; RAM is grouped. Init/UnInit may affect lighting. No service, fan PWM, boot, firmware or topology changes.\r\n\r\nTargets:\r\n";
 if(id==1303)scope=L"Binding ONLY: open/query selected HID interfaces or initialize/enumerate the configured GPU/RAM SDK at "+sdkRoot+L". No Apply/Frame/OFF/Restore operation. SDK Init/UnInit may affect lighting; original state is not readable. Release ownership when finished (maximum lease 5 minutes). No service, PWM, firmware, boot or topology changes.\r\n\r\nTargets:\r\n";
 uint32_t selection=hardwareSelection?hardwareSelection:1u<<pilotDevice;
 for(size_t i=0;i<pilotCandidates.size();i++)if(selection&(1u<<i)){scope+=hoshi::FromUtf8(pilotCandidates[i].record.name)+L" | "+pilotCandidates[i].identity.instance+L"\r\n";
  if(id==1304&&pilotCandidates[i].record.adapterId=="hoshizora.lianli.strimer.static"){
   const auto&c=pilotCandidates[i];const auto zoneName=pilotZone>=0&&static_cast<size_t>(pilotZone)<c.regionNames.size()?c.regionNames[static_cast<size_t>(pilotZone)]:L"Invalid logical port";
    if(pilotZone==hoshizora::pilot::strimer::Channel1GroupRegion)scope+=L"Selected group: "+zoneName+L". Static setting/color data is staged per port, then one multi-port enable report activates ports 1–6. The 15-second hold starts when the group-enable report is accepted; OFF uses the same grouped-enable path before release.\r\n";
    else{scope+=L"Selected logical port: "+zoneName+L" (index "+std::to_wstring(pilotZone)+L"). RGB: #";
     const wchar_t*hex=L"0123456789ABCDEF";for(uint8_t component:{pilotProfile.red,pilotProfile.green,pilotProfile.blue}){scope.push_back(hex[component>>4]);scope.push_back(hex[component&15]);}
     scope+=L" at "+std::to_wstring(pilotProfile.brightness)+L"% for 15 seconds, then black/OFF on that same port and release. No other port is included.\r\n";}
  }
 }
 if(id==1304){bool asrock=false;for(size_t i=0;i<pilotCandidates.size();i++)if((selection&(1u<<i))&&pilotCandidates[i].record.adapterId=="hoshizora.asrock.static"&&pilotCandidates[i].defaultRegion==6)asrock=true;
  if(asrock)scope+=L"\r\nASRock zone 6: also authorize up to two OEM GetZone (0x11) reads, one after accepted initial color and one after accepted black/OFF. Stored settings only; no optical/restoration proof. Query failures do not retry or undo accepted Lighting. Query latency is logged separately and does not extend the 15-second deadline.\r\n";
 }
 scope+=L"\r\nAuthorize this bounded session now?";
 if(MessageBoxW(window,scope.c_str(),L"Production lighting session scope",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)==IDOK)HardwareRun(id);
 return true;
}
void HardwarePanel(Canvas&g){
 RectF in=StageInner();
 StageHeader(g,L"Lighting Studio · production session",L"Dispatcher → state ledger → isolated adapter · static capability",132.f);
 Button(g,1300,RectF(in.GetRight()-124,in.Y+6,124,28),L"Back to Center",true,false,true,true);
 const float panY=124.f,panH=StageGridBottom()-panY;
 GlassPanel(g,RectF(in.X,panY,in.Width,panH),12.f,true);
 Button(g,1301,RectF(in.X+14,panY+10,148,28),L"Discover devices",false,false,!pilotBusy&&!hardwareBound,true);
 Button(g,1307,RectF(in.X+170,panY+10,174,28),L"Target "+std::to_wstring(pilotDevice+1)+L" ▾",false,false,!pilotBusy&&!pilotCandidates.empty(),true);
 Button(g,1313,RectF(in.X+352,panY+10,140,28),(hardwareSelection&(1u<<pilotDevice))?L"Selected ✓":L"Select target",false,false,!pilotBusy&&!pilotCandidates.empty(),true);
 Button(g,1314,RectF(in.X+500,panY+10,186,28),hardwareMeasure?L"Measure: ON":L"Measure: OFF",hardwareMeasure,false,!pilotBusy&&!hardwareBound,true);
 Button(g,1315,RectF(in.X+694,panY+10,in.Width-708,28),L"Select all",false,false,!pilotBusy&&!hardwareBound&&!pilotCandidates.empty(),true);
 if(!pilotCandidates.empty()){const auto&c=pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)];std::wstring title=hoshi::FromUtf8(c.record.name),identity=c.identity.instance,cap=L"Capability: static RGB / brightness. SDK provider is not bound until enumeration succeeds.";
  if(hardwareBound&&!pilotBusy)for(size_t i=0;i<hardwareTargets.size();i++)if(hardwareTargets[i].candidate==pilotDevice){auto view=hardwareRuntime->Inspect(i);title=hoshi::FromUtf8(hardwareTargets[i].record.name);identity=hoshi::FromUtf8(hardwareTargets[i].record.physicalId);cap=L"Bound / "+std::wstring(view.state.ownsLighting?L"owned":L"released")+L" · physical state UNKNOWN · accepted "+std::to_wstring(view.accepted)+(view.restoreAvailable?L" · host replay available":L" · original restore unavailable");}
  const int safeZone=pilotZone>=0&&static_cast<size_t>(pilotZone)<c.regionNames.size()?pilotZone:c.defaultRegion;
  const std::wstring zoneName=safeZone>=0&&static_cast<size_t>(safeZone)<c.regionNames.size()?c.regionNames[static_cast<size_t>(safeZone)]:L"Unavailable";
  if(c.record.adapterId=="hoshizora.lianli.strimer.static"&&pilotReply.available){unsigned ch1=0,ch2=0;for(unsigned z=0;z<6;z++)ch1+=(pilotReply.available>>z)&1u;for(unsigned z=6;z<12;z++)ch2+=(pilotReply.available>>z)&1u;cap=L"Capacity query: Channel 1 "+std::to_wstring(ch1)+L" ports; Channel 2 "+std::to_wstring(ch2)+L" ports. Cable/strip attachment is not detected.";}
  else if(c.record.adapterId=="hoshizora.lianli.strimer.static")cap=L"Capacity not queried. Port selection is disabled until the read-only query completes.";
  Text(g,title,in.X+16,panY+46,in.Width-32,24,15.5f,ink,true,StringAlignmentNear,true);
  Button(g,1308,RectF(in.X+16,panY+76,370,28),L"Logical port/group: "+zoneName+L" ▾",false,false,c.record.adapterId=="hoshizora.lianli.strimer.static"&&!pilotBusy&&!hardwareBound&&pilotReply.available!=0,true);
  Button(g,1316,RectF(in.X+396,panY+76,in.Width-412,28),L"Query available ports (read-only)",false,false,c.record.adapterId=="hoshizora.lianli.strimer.static"&&!pilotBusy&&!hardwareBound&&hardwareSelection==(1u<<pilotDevice),true);
  Text(g,L"Identity: "+identity,in.X+16,panY+110,in.Width-32,24,10.5f,muted,false,StringAlignmentNear,true);
  Text(g,cap,in.X+16,panY+134,in.Width-32,32,11.f,muted);}
 Text(g,pilotStatus,in.X+16,panY+168,in.Width-32,panH-174,11.f,cyan);
}
int RunProductionRuntimeSelfTest(){
 using namespace hoshizora;using namespace hoshizora::pilot;
 FILE*log=_wfopen(hardwareRuntimeTestReport.c_str(),L"wb");if(!log)return 2;unsigned failures=0,checks=0;
 auto check=[&](bool ok,const char*text){++checks;failures+=!ok;fprintf(log,"%s %s\n",ok?"PASS":"FAIL",text);fflush(log);};
 auto pump=[&]{auto end=GetTickCount64()+10000;while(pilotBusy&&GetTickCount64()<end){MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))if(msg.message!=WM_QUIT){TranslateMessage(&msg);DispatchMessageW(&msg);}Sleep(5);}return !pilotBusy;};
 page=2;hardwareView=true;hardwareSelection=15;pilotCandidates.clear();
 for(unsigned i=0;i<4;i++){Candidate c;c.defaultRegion=0;c.record.adapterId=i==0?"hoshizora.asrock.static":i==1?"hoshizora.coolmoon.static":i==2?"hoshizora.colorful.static":"hoshizora.lexar.static";c.record.deviceId=c.record.physicalId="explicit-mock:"+std::to_string(i);c.record.name="Runtime mock target "+std::to_string(i);c.record.lighting.flags=OnOff|Rgb|SingleColor|BrightnessContinuous;c.record.lighting.zones=1;c.record.adapterVersion="0.2.0";pilotCandidates.push_back(c);}
 pilotProfile.effect=1;pilotProfile.red=255;pilotProfile.green=pilotProfile.blue=0;pilotProfile.brightness=20;
 Activate(1304);check(pump()&&hardwareBound&&hardwareTargets.size()==4,"shipping GUI action binds four explicit mock targets through real isolated worker processes");
 std::shared_ptr<runtime::LightingSession> session;{std::lock_guard<std::mutex> lock(hardwareMutex);session=hardwareRuntime;}
 if(session){
  bool ok=true;for(size_t i=0;i<4;i++){auto s=session->Inspect(i);ok&=s.accepted==1&&s.state.requested.present&&s.state.planned.present&&s.state.submitted.present&&!s.state.confirmed.present&&s.state.unknown;}
  check(ok,"production dispatcher and persistent per-target ledger record transport only, never optical confirmation");
  fprintf(log,"EVIDENCE %s",hardwareEvidence.c_str());
  Activate(1305);check(pump(),"Stop handler completes asynchronously");
  unsigned before=0;for(size_t i=0;i<4;i++)before+=session->Inspect(i).attempts;Sleep(150);
  unsigned after=0;bool ownership=true;for(size_t i=0;i<4;i++){after+=session->Inspect(i).attempts;ownership&=session->Inspect(i).state.ownsLighting;}
  check(before==after&&ownership,"Stop adds no commands and retains ownership");
  hardwareSelection=2;Activate(1309);check(pump()&&session->Inspect(1).accepted==2&&session->Inspect(0).accepted==1&&session->Inspect(2).accepted==1&&session->Inspect(3).accepted==1,"explicit OFF targets only selected controller");
  Activate(1310);check(pump()&&session->Inspect(1).accepted==3,"explicit replay returns previous accepted host output within same lease");
  check(session->Inspect(1).state.restoration==RestoreResult::Partial&&session->Inspect(1).state.unknown,"host replay records PARTIAL fallback transport, never restoration verified");
  auto boundClients=hardwareClients;hardwareSelection=15;Activate(1311);check(pump()&&!hardwareBound&&!hardwareRuntime,"Release joins dispatcher, closes adapter processes and clears binding without OFF");
  bool releaseAck=!boundClients.empty();for(auto&client:boundClients){Reply terminal;releaseAck&=client->TerminalReply(terminal)&&terminal.ok&&terminal.released&&!terminal.owns&&terminal.session==hardwareSessionId&&terminal.epoch==hardwareSessionId;}
  check(releaseAck,"Release evidence is an ACK after worker cleanup, with matching session and epoch");
 }
 // A release from a different lease must not be accepted as graceful cleanup.
 {
  Client client;std::wstring why;Request q;q.operation=Operation::OpenSession;q.session=q.epoch=800;q.correlation=1;q.deadline=GetTickCount64()+60000;
  Reply reply;bool opened=client.Open(true,why,true)&&client.Exchange(q,reply)&&reply.ok;Request stale=q;stale.operation=Operation::Release;stale.epoch=801;stale.correlation=2;
  bool rejected=opened&&!client.Exchange(stale,reply)&&!reply.released;client.Close(&reply);
  check(rejected&&!reply.ok&&!reply.released,"wrong-epoch Release is rejected and cleanup is not mislabeled as acknowledged");
 }
 // Actual hung/stale child processes; no fake sleep in the GUI thread.
 for(unsigned fault:{1u,2u}){
  auto client=std::make_shared<Client>();std::wstring why;Request q;q.operation=Operation::OpenSession;q.session=q.epoch=100+fault;q.correlation=1;q.deadline=GetTickCount64()+60000;q.fixtureFault=fault;q.allowWrite=1;q.output.kind=OutputKind::RgbFrame;q.output.count=3;q.output.bytes[0]=51;
  Reply reply;bool opened=client->Open(true,why,true)&&client->Exchange(q,reply)&&reply.ok;
  DeviceRecord d;d.deviceId=d.physicalId="fault:"+std::to_string(fault);d.adapterId=q.adapter;d.adapterVersion="test";d.connection=ConnectionState::Available;d.ownsLighting=true;d.lighting.flags=OnOff|Rgb|SingleColor|BrightnessContinuous;d.lighting.zones=1;
  auto adapter=std::make_shared<runtime::WorkerAdapter>(client,q);runtime::LightingSession faultSession;
  bool bound=opened&&faultSession.Bind(d,adapter,{d.physicalId,d.adapterId,"test","mock",100+fault})&&faultSession.Open();
  const auto start=GetTickCount64();if(bound){faultSession.Start(pilotProfile,1);faultSession.WaitIdle(4000);faultSession.Stop();}
  check(bound&&GetTickCount64()-start<5000&&faultSession.Inspect(0).errors==1&&faultSession.Inspect(0).state.unknown,fault==1?"hung SDK surrogate is cancelled at process boundary with bounded Stop":"stale worker epoch is rejected and cannot confirm a new session");
  faultSession.Release();DWORD pid=reply.processId;client->Close();HANDLE process=OpenProcess(SYNCHRONIZE,FALSE,pid);bool exited=!process||WaitForSingleObject(process,1000)==WAIT_OBJECT_0;if(process)CloseHandle(process);check(exited,"isolated child process exits; no orphan after failure/release");
 }
 #include "../tests/shipping_deadline_checks.h"
 fprintf(log,"%u shipping GUI production-runtime checks, %u failures. Explicit mock IPC only; no physical discovery or SDK init.\n",checks,failures);fclose(log);return failures?1:0;
}
