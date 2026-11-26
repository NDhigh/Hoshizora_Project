#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <iterator>
#include <psapi.h>
#include <tlhelp32.h>
#include <sddl.h>
#include <winsvc.h>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include <io.h>

namespace hoshizora::sdk {
inline bool IsSdkTraceModulePath(const std::wstring& fullPath,const std::wstring& sdkRoot){
    std::wstring full=fullPath,root=sdkRoot;for(auto& c:full)if(c==L'/')c=L'\\';for(auto& c:root)if(c==L'/')c=L'\\';
    if(!root.empty()&&root.back()!=L'\\')root.push_back(L'\\');
    std::wstring lowerFull=full,lowerRoot=root;for(auto& c:lowerFull)c=static_cast<wchar_t>(towlower(c));for(auto& c:lowerRoot)c=static_cast<wchar_t>(towlower(c));
    const auto slash=full.find_last_of(L"\\/");const auto basename=slash==std::wstring::npos?full:full.substr(slash+1);
    const bool projectBridge=_wcsicmp(basename.c_str(),L"iGameSpaceCalc.dll")==0;
    const bool vendorBridge=_wcsicmp(basename.c_str(),L"iGameSpaceCalc.vendor.dll")==0;
    return (!lowerRoot.empty()&&lowerFull.rfind(lowerRoot,0)==0)||projectBridge||vendorBridge;
}
inline std::wstring TokenEvidence(){
    HANDLE token=nullptr;bool threadToken=OpenThreadToken(GetCurrentThread(),TOKEN_QUERY,TRUE,&token)!=FALSE;
    if(!threadToken&&!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return L"token=unavailable win32="+std::to_wstring(GetLastError());
    std::wstring sid=L"unavailable",integrity=L"unavailable",elevation=L"unavailable",user=L"unavailable";
    DWORD bytes=0;GetTokenInformation(token,TokenUser,nullptr,0,&bytes);
    if(bytes){std::vector<BYTE> data(bytes);if(GetTokenInformation(token,TokenUser,data.data(),bytes,&bytes)){
        LPWSTR text=nullptr;auto* value=reinterpret_cast<TOKEN_USER*>(data.data());
        if(ConvertSidToStringSidW(value->User.Sid,&text)){sid=text;LocalFree(text);}
    }}
    TOKEN_ELEVATION elevated{};if(GetTokenInformation(token,TokenElevation,&elevated,sizeof(elevated),&bytes))elevation=elevated.TokenIsElevated?L"true":L"false";
    bytes=0;GetTokenInformation(token,TokenIntegrityLevel,nullptr,0,&bytes);
    if(bytes){std::vector<BYTE> data(bytes);if(GetTokenInformation(token,TokenIntegrityLevel,data.data(),bytes,&bytes)){
        auto* label=reinterpret_cast<TOKEN_MANDATORY_LABEL*>(data.data());auto count=*GetSidSubAuthorityCount(label->Label.Sid);
        if(count)integrity=std::to_wstring(*GetSidSubAuthority(label->Label.Sid,count-1));
    }}
    CloseHandle(token);
    wchar_t name[512]{};DWORD nameSize=static_cast<DWORD>(std::size(name));if(GetUserNameW(name,&nameSize))user=name;
    DWORD session=0;const bool sessionOk=ProcessIdToSessionId(GetCurrentProcessId(),&session)!=FALSE;
    wchar_t cwd[32768]{};DWORD cwdSize=GetCurrentDirectoryW(static_cast<DWORD>(std::size(cwd)),cwd);
    return L"user="+user+L" sid="+sid+L" elevated="+elevation+L" integrityRid="+integrity+
        L" session="+(sessionOk?std::to_wstring(session):L"unavailable")+
        L" cwd="+(cwdSize&&cwdSize<std::size(cwd)?std::wstring(cwd):L"unavailable")+
        L" tokenSource="+(threadToken?L"thread-effective":L"process-effective");
}

inline std::wstring CtiioEvidence(){
    SC_HANDLE manager=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
    if(!manager)return L"service=CTIIO state=unavailable scmWin32="+std::to_wstring(GetLastError());
    SC_HANDLE service=OpenServiceW(manager,L"CTIIO",SERVICE_QUERY_STATUS|SERVICE_QUERY_CONFIG);
    if(!service){DWORD error=GetLastError();CloseServiceHandle(manager);return L"service=CTIIO state=unavailable openWin32="+std::to_wstring(error);}
    SERVICE_STATUS_PROCESS status{};DWORD needed=0;bool statusOk=QueryServiceStatusEx(service,SC_STATUS_PROCESS_INFO,reinterpret_cast<BYTE*>(&status),sizeof(status),&needed)!=FALSE;
    DWORD statusError=statusOk?0:GetLastError();
    DWORD configBytes=0;QueryServiceConfigW(service,nullptr,0,&configBytes);DWORD configError=GetLastError();DWORD startType=0;bool configOk=false;
    if(configBytes&&configError==ERROR_INSUFFICIENT_BUFFER){std::vector<BYTE> storage(configBytes);auto* config=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(storage.data());
        configOk=QueryServiceConfigW(service,config,configBytes,&configBytes)!=FALSE;if(configOk)startType=config->dwStartType;}
    CloseServiceHandle(service);CloseServiceHandle(manager);
    return L"service=CTIIO state="+(statusOk?std::to_wstring(status.dwCurrentState):L"unavailable")+
        L" statusWin32="+std::to_wstring(statusError)+L" startType="+(configOk?std::to_wstring(startType):L"unavailable")+
        L" configWin32="+(configOk?L"0":std::to_wstring(configError));
}

inline std::string Sha256File(const std::wstring& path){
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE)return "unavailable:open-"+std::to_string(GetLastError());
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;std::string result="unavailable:sha256";
    if(BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0))){
        DWORD objectBytes=0,hashBytes=0,got=0;
        if(BCRYPT_SUCCESS(BCryptGetProperty(algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectBytes),sizeof(objectBytes),&got,0))&&
           BCRYPT_SUCCESS(BCryptGetProperty(algorithm,BCRYPT_HASH_LENGTH,reinterpret_cast<PUCHAR>(&hashBytes),sizeof(hashBytes),&got,0))&&hashBytes==32){
            std::vector<UCHAR> object(objectBytes),digest(hashBytes);
            if(BCRYPT_SUCCESS(BCryptCreateHash(algorithm,&hash,object.data(),objectBytes,nullptr,0,0))){
                std::vector<UCHAR> chunk(65536);bool ok=true;
                for(;;){DWORD read=0;if(!ReadFile(file,chunk.data(),static_cast<DWORD>(chunk.size()),&read,nullptr)){ok=false;break;}if(!read)break;
                    if(!BCRYPT_SUCCESS(BCryptHashData(hash,chunk.data(),read,0))){ok=false;break;}}
                if(ok&&BCRYPT_SUCCESS(BCryptFinishHash(hash,digest.data(),hashBytes,0))){
                    static constexpr char digits[]="0123456789abcdef";result.clear();result.reserve(64);
                    for(UCHAR byte:digest){result.push_back(digits[byte>>4]);result.push_back(digits[byte&15]);}
                }
            }
        }
    }
    if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);CloseHandle(file);return result;
}

inline uint32_t CurrentProcessThreadCount(){
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snapshot==INVALID_HANDLE_VALUE)return 0;
    THREADENTRY32 entry{};entry.dwSize=sizeof(entry);uint32_t count=0;const DWORD pid=GetCurrentProcessId();
    if(Thread32First(snapshot,&entry))do{if(entry.th32OwnerProcessID==pid)++count;entry.dwSize=sizeof(entry);}while(Thread32Next(snapshot,&entry));
    CloseHandle(snapshot);return count;
}

class Trace {
    FILE* output_=nullptr;
    uint32_t sdkSamples_=0;bool sampleLimitWritten_=false;
public:
    Trace(uint64_t session,bool enabled){
        if(!enabled)return;wchar_t local[32768]{};auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);if(!n||n>=32768)return;
        std::error_code ec;auto root=std::filesystem::path(local)/L"Hoshizora Beta 12"/L"sdk-diagnostics";std::filesystem::create_directories(root,ec);if(ec)return;
        auto path=root/L"latest.log",previous=root/L"previous.log";MoveFileExW(path.c_str(),previous.c_str(),MOVEFILE_REPLACE_EXISTING);
        if(_wfreopen_s(&output_,path.c_str(),L"wb",stdout))output_=nullptr;
        if(output_){
            setvbuf(output_,nullptr,_IONBF,0);
            const auto handle=reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(output_)));
            const bool stdoutSet=SetStdHandle(STD_OUTPUT_HANDLE,handle)!=FALSE,stderrSet=SetStdHandle(STD_ERROR_HANDLE,handle)!=FALSE;
            const bool stderrDup=_dup2(_fileno(output_),_fileno(stderr))==0;if(stderrDup)setvbuf(stderr,nullptr,_IONBF,0);
            fprintf(output_,"SESSION %llu process=%lu thread=%lu clock=GetTickCount64; SDK void APIs have no device ACK\n",session,GetCurrentProcessId(),GetCurrentThreadId());
            fprintf(output_,"CAPTURE stdoutHandle=%d stderrHandle=%d stderrCRT=%d rawVendorEncoding=preserved\n",stdoutSet,stderrSet,stderrDup);
            Step("S1_CONTEXT",TokenEvidence());CtiioSnapshot("before-sdk");
        }
    }
    void Step(const char* stage,const std::wstring& detail=L""){
        if(output_)fprintf(output_,"TRACE %llu %s %ls\n",GetTickCount64(),stage,detail.c_str());
    }
    void CtiioSnapshot(const char* stage){if(output_)Step(stage,CtiioEvidence());}
    void SdkLibraries(const std::wstring& sdkRoot,const char* phase){
        if(!output_)return;HMODULE modules[1024]{};DWORD needed=0;
        if(!EnumProcessModules(GetCurrentProcess(),modules,sizeof(modules),&needed)){Step("S1_LIBRARIES",L"enumeration unavailable win32="+std::to_wstring(GetLastError()));return;}
        uint32_t found=0;const bool moduleListTruncated=needed>sizeof(modules);const size_t count=std::min<size_t>(needed/sizeof(HMODULE),std::size(modules));
        for(size_t i=0;i<count;i++){wchar_t path[32768]{};DWORD n=GetModuleFileNameExW(GetCurrentProcess(),modules[i],path,static_cast<DWORD>(std::size(path)));
            if(!n||n>=std::size(path))continue;std::wstring full(path);
            if(!IsSdkTraceModulePath(full,sdkRoot))continue;const auto hash=Sha256File(full);
            fprintf(output_,"S1_LIBRARY %llu phase=%s path=%ls sha256=%s\n",GetTickCount64(),phase?phase:"unspecified",full.c_str(),hash.c_str());++found;
        }
        std::wstring phaseWide;if(phase)for(const char* c=phase;*c;c++)phaseWide.push_back(static_cast<unsigned char>(*c));
        Step("S1_LIBRARIES_COMPLETE",L"phase="+(phaseWide.empty()?L"unspecified":phaseWide)+L" sdkRoot="+sdkRoot+L" matchingLoadedModules="+std::to_wstring(found)+L" moduleListTruncated="+(moduleListTruncated?L"true":L"false"));
    }
    void SampleSdk(const std::wstring& diagnostics,const char* event){
        if(!output_)return;if(sdkSamples_>=80){if(!sampleLimitWritten_){Step("SDK_SAMPLE_LIMIT",L"80 samples reached; later samples omitted");sampleLimitWritten_=true;}return;}
        DWORD handles=0;const bool handlesOk=GetProcessHandleCount(GetCurrentProcess(),&handles)!=FALSE;
        fprintf(output_,"SDK_SAMPLE %llu event=%s threads=%u handles=%s%lu %ls\n",GetTickCount64(),event,
            CurrentProcessThreadCount(),handlesOk?"":"unavailable:",handlesOk?handles:GetLastError(),diagnostics.c_str());++sdkSamples_;
    }
    ~Trace(){if(output_){Step("worker-scope-ended");fflush(output_);}}
};
}
