#include "../src/vendor_sdk_location.h"
#include "../src/sdk_trace.h"
#include <cstdio>

int wmain(int argc,wchar_t**argv){
    using namespace hoshizora::sdk;
    unsigned failures=0,checks=0;
    auto check=[&](bool ok,const char*label){++checks;if(!ok)++failures;std::printf("%s %s\n",ok?"PASS":"FAIL",label);};
    const std::wstring app=L"C:\\Hoshizora\\Beta12\\dist";
    const std::wstring vendor=L"C:\\Program Files\\LumaRgb\\vendor";
    const auto bridge=ProjectFrameBridgePath(app);
    const auto dram=VendorModulePath(vendor,L"iGameDRAM.dll");
    check(bridge==app+L"\\vendor\\iGameAPI\\iGameSpaceCalc.dll","project S2 bridge resolves from the application directory");
    check(dram==vendor+L"\\iGameAPI\\iGameDRAM.dll","RAM SDK resolves from the selected vendor root");
    check(bridge.find(vendor)==std::wstring::npos,"project bridge selection is independent of vendor root");
    check(IsSdkTraceModulePath(L"E:\\Hoshizora\\Beta12\\dist\\vendor\\iGameAPI\\iGameSpaceCalc.dll",vendor),"S1 includes the project bridge outside vendor root");
    check(IsSdkTraceModulePath(L"C:\\Program Files\\LumaRgb\\vendor\\iGameAPI\\iGameDRAM.dll",vendor),"S1 includes SDK modules inside vendor root");
    check(!IsSdkTraceModulePath(L"C:\\Windows\\System32\\unrelated.dll",vendor),"S1 excludes unrelated system modules");
    if(argc==3){
        std::wstring why;
        const bool ready=Preflight(argv[2],2,argv[1],why);
        check(ready,"offline PE preflight accepts selected vendor SDK root plus project bridge");
        std::wprintf(L"OFFLINE_PREFLIGHT %ls: %ls\n",ready?L"PASS":L"BLOCKED",why.c_str());
    }
    std::printf("Vendor bridge routing: %s (%u checks, %u failures); filesystem/PE reads only, no SDK load or hardware.\n",failures?"FAIL":"PASS",checks,failures);
    return failures?1:0;
}
