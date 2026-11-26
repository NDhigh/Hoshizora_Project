// Real GUI worker/message dispatch and a private named-pipe fixture. No SCM or hardware.
#include "../src/protocol.h"
#include <string>
std::wstring fixturePipe;
#define HOSHIZORA_UI_TEST_PIPE fixturePipe.c_str()
#define HOSHIZORA_UI_INTEGRATION
#define HOSHIZORA_BETA_SAFE
#define wWinMain HoshizoraOriginalEntry
#include "../src/ui.cpp"
#undef wWinMain

struct Fixture {
 HANDLE pipe=INVALID_HANDLE_VALUE,ready=nullptr,thread=nullptr;int mode=0;
 static bool Io(HANDLE p,bool writing,void* data,DWORD bytes){
  OVERLAPPED ov{};ov.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);DWORD got=0;
  BOOL ok=writing?WriteFile(p,data,bytes,&got,&ov):ReadFile(p,data,bytes,&got,&ov);
  if(!ok&&GetLastError()==ERROR_IO_PENDING){if(WaitForSingleObject(ov.hEvent,3000)==WAIT_OBJECT_0)ok=GetOverlappedResult(p,&ov,&got,FALSE);else{CancelIoEx(p,&ov);GetOverlappedResult(p,&ov,&got,TRUE);}}
  CloseHandle(ov.hEvent);return ok&&got==bytes;
 }
 static DWORD WINAPI Run(void* ptr){
  auto& f=*static_cast<Fixture*>(ptr);OVERLAPPED ov{};ov.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
  BOOL connected=ConnectNamedPipe(f.pipe,&ov);DWORD error=GetLastError();SetEvent(f.ready);
  if(!connected&&error==ERROR_PIPE_CONNECTED)connected=TRUE;
  if(!connected&&error==ERROR_IO_PENDING){DWORD n=0;if(WaitForSingleObject(ov.hEvent,3000)==WAIT_OBJECT_0)connected=GetOverlappedResult(f.pipe,&ov,&n,FALSE);else{CancelIoEx(f.pipe,&ov);GetOverlappedResult(f.pipe,&ov,&n,TRUE);}}
  CloseHandle(ov.hEvent);if(!connected)return 1;
  rgb::Request q{};if(!Io(f.pipe,false,&q,sizeof(q)))return 2;
  if(q.command!=rgb::Command::Status)return 3;
  if(f.mode==2){Sleep(1500);DisconnectNamedPipe(f.pipe);return 0;}
  if(f.mode==3){DisconnectNamedPipe(f.pipe);return 0;}
  rgb::Response r{};r.ok=1;if(f.mode==1)r.version=999;
  if(f.mode==4)Sleep(100);
  if(!Io(f.pipe,true,&r,sizeof(r)))return 4;
  if(f.mode!=1){BYTE ack=0;Io(f.pipe,false,&ack,1);}
  DisconnectNamedPipe(f.pipe);return 0;
 }
 bool Start(int value){mode=value;ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);pipe=CreateNamedPipeW(fixturePipe.c_str(),PIPE_ACCESS_DUPLEX|FILE_FLAG_OVERLAPPED|FILE_FLAG_FIRST_PIPE_INSTANCE,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT,1,sizeof(rgb::Response),sizeof(rgb::Request),0,nullptr);if(pipe==INVALID_HANDLE_VALUE)return false;thread=CreateThread(nullptr,0,Run,this,0,nullptr);return thread&&WaitForSingleObject(ready,2000)==WAIT_OBJECT_0;}
 bool Join(){if(!thread)return false;bool ok=WaitForSingleObject(thread,4000)==WAIT_OBJECT_0;DWORD code=99;if(ok)GetExitCodeThread(thread,&code);CloseHandle(thread);thread=nullptr;CloseHandle(ready);ready=nullptr;CloseHandle(pipe);pipe=INVALID_HANDLE_VALUE;return ok&&code==0;}
};
void Pump(){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){if(m.message!=WM_QUIT){TranslateMessage(&m);DispatchMessageW(&m);}}}
bool Idle(DWORD limit=2500){auto end=GetTickCount64()+limit;while(busy&&GetTickCount64()<end){Pump();MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);}return !busy;}
int wmain(){
 setvbuf(stdout,nullptr,_IONBF,0);int count=0,failed=0;auto check=[&](bool ok,const char*label){++count;failed+=!ok;printf("%s %s\n",ok?"PASS":"FAIL",label);};
 fixturePipe=L"\\\\.\\pipe\\HoshizoraGuiRuntime-"+std::to_wstring(GetCurrentProcessId());
 GdiplusStartupInput init;if(GdiplusStartup(&graphicsToken,&init,nullptr)!=Ok)return 2;
 offlineMode=true;page=4;auto instance=GetModuleHandleW(nullptr);WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.lpfnWndProc=WndProc;wc.lpszClassName=L"HoshizoraBeta4RuntimeFixture";RegisterClassExW(&wc);
 HWND h=CreateWindowExW(0,wc.lpszClassName,L"Beta4 runtime fixture",WS_OVERLAPPEDWINDOW,0,0,1280,900,nullptr,nullptr,instance,nullptr);if(!h)return 3;
 auto draft=state;auto n=submittedRequests;
 for(auto command:{rgb::Command::Apply,rgb::Command::Startup,rgb::Command::Rescan,rgb::Command::MoonConnect,rgb::Command::MoonApply,rgb::Command::MoonFan,rgb::Command::MoonControl,rgb::Command::MoonSaveMemory})Request(command);
 StartService();check(submittedRequests==n&&!serviceBusy&&!requestThread,"Beta Safe rejects RGB/startup/rescan/native/fan/boot/service-start paths before transport");
 // Transport gate remains closed even if caller fabricates a Live state.
 controlMode=hoshizora::foundation::ControlMode::Live;offlineMode=false;connected=liveAuthorized=statusReady=true;
 rgb::Request write{};write.command=rgb::Command::MoonFan;rgb::Response response{};check(!UiExchange(write,response,1),"lowest GUI transport gate also rejects PWM with forged Live flags");
 Request(rgb::Command::Apply);check(submittedRequests==n,"forged Live readiness cannot bypass Beta Safe write guard");
 for(int mode:{0,1,2,3,0}){
  Fixture f;check(f.Start(mode),"private pipe fixture started with first-instance ownership");
  auto begin=GetTickCount64();Request(rgb::Command::Status,{},true);check(GetTickCount64()-begin<150,"explicit readiness request returns asynchronously");
  auto submitted=submittedRequests;Request(rgb::Command::Status,{},true);check(submittedRequests==submitted,"concurrent UI request is coalesced while busy");
  check(Idle(),"bounded reply or failure returns through GUI mailbox");
  check(!liveAuthorized&&controlMode==hoshizora::foundation::ControlMode::Preview,"reply never authorizes Beta Safe Live");
  check(mode==0?connected&&connectionStage==hoshizora::foundation::ConnectionStage::NoDevice:!connected&&!statusReady,"no-device/mismatch/timeout/disconnect classified without fake readiness");
  check(f.Join(),"fixture exited and released private pipe for reconnection");
 }
 // Deliver an obsolete generation through the same mailbox used by the worker.
 auto old=std::make_unique<Job>(h);old->generation=requestGeneration-1;old->success=true;old->r.ok=1;old->r.hardwareReady=1;old->r.deviceCount=1;old->q.command=rgb::Command::Status;
 {std::lock_guard<std::mutex> lock(mailbox->lock);mailbox->reply=std::move(old);}SendMessageW(h,ResultMessage,0,0);
 check(connected&&!statusReady&&!liveAuthorized&&last.deviceCount==0,"obsolete response cannot overwrite the newer no-device readiness");
 check(memcmp(&draft,&state,sizeof(state))==0&&!evidence.attempted,"read-only lifecycle preserves hardware draft and command evidence");
 Fixture closing;check(closing.Start(4),"pending-close fixture started");Request(rgb::Command::Status,{},true);auto start=GetTickCount64();DestroyWindow(h);
 check(!mailbox&&!requestThread&&GetTickCount64()-start<2000,"close joins bounded worker and retires mailbox before HWND reuse");
 check(closing.Join(),"pending fixture releases resources after close");Pump();
 fontCache.clear();paintBuffer.reset();background.Clear();GdiplusShutdown(graphicsToken);
 printf("GUI runtime safety: %d checks, %d failures. Native hidden window + isolated pipe fixtures; no SCM mutation or hardware.\n",count,failed);return failed?1:0;
}

