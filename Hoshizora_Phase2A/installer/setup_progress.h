// Included by setup.cpp after the main UI globals. No service/hardware code.
constexpr UINT InstallProgressMessage=WM_APP+30,InstallAutoCloseMessage=WM_APP+31;
struct InstallJob {
 HWND owner{};UINT_PTR generation=0;Context settings;std::vector<Payload> payload;
 std::mutex mutex;std::thread worker;std::wstring phase=L"Preparing installation",file;
 std::vector<std::wstring> lines;unsigned done=0,total=1;bool finished=false;Result result;
 ~InstallJob(){if(worker.joinable())worker.join();}
};
std::unique_ptr<InstallJob> installJob;
UINT_PTR installGeneration=0;
HWND progressWindow{},progressLabel{},progressBar{},progressFiles{};
std::vector<std::wstring> lastInstallProgress;
void ProgressChanged(void*opaque,const wchar_t*phase,const wchar_t*file,unsigned done,unsigned total)noexcept{
 auto*j=static_cast<InstallJob*>(opaque);
 try{
  {std::lock_guard<std::mutex> lock(j->mutex);j->phase=phase;j->file=file;j->done=done;j->total=std::max(1u,total);
   std::wstring row=phase;if(file&&*file)row+=L": "+std::wstring(file);
   if(j->lines.empty()||j->lines.back()!=row){if(j->lines.size()==64)j->lines.erase(j->lines.begin());j->lines.push_back(std::move(row));}}
  PostMessageW(j->owner,InstallProgressMessage,j->generation,0);
 }catch(...){/* Progress allocation failure must not affect file transaction. */}
}
LRESULT CALLBACK ProgressProc(HWND h,UINT msg,WPARAM w,LPARAM l){
 if(msg==WM_CLOSE)return 0;
 if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLORLISTBOX){SetTextColor((HDC)w,RGB(224,232,253));SetBkColor((HDC)w,RGB(12,18,36));return (LRESULT)background;}
 if(msg==WM_ERASEBKGND){RECT r{};GetClientRect(h,&r);FillRect((HDC)w,&r,background);return 1;}
 return DefWindowProcW(h,msg,w,l);
}
void CloseInstallProgress(){
 if(progressWindow)DestroyWindow(progressWindow);progressWindow=progressLabel=progressBar=progressFiles=nullptr;
}
bool OpenInstallProgress(){
 INITCOMMONCONTROLSEX controls{sizeof controls,ICC_PROGRESS_CLASS};InitCommonControlsEx(&controls);
 WNDCLASSW wc{};wc.lpfnWndProc=ProgressProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"HoshizoraInstallProgress";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&wc);
 RECT owner{};GetWindowRect(window,&owner);RECT r{0,0,Px(540),Px(292)};DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU;AdjustWindowRectExForDpi(&r,style,FALSE,WS_EX_DLGMODALFRAME,dpi);
 int width=r.right-r.left,height=r.bottom-r.top;
 progressWindow=CreateWindowExW(WS_EX_DLGMODALFRAME,wc.lpszClassName,L"Installing HOSHIZORA",style,owner.left+((owner.right-owner.left)-width)/2,owner.top+((owner.bottom-owner.top)-height)/2,width,height,window,nullptr,wc.hInstance,nullptr);
 if(!progressWindow)return false;
 EnableMenuItem(GetSystemMenu(progressWindow,FALSE),SC_CLOSE,MF_BYCOMMAND|MF_GRAYED);
 auto add=[&](const wchar_t*cls,const wchar_t*text,DWORD childStyle,int x,int y,int w,int ht,int id){auto c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|childStyle,Px(x),Px(y),Px(w),Px(ht),progressWindow,(HMENU)(INT_PTR)id,wc.hInstance,nullptr);SendMessageW(c,WM_SETFONT,(WPARAM)font,TRUE);return c;};
 progressLabel=add(L"STATIC",L"Preparing installation...",SS_LEFT,20,18,500,48,201);
 progressBar=add(PROGRESS_CLASSW,L"",PBS_SMOOTH,20,78,500,22,202);
 progressFiles=add(L"LISTBOX",L"",WS_BORDER|WS_VSCROLL|LBS_NOINTEGRALHEIGHT,20,116,500,112,203);
 for(const auto&p:package)SendMessageW(progressFiles,LB_ADDSTRING,0,(LPARAM)p.name.c_str());
 add(L"STATIC",L"Please wait. Setup closes automatically after a successful install.",SS_LEFT,20,246,500,40,204);
 if(!progressLabel||!progressBar||!progressFiles){CloseInstallProgress();return false;}
 const bool visible=IsWindowVisible(window)!=FALSE;EnableWindow(window,FALSE);ShowWindow(progressWindow,visible?SW_SHOWNORMAL:SW_HIDE);UpdateWindow(progressWindow);return true;
}
bool BeginInstall(){
 lastInstallProgress.clear();
 if(!OpenInstallProgress()){Status(L"Could not open installation progress. No files were changed.");installBusy=false;return false;}
 try{
  installJob=std::make_unique<InstallJob>();auto*j=installJob.get();j->owner=window;j->generation=++installGeneration;j->settings=context;j->payload=package;j->settings.progressUser=j;j->settings.progress=ProgressChanged;
  j->worker=std::thread([j]{
   HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);Result result;
   try{result=SUCCEEDED(com)?Install(j->settings,j->payload):Result{false,L"Cannot initialize installation components. No files were changed."};}
   catch(...){result={false,L"Installation was interrupted. Recovery data, if present, is retained for retry."};}
   if(SUCCEEDED(com))CoUninitialize();
   {std::lock_guard<std::mutex> lock(j->mutex);j->result=std::move(result);j->finished=true;}
   PostMessageW(j->owner,InstallProgressMessage,j->generation,0);
  });return true;
 }catch(...){installJob.reset();CloseInstallProgress();EnableWindow(window,TRUE);installBusy=false;Status(L"Could not start installation. No files were changed.");return false;}
}
void RefreshInstallProgress(UINT_PTR generation){
 if(!installJob||installJob->generation!=generation)return;
 bool finished=false;Result result;std::wstring label;unsigned done=0,total=1;std::vector<std::wstring> lines;
 {std::lock_guard<std::mutex> lock(installJob->mutex);finished=installJob->finished;result=installJob->result;label=installJob->phase;if(!installJob->file.empty())label+=L"\r\n"+installJob->file;done=installJob->done;total=installJob->total;lines=installJob->lines;}
 if(progressWindow){SetWindowTextW(progressLabel,label.c_str());SendMessageW(progressBar,PBM_SETRANGE32,0,total);SendMessageW(progressBar,PBM_SETPOS,done,0);SendMessageW(progressFiles,WM_SETREDRAW,FALSE,0);SendMessageW(progressFiles,LB_RESETCONTENT,0,0);for(const auto&row:lines)SendMessageW(progressFiles,LB_ADDSTRING,0,(LPARAM)row.c_str());if(!lines.empty())SendMessageW(progressFiles,LB_SETTOPINDEX,lines.size()-1,0);SendMessageW(progressFiles,WM_SETREDRAW,TRUE,0);InvalidateRect(progressFiles,nullptr,TRUE);}
 if(!finished)return;
 installJob.reset();lastInstallProgress=std::move(lines);CloseInstallProgress();EnableWindow(window,TRUE);context.confirmedIdenticalOverwrite=false;context.replacesVersion.clear();installBusy=false;
 Status(result.detail);
 if(result.ok){installCompleted=true;existingInstall=true;context.missingRegisteredInstall=false;PostMessageW(window,InstallAutoCloseMessage,generation,0);}
 else {EnableWindow(primary,TRUE);EnableActions();SetForegroundWindow(window);SetFocus(primary);}
}
