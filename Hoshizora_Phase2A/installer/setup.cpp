#include "setup_core.h"
#include "uninstall_handoff.h"
#include <commctrl.h>
#include <cstdio>
#include <thread>
#include <mutex>
#include <memory>
#ifndef HOSHI_UNINSTALL
#include "payload_generated.h"
#endif

namespace {
using namespace hoshizora::setup;
HWND window{},statusControl{},desktopControl{},primary{},rollbackButton{},clearButton{},pathControl{},browseButton{},pathLabel{};
HFONT font{},titleFont{};HBRUSH background{};Context context;
bool removeMode=false,removeWorker=false,existingInstall=false,locationReady=false;
bool installBusy=false,installCompleted=false;
std::wstring startupError;UINT dpi=96;
int Px(int logical){return MulDiv(logical,(int)dpi,96);}
std::vector<Payload> package;
std::wstring ModulePath(){wchar_t p[32768]{};GetModuleFileNameW(nullptr,p,32768);return p;}
void Status(const std::wstring&text){SetWindowTextW(statusControl,text.c_str());}
void EnableActions(){bool foreign=locationReady&&!existingInstall&&Exists(context.root/MarkerName);bool recovery=!foreign&&Exists(JournalDir(context));bool installed=locationReady&&existingInstall&&Exists(context.root/MarkerName);EnableWindow(rollbackButton,!removeMode&&!recovery&&installed&&Exists(context.root/L".rollback"));EnableWindow(clearButton,!removeMode&&!recovery&&installed&&Exists(context.root/L".rollback"));if(!removeMode)SetWindowTextW(primary,recovery?L"Recover installation":context.missingRegisteredInstall?L"Repair installation":L"Install / Upgrade");}
bool Destination(){
 context.replacesVersion.clear();
 wchar_t text[32768]{};GetWindowTextW(pathControl,text,32768);fs::path root;std::wstring why;
 if(existingInstall){
  if(!NormalizeInstallRoot(text,root,why)){Status(why);return false;}
  if(!SamePath(root,context.root)){Status(L"An installation already exists. Uninstall it before choosing another location.");return false;}
 }else{
  if(SelectInstallDestination(text,root,why)==DestinationChoice::Blocked){Status(why);return false;}
  Status(why);
 }
 context.root=root;EnableActions();SeparateDestination separate;auto choice=ProposeSeparateInstallation(context,separate,why);
 if(choice!=SeparateChoice::NotNeeded){Status(why);return choice!=SeparateChoice::Blocked;}
 if(Exists(JournalDir(context)))Status(L"An interrupted installation is recorded here. Recover installation validates the saved transaction before restoring it. No new installation runs until you choose Install again.");return true;
}
bool ConfirmSeparateInstallation(){
 SeparateDestination separate;std::wstring why;auto choice=ProposeSeparateInstallation(context,separate,why);
 if(choice==SeparateChoice::NotNeeded)return true;if(choice==SeparateChoice::Blocked){Status(why);return false;}
 const auto existingBeta=BetaNumber(separate.version);
 const bool replaceable=existingBeta&&existingBeta<BetaNumber(Version);
 auto question=L"Existing installation ("+separate.version+L"):\r\n"+separate.occupied.wstring()+L"\r\n\r\n";
 question+=replaceable?L"Yes: replace this beta with Beta 10 in the same folder. The old beta and its rollback copy will be removed after success; a failed installation restores them.\r\n\r\nNo: keep the old beta and install separately at:\r\n":L"Install Beta 10 separately at:\r\n";
 question+=separate.proposed.wstring()+L"\r\n\r\nPreferences and other files are kept. Cancel makes no changes.";
 installBusy=true;int answer=MessageBoxW(window,question.c_str(),L"Upgrade existing HOSHIZORA",(replaceable?MB_YESNOCANCEL:MB_OKCANCEL)|MB_DEFBUTTON1|MB_ICONQUESTION);installBusy=false;
 if(answer==IDCANCEL){Status(L"Installation cancelled. Existing files and registration were kept.");return false;}
 if(replaceable&&answer==IDYES){context.replacesVersion=separate.version;return true;}
 if((replaceable&&answer!=IDNO)||(!replaceable&&answer!=IDOK))return false;

 context.root=separate.proposed;SetWindowTextW(pathControl,context.root.parent_path().c_str());return Destination();
}
void Browse(){
 IFileOpenDialog*dialog=nullptr;if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){Status(L"The folder picker is unavailable. You can enter a folder path directly.");return;}
 DWORD options=0;dialog->GetOptions(&options);dialog->SetOptions(options|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR);dialog->SetTitle(L"Choose a parent folder; Setup adds Hoshizora");dialog->SetOkButtonLabel(L"Use this parent");
 fs::path initial=context.root.parent_path();while(!initial.empty()&&!Exists(initial))initial=initial.parent_path();IShellItem*folder=nullptr;
 if(!initial.empty()&&SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(),nullptr,IID_PPV_ARGS(&folder)))){dialog->SetFolder(folder);folder->Release();}
 if(SUCCEEDED(dialog->Show(window))){IShellItem*item=nullptr;if(SUCCEEDED(dialog->GetResult(&item))){PWSTR path=nullptr;if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){SetWindowTextW(pathControl,path);CoTaskMemFree(path);Destination();}item->Release();}}dialog->Release();
}
bool Dependencies(std::wstring&text){
 SYSTEM_INFO system{};GetNativeSystemInfo(&system);if(system.wProcessorArchitecture!=PROCESSOR_ARCHITECTURE_AMD64){text=L"This beta requires Windows x64 (AMD64).";return false;}
 HMODULE gdip=LoadLibraryExW(L"gdiplus.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!gdip){text=L"A required Windows graphics component is unavailable.";return false;}FreeLibrary(gdip);
 text=Exists(JournalDir(context))?L"An interrupted installation is recorded here.\r\nRecover installation validates the saved transaction before restoring it.":context.missingRegisteredInstall?L"Windows still lists HOSHIZORA at this path, but the application folder is missing or empty.\r\nClick Repair installation to restore its app files here.":existingInstall?L"HOSHIZORA is installed in this folder. Upgrades keep this location.\r\nTo choose another drive, uninstall this copy first.":L"Choose any parent folder on a local drive.\r\nSetup creates a Hoshizora subfolder there for the application files.";
 text+=L"\r\n\r\nThis beta installs the app for your Windows account.\r\nLighting service setup is not included in this beta.";return true;
}
bool Payloads(std::wstring&error){
#ifndef HOSHI_UNINSTALL
 for(const auto&entry:EmbeddedPayloads){HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(entry.resource),RT_RCDATA);HGLOBAL loaded=r?LoadResource(nullptr,r):nullptr;auto*data=loaded?static_cast<const unsigned char*>(LockResource(loaded)):nullptr;DWORD size=r?SizeofResource(nullptr,r):0;if(!data||!size){error=L"Embedded payload is missing or unreadable.";return false;}Payload p;p.name=entry.name;p.bytes.assign(data,data+size);p.sha256=entry.sha256;if(Hash(p.bytes)!=p.sha256){error=L"Embedded payload checksum mismatch.";return false;}package.push_back(std::move(p));}
 return true;
#else
 (void)error;return true;
#endif
}
bool ConfirmInstallOverwrite(){
 context.confirmedIdenticalOverwrite=false;
 const bool identical=IdenticalUnregisteredCopy(context.root,package);
 Context probe=context;probe.confirmedIdenticalOverwrite=identical;
 std::wstring why;if(!Preflight(probe,package,why)){Status(why);return false;}
 if(!context.replacesVersion.empty()||(!identical&&!Exists(context.root/MarkerName)))return true;
 std::wstring question=L"Destination:\r\n"+context.root.wstring()+L"\r\n\r\n";
 question+=identical?L"A matching copy of this app is already here. Overwrite its app files and register this installation?":L"HOSHIZORA is already installed here. Replace its app files with this package?";
 question+=L"\r\n\r\nFiles:\r\n";for(const auto&p:package)question+=p.name+L"\r\n";
 question+=L"\r\nOther files, preferences and lighting profiles will be kept. Cancel makes no changes.";
 if(MessageBoxW(window,question.c_str(),L"Confirm overwrite / reinstall",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDOK){Status(L"Installation cancelled. No files or registration were changed.");return false;}
 context.confirmedIdenticalOverwrite=identical;return true;
}
bool StartRemovalCopy(){
 RemovalHandoff handoff;std::wstring why;bool ready=LaunchRemovalHelper(context,ModulePath(),handoff,why);if(!ready)Status(why);return ready;
}
void RecoverSelectedInstallation(){
 installBusy=true;
 const auto question=L"Recover the interrupted installation at:\r\n"+context.root.wstring()+L"\r\n\r\nSetup validates the saved transaction and restores its previous app files and registration. Unrecognized changes block recovery. Cancel makes no changes.";
 if(MessageBoxW(window,question.c_str(),L"Recover HOSHIZORA installation",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDOK){installBusy=false;Status(L"Recovery cancelled. No files or registration were changed.");return;}
 auto result=RecoverTransaction(context);installBusy=false;
 if(result.ok){
  std::wstring why;locationReady=ResolveSetupLocation(context,existingInstall,why);
  SetWindowTextW(pathLabel,existingInstall?L"Installation folder":L"Parent folder (Setup adds Hoshizora)");
  const auto shown=existingInstall?context.root:context.root.parent_path();SetWindowTextW(pathControl,shown.c_str());
  SendMessageW(pathControl,EM_SETREADONLY,existingInstall||!locationReady,0);EnableWindow(browseButton,locationReady&&!existingInstall);EnableWindow(primary,locationReady);
  if(!locationReady)result.detail+=L"\r\n"+why;
 }
 EnableActions();Status(result.detail);
}
#include "setup_progress.h"
LRESULT CALLBACK WndProc(HWND h,UINT msg,WPARAM w,LPARAM l){
 switch(msg){
 case WM_CREATE:{window=h;SetWindowTextW(h,removeMode?L"Uninstall HOSHIZORA Beta 10":L"HOSHIZORA Setup - Beta 10");
  dpi=GetDpiForWindow(h);font=CreateFontW(-Px(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");titleFont=CreateFontW(-Px(28),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");background=CreateSolidBrush(RGB(12,18,36));
  auto add=[&](const wchar_t*cls,const wchar_t*label,DWORD style,int x,int y,int width,int height,int id){HWND child=CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,Px(x),Px(y),Px(width),Px(height),h,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);SendMessageW(child,WM_SETFONT,(WPARAM)font,TRUE);return child;};
  auto title=add(L"STATIC",L"HOSHIZORA",0,28,24,600,42,0);SendMessageW(title,WM_SETFONT,(WPARAM)titleFont,TRUE);add(L"STATIC",removeMode?L"Remove the app; keep your preferences and lighting profiles.":L"One Universe. Every Light.",0,30,72,620,30,0);
  pathLabel=add(L"STATIC",removeMode&&!locationReady?L"Opened uninstaller location (not a validated installation)":(removeMode||existingInstall?L"Installation folder":L"Parent folder (Setup adds Hoshizora)"),0,30,120,620,24,0);
  const auto shownRoot=removeMode&&!locationReady?fs::path(ModulePath()).parent_path():(!removeMode&&!existingInstall?context.root.parent_path():context.root);
  pathControl=add(L"EDIT",shownRoot.c_str(),WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP,30,151,removeMode?620:505,34,11);SendMessageW(pathControl,EM_SETLIMITTEXT,240,0);
  browseButton=add(L"BUTTON",L"Browse...",BS_PUSHBUTTON|WS_TABSTOP,547,151,103,34,12);
  if(removeMode)ShowWindow(browseButton,SW_HIDE);
  if(removeMode||existingInstall||!locationReady){SendMessageW(pathControl,EM_SETREADONLY,TRUE,0);EnableWindow(browseButton,FALSE);}
  std::wstring dependencies;bool supported=Dependencies(dependencies);if(!locationReady)dependencies=startupError;if(removeMode&&locationReady)dependencies=context.unregisteredRemoval?L"Windows registration was not found. This folder's manifest and app files were verified.\r\n\r\nOnly this verified copy will be removed. Your lighting profiles and preferences stay on this PC.":L"Only this installation's application files and shortcuts will be removed.\r\n\r\nYour lighting profiles and preferences stay on this PC.";
  statusControl=add(L"STATIC",dependencies.c_str(),0,30,210,620,135,0);
  desktopControl=add(L"BUTTON",L"Create a Desktop shortcut",BS_AUTOCHECKBOX|WS_TABSTOP,30,363,310,30,10);if(removeMode)ShowWindow(desktopControl,SW_HIDE);
  if(existingInstall&&Exists(context.desktop/L"Hoshizora Beta 10.lnk")&&LinkOwned(context.desktop/L"Hoshizora Beta 10.lnk",context.root/L"Hoshizora.exe")){context.desktopShortcut=true;SendMessageW(desktopControl,BM_SETCHECK,BST_CHECKED,0);}
  primary=add(L"BUTTON",removeMode?L"Uninstall":context.missingRegisteredInstall?L"Repair installation":L"Install / Upgrade",BS_DEFPUSHBUTTON|WS_TABSTOP,30,422,170,38,1);EnableWindow(primary,supported&&locationReady);
  rollbackButton=add(L"BUTTON",L"Roll back",BS_PUSHBUTTON|WS_TABSTOP,213,422,120,38,2);clearButton=add(L"BUTTON",L"Keep this version",BS_PUSHBUTTON|WS_TABSTOP,346,422,170,38,3);add(L"BUTTON",L"Close",BS_PUSHBUTTON|WS_TABSTOP,530,422,120,38,4);EnableActions();if(removeMode){ShowWindow(rollbackButton,SW_HIDE);ShowWindow(clearButton,SW_HIDE);}else if(locationReady&&!existingInstall)Destination();return 0;}
 case WM_COMMAND:{int id=LOWORD(w);if(id==4){if(!installBusy)DestroyWindow(h);return 0;}if(installBusy&&id!=1)return 0;if(id==11&&HIWORD(w)==EN_CHANGE&&statusControl&&locationReady&&!existingInstall&&!removeMode){Destination();return 0;}if(HIWORD(w)!=BN_CLICKED)return 0;if(id==12&&!existingInstall&&!removeMode&&locationReady){Browse();return 0;}
  if(id==1){if(installBusy||installCompleted||!IsWindowEnabled(h))return 0;if(removeMode){
   // A modal confirmation pumps messages. Guard removal just like install,
   // including Cancel, so a nested click cannot recurse into another dialog.
   installBusy=true;struct RemovalGuard{~RemovalGuard(){installBusy=false;}} removalGuard;
   if(MessageBoxW(h,L"Remove this HOSHIZORA installation and its shortcuts? Your preferences and lighting profiles will be kept.",L"Uninstall HOSHIZORA",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDOK)return 0;if(!removeWorker){if(StartRemovalCopy())DestroyWindow(h);return 0;}if(Exists(JournalDir(context))){auto recovered=RecoverTransaction(context);if(!recovered.ok){Status(recovered.detail);return 0;}}std::wstring why;if(!ValidateRemovalTarget(context,ModulePath(),true,why,context.root)){Status(why);return 0;}auto result=Uninstall(context);Status(result.detail);if(result.ok){DestroyWindow(h);}return 0;}
   if(!locationReady||!Destination()||!ConfirmSeparateInstallation())return 0;if(Exists(JournalDir(context))){RecoverSelectedInstallation();return 0;}std::wstring error;if(package.empty()&&!Payloads(error)){Status(error);return 0;}context.desktopShortcut=SendMessageW(desktopControl,BM_GETCHECK,0,0)==BST_CHECKED;installBusy=true;if(!ConfirmInstallOverwrite()){installBusy=false;return 0;}EnableWindow(primary,FALSE);if(!BeginInstall())EnableWindow(primary,TRUE);return 0;}
  if(id==2&&IsWindowEnabled(rollbackButton)&&Destination()&&MessageBoxW(h,L"Restore the previous app version? Your lighting profiles are kept.",L"Roll back HOSHIZORA",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)==IDOK){auto r=Rollback(context);Status(r.detail);EnableActions();}
  if(id==3&&IsWindowEnabled(clearButton)&&Destination()&&MessageBoxW(h,L"Remove the previous app version backup and keep this version?",L"Keep this version",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)==IDOK){auto r=AcceptUpgrade(context);Status(r.detail);EnableActions();}return 0;}
 case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:SetTextColor((HDC)w,RGB(224,232,253));SetBkColor((HDC)w,RGB(12,18,36));return (LRESULT)background;
 case WM_ERASEBKGND:{RECT r{};GetClientRect(h,&r);FillRect((HDC)w,&r,background);return 1;}
 case InstallProgressMessage:RefreshInstallProgress(w);return 0;
 case InstallAutoCloseMessage:if(installCompleted&&!installBusy&&w==installGeneration)DestroyWindow(h);return 0;
 case WM_CLOSE:if(!installBusy)DestroyWindow(h);return 0;
 case WM_DESTROY:installJob.reset();CloseInstallProgress();DeleteObject(font);DeleteObject(titleFont);DeleteObject(background);PostQuitMessage(0);return 0;
 }return DefWindowProcW(h,msg,w,l);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int show){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);SetDllDirectoryW(L"");SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_USER_DIRS);CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);context=UserContext();
#ifdef HOSHI_UNINSTALL
 removeMode=true;int count=0;LPWSTR*args=CommandLineToArgvW(GetCommandLineW(),&count);DWORD parentPid=0;std::wstring readyName;fs::path helperRoot;
 if(count==7&&!wcscmp(args[1],L"--remove-after")&&!wcscmp(args[3],L"--ready")&&!wcscmp(args[5],L"--install-root")){wchar_t*end=nullptr;unsigned long pid=wcstoul(args[2],&end,10);readyName=args[4];if(!end||*end||!pid||pid==GetCurrentProcessId()||readyName.rfind(L"Local\\Hoshizora-UninstallReady-",0)!=0){LocalFree(args);CoUninitialize();return 2;}parentPid=pid;helperRoot=args[6];removeWorker=true;}
 else if(count!=1){LocalFree(args);CoUninitialize();return 2;}LocalFree(args);
 locationReady=ValidateRemovalTarget(context,ModulePath(),removeWorker,startupError,helperRoot);existingInstall=locationReady;
 if(removeWorker){
  if(!locationReady){CoUninitialize();return 2;}
  if(!WaitForRemovalParent(context,ModulePath(),parentPid,readyName,startupError)){CoUninitialize();return 3;}
 }
#else
 locationReady=ResolveSetupLocation(context,existingInstall,startupError);
#endif
 WNDCLASSEXW c{};c.cbSize=sizeof c;c.hInstance=instance;c.lpszClassName=L"HoshizoraBetaSetup";c.lpfnWndProc=WndProc;c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));c.hIconSm=c.hIcon;if(!RegisterClassExW(&c)){CoUninitialize();return 1;}dpi=GetDpiForSystem();DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;RECT frame{0,0,Px(680),Px(486)};AdjustWindowRectExForDpi(&frame,style,FALSE,0,dpi);HWND h=CreateWindowExW(0,c.lpszClassName,L"HOSHIZORA Setup - 0.2.0 Beta 10",style,CW_USEDEFAULT,CW_USEDEFAULT,frame.right-frame.left,frame.bottom-frame.top,nullptr,nullptr,instance,nullptr);if(!h){CoUninitialize();return 1;}
 ShowWindow(h,show);UpdateWindow(h);
 if(removeWorker){
  std::wstring why;
  if(ValidateRemovalTarget(context,ModulePath(),true,why,context.root)){
   auto r=Uninstall(context);Status(r.detail);
   if(r.ok){DestroyWindow(h);}else{ShowWindow(h,SW_SHOWNORMAL);SetForegroundWindow(h);}
  }else{Status(why);EnableWindow(primary,FALSE);ShowWindow(h,SW_SHOWNORMAL);SetForegroundWindow(h);}
 }
 MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(!IsDialogMessageW(h,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}CoUninitialize();return (int)msg.wParam;
}
