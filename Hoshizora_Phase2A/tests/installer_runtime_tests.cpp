#include "../installer/setup_core.h"
#include <cstdio>
using namespace hoshizora::setup;
int wmain(int argc,wchar_t**argv){
 if(argc!=3)return 2;const fs::path beta=argv[1],sandbox=argv[2];if(!SafeExistingPath(sandbox)||Exists(sandbox))return 2;
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);int failures=0,checks=0;auto check=[&](bool ok,const char* label){++checks;if(!ok)++failures;printf("%s %s\n",ok?"PASS":"FAIL",label);};
 Context c;c.root=sandbox/L"Ứng dụng Hoshizora"/L"User chosen folder";c.programs=sandbox/L"start-menu";c.desktop=sandbox/L"desktop";c.registryKey=L"Software\\HoshizoraFullPayloadTest-"+std::to_wstring(GetCurrentProcessId());
 std::vector<Payload> payload;for(auto name:{L"Hoshizora.exe",L"HoshizoraService.exe",L"HoshizoraSession.exe",L"Uninstall.exe"}){Payload p;p.name=name;if(!Read(beta/L"dist"/name,p.bytes))return 3;p.sha256=Hash(p.bytes);payload.push_back(std::move(p));}
 check(Install(c,payload).ok,"fresh isolated install of real beta EXEs");bool present=false;check(RegisteredOwner(c,present)&&present,"real beta registration at isolated HKCU key");
 Context discovered=c;discovered.root=sandbox/L"unused default";std::wstring why;bool existing=false;check(ResolveSetupLocation(discovered,existing,why)&&existing&&SamePath(discovered.root,c.root),"real installed custom location rediscovered");
 check(ValidateRemovalTarget(discovered,c.root/L"Uninstall.exe",false,why),"real installed uninstaller matches custom root and manifest");
 const auto helper=sandbox/L"temporary-uninstall.exe";check(CopyFileW((c.root/L"Uninstall.exe").c_str(),helper.c_str(),TRUE)!=FALSE&&ValidateRemovalTarget(discovered,helper,true,why),"real temporary helper bytes bind to registered custom root");RemoveOwnedFile(helper);
 const auto capture=beta/L"report"/L"screenshots"/L"installed-overview.png";
 std::wstring command=L"\""+(c.root/L"Hoshizora.exe").wstring()+L"\" --offline --capture-hidden --screenshot \""+capture.wstring()+L"\" --config-root \""+(sandbox/L"user-config").wstring()+L"\"";
 STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;PROCESS_INFORMATION pi{};
 bool launched=CreateProcessW((c.root/L"Hoshizora.exe").c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,c.root.c_str(),&si,&pi)!=FALSE;check(launched,"launch installed GUI without console or administrator");
 if(launched){CloseHandle(pi.hThread);bool ended=WaitForSingleObject(pi.hProcess,15000)==WAIT_OBJECT_0;DWORD code=999;GetExitCodeProcess(pi.hProcess,&code);if(!ended)TerminateProcess(pi.hProcess,99);CloseHandle(pi.hProcess);check(ended&&code==0,"installed GUI offline capture exits zero");}
 std::vector<unsigned char> image;check(Read(capture,image)&&image.size()>10000&&image[0]==137&&image[1]=='P',"genuine installed GUI PNG captured");
 std::vector<unsigned char> original=payload[0].bytes;check(FileHash(c.root/L"Hoshizora.exe")==Hash(original),"runtime unchanged after launch");
 check(Uninstall(c).ok,"uninstall real payload after GUI exits");check(RegisteredOwner(c,present)&&!present,"real payload isolated registration removed");check(!Exists(c.root/L"Hoshizora.exe"),"installed GUI removed");
 printf("Installed runtime: %d checks, %d failures. Real Windows binaries; isolated files/registration; no service installed or started.\n",checks,failures);CoUninitialize();return failures?1:0;
}
