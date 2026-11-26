// Real Win32 event dispatch and production UI/runtime; in-memory device sinks.
#define wWinMain HoshizoraEmbeddedGuiEntry
#include "../src/ui.cpp"
#undef wWinMain
#include <fstream>
#include <iostream>
int wmain(int argc,wchar_t**argv){
 if(argc!=2)return 2;FILE* log=_wfopen(argv[1],L"wb");if(!log)return 3;
 auto lineOut=[&](const std::string&s){fwrite(s.data(),1,s.size(),log);fputc('\n',log);fflush(log);};
 int failures=0,checks=0;auto check=[&](bool ok,const char*name){++checks;if(!ok)++failures;lineOut(std::string("{\"result\":\"")+(ok?"PASS":"FAIL")+"\",\"check\":\""+name+"\"}");};
 selfTest=true;offlineMode=true;launchSafePreview=true;page=2;moonPage=false;dpiScale=1;
 GdiplusStartupInput init;GdiplusStartup(&graphicsToken,&init,nullptr);
 WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=WndProc;cls.lpszClassName=L"HoshizoraBeta5GuiE2E";RegisterClassW(&cls);
 HWND h=CreateWindowExW(0,cls.lpszClassName,L"HOSHIZORA Beta5 GUI mock integration",WS_OVERLAPPEDWINDOW,0,0,1320,980,nullptr,nullptr,cls.hInstance,nullptr);
 if(!h){fclose(log);return 4;}Layout();Viewport(1280,900);
 {
 Bitmap bitmap(1280,900,PixelFormat32bppARGB);Graphics graphics(&bitmap);
 auto click=[&](int id){Paint(graphics);for(const auto&hit:hits)if(hit.id==id){int x=static_cast<int>(offsetX+(hit.box.X+hit.box.Width/2)*scale),y=static_cast<int>(offsetY+(hit.box.Y+hit.box.Height/2)*scale);SendMessageW(h,WM_LBUTTONDOWN,0,MAKELPARAM(x,y));SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(x,y));return true;}return false;};
 const auto hardwareDraft=state;const auto beforeSubmitted=submittedRequests;const auto beforeEvidence=evidence.attempted;
 check(click(1200)&&mockRuntimeView,"mouse opens mock lighting editor");
 check(click(1213)&&click(1214)&&mockTargetMask==31,"mouse selects all five targets");
 SendMessageW(h,WM_COMMAND,101,0);check(mockProfile.effect==1,"menu selection dispatch selects Static");
 SetWindowTextW(edits[0],L"37");SetWindowTextW(edits[1],L"83");SetWindowTextW(edits[2],L"149");
 check(mockProfile.red==37&&mockProfile.green==83&&mockProfile.blue==149,"native RGB edit notifications update mock profile");
 check(click(1250),"mouse starts production mock runtime");Sleep(130);click(1252);auto s=mockRuntime.Inspect();
 check(s.correlationId&&s.devices[0].commands&&s.devices[1].commands&&s.devices[2].commands,"GUI request accepted by three compatible adapters");
 check(!s.devices[3].commands&&!s.devices[4].commands,"unsupported and ownership conflict targets emit no command");
 check(mockProfile.brightness==80&&s.devices[0].output.bytes[0]==30&&s.devices[0].output.bytes[1]==66&&s.devices[0].output.bytes[2]==119,"Static RGB37,83,149 at default80percent expected30,66,119 equals actual");
 check(s.devices[1].output.kind==hoshizora::OutputKind::DiscreteBrightness,"Brightness-only sink receives discrete output not RGB");
 bool stages[6]{};for(const auto&t:s.trace){check(t.correlationId==s.correlationId,"trace retains request correlation");const char*names[]{"ApplicationRequest","EffectFrame","CapabilityTranslate","RegistryResolve","AdapterSubmit","MockOutput"};for(int i=0;i<6;i++)if(t.stage==names[i])stages[i]=true;
  lineOut("{\"correlation\":"+std::to_string(t.correlationId)+",\"sequence\":"+std::to_string(t.sequence)+",\"device\":"+std::to_string(t.device)+",\"stage\":\""+t.stage+"\"}");}
 check(std::all_of(std::begin(stages),std::end(stages),[](bool b){return b;}),"one GUI request traverses all six pipeline stages");
 auto exportOutput=[&](const char*scenario){auto snap=mockRuntime.Inspect();for(size_t i=0;i<5;i++){const auto&d=snap.devices[i];std::string row="{\"scenario\":\""+std::string(scenario)+"\",\"correlation\":"+std::to_string(snap.correlationId)+",\"device\":"+std::to_string(i)+",\"commands\":"+std::to_string(d.commands)+",\"kind\":"+std::to_string(static_cast<int>(d.output.kind))+",\"actual\":[";for(size_t j=0;j<d.output.count;j++){if(j)row+=",";row+=std::to_string(d.output.bytes[j]);}lineOut(row+"]}");}};exportOutput("static RGB37,83,149 brightness80 expected A[30,66,119]");
 SendMessageW(h,WM_COMMAND,104,0);click(1250);Sleep(130);s=mockRuntime.Inspect();check(s.devices[1].plan.support==hoshizora::Support::Unsupported,"GUI Rainbow blocked on brightness-only target");
 SendMessageW(h,WM_COMMAND,102,0);click(1250);Sleep(280);s=mockRuntime.Inspect();check(s.devices[1].plan.support==hoshizora::Support::Adapted,"GUI Breath adapted to dimmer");exportOutput("Breath adapted");
 click(1220);auto disconnected=mockRuntime.Inspect().devices[0].commands;Sleep(140);check(mockRuntime.Inspect().devices[0].commands==disconnected,"GUI disconnect is a command barrier");
 click(1220);Sleep(140);check(mockRuntime.Inspect().devices[0].commands==disconnected,"GUI reconnect requires explicit Start");
 click(1240);click(1250);Sleep(140);check(mockRuntime.Inspect().devices[4].commands>0,"GUI resolves conflict then explicitly starts E");
 click(1251);auto stopped=mockRuntime.Inspect();Sleep(140);check(!stopped.workerActive&&stopped.acceptedCommands==mockRuntime.Inspect().acceptedCommands,"GUI Stop joins worker and prevents further output");
 check(std::memcmp(&hardwareDraft,&state,sizeof state)==0,"mock operations preserve complete production settings draft");
 check(submittedRequests==beforeSubmitted&&evidence.attempted==beforeEvidence,"mock output does not claim hardware command evidence or IPC");
 for(auto size:{PointF(1280,900),PointF(1920,1080),PointF(1200,1600)}){Viewport(size.X,size.Y);Paint(graphics);bool ok=true;for(const auto&hit:hits)ok&=hit.box.X>=0&&hit.box.Y>=0&&hit.box.GetRight()<=CanvasW+extraX+.1f&&hit.box.GetBottom()<=CanvasH+extraY+.1f&&HitTest(hit.box.X+hit.box.Width/2,hit.box.Y+hit.box.Height/2)==hit.id;check(ok,"mock layout bounds and unique hit targets");}
 }
 DestroyWindow(h);fontCache.clear();paintBuffer.reset();background.Clear();GdiplusShutdown(graphicsToken);
 lineOut("{\"checks\":"+std::to_string(checks)+",\"failures\":"+std::to_string(failures)+",\"scope\":\"real Win32 GUI dispatch, mock adapters, no physical writes\"}");fclose(log);std::cout<<checks<<" checks, "<<failures<<" failures\n";return failures?1:0;
}
