#define wWinMain EmbeddedHoshizoraGui
#include "../src/ui.cpp"
#include <algorithm>
#undef wWinMain
#include <iostream>
int wmain(int argc,wchar_t**argv){
 if(argc!=2)return 2;FILE* log=_wfopen(argv[1],L"wb");if(!log)return 3;unsigned count=0,fail=0;
 auto check=[&](bool ok,const char*name){++count;fail+=!ok;fprintf(log,"%s %s\n",ok?"PASS":"FAIL",name);fflush(log);};
 selfTest=true;offlineMode=true;launchSafePreview=true;page=2;dpiScale=1;GdiplusStartupInput init;if(GdiplusStartup(&graphicsToken,&init,nullptr)!=Ok)return 4;
 WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"HoshizoraAdapterGuiFixture";cls.lpfnWndProc=WndProc;RegisterClassW(&cls);
 HWND h=CreateWindowExW(0,cls.lpszClassName,L"Beta6 adapter fixture",WS_OVERLAPPEDWINDOW,0,0,1320,960,nullptr,nullptr,cls.hInstance,nullptr);if(!h)return 5;Layout();Viewport(1280,900);
 auto draw=[&]{Bitmap b(1280,900,PixelFormat32bppARGB);Graphics g(&b);Paint(g);};
 auto click=[&](int id){draw();for(const auto&hit:hits)if(hit.id==id){int x=(int)(offsetX+(hit.box.X+hit.box.Width/2)*scale),y=(int)(offsetY+(hit.box.Y+hit.box.Height/2)*scale);SendMessageW(h,WM_LBUTTONDOWN,0,MAKELPARAM(x,y));SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(x,y));return true;}return false;};
 auto pump=[&]{ULONGLONG end=GetTickCount64()+10000;while(pilotBusy&&GetTickCount64()<end){MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){if(msg.message!=WM_QUIT){TranslateMessage(&msg);DispatchMessageW(&msg);}}Sleep(5);}return !pilotBusy;};
 const auto before=state;auto requests=submittedRequests;
 check(click(1300)&&hardwareView,"mouse opens adapter acceptance Studio through production handler");
 check(click(1301)&&pump(),"metadata discovery completes asynchronously without a service or RGB command");
 auto strimer=std::find_if(pilotCandidates.begin(),pilotCandidates.end(),[](const auto&c){return c.record.adapterId=="hoshizora.lianli.strimer.static";});
 const bool strimerShape=strimer==pilotCandidates.end()||(strimer->identity.vid==0x0cf2&&strimer->identity.pid==0xa200&&strimer->identity.usagePage==0xff72&&strimer->identity.usage==0x00a1&&strimer->identity.inputBytes==65&&strimer->identity.outputBytes==255&&strimer->identity.featureBytes==7&&strimer->record.lighting.zones==1&&strimer->defaultRegion==0&&strimer->regionNames.size()==12&&strimer->regionNames[0]==L"Channel 1 · port 1 (index 0)"&&strimer->regionNames[5]==L"Channel 1 · port 6 (index 5)"&&strimer->regionNames[6]==L"Channel 2 · port 1 (index 6)"&&strimer->regionNames[11]==L"Channel 2 · port 6 (index 11)");
 check(strimerShape,"present Strimer candidate exposes twelve correctly indexed logical ports");
 fprintf(log,"DISCOVERY candidates=%zu; strimerCandidate=%s; metadata only; not physical-control evidence\n",pilotCandidates.size(),strimer==pilotCandidates.end()?"absent":"present");
 if(strimer!=pilotCandidates.end()){
  hoshizora::pilot::Request capacityRequest;const bool built=BuildStrimerCapacityRequest(*strimer,77,GetTickCount64(),capacityRequest);
  check(built&&capacityRequest.operation==hoshizora::pilot::Operation::OpenSession&&capacityRequest.allowWrite==0&&capacityRequest.zone==0&&capacityRequest.output.kind==hoshizora::OutputKind::RgbFrame&&capacityRequest.output.count==3&&!capacityRequest.output.bytes[0]&&!capacityRequest.output.bytes[1]&&!capacityRequest.output.bytes[2],"capacity query uses exact Strimer identity through production runtime with writes disabled and neutral output");
  auto wrongTarget=*strimer;wrongTarget.record.adapterId="hoshizora.coolmoon.static";check(!BuildStrimerCapacityRequest(wrongTarget,78,GetTickCount64(),capacityRequest),"capacity query builder rejects a non-Strimer target");
  pilotDevice=(int)(strimer-pilotCandidates.begin());pilotZone=0;hardwareSelection=1u<<pilotDevice;pilotReply.available=hoshizora::pilot::strimer::AvailablePortMask(4);draw();bool portPicker=false,capacityQuery=false;for(const auto&hit:hits){portPicker|=hit.id==1308;capacityQuery|=hit.id==1316;}check(portPicker&&capacityQuery,"Strimer Hardware Studio exposes an available-port picker and explicit read-only capacity query");
  const bool wasSelfTest=selfTest,wasSafe=launchSafePreview;selfTest=false;launchSafePreview=false;pilotReply={};const auto beforeGeneration=pilotGeneration;const bool blocked=HardwareAction(1304)&&!pilotBusy&&pilotGeneration==beforeGeneration&&pilotStatus.find(L"Query Strimer port capacity first")!=std::wstring::npos;selfTest=wasSelfTest;launchSafePreview=wasSafe;
  check(blocked,"Strimer color trial is blocked until a live capacity query and available port selection");
 }
 if(!pilotCandidates.empty()){
  check(pilotCandidates[0].record.support==hoshizora::SupportClass::Experimental&&!pilotCandidates[0].record.ownsLighting&&pilotCandidates[0].record.connection==hoshizora::ConnectionState::DetectedUnsupported,"metadata or unbound provider never implies ready/owned/verified hardware");
  check(click(1302)&&pump(),"GUI command preview reaches private production adapter worker and returns");
  check(pilotReply.ok&&pilotReply.evidence==hoshizora::pilot::Evidence::Generated&&pilotRoute.generated&&!pilotReply.submitted&&!pilotReply.transportAccepted,"actual bridge reply is COMMAND GENERATED only, not submitted or transport verified");
  check(pilotRoute.trace.size()>=6&&pilotReply.correlation==pilotRoute.correlationId,"GUI through engine translator registry proxy worker bridge retains request correlation");
  for(const auto&t:pilotRoute.trace)fprintf(log,"TRACE %llu %s %s\n",(unsigned long long)t.correlationId,t.stage.c_str(),t.detail.c_str());
  for(size_t i=1;i<pilotCandidates.size();i++){pilotDevice=(int)i;pilotZone=pilotCandidates[i].defaultRegion;check(click(1302)&&pump()&&pilotReply.ok&&pilotRoute.generated&&!pilotReply.submitted,"another registered vendor adapter uses the same Studio preview and IPC path without hardware initialization");}
 }
 auto generation=pilotGeneration;PilotRun(1303);PilotRun(1304);check(!pilotBusy&&pilotGeneration==generation,"self-test/offline launch rejects physical actions even at dispatch boundary");
 auto oldStatus=pilotStatus;SendMessageW(h,PilotResultMessage,pilotGeneration+100,0);check(pilotStatus==oldStatus,"stale acceptance completion cannot revive readiness");
 using namespace hoshizora::pilot;Client client;std::wstring why;hoshizora::pilot::Request q;q.correlation=99;q.operation=Operation::Probe;q.deadline=GetTickCount64()+30000;Reply reply;
 check(client.Open(true,why)&&client.Exchange(q,reply)&&!reply.ok&&reply.evidence==Evidence::Refused,"preview-only worker rejects configuration/live commands before backend initialization");client.Close();
 check(client.Open(false,why)&&!client.Exchange(q,reply),"live worker rejects non-GUI parent process even with an inherited pipe");client.Close();
 // Read-result telemetry fixture only: no controller initialization or query.
 rgb::MoonStatus metadata;strcpy_s(metadata.product,"Coolmoon V10 / 0000000A");strcpy_s(metadata.firmware,"2.4.9");strcpy_s(metadata.serial,"PRIVATE-SERIAL");metadata.portCount=10;
 for(unsigned i=0;i<10;i++){metadata.leds[i]=10+i;metadata.order[i]=9-i;metadata.direction[i]=i%2;metadata.multiplier[i]=i%3;metadata.type[i]=i;}
 Reply metadataReply;CopyQueriedHubMetadata(metadataReply,metadata);auto savedReply=pilotReply;pilotReply=metadataReply;auto json=PilotEvidenceJson();pilotReply=savedReply;
 check(json.find("\"queried\":true")!=std::string::npos&&json.find("\"product\":\"Coolmoon V10 / 0000000A\"")!=std::string::npos&&json.find("\"physicalPortIndex\":9,\"configuredLEDCount\":19,\"orderIndex\":0,\"direction\":1,\"multiplier\":0,\"type\":9")!=std::string::npos,"configuration evidence preserves the last port as well as queried product/firmware; no collapsed topology");
 check(json.find("PRIVATE-SERIAL")==std::string::npos&&json.find("\"physicalConnectivityVerified\":false")!=std::string::npos,"configuration evidence excludes serial and does not claim physically connected outputs");
 bool sources=true;for(const auto&candidate:pilotCandidates)sources&=candidate.record.capabilitySource==hoshizora::CapabilitySource::BackendImplementation;check(sources,"configuration telemetry does not relabel backend-derived static lighting capabilities as queried or verified");
 check(!memcmp(&state,&before,sizeof state)&&requests==submittedRequests,"acceptance preview preserves hardware profiles and production service IPC count");
 for(auto size:{PointF(1280,900),PointF(1920,1080),PointF(1200,1600)}){Viewport(size.X,size.Y);draw();bool bounds=true;for(const auto&hit:hits)bounds&=hit.box.X>=0&&hit.box.Y>=0&&hit.box.GetRight()<=CanvasW+extraX+.1f&&hit.box.GetBottom()<=CanvasH+extraY+.1f&&HitTest(hit.box.X+hit.box.Width/2,hit.box.Y+hit.box.Height/2)==hit.id;check(bounds,"adapter workspace controls have bounded disjoint hit targets");}
 Viewport(1280,900);check(click(1200)&&mockRuntimeView&&!hardwareView,"mock and physical workspaces remain visibly separate");
 click(1210);click(1212);SendMessageW(h,WM_COMMAND,102,0);UpdateEdits();draw();bool rgbHit=false;for(const auto&hit:hits)rgbHit|=hit.id==40||(hit.id>=45&&hit.id<=50);
 check(mockTargetMask==2&&!ColorEditable()&&!IsWindowEnabled(edits[0])&&!rgbHit,"brightness-only target disables RGB picker presets and native edit fields");
 auto color=mockProfile.red;SetWindowTextW(edits[0],L"17");Activate(50);SendMessageW(h,WM_COMMAND,104,0);check(mockProfile.red==color&&mockProfile.effect==2,"unsupported RGB edits and Rainbow selection cannot bypass target capability filtering");
 DestroyWindow(h);fontCache.clear();paintBuffer.reset();background.Clear();GdiplusShutdown(graphicsToken);fprintf(log,"%u GUI adapter checks, %u failures. Real private worker/Win32 dispatch; NO physical initialization or lighting writes.\n",count,fail);fclose(log);return fail?1:0;
}
