// Message-dispatch regression tests for retained non-Safe Live state and modal
// reentry. No service start, IPC exchange, hardware access or settings save.
#define HOSHIZORA_UI_TEST_PIPE L"\\\\.\\pipe\\HoshizoraAuthorizationFixtureUnused"
#define HOSHIZORA_UI_INTEGRATION
#define wWinMain HoshizoraOriginalEntry
#include "../src/ui.cpp"
#undef wWinMain

namespace {
int unexpectedWizards=0;
BOOL CALLBACK CloseUnexpectedWizard(HWND h,LPARAM){
 wchar_t cls[128]{};GetClassNameW(h,cls,128);
 if(wcscmp(cls,L"HoshizoraFirstRunWindow")==0){++unexpectedWizards;PostMessageW(h,WM_CLOSE,0,0);}
 return TRUE;
}
void CALLBACK ModalTimeout(HWND,UINT,UINT_PTR,DWORD){EnumThreadWindows(GetCurrentThreadId(),CloseUnexpectedWizard,0);}
}
int wmain(){
 setvbuf(stdout,nullptr,_IONBF,0);int count=0,failed=0;
 auto check=[&](bool ok,const char* text){++count;failed+=!ok;printf("%s %s\n",ok?"PASS":"FAIL",text);};
 GdiplusStartupInput init;if(GdiplusStartup(&graphicsToken,&init,nullptr)!=Ok)return 2;
 offlineMode=true;selfTest=true;auto instance=GetModuleHandleW(nullptr);
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.lpfnWndProc=WndProc;wc.lpszClassName=L"HoshizoraAuthorizationFixture";RegisterClassExW(&wc);
 HWND h=CreateWindowExW(0,wc.lpszClassName,L"Authorization fixture",WS_OVERLAPPEDWINDOW,0,0,1280,900,nullptr,nullptr,instance,nullptr);if(!h)return 3;
 using namespace hoshizora::foundation;
 rgb::Response good{};good.ok=1;good.hardwareReady=1;good.deviceCount=1;
 auto deliver=[&](const rgb::Response&r,bool success=true,bool probe=false,rgb::Command command=rgb::Command::Status){
  auto*job=new Job(h);job->r=r;job->success=success;job->probe=probe;job->q.command=command;
  SendMessageW(h,ResultMessage,0,reinterpret_cast<LPARAM>(job));
 };
 auto authorize=[&](){controlMode=ControlMode::Live;liveAuthorized=statusReady=connected=true;offlineMode=false;};
 controlMode=ControlMode::Preview;liveAuthorized=false;deliver(good);
 check(!liveAuthorized&&controlMode==ControlMode::Preview,"ordinary valid Status cannot create Live authorization");
 authorize();deliver(good);
 check(liveAuthorized==!BetaSafe&&statusReady,"ordinary valid Status retains existing consent only outside Beta Safe");
 check(connectionFacts.live==(!BetaSafe?EvidenceValue::Yes:EvidenceValue::No),"readiness display matches retained authorization");
 authorize();deliver(good,false);
 check(!liveAuthorized&&!statusReady,"transport failure revokes Live authorization and readiness");
 deliver(good);check(!liveAuthorized,"later ordinary reconnect cannot reauthorize after failure");
 for(int invalid=0;invalid<5;++invalid){
  authorize();auto r=good;
  if(invalid==0)r.version=999;
  if(invalid==1)r.ok=0;
  if(invalid==2)r.hardwareReady=0;
  if(invalid==3)r.deviceCount=0;
  if(invalid==4)r.moon.conflict=1;
  deliver(r);check(!liveAuthorized&&!statusReady,"incompatible/rejected/not-ready/no-device/conflict Status revokes authorization");
 }
 controlMode=ControlMode::Preview;liveAuthorized=false;deliver(good,true,true);
 check(liveAuthorized==!BetaSafe&&controlMode==(BetaSafe?ControlMode::Preview:ControlMode::Live),"explicit valid probe authorizes only non-Safe build");
 authorize();deliver(good,false,false,rgb::Command::Diagnostics);
 check(!liveAuthorized&&!statusReady,"Diagnostics transport failure also revokes authorization");
 // Use actual activation dispatch with selfTest disabled. A timer closes any
 // accidentally opened wizard so an unfixed build fails instead of hanging.
 offlineMode=true;selfTest=false;EnableWindow(h,FALSE);
 UINT_PTR timer=SetTimer(nullptr,0,50,ModalTimeout);
 if(!timer)return 4;
 auto start=GetTickCount64();Activate(1031);KillTimer(nullptr,timer);
 check(unexpectedWizards==0&&GetTickCount64()-start<500&&!IsWindowEnabled(h),"disabled owner rejects First-run activation without opening nested modal");
 const auto submitted=submittedRequests;Activate(1032);
 check(submittedRequests==submitted&&!requestThread,"disabled owner cannot dispatch read-only worker activation either");
 EnableWindow(h,TRUE);selfTest=true;DestroyWindow(h);
 fontCache.clear();paintBuffer.reset();background.Clear();GdiplusShutdown(graphicsToken);
 printf("GUI authorization (%s): %d checks, %d failures. Hidden window and synthetic replies only; no SCM/IPC/hardware.\n",BetaSafe?"Beta Safe":"retained non-Safe",count,failed);
 return failed?1:0;
}
