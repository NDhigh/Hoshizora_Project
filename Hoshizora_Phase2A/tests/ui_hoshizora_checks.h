// Included inside RunSelfTests; all requests remain blocked by selfTest/offlineMode.
{
 auto hardware=state;auto originalAppearance=appearance;unsigned sent=submittedRequests;
 evidence={};appearance={};savedAppearance=appearance;
 for(int p=0;p<6;p++){HoshiAction(1000+p);check(page==p&&moonPage==(p==3),L"Navigation selects the matching native page");check(memcmp(&state,&hardware,sizeof(state))==0,L"Navigation preserves the complete hardware draft");}
 for(int i=0;i<100;i++){HoshiAction(1100+i%4);HoshiAction(1140+i%6);HoshiArrow(1120,1);HoshiArrow(1121,-1);}
 check(memcmp(&state,&hardware,sizeof(state))==0&&submittedRequests==sent,L"100 appearance edits cannot modify hardware settings or submit IPC");
 HoshiAction(1117);check(appearance==savedAppearance&&!appearanceDirty,L"Undo appearance restores saved visual settings only");
 HoshiAction(1102);HoshiAction(1118);check(appearance==hoshi::AppearanceSettings{},L"Reset previews the default appearance");
 unsigned rejected=blockedRequests;for(auto c:{rgb::Command::Apply,rgb::Command::MoonApply,rgb::Command::MoonFan,rgb::Command::Startup,rgb::Command::MoonSaveMemory,rgb::Command::Status})Request(c);
 check(blockedRequests==rejected+6&&submittedRequests==sent,L"Offline gate blocks all writes and status IPC");check(!evidence.attempted,L"Blocked requests never claim hardware command evidence");
 evidence.Begin(2);evidence.Complete(true,true,L"Accepted");check(evidence.accepted&&evidence.Label().find(L"optical")!=std::wstring::npos,L"Accepted service response never implies optical confirmation");evidence.Complete(false,false,L"Timeout");check(!evidence.accepted&&!evidence.replied,L"Transport failure clears command confirmation");
 auto*failure=new Job{window};failure->q.command=rgb::Command::Status;failure->success=false;SendMessageW(window,ResultMessage,0,(LPARAM)failure);check(!connected&&memcmp(&state,&hardware,sizeof(state))==0,L"Service missing/timeout preserves hardware drafts");
 failure=new Job{window};failure->q.command=rgb::Command::Status;failure->success=true;failure->r.ok=0;failure->r.settings.global.speed=999;failure->revision=editRevision;auto oldDirty=dirty;dirty=false;SendMessageW(window,ResultMessage,0,(LPARAM)failure);check(memcmp(&state,&hardware,sizeof(state))==0,L"Invalid service profile cannot replace the user's draft");dirty=oldDirty;
 // Valid parameter ranges alone must not turn a rejected status into a draft.
 for(int variant=0;variant<2;variant++){
  auto* rejectedStatus=new Job{window};rejectedStatus->q.command=rgb::Command::Status;rejectedStatus->success=true;rejectedStatus->revision=editRevision;
  rejectedStatus->r.ok=variant?1:0;rejectedStatus->r.deviceCount=variant?33:1;rejectedStatus->r.settings.ram.red=(hardware.ram.red+1)%256;dirty=false;statusReady=true;
  SendMessageW(window,ResultMessage,0,(LPARAM)rejectedStatus);
  check(memcmp(&state,&hardware,sizeof(state))==0&&!statusReady,L"Rejected or oversized Status preserves clean draft and revokes readiness");
 }
 dirty=oldDirty;last.moon.connected=1;connected=false;statusReady=true;
 check(!hoshizora::foundation::CurrentHubConnection(connected,statusReady,last.moon),L"Cached hub does not remain online after IPC loss");
 auto previousMode=controlMode;auto previousOffline=offlineMode;auto previousAttempts=connectAttempts;
 controlMode=hoshizora::foundation::ControlMode::Preview;offlineMode=true;connectAttempts=0;auto priorReady=statusReady;
 SendMessageW(window,InstallMessage,0,0);
 check(controlMode==hoshizora::foundation::ControlMode::Preview&&offlineMode&&submittedRequests==sent&&statusReady==priorReady&&connectAttempts==0,L"Explicit service-start completion leaves Preview without IPC or auto Live");
 controlMode=previousMode;offlineMode=previousOffline;connectAttempts=previousAttempts;
 connected=false;last={};last.moon.conflict=1;HoshiAction(1003);check(!busy&&submittedRequests==sent,L"Hub busy/owned-by-other-app navigation cannot reconnect implicitly");
 focus=1005;SendMessageW(window,WM_KEYDOWN,VK_RETURN,0);check(page==5,L"Keyboard Enter opens Settings through the real window handler");focus=1118;SendMessageW(window,WM_KEYDOWN,VK_SPACE,0);check(appearance==hoshi::AppearanceSettings{},L"Keyboard Space activates Reset appearance");
 auto beforeSuspend=state;auto cacheBuilds=background.BuildCount();SendMessageW(window,WM_SIZE,SIZE_MINIMIZED,0);check(cacheBuilds==background.BuildCount(),L"Minimize notification does not rebuild the background");SendMessageW(window,WM_POWERBROADCAST,PBT_APMSUSPEND,0);SendMessageW(window,WM_POWERBROADCAST,PBT_APMRESUMEAUTOMATIC,0);check(submittedRequests==sent&&memcmp(&state,&beforeSuspend,sizeof(state))==0,L"Simulated suspend/resume does not submit hardware commands or alter drafts");
 for(float dpi:{1.f,1.25f,1.5f,2.f})for(auto dimensions:{PointF(1280,720),PointF(1366,768),PointF(1280,900),PointF(1600,1000)})for(int p=0;p<6;p++){
  dpiScale=dpi;page=p;moonPage=p==3;moonTab=4;Viewport(dimensions.X*dpi,dimensions.Y*dpi);Bitmap rendered((int)(dimensions.X*dpi),(int)(dimensions.Y*dpi),PixelFormat32bppPARGB);Graphics rg(&rendered);Paint(rg);
  bool bounds=true,centers=true;for(auto&hit:hits){bounds&=hit.box.X>=0&&hit.box.Y>=0&&hit.box.GetRight()<=CanvasW+extraX+.1f&&hit.box.GetBottom()<=CanvasH+extraY+.1f;centers&=HitTest(hit.box.X+hit.box.Width/2,hit.box.Y+hit.box.Height/2)==hit.id;}
  check(bounds,L"Every HOSHIZORA page has bounded logical hit targets at 100–200% DPI");check(centers,L"Every HOSHIZORA page has non-overlapping control centers at 100–200% DPI");
 }
 Viewport(1280,720);check(scrollX==0&&scrollY==0&&scale==1.f&&extraY==0.f,L"1280x720 desktop viewport locks 100vh with zero vertical or horizontal scrollbars");
 dpiScale=2;Viewport(1110,790);check(scrollX==0&&scrollY==0&&CanvasW*scale<=1110.f+.1f&&CanvasH*scale<=790.f+.1f,L"Small high-DPI viewport fits 100vh fluidly with zero scrollbars");
 appearance=originalAppearance;background.Clear();dpiScale=1;scrollX=scrollY=0;page=2;moonPage=false;Viewport(CanvasW,CanvasH);evidence={};
}
