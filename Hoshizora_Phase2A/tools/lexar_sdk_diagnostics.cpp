// Explicit, RAM-only diagnostic of the same Backend used by the production
// worker. This is not GUI/production-session hardware acceptance. No Apply,
// Frame, OFF, Restore, direct SMBus/HID or service-control API is invoked here.
#include "../src/vendor_backend.h"
#include "../src/vendor_sdk_location.h"
#include "../src/sdk_trace.h"
#include <tlhelp32.h>
#include <fstream>
#include <sstream>

static std::string Utf8(const std::wstring& text){
 int n=WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),nullptr,0,nullptr,nullptr);
 std::string result(n,' ');WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),result.data(),n,nullptr,nullptr);return result;
}
static std::string Json(const std::string& value){
 std::string s="\"";for(unsigned char c:value){if(c=='\\'||c=='\"'){s+='\\';s+=c;}else if(c<32){char t[7];snprintf(t,sizeof t,"\\u%04x",c);s+=t;}else s+=c;}return s+'\"';
}
static std::string Modules(){
 std::string result="[";bool first=true;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId());
 if(snapshot!=INVALID_HANDLE_VALUE){MODULEENTRY32W e{};e.dwSize=sizeof e;if(Module32FirstW(snapshot,&e))do{if(!first)result+=",";first=false;result+=Json(Utf8(e.szExePath));}while(Module32NextW(snapshot,&e));CloseHandle(snapshot);}return result+"]";
}
int wmain(int argc,wchar_t**argv){
 if(argc!=4||wcscmp(argv[1],L"--initialize-ram-no-lighting")){fwprintf(stderr,L"Usage: LexarSdkDiagnostics.exe --initialize-ram-no-lighting <absolute vendor root> <absolute JSON output>\n");return 64;}
 auto output=std::filesystem::path(argv[3]);if(!output.is_absolute())return 65;
 hoshizora::sdk::Trace trace(GetTickCount64(),true);std::wstring why;const auto begin=GetTickCount64();
 const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 trace.Step("diagnostic-scope",L"RAM-only; standalone real SDK, not production GUI acceptance; no lighting submission");
 trace.Step("outer-COM-result",std::to_wstring(static_cast<uint32_t>(com)));
 bool preflight=hoshizora::sdk::Preflight(argv[2],2,why);trace.Step("dependency-preflight",why);
 rgb::Backend backend;bool initialized=false;
 if(preflight&&SUCCEEDED(com))initialized=backend.InitializeLightingTargets(argv[2],2,why);
 const auto enumeration=backend.DescribeLightingEnumeration(2);rgb::Response response{};backend.Describe(response);
 const auto loaded=Modules();const auto initComplete=GetTickCount64();
 trace.Step("diagnostic-result",why);trace.Step("diagnostic-shutdown-begin");backend.Shutdown();trace.Step("diagnostic-shutdown-returned");
 if(SUCCEEDED(com))CoUninitialize();const auto end=GetTickCount64();
 std::ostringstream json;json<<"{\n\"schemaVersion\":1,\"scope\":\"standalone real SDK RAM-only diagnostic; not production session acceptance\","
 <<"\"processId\":"<<GetCurrentProcessId()<<",\"vendorRoot\":"<<Json(Utf8(argv[2]))<<",\"comHRESULT\":"<<static_cast<uint32_t>(com)
 <<",\"preflight\":"<<(preflight?"true":"false")<<",\"backendInitializeReturnedTrue\":"<<(initialized?"true":"false")
 <<",\"vendorInitSuccessStatus\":null,\"vendorInitReturnType\":\"void\",\"rawControllerCount\":"<<enumeration.rawCount
 <<",\"enumerationQueried\":"<<(enumeration.queried?"true":"false")<<",\"acceptedControllerCount\":"<<enumeration.acceptedCount
 <<",\"zeroChannelCount\":"<<enumeration.zeroChannelCount<<",\"controllerInitMs\":"<<enumeration.initElapsedMs
 <<",\"initializationElapsedMs\":"<<(initComplete-begin)<<",\"shutdownElapsedMs\":"<<(end-initComplete)
 <<",\"detail\":"<<Json(Utf8(why))<<",\"loadedModules\":"<<loaded<<",\"controllers\":[";
 for(unsigned i=0;i<response.deviceCount;i++){if(i)json<<',';auto&d=response.devices[i];json<<"{\"kind\":"<<d.kind<<",\"index\":"<<d.index<<",\"channels\":"<<d.channels<<",\"leds\":"<<d.leds<<",\"name\":"<<Json(d.name)<<",\"id\":"<<Json(d.id)<<'}';}
 json<<"],\"lightingCommandsSubmitted\":0,\"shutdownReturned\":true,\"physicalMapping\":\"NOT RUN\",\"opticalResult\":\"NOT RUN\"}\n";
 std::ofstream out(output,std::ios::binary);out<<json.str();out.close();if(!out)return 74;
 return preflight&&SUCCEEDED(com)&&initialized?0:1;
}
