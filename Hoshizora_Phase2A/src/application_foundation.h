#pragma once
#include "protocol.h"
#include <shlobj.h>
#include <cwchar>
#include <cwctype>
#include <vector>
#include <string>

namespace hoshizora::foundation {
#ifdef HOSHIZORA_BETA_SAFE
inline constexpr bool BetaSafe=true;
#else
inline constexpr bool BetaSafe=false;
#endif
enum class ControlMode { Preview, Live };
struct SessionSettings { bool completed=false; ControlMode preferred=ControlMode::Preview; };
enum class ParseResult { Valid, Invalid, FutureSchema };
inline std::string Serialize(const SessionSettings& s) {
    return std::string("HOSHIZORA_SESSION\nschema=1\ncompleted=")+(s.completed?"1":"0")+"\nmode="+(s.preferred==ControlMode::Live?"live":"preview")+"\n";
}
inline ParseResult Parse(const std::string& text,SessionSettings& out) {
    out={}; const std::string prefix="HOSHIZORA_SESSION\nschema=";
    if(text.compare(0,prefix.size(),prefix)!=0)return ParseResult::Invalid;
    size_t end=text.find('\n',prefix.size());if(end==std::string::npos)return ParseResult::Invalid;
    const auto schema=text.substr(prefix.size(),end-prefix.size());
    if(schema.empty()||schema.size()>6||schema.find_first_not_of("0123456789")!=std::string::npos)return ParseResult::Invalid;
    const auto version=std::stoul(schema);if(version>1)return ParseResult::FutureSchema;if(version!=1)return ParseResult::Invalid;
    for(bool completed:{false,true})for(auto mode:{ControlMode::Preview,ControlMode::Live}){
        SessionSettings candidate{completed,mode};if(text==Serialize(candidate)){out=candidate;return ParseResult::Valid;}
    }
    return ParseResult::Invalid;
}
inline std::wstring UserRoot() {
    PWSTR path=nullptr;std::wstring result;
    if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path))&&path){result=path;CoTaskMemFree(path);result+=L"\\Hoshizora";}
    return result;
}
inline bool AbsoluteLocalRoot(const std::wstring& path) {
    // Test overrides are explicit local absolute paths, never network shares.
    return path.size()>3&&((path[0]>=L'A'&&path[0]<=L'Z')||(path[0]>=L'a'&&path[0]<=L'z'))&&path[1]==L':'&&(path[2]==L'\\'||path[2]==L'/')&&path.find(L"..") == std::wstring::npos;
}
inline bool RegularPath(const std::wstring& path,bool directory,bool allowMissing) {
    DWORD a=GetFileAttributesW(path.c_str());if(a==INVALID_FILE_ATTRIBUTES){const DWORD e=GetLastError();return allowMissing&&(e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND);}
    return !(a&FILE_ATTRIBUTE_REPARSE_POINT)&&bool(a&FILE_ATTRIBUTE_DIRECTORY)==directory;
}
inline bool ReadSmall(const std::wstring& path,std::string& text) {
    text.clear();if(!RegularPath(path,false,false))return false;
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(file==INVALID_HANDLE_VALUE)return false;
    LARGE_INTEGER size{};bool ok=GetFileSizeEx(file,&size)&&size.QuadPart>=0&&size.QuadPart<=1024;
    if(ok){text.resize(static_cast<size_t>(size.QuadPart));DWORD n=0;ok=ReadFile(file,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)&&n==text.size();}CloseHandle(file);return ok;
}
class SessionStore {
    std::wstring root_;bool protected_=false;
public:
    explicit SessionStore(std::wstring root=L""):root_(root.empty()?UserRoot():std::move(root)){}
    const std::wstring& Root()const{return root_;}
    std::wstring Path()const{return root_+L"\\session.ini";}
    bool Protected()const{return protected_;}
    bool Load(SessionSettings& settings,std::wstring& message) {
        settings={};protected_=false;std::string text;
        if(!ReadSmall(Path(),text)){message=L"Preview is the safe default. Complete setup to choose a control mode.";return false;}
        auto result=Parse(text,settings);protected_=result==ParseResult::FutureSchema;
        if(result!=ParseResult::Valid){message=protected_?L"A newer session schema is preserved. This build stays in Preview.":L"Invalid session settings; Preview selected. Hardware profiles are unchanged.";return false;}
        message=L"Setup preference loaded. This session starts in Preview; enable Live explicitly in Diagnostics.";return true;
    }
    bool Save(const SessionSettings& settings,std::wstring& message) {
        std::string prior;SessionSettings old;
        if(protected_||(ReadSmall(Path(),prior)&&Parse(prior,old)==ParseResult::FutureSchema)){protected_=true;message=L"Newer session settings were preserved. This selection applies only to this session.";return false;}
        if(!AbsoluteLocalRoot(root_)||!RegularPath(root_,true,true)||!RegularPath(Path(),false,true)){message=L"Session settings require a regular local user folder.";return false;}
        int e=SHCreateDirectoryExW(nullptr,root_.c_str(),nullptr);if(e!=ERROR_SUCCESS&&e!=ERROR_ALREADY_EXISTS&&e!=ERROR_FILE_EXISTS){message=L"Could not create session settings folder.";return false;}
        auto temporary=Path()+L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
        HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(file==INVALID_HANDLE_VALUE){message=L"Could not stage session settings.";return false;}
        auto text=Serialize(settings);DWORD n=0;bool ok=WriteFile(file,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)&&n==text.size()&&FlushFileBuffers(file);CloseHandle(file);
        if(ok)ok=MoveFileExW(temporary.c_str(),Path().c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
        if(!ok)DeleteFileW(temporary.c_str());message=ok?L"Control preference saved. No hardware command was sent.":L"Session settings could not be saved; previous settings remain.";return ok;
    }
};
struct ServiceInspection {
    bool queryAllowed=false,installed=false,running=false;
    DWORD error=0;std::wstring description;
};
inline ServiceInspection InspectService() {
#ifdef HOSHIZORA_PORTABLE_RUNTIME
    ServiceInspection info;info.installed=GetFileAttributesW((rgb::ExeDir()+L"\\HoshizoraService.exe").c_str())!=INVALID_FILE_ATTRIBUTES;info.queryAllowed=info.installed;
    rgb::Request request{};rgb::Response response{};info.running=info.installed&&rgb::Exchange(request,response,180);
    info.error=info.installed?ERROR_SUCCESS:ERROR_SERVICE_DOES_NOT_EXIST;
    info.description=info.running?L"Beta 12 portable service is running.":L"Beta 12 portable service is stopped. Start it from this package.";return info;
#else
    ServiceInspection info;SC_HANDLE manager=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
    if(!manager){info.error=GetLastError();info.description=L"Windows service manager is unavailable.";return info;}
    SC_HANDLE service=OpenServiceW(manager,rgb::ServiceName,SERVICE_QUERY_STATUS);
    if(!service){info.error=GetLastError();info.description=info.error==ERROR_SERVICE_DOES_NOT_EXIST?L"Lighting service is not installed. You can continue in Preview.":L"Unable to check the lighting service. You can continue in Preview.";CloseServiceHandle(manager);return info;}
    info.installed=true;SERVICE_STATUS_PROCESS status{};DWORD count=0;
    info.queryAllowed=QueryServiceStatusEx(service,SC_STATUS_PROCESS_INFO,reinterpret_cast<BYTE*>(&status),sizeof(status),&count)!=FALSE;
    info.running=info.queryAllowed&&status.dwCurrentState==SERVICE_RUNNING;
    if(!info.queryAllowed)info.error=GetLastError();
    info.description=!info.queryAllowed?L"Unable to read the lighting service status. You can continue in Preview.":
        info.running?L"Lighting service is running.":L"Lighting service is not running. You can continue in Preview.";
    CloseServiceHandle(service);CloseServiceHandle(manager);return info;
#endif
}
enum class ConnectionStage { Unknown, NotInstalled, Stopped, Running, IpcConnected, ProtocolCompatible, NoDevice, AdapterNotReady, OwnershipConflict, SafetyBlocked, ControlAvailable };
inline const wchar_t* ConnectionLabel(ConnectionStage state){
    switch(state){
    case ConnectionStage::NotInstalled:return L"Lighting service not installed";
    case ConnectionStage::Stopped:return L"Lighting service stopped";
    case ConnectionStage::Running:return L"Service running; IPC not connected";
    case ConnectionStage::IpcConnected:return L"IPC connected; protocol incompatible";
    case ConnectionStage::ProtocolCompatible:return L"Protocol compatible; status not accepted";
    case ConnectionStage::NoDevice:return L"No supported lighting device detected";
    case ConnectionStage::AdapterNotReady:return L"Lighting adapter not ready";
    case ConnectionStage::OwnershipConflict:return L"Hardware ownership conflict";
    case ConnectionStage::SafetyBlocked:return L"Live control blocked by safety checks";
    case ConnectionStage::ControlAvailable:return L"Control available (service report)";
    default:return L"Connection not checked";
    }
}
inline ConnectionStage ObserveConnection(const ServiceInspection& service,bool transport,const rgb::Response& r,bool safetyAllowed=true){
    if(!service.installed)return service.error==ERROR_SERVICE_DOES_NOT_EXIST?ConnectionStage::NotInstalled:ConnectionStage::Unknown;
    if(!service.queryAllowed)return ConnectionStage::Unknown;
    if(!service.running)return ConnectionStage::Stopped;
    if(!transport)return ConnectionStage::Running;
    if(r.magic!=rgb::Magic||r.version!=rgb::Version)return ConnectionStage::IpcConnected;
    if(r.ok!=1)return ConnectionStage::ProtocolCompatible;
    if(r.moon.conflict)return ConnectionStage::OwnershipConflict;
    if(r.deviceCount>32||!rgb::ValidSettings(r.settings)||!safetyAllowed)return ConnectionStage::SafetyBlocked;
    if(r.deviceCount==0&&r.moon.connected!=1&&r.strimerDetected!=1)return ConnectionStage::NoDevice;
    if(r.hardwareReady!=1)return ConnectionStage::AdapterNotReady;
    return ConnectionStage::ControlAvailable;
}
// A saved preference and completion of onboarding never activate Live control.
// An explicit in-app action must perform fresh readiness checks each session.
inline ControlMode InitialControlMode(const SessionSettings&){return ControlMode::Preview;}
struct LiveReadiness {
    bool transport=false,allowed=false;rgb::Response response{};std::wstring message;
    ConnectionStage stage=ConnectionStage::Unknown;
};
inline bool AcceptedSnapshot(const rgb::Response& response) {
    return response.magic==rgb::Magic&&response.version==rgb::Version&&response.ok==1&&
        response.deviceCount<=32&&rgb::ValidSettings(response.settings);
}
inline void SanitizeResponse(rgb::Response& response) {
    response.message[511]=0;response.moon.source[259]=0;response.moon.detail[383]=0;
    response.moon.product[63]=0;response.moon.firmware[31]=0;response.moon.serial[23]=0;
    for(auto& device:response.devices){device.name[127]=0;device.id[127]=0;}
}
inline bool CanRequestServiceStart(bool previewLocked,bool testMode,bool requestBusy,bool serviceBusy) {
    return !BetaSafe&&!previewLocked&&!testMode&&!requestBusy&&!serviceBusy;
}
inline bool CurrentHubConnection(bool transport,bool ready,const rgb::MoonStatus& hub) {
    return transport&&ready&&hub.connected==1;
}
inline bool ValidLiveResponse(const rgb::Response& response) {
    // Protocol v7 Status reports adapter availability, not fine-grained write
    // permissions or optical confirmation. Each write is still checked by the
    // service and its accepted/rejected result is recorded separately.
    return AcceptedSnapshot(response)&&response.hardwareReady==1&&
        (response.deviceCount>0||response.moon.connected==1||response.strimerDetected==1)&&!response.moon.conflict;
}
template<class Exchange>
LiveReadiness ProbeLive(const ServiceInspection& service,bool explicitConsent,Exchange exchange) {
    LiveReadiness result;
    result.stage=ObserveConnection(service,false,result.response);
    if(!explicitConsent){result.message=L"Preview selected. No IPC request was sent.";return result;}
    if(!service.queryAllowed||!service.installed||!service.running){result.message=L"Live requires a running compatible service and permission to inspect it. Preview remains available.";return result;}
    rgb::Request request{};request.command=rgb::Command::Status;result.transport=exchange(request,result.response);
    result.allowed=!BetaSafe&&result.transport&&ValidLiveResponse(result.response);
    result.stage=ObserveConnection(service,result.transport,result.response);
    result.message=BetaSafe?L"Read-only check complete. Beta Safe blocks Live activation and service start. Hardware ownership remains unverified.":result.allowed?L"Live control is available. Setup only read status; physical LED response is unverified.":
        (result.transport?L"Service replied, but no ready adapter with valid ownership was confirmed. Preview remains available.":L"Status timed out or access was denied. Preview remains available.");
    return result;
}
inline LiveReadiness ProbeLive(const ServiceInspection& service,bool explicitConsent) {
    return ProbeLive(service,explicitConsent,[](const rgb::Request& q,rgb::Response& r){return rgb::Exchange(q,r,1200);});
}
inline bool CanSubmit(ControlMode mode,bool readOnly,bool connected,bool ready,bool previewLocked=false) {
    return !previewLocked&&(!BetaSafe||readOnly)&&mode==ControlMode::Live&&(readOnly||(connected&&ready));
}
// The Diagnostics Live action sends only Status; a valid response authorizes
// Live for this session. It does not submit lighting until the user presses Apply.
inline bool CanCheckConnection(bool previewLocked,bool testMode,bool requestBusy,bool serviceBusy){
    return !previewLocked&&!testMode&&!requestBusy&&!serviceBusy;
}
inline bool CanDiscoveryAction(rgb::Command command,bool previewLocked,bool testMode,bool connected,bool conflict){
    if(BetaSafe||previewLocked||testMode||!connected||conflict)return false;
    return command==rgb::Command::Rescan||command==rgb::Command::MoonConnect;
}
enum class EvidenceValue { Unknown, No, Yes, Reported };
inline const wchar_t* EvidenceLabel(EvidenceValue v){
    switch(v){case EvidenceValue::No:return L"No";case EvidenceValue::Yes:return L"Yes";case EvidenceValue::Reported:return L"Reported by service";default:return L"Unknown";}
}
struct ConnectionFacts {
    EvidenceValue installed=EvidenceValue::Unknown,running=EvidenceValue::Unknown,ipc=EvidenceValue::Unknown,
      protocol=EvidenceValue::Unknown,adapterAvailable=EvidenceValue::Unknown,adapterReady=EvidenceValue::Unknown,
      ownership=EvidenceValue::Unknown,live=EvidenceValue::No;
};
inline ConnectionFacts ReadConnectionFacts(const ServiceInspection& scm,bool attempted,bool transport,const rgb::Response& r,bool authorized=false){
    ConnectionFacts f;using V=EvidenceValue;
    if(scm.installed)f.installed=V::Yes;else if(scm.error==ERROR_SERVICE_DOES_NOT_EXIST)f.installed=V::No;
    if(scm.queryAllowed)f.running=scm.running?V::Yes:V::No;
    if(attempted)f.ipc=transport?V::Yes:V::No;
    // Exchange may reject protocol identity while preserving its received header.
    if(transport||r.magic!=rgb::Magic||r.version!=rgb::Version)f.protocol=(r.magic==rgb::Magic&&r.version==rgb::Version)?V::Yes:V::No;
    if(transport&&AcceptedSnapshot(r)){
        f.adapterAvailable=(r.deviceCount||r.moon.connected==1||r.strimerDetected==1)?V::Reported:V::No;
        f.adapterReady=r.hardwareReady==1?V::Reported:V::No;
        if(r.moon.conflict)f.ownership=V::No;
    }
    // v7 has no independent ownership proof. Neither no conflict nor ready=1
    // establishes ownership. Beta Safe consequently cannot authorize Live.
    f.live=(!BetaSafe&&authorized)?V::Yes:V::No;return f;
}
inline bool ReadinessAfterReply(bool previous,rgb::Command command,bool transport,const rgb::Response& response) {
    if(!transport)return false;
    // Diagnostics deliberately lacks readiness/device data in the retained v7
    // response. Only a Status reply can grant or revoke adapter readiness.
    return command==rgb::Command::Status?ValidLiveResponse(response):previous;
}
inline void AdoptStatusDraft(const rgb::Settings& received,bool unsaved,rgb::Settings& draft) {
    if(!unsaved)draft=received;
}
} // namespace hoshizora::foundation
