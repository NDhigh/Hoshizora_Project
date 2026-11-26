#include "../src/vendor_sdk_location.h"
#include <cstdio>
int wmain(int argc,wchar_t**argv){
 using namespace hoshizora::sdk;unsigned failures=0,checks=0;auto check=[&](bool ok,const char*s){++checks;failures+=!ok;printf("%s %s\n",ok?"PASS":"FAIL",s);};
 const std::wstring app=L"C:\\Hoshizora\\Beta12\\dist",vendor=L"C:\\Program Files\\LumaRgb\\vendor";
 const auto bridge=ProjectFrameBridgePath(app),ramModule=VendorModulePath(vendor,L"iGameDRAM.dll");
 check(bridge==app+L"\\vendor\\iGameAPI\\iGameSpaceCalc.dll","S2 bridge is rooted under the application directory");
 check(ramModule==vendor+L"\\iGameAPI\\iGameDRAM.dll","RAM SDK module is rooted under the selected licensed vendor directory");
 check(bridge.find(vendor)==std::wstring::npos,"project bridge path is independent from vendor root");
 wchar_t previous[32768]{};auto n=GetEnvironmentVariableW(L"HOSHIZORA_VENDOR_ROOT",previous,32768);
 SetEnvironmentVariableW(L"HOSHIZORA_VENDOR_ROOT",nullptr);check(Locate(L"C:\\app")==L"C:\\app\\vendor","portable root selected without developer-machine path");
 SetEnvironmentVariableW(L"HOSHIZORA_VENDOR_ROOT",L"relative-invalid");check(Locate(L"C:\\app")==L"relative-invalid","explicit invalid override never falls back");
 std::wstring why;check(!Preflight(L"relative-invalid",3,why),"relative SDK root rejected before loading");
 std::vector<std::string> imports;check(argc>1&&ReadPe(argv[1],imports,why)&&!imports.empty(),"actual shipping PE x64 and imports inspected without loading");
 wchar_t temp[32768]{};GetTempPathW(32768,temp);auto path=std::filesystem::path(temp)/(L"Hoshizora-invalid-"+std::to_wstring(GetCurrentProcessId())+L".dll");
 {std::ofstream f(path,std::ios::binary);f<<"invalid fixture";}imports.clear();check(!ReadPe(path,imports,why),"malformed PE rejected");std::filesystem::remove(path);
 SetEnvironmentVariableW(L"HOSHIZORA_VENDOR_ROOT",n&&n<32768?previous:nullptr);
 if(argc>2){std::filesystem::path executable(argv[1]);bool ready=Preflight(argv[2],3,executable.parent_path().wstring(),why);printf("HOST_PREFLIGHT %s: %ls\n",ready?"PASS":"BLOCKED",why.c_str());}
 printf("%u SDK location checks, %u failures; bytes only, no SDK initialization.\n",checks,failures);return failures?1:0;
}
