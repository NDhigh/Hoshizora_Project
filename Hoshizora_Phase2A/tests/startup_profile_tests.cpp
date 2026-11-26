#include "../src/startup_policy.h"
#include "../src/portable_startup.h"
#include "../src/profile_persistence.h"
#include <cstdio>
#include <filesystem>
using namespace hoshizora;
struct FakeScm {
 StartupState state{};int writes=0,failWrite=-1,reads=0;bool failRead=false;DWORD error=0;
 DWORD Error(){return error;}
 bool Read(StartupState&s){++reads;if(failRead){error=ERROR_ACCESS_DENIED;return false;}s=state;return true;}
 bool SetType(DWORD v){++writes;if(writes==failWrite){error=ERROR_ACCESS_DENIED;return false;}state.type=v;return true;}
 bool SetDelayed(bool v){++writes;if(writes==failWrite){error=ERROR_ACCESS_DENIED;return false;}state.delayed=v;return true;}
};
int wmain(int argc,wchar_t**argv){
 if(argc!=2)return 2;std::filesystem::path root=argv[1];if(!root.is_absolute()||std::filesystem::exists(root))return 2;std::filesystem::create_directories(root);
 int checks=0,failed=0;auto check=[&](bool ok,const char* label){++checks;if(!ok)++failed;printf("%s %s\n",ok?"PASS":"FAIL",label);};
 FakeScm scm;auto result=ConfigureServiceStartup(scm,true);check(result.ok&&result.changed&&scm.state.type==SERVICE_AUTO_START&&scm.state.delayed,"enables service auto delayed only");
 int writes=scm.writes;result=ConfigureServiceStartup(scm,true);check(result.ok&&!result.changed&&scm.writes==writes,"repeated enabled toggle has zero SCM writes");
 result=ConfigureServiceStartup(scm,false);check(result.ok&&scm.state.type==SERVICE_DEMAND_START&&!scm.state.delayed,"disables auto start without stopping service");
 for(int failure:{1,2}){FakeScm api;api.failWrite=failure;result=ConfigureServiceStartup(api,true);check(!result.ok&&result.rolledBack&&api.state==StartupState{},"failed startup change rolls back original configuration");}
 FakeScm denied;denied.failRead=true;check(!ConfigureServiceStartup(denied,true).ok&&denied.writes==0,"query denial causes zero configuration writes");
 auto path=(root/L"profile.bin").wstring();rgb::Settings a{},loaded{};a.global.effect=14;a.global.musicRainbow=0;a.global.red=255;a.gpu.red=11;a.ram.blue=123;a.pcb.enabled=0;a.moon.mode=1;
 a.moonExtra.fan.managed=1;a.moonExtra.fan.duty=73; // Persistence only; no fan control object exists here.
 auto save=PersistProfile(path,a,false);check(save.ok&&save.changed,"valid applied profile staged and activated");bool migration=false;check(ReadProfileFile(path,loaded,migration)==ProfileRead::Valid&&!migration&&loaded.ram.blue==123&&loaded.pcb.enabled==0,"profile readback preserves independent RGB values");
 WIN32_FILE_ATTRIBUTE_DATA before{},after{};GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&before);save=PersistProfile(path,a,false);GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&after);check(save.ok&&!save.changed&&CompareFileTime(&before.ftLastWriteTime,&after.ftLastWriteTime)==0,"unchanged Apply skips disk write");
 auto b=a;b.global.blue=222;save=PersistProfile(path,b,false);check(save.ok&&save.changed,"second Apply activates new saved profile");
 check(ReadProfileFile(path+L".previous",loaded,migration)==ProfileRead::Valid&&loaded.global.blue==a.global.blue,"last valid profile backup retained");
 check(loaded.moonExtra.fan.duty==73&&loaded.moonExtra.fan.managed==1,"persistence preserves fan fields without executing them");
 auto invalid=a;invalid.global.speed=999;check(!PersistProfile(path,invalid,false).ok,"invalid parameters cannot replace saved file");
 HANDLE held=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);save=PersistProfile(path,a,false);check(!save.ok,"locked primary prevents activation");if(held!=INVALID_HANDLE_VALUE)CloseHandle(held);
 check(ReadProfileFile(path,loaded,migration)==ProfileRead::Valid&&loaded.global.blue==222,"failed activation leaves old primary intact");
 const auto future=(root/L"future.bin").wstring();rgb::DiskHeader header;header.version=rgb::Version+1;check(StageProfile(future,&header,sizeof(header)),"future schema fixture created");check(ReadProfileFile(future,loaded,migration)==ProfileRead::Future&&!PersistProfile(future,a,false).ok,"future schema cannot be overwritten or downgraded");
 const auto corrupt=(root/L"damaged.bin").wstring();uint8_t bytes[20]{};StageProfile(corrupt,bytes,sizeof bytes);check(ReadProfileFile(corrupt,loaded,migration)==ProfileRead::Invalid,"corrupt profile rejected");
 const auto link=(root/L"linked.bin").wstring();check(CreateHardLinkW(link.c_str(),path.c_str(),nullptr)!=FALSE,"hardlink fixture created");check(!PersistProfile(path,a,false).ok&&ReadProfileFile(link,loaded,migration)==ProfileRead::Unsafe,"hardlinked profile rejected");
 const std::wstring taskXml=rgb::BuildPortableStartupTaskXml(L"E:\\A & B\\HoshizoraStartup.exe",L"E:\\A & B",L"S-1-5-21-1-2-3");
 check(taskXml.find(L"<RunLevel>HighestAvailable</RunLevel>")!=std::wstring::npos,"portable startup task runs at HighestAvailable privilege");
 check(taskXml.find(L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit>")!=std::wstring::npos,"portable startup task never auto-terminates after 72h");
 check(taskXml.find(L"<Delay>PT3S</Delay>")!=std::wstring::npos,"portable startup logon trigger delays 3s for driver readiness");
 check(taskXml.find(L"<Command>E:\\A &amp; B\\HoshizoraStartup.exe</Command>")!=std::wstring::npos,"portable startup task XML escapes helper path safely");
 check(taskXml.find(L"<Arguments>--scheduled</Arguments>")!=std::wstring::npos,"portable startup task passes scheduled argument");
 printf("Startup/profile: %d checks, %d failures. Fake SCM + isolated disk integration; no service or hardware mutations.\n",checks,failed);return failed?1:0;
}
