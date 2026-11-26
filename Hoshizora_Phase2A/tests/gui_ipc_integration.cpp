// Real GUI handlers and worker over a real named pipe to the isolated --mock process.
// No command-line pipe override or test switch is exposed by the production GUI.
#define HOSHIZORA_UI_INTEGRATION
#define wWinMain HoshizoraOriginalEntry
#include "../src/ui.cpp"
#undef wWinMain
#include <cstdio>
bool PumpUntilIdle(DWORD limit){ULONGLONG end=GetTickCount64()+limit;while(busy&&GetTickCount64()<end){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);}return !busy;}
int wmain(int argc,wchar_t**argv){
 setvbuf(stdout,nullptr,_IONBF,0);
 int count=0,failed=0;auto check=[&](bool ok,const char*label){++count;failed+=!ok;printf("%s %s\n",ok?"PASS":"FAIL",label);};
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);GdiplusStartupInput init;if(GdiplusStartup(&graphicsToken,&init,nullptr)!=Ok)return 2;
 offlineMode=true;selfTest=false;page=4;HINSTANCE instance=GetModuleHandleW(nullptr);WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.lpfnWndProc=WndProc;wc.lpszClassName=L"HoshizoraGuiIpcTest";RegisterClassExW(&wc);
 HWND h=CreateWindowExW(0,wc.lpszClassName,L"Isolated GUI IPC integration",WS_OVERLAPPEDWINDOW,0,0,1280,900,nullptr,nullptr,instance,nullptr);if(!h)return 3;
 auto draft=state;unsigned before=submittedRequests;Request(rgb::Command::Status);Request(rgb::Command::Apply);check(submittedRequests==before&&!busy,"Preview performs zero pipe submissions");
 offlineMode=false;controlMode=hoshizora::foundation::ControlMode::Live;Request(rgb::Command::Status);check(PumpUntilIdle(3000),"real GUI worker returns through Windows message queue");
 check(connected&&last.ok==1&&last.hardwareReady==0&&last.deviceCount==0,"real mock service reports no devices and not ready");
 check(connectionStage==hoshizora::foundation::ConnectionStage::NoDevice&&!statusReady&&!liveAuthorized,"no-device response cannot grant control");
 check(!evidence.attempted,"read-only integration does not claim lighting applied");
 before=submittedRequests;Request(rgb::Command::Apply);Request(rgb::Command::MoonFan);check(submittedRequests==before,"not-ready state blocks lighting and PWM submissions");
 page=1;Layout();{Bitmap frame(1280,900,PixelFormat32bppPARGB);Graphics g(&frame);Paint(g);}check(!busy,"no-device Devices page renders without adapter initialization");
 if(argc>1){screenshot=argv[1];check(SaveScreenshot(),"native no-device frame captured from real GUI rendering");screenshot.clear();}
 rgb::Request q{};q.command=rgb::Command::Stop;rgb::Response reply{};check(rgb::Exchange(q,reply,2000,rgb::MockPipeName)&&reply.ok,"stop only isolated mock process through mock pipe");
 Request(rgb::Command::Status);check(PumpUntilIdle(3000)&&!connected&&!statusReady,"missing service is bounded and revokes readiness");
 check(memcmp(&draft,&state,sizeof(state))==0,"readiness transitions preserve hardware draft");
 DestroyWindow(h);fontCache.clear();paintBuffer.reset();background.Clear();GdiplusShutdown(graphicsToken);
 printf("GUI IPC integration: %d checks, %d failures. Real hidden Win32 GUI worker + mock service process; NO live hardware.\n",count,failed);return failed?1:0;
}
