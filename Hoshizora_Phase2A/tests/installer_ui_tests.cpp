#include "../installer/setup_core.h"
#include <cstdio>
static unsigned fixturePrompts=0;
static int fixtureAnswer=IDCANCEL;
static bool fixtureReentrant=false;
int WINAPI FixtureMessageBox(HWND owner,LPCWSTR,LPCWSTR,UINT){
 ++fixturePrompts;
 if(fixtureReentrant)SendMessageW(owner,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 return fixtureAnswer;
}
#define MessageBoxW FixtureMessageBox
#define wWinMain EmbeddedSetupEntry
#include "../installer/setup.cpp"
#undef wWinMain
#undef MessageBoxW
int wmain(int argc,wchar_t**argv){
 if(argc!=2)return 2;fs::path sandbox(argv[1]);if(Exists(sandbox)||!SafeExistingPath(sandbox))return 2;
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);int checks=0,failed=0;
 setvbuf(stdout,nullptr,_IONBF,0);
 auto check=[&](bool pass,const char*name){++checks;failed+=!pass;printf("%s %s\n",pass?"PASS":"FAIL",name);};
 context={};context.root=sandbox/L"parent"/L"Hoshizora";context.programs=sandbox/L"programs";context.desktop=sandbox/L"desktop";context.registryKey=L"Software\\HoshizoraInstallerUiTest-"+std::to_wstring(GetCurrentProcessId());
 for(auto name:{L"Hoshizora.exe",L"Uninstall.exe",L"DEPLOYMENT.txt"}){std::vector<unsigned char> bytes(64,0x41);package.push_back({name,bytes,Hash(bytes)});}
 locationReady=true;WNDCLASSW wc{};wc.lpfnWndProc=WndProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"HoshizoraInstallerUiFixture";RegisterClassW(&wc);
 auto open=[&]{window=statusControl=pathControl=pathLabel=primary=rollbackButton=clearButton=browseButton=desktopControl=nullptr;installBusy=installCompleted=false;auto h=CreateWindowExW(0,wc.lpszClassName,L"Setup fixture",WS_OVERLAPPEDWINDOW,0,0,700,540,nullptr,nullptr,wc.hInstance,nullptr);return h;};
 auto pump=[&](HWND h){ULONGLONG until=GetTickCount64()+10000;while(GetTickCount64()<until){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){if(m.message!=WM_QUIT){TranslateMessage(&m);DispatchMessageW(&m);}}if(!installBusy&&(!IsWindow(h)||!installCompleted))return true;Sleep(2);}return false;};
 HWND h=open();if(!h)return 3;
 check(!Exists(context.root),"opening fresh GUI does not create the destination");
 SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(installBusy&&IsWindow(progressWindow)&&!IsWindowEnabled(h),"Install opens owned progress popup and disables owner while worker runs");
 SendMessageW(h,WM_CLOSE,0,0);SendMessageW(h,WM_COMMAND,MAKEWPARAM(4,BN_CLICKED),0);SendMessageW(progressWindow,WM_CLOSE,0,0);
 check(IsWindow(h)&&IsWindow(progressWindow),"close requests cannot tear down an active file transaction");
 for(int i=0;i<10;i++)SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(pump(h)&&installCompleted&&!installBusy&&!installJob&&!IsWindow(h)&&!progressWindow,"success joins worker and automatically closes popup and Setup");
 check(fixturePrompts==0,"fresh install and repeat commands never show overwrite confirmation");
 for(auto name:{L"Hoshizora.exe",L"Uninstall.exe",L"DEPLOYMENT.txt"}){auto wanted=std::wstring(L"Installed: ")+name;check(std::find(lastInstallProgress.begin(),lastInstallProgress.end(),wanted)!=lastInstallProgress.end(),"progress names each actual committed file");}
 check(!lastInstallProgress.empty()&&lastInstallProgress.back()==L"Installation complete","complete progress appears only after transaction commit");
 check(lastInstallProgress.size()<=64,"progress history is bounded");
 const auto manifest=FileHash(context.root/MarkerName),log=FileHash(context.root/LogName);WindowsSnapshot before;CaptureWindows(context,before);
 bool discovered=false;std::wstring why;check(ResolveSetupLocation(context,discovered,why)&&discovered,"new Setup session rediscovers the registered install");existingInstall=discovered;h=open();
 fixtureReentrant=true;fixtureAnswer=IDCANCEL;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(fixturePrompts==1&&!installCompleted&&!installBusy&&!progressWindow&&!installJob,"overwrite Cancel starts no progress popup or worker");
 check(FileHash(context.root/MarkerName)==manifest&&FileHash(context.root/LogName)==log,"Cancel and nested install command change no installed bytes or log");
 WindowsSnapshot after;CaptureWindows(context,after);check(before.values.size()==after.values.size()&&std::equal(before.values.begin(),before.values.end(),after.values.begin(),[](const auto&a,const auto&b){return a.name==b.name&&a.type==b.type&&a.bytes==b.bytes;}),"Cancel preserves exact installation registration");
 fixtureAnswer=IDOK;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);for(int i=0;i<10;i++)SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(pump(h)&&fixturePrompts==2&&installCompleted&&!IsWindow(h),"confirmed reinstall runs once and automatically closes Setup");
 check(Uninstall(context).ok,"private fixture cleanup succeeds without production registration access");
 check(Exists(context.root),"uninstall leaves its empty application directory for owner preference");
 auto repairedRoot=context.root;check(Register(context),"private orphan registration fixture created");context.root=sandbox/L"wrong default";existingInstall=false;
 locationReady=ResolveSetupLocation(context,existingInstall,why);
 check(locationReady&&existingInstall&&context.missingRegisteredInstall&&SamePath(context.root,repairedRoot),"missing custom install resolves to its registered path and enables repair");
 h=open();wchar_t caption[64]{};GetWindowTextW(primary,caption,64);check(std::wstring(caption)==L"Repair installation"&&IsWindowEnabled(primary),"repair action is labelled and enabled");
 wchar_t shown[32768]{};GetWindowTextW(pathControl,shown,32768);check(SamePath(shown,repairedRoot),"repair GUI shows registered path instead of default folder");
 auto promptsBefore=fixturePrompts;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(pump(h)&&installCompleted&&!context.missingRegisteredInstall&&Exists(context.root/L"Hoshizora.exe")&&fixturePrompts==promptsBefore&&!IsWindow(h),"explicit repair restores files and auto-closes without false overwrite prompt");
 check(Uninstall(context).ok,"repaired private fixture cleanup succeeds");
 existingInstall=false;context.root=sandbox/L"failure parent"/L"Hoshizora";context.programs=sandbox/L"failure programs";context.desktop=sandbox/L"failure desktop";context.registryKey+=L"-failure";context.injectCommitFailure=1;h=open();
 const auto staleGeneration=installGeneration;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 SendMessageW(h,InstallProgressMessage,staleGeneration,0);check(installBusy,"stale notification cannot complete another installation");
 check(pump(h)&&IsWindow(h)&&IsWindowEnabled(h)&&!installCompleted&&!installBusy&&!installJob&&!progressWindow,"failure closes progress but retains enabled Setup with no worker");
 wchar_t errorText[2048]{};GetWindowTextW(statusControl,errorText,2048);check(wcsstr(errorText,L"failed")!=nullptr,"failed transaction remains visible as an error");
 check(std::find(lastInstallProgress.begin(),lastInstallProgress.end(),L"Installation complete")==lastInstallProgress.end(),"failed operation never announces completion");
 context.injectCommitFailure=-1;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);check(pump(h)&&installCompleted&&!IsWindow(h),"retry after failure commits and auto-closes");check(Uninstall(context).ok,"failed/retried private fixture cleanup succeeds");
 // Recovery must be reachable through the shipping handler even when a
 // partial transaction has removed the manifest. No automatic retry/install.
 check(Install(context,package).ok,"prepare registered interrupted-install fixture");
 RecoverySnapshot interrupted;check(SaveSnapshot(context,package,interrupted),"prepare durable registered recovery snapshot");
 const auto journalHash=FileHash(JournalDir(context)/L"snapshot.bin");RemoveOwnedFile(context.root/MarkerName);
 locationReady=ResolveSetupLocation(context,existingInstall,why);
 check(locationReady&&existingInstall&&!Exists(context.root/MarkerName),"registered missing-manifest transaction remains accessible for explicit recovery");
 h=open();GetWindowTextW(primary,caption,64);check(std::wstring(caption)==L"Recover installation"&&IsWindowEnabled(primary),"interrupted transaction shows Recover installation action");
 fixtureAnswer=IDCANCEL;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(!installBusy&&!installJob&&!Exists(context.root/MarkerName)&&FileHash(JournalDir(context)/L"snapshot.bin")==journalHash,"recovery Cancel preserves files and journal without starting worker");
 fixtureAnswer=IDOK;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(IsWindow(h)&&!installBusy&&!installCompleted&&!installJob&&Exists(context.root/MarkerName)&&!Exists(JournalDir(context)),"confirmed recovery restores manifest without installing or auto-closing");
 check(Uninstall(context).ok,"recovered registered fixture clean uninstall");DestroyWindow(h);
 existingInstall=false;context.root=sandbox/L"interrupted fresh parent"/L"Hoshizora";context.programs=sandbox/L"interrupted programs";context.desktop=sandbox/L"interrupted desktop";context.registryKey+=L"-interrupted";MakeDirectory(context.root);
 check(SaveSnapshot(context,package,interrupted)&&Write(context.root/package[0].name,package[0].bytes),"prepare fresh partial install with no registration or manifest");
 locationReady=ResolveSetupLocation(context,existingInstall,why);h=open();fixtureAnswer=IDOK;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(IsWindow(h)&&!existingInstall&&!Exists(JournalDir(context))&&!Exists(context.root/package[0].name),"fresh selected-root recovery removes only known partial payload");
 SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);check(pump(h)&&installCompleted&&!IsWindow(h),"separate Install click succeeds after fresh-root recovery");check(Uninstall(context).ok,"fresh recovery fixture clean uninstall");
 // A previous beta's rollback/recovery must not become active controls here.
 Context prior=context;prior.root=sandbox/L"foreign parent"/L"Hoshizora";prior.programs=sandbox/L"foreign programs";prior.desktop=sandbox/L"foreign desktop";prior.registryKey+=L"-foreign";
 check(Install(prior,package).ok&&Install(prior,package).ok,"prepare foreign install with rollback in isolated HKCU");
 auto oldManifest=Manifest(package);oldManifest.replace(oldManifest.find("version="),std::string("version=").size()+Utf8(Version).size(),"version=0.2.0-beta.5");WriteText(prior.root/MarkerName,oldManifest);
 const auto oldHash=FileHash(prior.root/MarkerName),oldLog=FileHash(prior.root/LogName),oldBackup=FileHash(prior.root/L".rollback"/MarkerName);
 context=prior;context.programs=sandbox/L"separate programs";context.desktop=sandbox/L"separate desktop";context.registryKey+=L"-separate";existingInstall=false;locationReady=true;h=open();
 check(!IsWindowEnabled(rollbackButton)&&!IsWindowEnabled(clearButton),"foreign rollback controls stay disabled");
 auto separateRoot=prior.root.parent_path()/L"Hoshizora Beta 10"/L"Hoshizora";auto beforePrompts=fixturePrompts;fixtureAnswer=IDCANCEL;fixtureReentrant=true;
 SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(fixturePrompts==beforePrompts+1&&!installBusy&&!installJob&&!Exists(separateRoot.parent_path())&&SamePath(context.root,prior.root),"separate-folder Cancel and reentrant click create nothing");
 check(FileHash(prior.root/MarkerName)==oldHash&&FileHash(prior.root/LogName)==oldLog&&FileHash(prior.root/L".rollback"/MarkerName)==oldBackup,"Cancel preserves foreign manifest log and rollback");
 fixtureAnswer=IDNO;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(pump(h)&&installCompleted&&!IsWindow(h)&&SamePath(context.root,separateRoot)&&fixturePrompts==beforePrompts+2,"confirm separate destination installs once and auto-closes");
 bool registered=false;check(RegisteredOwner(prior,registered)&&registered&&FileHash(prior.root/MarkerName)==oldHash&&FileHash(prior.root/L".rollback"/MarkerName)==oldBackup,"separate GUI install preserves prior registered installation");
 check(Uninstall(context).ok&&Uninstall(prior).ok,"private side-by-side fixtures clean up independently");

 context={};context.root=sandbox/L"replace parent"/L"Hoshizora";context.programs=sandbox/L"replace programs"/L"Hoshizora Beta 10";context.desktop=sandbox/L"replace desktop";context.registryKey=L"Software\\HoshizoraReplaceUiTest-"+std::to_wstring(GetCurrentProcessId())+L"\\HoshizoraBeta10";
 Context previous;check(PreviousContext(context,L"0.2.0-beta.5",previous)&&Install(previous,package).ok,"prepare previous beta for actual replacement handler");
 auto replaceManifest=Manifest(package);replaceManifest.replace(replaceManifest.find(Utf8(Version)),Utf8(Version).size(),"0.2.0-beta.5");WriteText(previous.root/MarkerName,replaceManifest);Register(previous,nullptr,L"0.2.0-beta.5");
 existingInstall=false;locationReady=true;h=open();fixtureAnswer=IDCANCEL;fixtureReentrant=true;auto replacePrompts=fixturePrompts;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(!installBusy&&!installJob&&context.replacesVersion.empty()&&fixturePrompts==replacePrompts+1&&RegisteredOwner(previous,registered)&&registered,"replacement Cancel and nested click keep previous beta intact");
 fixtureAnswer=IDYES;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);for(int i=0;i<5;++i)SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);
 check(pump(h)&&installCompleted&&!IsWindow(h)&&SamePath(context.root,previous.root)&&fixturePrompts==replacePrompts+2,"Yes replaces in the same folder once with one confirmation");
 check(RegisteredOwner(context,registered)&&registered&&RegisteredOwner(previous,registered)&&!registered&&context.replacesVersion.empty(),"replacement UI commits new ownership and clears temporary consent");
 check(Unregister(context),"prepare installed UI fixture without Windows registration");
 std::wstring removalWhy;locationReady=ValidateRemovalTarget(context,context.root/L"Uninstall.exe",false,removalWhy);removeMode=true;existingInstall=locationReady;h=open();
 wchar_t removalStatus[1024]{};GetWindowTextW(statusControl,removalStatus,1024);
 check(locationReady&&IsWindowEnabled(primary)&&wcsstr(removalStatus,L"Windows registration was not found"),"verified orphan Uninstall is enabled and explains missing registration");
 fixtureAnswer=IDCANCEL;SendMessageW(h,WM_COMMAND,MAKEWPARAM(1,BN_CLICKED),0);check(Exists(context.root/L"Hoshizora.exe")&&IsWindow(h),"orphan Uninstall Cancel keeps installed files");DestroyWindow(h);removeMode=false;check(Uninstall(context).ok,"orphan UI fixture clean removal");
 UnregisterClassW(wc.lpszClassName,wc.hInstance);CoUninitialize();printf("Installer GUI lifecycle: %d checks, %d failures. Real hidden HWND and production handlers; dialog response stub; isolated file/HKCU only. No shipping uninstall launch or service/hardware actions.\n",checks,failed);return failed?1:0;
}
