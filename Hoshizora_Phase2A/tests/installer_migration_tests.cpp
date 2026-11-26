#define HOSHI_INSTALLER_TESTING
#include "../installer/setup_core.h"
#include <cstdio>
using namespace hoshizora::setup;
namespace {
std::string crashAt;
void Crash(const char*point){if(crashAt==point)ExitProcess(73);}
Context Target(const fs::path&base,const std::wstring&key){Context c;c.root=base/L"Hoshizora";c.programs=base/L"programs"/L"Hoshizora Beta 10";c.desktop=base/L"desktop";c.registryKey=key;c.desktopShortcut=true;return c;}
std::vector<Payload> Bytes(unsigned char value){std::vector<Payload> out;for(auto name:{L"Hoshizora.exe",L"Uninstall.exe",L"DEPLOYMENT.txt"}){std::vector<unsigned char>b(64,value);out.push_back({name,b,Hash(b)});}return out;}
bool Prior(const Context&c,Context&old,const wchar_t*version=L"0.2.0-beta.5"){if(!PreviousContext(c,version,old)||!Install(old,Bytes(0x41)).ok)return false;auto m=Manifest(Bytes(0x41));m.replace(m.find(Utf8(Version)),Utf8(Version).size(),Utf8(version));if(!WriteText(old.root/MarkerName,m)||!Register(old,nullptr,version))return false;MakeDirectory(old.root/L".rollback");for(const auto&p:Bytes(0x40))Write(old.root/L".rollback"/p.name,p.bytes);auto backup=Manifest(Bytes(0x40));backup.replace(backup.find(Utf8(Version)),Utf8(Version).size(),"0.2.0-beta.4");return WriteText(old.root/L".rollback"/MarkerName,backup)&&WriteText(old.root/L"owner-profile.txt","preserve profile");}
DWORD Child(const fs::path&base,const std::wstring&key,const std::wstring&point){wchar_t module[32768]{};GetModuleFileNameW(nullptr,module,32768);std::wstring command=L"\""+std::wstring(module)+L"\" --crash \""+base.wstring()+L"\" \""+key+L"\" "+point;STARTUPINFOW si{sizeof si};si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;PROCESS_INFORMATION pi{};if(!CreateProcessW(module,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return 900;CloseHandle(pi.hThread);DWORD code=901;if(WaitForSingleObject(pi.hProcess,10000)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);else{TerminateProcess(pi.hProcess,99);WaitForSingleObject(pi.hProcess,1000);}CloseHandle(pi.hProcess);return code;}
}
int wmain(int argc,wchar_t**argv){
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(argc==5&&!wcscmp(argv[1],L"--crash")){auto c=Target(argv[2],argv[3]);c.replacesVersion=L"0.2.0-beta.5";c.checkpoint=Crash;crashAt=Utf8(argv[4]);return Install(c,Bytes(0x42)).ok?0:1;}
 if(argc!=2)return 2;fs::path sandbox=argv[1];if(!SafeExistingPath(sandbox)||Exists(sandbox))return 2;
 int checks=0,failures=0;auto check=[&](bool pass,const char*label){++checks;failures+=!pass;printf("%s %s\n",pass?"PASS":"FAIL",label);};unsigned serial=0;
 auto next=[&]{++serial;return Target(sandbox/std::to_wstring(serial),L"Software\\HoshizoraMigrationTest-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(serial)+L"\\HoshizoraBeta10");};
 auto c=next();Context old;check(Prior(c,old),"prepare Beta 5 with its own key, shortcuts and Beta 4 rollback");auto profile=FileHash(c.root/L"owner-profile.txt");
 check(!Install(c,Bytes(0x42)).ok&&FileHash(c.root/L"Hoshizora.exe")==Bytes(0x41)[0].sha256,"no confirmation means no cross-beta overwrite");
 c.replacesVersion=L"0.2.0-beta.5";c.injectRegistrationFailure=1;check(!Install(c,Bytes(0x42)).ok,"registration failure aborts replacement");bool present=false;
 check(RegisteredOwner(old,present)&&present&&FileHash(c.root/L"Hoshizora.exe")==Bytes(0x41)[0].sha256&&FileHash(c.root/L".rollback"/L"Hoshizora.exe")==Bytes(0x40)[0].sha256,"failed replacement restores old registration, runtime and older backup");
 check(RegisteredOwner(c,present)&&!present&&Exists(old.programs/L"Hoshizora.lnk")&&Exists(old.desktop/old.desktopLinkName),"failed replacement restores old shortcuts and removes new registration");
 c.injectRegistrationFailure=-1;check(Install(c,Bytes(0x42)).ok,"confirmed Beta 5 to Beta 10 replacement succeeds in place");
 check(RegisteredOwner(c,present)&&present&&RegisteredOwner(old,present)&&!present,"successful replacement transfers registration between beta namespaces");
 check(FileHash(c.root/L"Hoshizora.exe")==Bytes(0x42)[0].sha256&&!Exists(c.root/L".rollback")&&!Exists(old.programs/L"Hoshizora.lnk")&&!Exists(old.desktop/old.desktopLinkName),"old payload backup and owned shortcuts are retired only after replacement");
 check(FileHash(c.root/L"owner-profile.txt")==profile,"replacement preserves unrelated owner profile");c.replacesVersion.clear();check(Uninstall(c).ok,"replacement fixture cleans up using Beta 10 ownership");
 for(auto point:{L"journal-ready",L"install-file",L"install-manifest",L"install-registration",L"install-legacy-registration",L"install-replacement-cleanup",L"transaction-committed"}){
  c=next();check(Prior(c,old),"prepare cross-beta crash fixture");profile=FileHash(c.root/L"owner-profile.txt");
  check(Child(c.root.parent_path(),c.registryKey,point)==73,"real child terminates at the selected replacement boundary");
  check(RecoverTransaction(c).ok,"fresh process context recovers both beta namespaces from durable journal");const bool committed=std::wstring(point)==L"transaction-committed";
  check(RegisteredOwner(old,present)&&present!=committed&&RegisteredOwner(c,present)&&present==committed,"crash recovery keeps exactly the committed registration");
  check(FileHash(c.root/L"Hoshizora.exe")==Bytes(committed?0x42:0x41)[0].sha256&&FileHash(c.root/L"owner-profile.txt")==profile,"crash recovery restores correct runtime and preserves owner data");
  check(committed?!Exists(c.root/L".rollback"):FileHash(c.root/L".rollback"/L"Hoshizora.exe")==Bytes(0x40)[0].sha256,"crash recovery respects the original old rollback or committed replacement");
  check(Uninstall(committed?c:old).ok,"recovered replacement fixture clean uninstall");
 }
 c=next();check(Prior(c,old)&&Unregister(old),"prepare recognized old beta with missing registration");c.replacesVersion=L"0.2.0-beta.5";check(Install(c,Bytes(0x42)).ok,"verified unregistered old beta can be replaced after confirmation");c.replacesVersion.clear();check(Uninstall(c).ok,"orphan replacement fixture cleanup");
 c=next();check(Prior(c,old),"prepare conflicting ownership fixture");auto foreign=old;foreign.root=c.root.parent_path()/L"different installation";Unregister(old);check(Register(foreign),"old beta key now points to a different location");c.replacesVersion=L"0.2.0-beta.5";
 check(!Install(c,Bytes(0x42)).ok&&FileHash(c.root/L"Hoshizora.exe")==Bytes(0x41)[0].sha256,"replacement refuses to steal another root's legacy registration");Unregister(foreign);c.replacesVersion.clear();check(Uninstall(old).ok,"conflicting fixture cleanup");
 c=next();check(Prior(c,old),"prepare old-format recovery compatibility fixture");RecoverySnapshot snapshot;check(SaveSnapshot(old,Bytes(0x42),snapshot),"save recovery state with no migration");std::vector<unsigned char>journal;Read(JournalDir(old)/L"snapshot.bin",journal);
 const std::string v2="HOSHIZORA_RECOVERY_V2",v1="HOSHIZORA_RECOVERY_V1";auto marker=std::search(journal.begin(),journal.end(),v2.begin(),v2.end());if(marker!=journal.end())std::copy(v1.begin(),v1.end(),marker);journal.resize(journal.size()-4);Write(JournalDir(old)/L"snapshot.bin",journal);WriteText(JournalDir(old)/L"ready",Hash(journal));
 check(RecoverTransaction(old).ok&&FileHash(old.root/L"Hoshizora.exe")==Bytes(0x41)[0].sha256,"existing V1 recovery journal remains readable after update");check(Uninstall(old).ok,"old-format recovery fixture cleanup");
 check(BetaNumber(Version)==10&&BetaNumber(L"0.2.0-beta.09")==0&&BetaNumber(L"0.2.0-beta.10x")==0,"two-digit current identity rejects noncanonical version text");
 c=next();check(!PreviousContext(c,Version,old)&&!PreviousContext(c,L"0.2.0-beta.11",old),"replacement cannot adopt current or future beta registration as legacy");
 check(Prior(c,old,L"0.2.0-beta.9"),"prepare immediate Beta 9 predecessor with separate registration");c.replacesVersion=L"0.2.0-beta.9";
 check(Install(c,Bytes(0x43)).ok&&RegisteredOwner(c,present)&&present&&RegisteredOwner(old,present)&&!present,"Beta 9 to Beta 10 replacement transfers only the validated predecessor");
 c.replacesVersion.clear();check(Uninstall(c).ok,"Beta 10 replacement cleanup uses the two-digit identity");
 printf("Installer cross-beta migration: %d checks, %d failures. Isolated files, HKCU and real crash processes; no owner installation changes.\n",checks,failures);CoUninitialize();return failures?1:0;
}
