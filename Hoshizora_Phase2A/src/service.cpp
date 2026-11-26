#include "application_identity.h"
#include "startup_policy.h"
#include "portable_startup.h"
#include "profile_persistence.h"
#include "protocol.h"
#include "vendor_backend.h"
#include "motherboard_backend.h"
#include "mooncenter_backend.h"
#include "mooncenter_import.h"
#include "effect_engine.h"
#include "storage_security.h"
#include "settings_storage.h"
#include "pilot_server.h"
#include "pilot_identity.h"
#include "runtime_server.h"
#include "strimer_frame_worker.h"
#include "strimer_matrix_engine.h"
#include <sddl.h>
#include <share.h>
#include <shlobj.h>
#include <shellapi.h>
#include <cstdio>
#include <vector>
#include <fstream>
#include <cstring>
#include <wtsapi32.h>
#include <userenv.h>
#include <filesystem>

namespace {
using namespace rgb;
namespace pilot=hoshizora::pilot;
HANDLE stopEvent=nullptr;
HANDLE sessionEvent=nullptr;
SERVICE_STATUS_HANDLE statusHandle=nullptr;
SERVICE_STATUS serviceStatus{};
bool mockMode=false;
std::wstring installDir,dataDir;
Settings current;
bool haveSaved=false,ready=false,rgbReady=false,rgbDevices=false;
bool moonProducer=false;ULONGLONG identifyRgbUntil=0;
bool moonWantActive=false;ULONGLONG moonRecoverAt=0;DWORD moonRecoverDelayMs=1500;uint64_t moonReconnectCount=0;
void ResetMoonRecovery(DWORD delayMs=1500){moonRecoverDelayMs=delayMs;moonRecoverAt=GetTickCount64()+delayMs;}
void ClearMoonRecovery(){moonWantActive=false;moonRecoverAt=0;moonRecoverDelayMs=1500;}
Backend backend;
MotherboardBackend motherboard;
MooncenterBackend mooncenter;
MoonStatus moonImportInfo{};
HANDLE sessionHelper=nullptr;
DWORD helperSession=0;
std::wstring lastMessage=L"Ready. Use Rescan to detect RGB devices.";
constexpr size_t MaxStrimerHubs=4;
struct StrimerHubSlot {
    pilot::LianLiStrimerHidTransport transport;
    pilot::StrimerProtocolController protocol{transport};
    bool connected=false,mbSynced=false;
    int ch2PortCount=-1;
    unsigned fwMajor=0,fwMinor=0;
};
std::array<StrimerHubSlot,MaxStrimerHubs> strimerHubs{};
size_t strimerHubCount=0;
pilot::StrimerFrameWorker strimerFrameWorker{strimerHubs[0].protocol};
bool strimerConnected=false,strimerActive=false,strimerStreaming=false,strimerPortsConfigured=false,strimerMbSyncActive=false;
bool timerPeriodActive=false,serviceRamNeedsElevation=false;
int startupRamRetryCount=0;
ULONGLONG startupRamNextRetryMs=0;
uint16_t strimerActiveMask=0;
ULONGLONG strimerLastFrame=0,strimerNextDueMs=0;
double strimerLastMatrixSec=0.0;
pilot::strimer::StrimerMatrixEngine strimerMatrixEngine;
constexpr ULONGLONG DefaultStrimerFrameIntervalMs=40; // Matches StrimerPlusDevice::writeDelayTime = 40 ms (25.0 Hz MCU cadence).
ULONGLONG strimerFrameIntervalMs=DefaultStrimerFrameIntervalMs;
bool strimerCommitEnableEachFrame=true;
void LoadStrimerRuntimeTuning(){
    strimerFrameIntervalMs=DefaultStrimerFrameIntervalMs;
    strimerCommitEnableEachFrame=true;
    wchar_t buf[32]{};
    if(GetEnvironmentVariableW(L"HOSHIZORA_STRIMER_INTERVAL_MS",buf,static_cast<DWORD>(std::size(buf)))>0){
        wchar_t* end=nullptr;unsigned long v=wcstoul(buf,&end,10);
        if(end&&!*end&&v>=16&&v<=80)strimerFrameIntervalMs=v;
    }
    if(GetEnvironmentVariableW(L"HOSHIZORA_STRIMER_REARM",buf,static_cast<DWORD>(std::size(buf)))>0){
        if(wcscmp(buf,L"0")==0)strimerCommitEnableEachFrame=false;
    }
}
struct StrimerTelemetrySample {
    ULONGLONG tMs=0;
    uint32_t mode=0,matrixMode=0;
    int32_t effect=0;
    uint16_t rmsMilli=0,peakMilli=0,envMilli=0,driveMilli=0,pulseMilli=0;
    uint16_t hidSendMs=0,frameGapMs=0;
    uint8_t dirtyPorts=0,queuedSignals=0,activeDrops=0,busySkips=0;
};
std::array<StrimerTelemetrySample,64> strimerTelemetryBuf{};
size_t strimerTelemetryCount=0;
ULONGLONG strimerTelemetryLastFlush=0;
uint32_t strimerBusySkips=0;
bool SafeDataFile(const std::wstring&path);
void Log(const std::wstring&s);
void FlushStrimerTelemetry(){
    if(strimerTelemetryCount==0||dataDir.empty())return;
    const std::wstring path=dataDir+L"\\strimer_telemetry.csv";
    if(!SafeDataFile(path)||!SafeDataFile(path+L".previous")){strimerTelemetryCount=0;return;}
    WIN32_FILE_ATTRIBUTE_DATA a{};
    bool needHeader=(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&a)==FALSE);
    if(!needHeader&&a.nFileSizeLow>2u*1024u*1024u){
        MoveFileExW(path.c_str(),(path+L".previous").c_str(),MOVEFILE_REPLACE_EXISTING);
        needHeader=true;
    }
    FILE* f=_wfsopen(path.c_str(),L"a",_SH_DENYNO);
    if(f){
        if(needHeader)fprintf(f,"t_ms,mode,studio_effect,matrix_mode,audio_rms,audio_peak,strimer_env,drive_level,drive_pulse,dirty_ports,hid_send_ms,frame_gap_ms,queued_signals,active_drops,busy_skips\n");
        for(size_t i=0;i<strimerTelemetryCount;i++){
            const auto& r=strimerTelemetryBuf[i];
            fprintf(f,"%llu,%u,%d,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%u,%u,%u,%u\n",
                r.tMs,r.mode,r.effect,r.matrixMode,
                r.rmsMilli/1000.0,r.peakMilli/1000.0,r.envMilli/1000.0,r.driveMilli/1000.0,r.pulseMilli/1000.0,
                r.dirtyPorts,r.hidSendMs,r.frameGapMs,r.queuedSignals,r.activeDrops,r.busySkips);
        }
        fclose(f);
    }
    strimerTelemetryCount=0;
    strimerTelemetryLastFlush=MonotonicMs();
}
void RecordStrimerTelemetry(ULONGLONG nowQpc,ULONGLONG gapMs){
    float rms=0.f,peak=0.f;backend.ReadAudioLevels(rms,peak);
    std::array<uint8_t,300>pal{};double dl=0,dp=0,al=0,rs=0;
    backend.ReadStrimerTelemetry(pal,dl,dp,al,rs);
    const bool isStudio=(current.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio));
    const Profile& ap=isStudio?current.strimer.studio:current.global;
    StrimerTelemetrySample row{};
    row.tMs=nowQpc;
    row.mode=current.strimer.mode;
    row.effect=ap.effect;
    row.matrixMode=isStudio?current.strimer.studioMatrixMode:0;
    row.rmsMilli=static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(rms*1000.f)),0,1000));
    row.peakMilli=static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(peak*1000.f)),0,1000));
    row.envMilli=static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(al*1000.0)),0,1000));
    row.driveMilli=static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(dl*1000.0)),0,1000));
    row.pulseMilli=static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(dp*1000.0)),0,1000));
    row.hidSendMs=static_cast<uint16_t>(std::min<uint32_t>(strimerFrameWorker.LastHidSendMs(),65535u));
    row.frameGapMs=static_cast<uint16_t>(std::min<ULONGLONG>(gapMs,65535u));
    row.dirtyPorts=static_cast<uint8_t>(std::min<uint32_t>(strimerFrameWorker.LastDirtyPorts(),255u));
    row.queuedSignals=static_cast<uint8_t>(std::min<unsigned>(strimerMatrixEngine.QueuedCount(),255u));
    row.activeDrops=static_cast<uint8_t>(std::min<unsigned>(strimerMatrixEngine.ActiveDropCount(0)+strimerMatrixEngine.ActiveDropCount(1),255u));
    row.busySkips=static_cast<uint8_t>(std::min<uint32_t>(strimerBusySkips,255u));
    strimerBusySkips=0;
    if(strimerTelemetryCount<strimerTelemetryBuf.size())strimerTelemetryBuf[strimerTelemetryCount++]=row;
    if(strimerTelemetryCount>=12||(strimerTelemetryLastFlush&&nowQpc-strimerTelemetryLastFlush>=300))FlushStrimerTelemetry();
}
void UpdateHighResTimer(bool enable){
    using TimerFn=UINT (WINAPI*)(UINT);
    static HMODULE winmm=LoadLibraryExW(L"winmm.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    static TimerFn beginFn=winmm?reinterpret_cast<TimerFn>(GetProcAddress(winmm,"timeBeginPeriod")):nullptr;
    static TimerFn endFn=winmm?reinterpret_cast<TimerFn>(GetProcAddress(winmm,"timeEndPeriod")):nullptr;
    if(enable&&!timerPeriodActive&&beginFn)timerPeriodActive=(beginFn(1)==0);
    else if(!enable&&timerPeriodActive&&endFn){endFn(1);timerPeriodActive=false;}
}

bool StrimerUsesHostFrames(const Settings&s){
    if(!s.enabled)return false;
    if(s.strimer.mode==static_cast<uint32_t>(StrimerMode::FollowCenter))return s.synchronized||s.space;
    if(s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio))return s.strimer.studio.enabled!=0;
    return false;
}
bool CenterStrimerActive(const Settings&s){
    if(!s.enabled)return false;
    if(s.strimer.mode==static_cast<uint32_t>(StrimerMode::Native)||s.strimer.mode==static_cast<uint32_t>(StrimerMode::MotherboardSync))return true;
    return StrimerUsesHostFrames(s);
}
uint16_t DesiredStrimerMask(const Settings&s,int ch2PortCount){
    uint16_t mask=0;
    if(s.strimer.channelMask&1u)mask|=pilot::strimer::Channel1MultiPortMask;
    if(s.strimer.channelMask&2u)mask|=pilot::strimer::Channel2PortMaskForCount(ch2PortCount);
    return mask?mask:pilot::strimer::Channel1MultiPortMask;
}
void CloseStrimer(){
    FlushStrimerTelemetry();
    strimerStreaming=false;
    strimerBusySkips=0;
    backend.SetStrimerFastPoll(false);
    UpdateHighResTimer(false);
    strimerMatrixEngine.Reset();
    strimerLastMatrixSec=0.0;
    if(!strimerFrameWorker.Stop()){lastMessage=L"Strimer sender did not stop safely; its exclusive HID handle remains open.";Log(lastMessage);return;}
    for(auto& hub : strimerHubs){hub.transport.Close();hub.connected=false;hub.mbSynced=false;hub.ch2PortCount=-1;hub.fwMajor=hub.fwMinor=0;}
    strimerHubCount=0;strimerConnected=false;strimerActive=false;strimerPortsConfigured=false;strimerMbSyncActive=false;strimerActiveMask=0;strimerLastFrame=0;strimerNextDueMs=0;
}
bool StrimerOwnerConflict(std::wstring&why){
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE){why=L"Cannot inspect L-Connect ownership before Strimer synchronization.";return true;}
    const wchar_t*blocked[]{L"L-Connect 3.exe",L"L-Connect-Service.exe",L"L-Connect-Service-Watcher.exe",L"L-Connect EdgeHub Alert Service.exe",L"L-Connect-EdgeHub.exe",L"L-Connect-EdgeHub-Alert-Service.exe",L"LedRgbService.exe"};
    PROCESSENTRY32W process{};process.dwSize=sizeof(process);bool conflict=false;
    if(!Process32FirstW(snapshot,&process)){CloseHandle(snapshot);why=L"Cannot inspect running processes before Strimer synchronization.";return true;}
    do{for(auto*name:blocked)if(!_wcsicmp(process.szExeFile,name)){why=L"Close L-Connect 3 and its service before HOSHIZORA can own Strimer: "+std::wstring(name);conflict=true;break;}if(conflict)break;}while(Process32NextW(snapshot,&process));
    CloseHandle(snapshot);return conflict;
}
bool ConnectStrimer(std::wstring&why){
    std::wstring conflict;if(StrimerOwnerConflict(conflict)){why=conflict;return false;}
    std::wstring discovery;auto found=pilot::Discover(discovery,pilot::strimer::VendorId,pilot::strimer::ProductId,pilot::strimer::UsagePage,pilot::strimer::Usage);
    found.erase(std::remove_if(found.begin(),found.end(),[](const pilot::Identity&id){return !pilot::strimer::ExactIdentity(id);}),found.end());
    if(found.empty()){why=L"Lian Li Strimer Plus V2 MI_01 was not detected. "+discovery;return false;}
    std::array<pilot::StrimerProtocolController*,MaxStrimerHubs> ptrs{};
    strimerHubCount=0;
    for(const auto& id : found){
        if(strimerHubCount>=MaxStrimerHubs)break;
        auto& hub=strimerHubs[strimerHubCount];
        std::wstring openWhy;
        if(!hub.transport.OpenExact(id,openWhy)){if(strimerHubCount==0)why=openWhy;continue;}
        hub.connected=true;
        unsigned ch2=0;std::wstring qWhy;
        hub.ch2PortCount=hub.protocol.QueryChannel2PortCount(ch2,qWhy)?static_cast<int>(ch2):-1;
        hub.protocol.QueryFirmwareVersion(hub.fwMajor,hub.fwMinor,qWhy);
        ptrs[strimerHubCount]=&hub.protocol;
        ++strimerHubCount;
    }
    if(strimerHubCount==0)return false;
    strimerFrameWorker.SetControllers(ptrs.data(),strimerHubCount);
    strimerConnected=true;
    why=std::to_wstring(strimerHubCount)+L" Strimer Plus V2 controller(s) opened cleanly (Channel 1 + Channel 2).";
    return true;
}
size_t ProbeStrimerCount(){
    std::wstring error;auto found=pilot::Discover(error,pilot::strimer::VendorId,pilot::strimer::ProductId,pilot::strimer::UsagePage,pilot::strimer::Usage);
    return static_cast<size_t>(std::count_if(found.begin(),found.end(),[](const pilot::Identity&id){return pilot::strimer::ExactIdentity(id);}));
}
bool StrimerFramesAll(const Settings&s,const std::array<uint8_t,300>&source,int ch2PortCount,std::array<pilot::strimer::PortFrame,pilot::strimer::PortCount>&out){
    std::array<uint8_t,300>palette=source;
    double driveLevel=1.0,drivePulse=0.0,audioLevel=0.0,renderSec=0.0;
    const double nowSec=static_cast<double>(MonotonicMs())/1000.0;
    if(!backend.ReadStrimerTelemetry(palette,driveLevel,drivePulse,audioLevel,renderSec)){
        renderSec=nowSec;
    }
    const double dt=strimerLastMatrixSec>0.0?std::clamp(nowSec-strimerLastMatrixSec,0.001,0.25):0.020;
    strimerLastMatrixSec=nowSec;
    const bool isStudio=(s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio));
    const Profile& activeP=isStudio?s.strimer.studio:s.global;
    pilot::strimer::StrimerMatrixInput mi{};
    mi.matrixMode=isStudio?static_cast<uint8_t>(s.strimer.studioMatrixMode):0;
    mi.studioEffect=activeP.effect;
    mi.speed=activeP.speed;
    mi.direction=activeP.direction;
    mi.ch2PortCount=ch2PortCount;
    mi.channelMask=s.strimer.channelMask;
    mi.dt=dt;
    mi.time=nowSec;
    mi.driveLevel=driveLevel;
    mi.drivePulse=drivePulse;
    mi.audioLevel=audioLevel;
    mi.audioDriven=MusicEffect(activeP.effect)||(isStudio&&StrimerMeteorUsesAudio(s));
    strimerMatrixEngine.Render(source,palette,mi,out);
    return true;
}
bool ApplyStrimerCenter(const Settings&s,std::wstring&detail){
    if(!strimerFrameWorker.Stop()){detail=L"Strimer settings were not changed because its background HID sender did not stop safely.";return false;}
    if(!CenterStrimerActive(s)){
        if(strimerConnected&&strimerActive){
            std::wstring off;bool allOk=true;
            for(size_t i=0;i<strimerHubCount;i++){
                if(strimerHubs[i].mbSynced){strimerHubs[i].protocol.SetMotherboardSync(false,off);strimerHubs[i].mbSynced=false;}
                allOk&=strimerHubs[i].protocol.ApplyOffPortsGroup(pilot::strimer::AllPortsMultiMask,off);
            }
            detail=allOk?L"Strimer Channel 1 & Channel 2 turned OFF.":(L"Strimer OFF failed; controller state is unknown. "+off);
        }
        CloseStrimer();return true;
    }
    std::wstring why;
    if(strimerConnected&&StrimerOwnerConflict(why)){detail=L"Strimer control released because another Lian Li controller process opened. "+why;CloseStrimer();return false;}
    if(!strimerConnected&&!ConnectStrimer(why)){detail=L"Strimer not synchronized: "+why;CloseStrimer();return false;}

    if(s.strimer.mode==static_cast<uint32_t>(StrimerMode::MotherboardSync)){
        for(size_t i=0;i<strimerHubCount;i++){
            if(!strimerHubs[i].protocol.SetMotherboardSync(true,why)){detail=L"Strimer Motherboard Sync failed: "+why;CloseStrimer();return false;}
            strimerHubs[i].mbSynced=true;
        }
        strimerActive=true;strimerStreaming=false;backend.SetStrimerFastPoll(false);UpdateHighResTimer(false);strimerPortsConfigured=false;strimerMbSyncActive=true;strimerActiveMask=0;strimerLastFrame=0;
        detail=L"Strimer Plus V2 switched to Motherboard ARGB Sync across all connected hubs (zero host CPU/RAM frame loop).";
        return true;
    }

    if(s.strimer.mode==static_cast<uint32_t>(StrimerMode::Native)){
        for(size_t i=0;i<strimerHubCount;i++){
            if(!strimerHubs[i].protocol.ApplyNativeSettings(s.strimer,strimerHubs[i].mbSynced,why)){detail=L"Strimer hardware-native apply failed: "+why;CloseStrimer();return false;}
            strimerHubs[i].mbSynced=false;
        }
        strimerActive=true;strimerStreaming=false;backend.SetStrimerFastPoll(false);UpdateHighResTimer(false);strimerPortsConfigured=false;strimerMbSyncActive=false;strimerActiveMask=pilot::strimer::AllPortsMultiMask;strimerLastFrame=0;
        detail=L"Strimer Plus V2 hardware-native presets applied (Complete/Individual + Ch1/Ch2; zero host frame thread).";
        return true;
    }

    // Host-rendered modes (FollowCenter & Studio)
    for(size_t i=0;i<strimerHubCount;i++){
        if(strimerHubs[i].mbSynced){strimerHubs[i].protocol.SetMotherboardSync(false,why);strimerHubs[i].mbSynced=false;}
    }
    strimerMbSyncActive=false;
    std::array<uint8_t,300>frame{};
    if(!backend.ReadStrimerFrame(frame)){detail=L"Strimer not synchronized: Center renderer did not publish a frame.";CloseStrimer();return false;}
    const uint16_t targetMask=DesiredStrimerMask(s,strimerHubs[0].ch2PortCount);
    const Profile& strimerProfile=s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)?s.strimer.studio:s.global;
    const bool hybridMatrix=(s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)&&s.strimer.studioMatrixMode!=0);
    if(strimerProfile.effect==0){
        for(size_t i=0;i<strimerHubCount;i++){
            if(!strimerHubs[i].protocol.ApplyOffPortsGroup(pilot::strimer::AllPortsMultiMask,why)){detail=L"Strimer OFF failed; controller state is unknown. "+why;CloseStrimer();return false;}
        }
        strimerActive=false;strimerStreaming=false;backend.SetStrimerFastPoll(false);UpdateHighResTimer(false);strimerPortsConfigured=false;strimerActiveMask=0;
        detail=s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)?L"Strimer Studio applied Sleep across Ch1 & Ch2.":L"Strimer turned OFF to match Center Sleep.";
        CloseStrimer();return true;
    }
    if(strimerProfile.effect==1&&!hybridMatrix){
        const std::array<uint8_t,3>color{frame[0],frame[1],frame[2]};
        const uint16_t offMask=static_cast<uint16_t>(pilot::strimer::AllPortsMultiMask&~targetMask);
        for(size_t i=0;i<strimerHubCount;i++){
            if(offMask)strimerHubs[i].protocol.ApplyOffPortsGroup(offMask,why);
            if(!strimerHubs[i].protocol.ApplyStaticPortsGroup(targetMask,color,why)){detail=L"Strimer static apply failed: "+why;CloseStrimer();return false;}
        }
        strimerActive=true;strimerStreaming=false;backend.SetStrimerFastPoll(false);UpdateHighResTimer(false);strimerPortsConfigured=false;strimerActiveMask=targetMask;strimerLastFrame=0;
        detail=s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)?L"Strimer Studio static color applied across selected channels.":L"Strimer follows Center static color across selected channels.";
        return true;
    }
    strimerLastMatrixSec=0.0;
    std::array<pilot::strimer::PortFrame,pilot::strimer::PortCount>ports{};
    StrimerFramesAll(s,frame,strimerHubs[0].ch2PortCount,ports);
    const uint16_t offMask=static_cast<uint16_t>(pilot::strimer::AllPortsMultiMask&~targetMask);
    const bool needConfig=!strimerPortsConfigured||strimerActiveMask!=targetMask;
    for(size_t i=0;i<strimerHubCount;i++){
        if(needConfig&&offMask)strimerHubs[i].protocol.ApplyOffPortsGroup(offMask,why);
        if(!strimerHubs[i].protocol.ApplyPortsFrameGroup(ports,targetMask,needConfig,why)){detail=L"Strimer host sync failed: "+why;CloseStrimer();return false;}
    }
    LoadStrimerRuntimeTuning();
    strimerActive=true;strimerStreaming=true;backend.SetStrimerFastPoll(true);UpdateHighResTimer(true);strimerPortsConfigured=true;strimerActiveMask=targetMask;
    const ULONGLONG nowInit=MonotonicMs();strimerLastFrame=nowInit;strimerNextDueMs=nowInit+strimerFrameIntervalMs;strimerBusySkips=0;strimerTelemetryLastFlush=nowInit;
    strimerFrameWorker.SetCommitEnable(strimerCommitEnableEachFrame);
    strimerFrameWorker.PrimeCache(ports,targetMask);
    if(!strimerFrameWorker.Start()){detail=L"Strimer frame worker could not start after initial frame; synchronization stopped.";CloseStrimer();return false;}
    detail=hybridMatrix?L"Strimer Studio + L-Connect matrix queued animation active (25 Hz MCU-locked QPC delta HID).":(s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)?L"Strimer Studio low-latency host animation active (25 Hz MCU-locked QPC).":L"Strimer follows Center Global/Space with 25 Hz MCU-locked QPC delta HID.");
    return true;
}

void Message(Response&r,const std::wstring&s){wcsncpy_s(r.message,s.c_str(),_TRUNCATE);}
std::wstring WinError(DWORD e=GetLastError()) { wchar_t* p=nullptr;FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,e,0,(LPWSTR)&p,0,nullptr);std::wstring s=p?p:L"Windows error";if(p)LocalFree(p);return s+L" ("+std::to_wstring(e)+L")"; }
void Log(const std::wstring&s){
    std::wstring path=dataDir+L"\\service.log";
    if(!SafeDataFile(path)||!SafeDataFile(path+L".previous"))return;
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&a)&&a.nFileSizeLow>1024*1024)MoveFileExW(path.c_str(),(path+L".previous").c_str(),MOVEFILE_REPLACE_EXISTING);
    FILE*f=_wfopen(path.c_str(),L"a, ccs=UTF-8");if(!f)return;
    SYSTEMTIME t{};GetLocalTime(&t);fwprintf(f,L"%04d-%02d-%02d %02d:%02d:%02d %s\n",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,s.c_str());fclose(f);
}
bool ProcessElevated(){
    HANDLE token=nullptr;TOKEN_ELEVATION elevation{};DWORD bytes=0;bool elevated=OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)&&GetTokenInformation(token,TokenElevation,&elevation,sizeof(elevation),&bytes)&&elevation.TokenIsElevated!=0;if(token)CloseHandle(token);return elevated;
}
std::wstring ProcessIdentity(){
    wchar_t user[256]{};DWORD count=static_cast<DWORD>(std::size(user));std::wstring name=GetUserNameW(user,&count)?user:L"unknown";
    return L"Execution account="+name+L", elevated="+(ProcessElevated()?L"yes":L"no");
}
bool ExpectsRamDevices(const Settings&s){
    return !mockMode&&s.enabled&&(s.targetMask&2u)&&s.ram.enabled;
}
void UpdateRamRecoveryState(const Settings&s){
    if(mockMode||!ExpectsRamDevices(s)){serviceRamNeedsElevation=false;startupRamNextRetryMs=0;return;}
    const auto ramEnum=backend.DescribeLightingEnumeration(2);
    if(ramEnum.rawCount>0){serviceRamNeedsElevation=false;startupRamNextRetryMs=0;}
    else serviceRamNeedsElevation=!ProcessElevated();
}
void AppendRamStatusHint(const Settings&s){
    if(!mockMode&&serviceRamNeedsElevation&&ExpectsRamDevices(s)){
        if(lastMessage.find(L"CTIIO")==std::wstring::npos&&lastMessage.find(L"Administrator")==std::wstring::npos){
            if(!lastMessage.empty())lastMessage+=L" ";
            lastMessage+=L"Lexar RAM (CTIIO) requires Administrator service elevation — click Rescan devices to restart elevated.";
        }
    }
}
bool PrepareData(){
    if(mockMode) {dataDir=installDir+L"\\simulation-data";return CreateDirectoryW(dataDir.c_str(),nullptr)||GetLastError()==ERROR_ALREADY_EXISTS;}
#ifdef HOSHIZORA_PORTABLE_RUNTIME
    dataDir=installDir+L"\\user-data\\service";std::error_code ec;std::filesystem::create_directories(dataDir,ec);
    if(ec||rgb::IsReparse(dataDir)){lastMessage=L"Portable service data directory is unavailable or is a reparse point.";return false;}return true;
#else
    // Keep Beta 12 state isolated from both prior Hoshizora beta data and the
    // legacy Luma profile in LedRamGpu.
    else { PWSTR p=nullptr;SHGetKnownFolderPath(FOLDERID_ProgramData,0,nullptr,&p);dataDir=std::wstring(p?p:L"C:\\ProgramData")+L"\\HoshizoraBeta12";CoTaskMemFree(p); }
    std::wstring error;bool ok=ProtectedDirectory(dataDir,error);if(!ok)lastMessage=error;return ok;
#endif
}
bool SafeDataFile(const std::wstring&path){
#ifdef HOSHIZORA_PORTABLE_RUNTIME
    return SafeExistingFile(path);
#else
    return mockMode?SafeExistingFile(path):SecureExistingFile(path);
#endif
}
bool Save();
bool RefreshRoute(Settings&s){
    const auto before=s.moonRoute;
    s.moonRoute={}; // Reserved v7 fields: retired virtual routing stays inactive.
    return std::memcmp(&before,&s.moonRoute,sizeof(before))!=0;
}
bool Load(){
    const std::wstring target=dataDir+L"\\profile.bin";
    if(!SafeDataFile(target))return false;
    bool migrated=false;auto read=hoshizora::ReadProfileFile(target,current,migrated);
    if(read==hoshizora::ProfileRead::Future||read==hoshizora::ProfileRead::Unsafe){Log(L"Newer or inaccessible profile preserved; startup restoration skipped.");return false;}
    if(read!=hoshizora::ProfileRead::Valid){
        const auto backup=target+L".previous";
        if(!SafeDataFile(backup)||hoshizora::ReadProfileFile(backup,current,migrated)!=hoshizora::ProfileRead::Valid){Log(L"No valid saved profile; startup restoration skipped.");return false;}
        Log(L"Recovered previous valid profile in memory. Primary file not rewritten at startup.");
    }
    RefreshRoute(current);
    if(migrated)Log(L"Legacy profile loaded through v7 migration. Disk is preserved until explicit Apply.");
    return true;
}
bool Save(){
#ifdef HOSHIZORA_PORTABLE_RUNTIME
    const auto result=hoshizora::PersistProfile(dataDir+L"\\profile.bin",current,false);
#else
    const auto result=hoshizora::PersistProfile(dataDir+L"\\profile.bin",current,!mockMode);
#endif
    if(!result.ok)Log(result.detail);
    return result.ok;
}
void ReportState(DWORD state,DWORD error=NO_ERROR){
    if(!statusHandle)return;serviceStatus.dwServiceType=SERVICE_WIN32_OWN_PROCESS;serviceStatus.dwCurrentState=state;
    serviceStatus.dwControlsAccepted=state==SERVICE_RUNNING?SERVICE_ACCEPT_STOP|SERVICE_ACCEPT_SHUTDOWN|SERVICE_ACCEPT_SESSIONCHANGE|SERVICE_ACCEPT_POWEREVENT:0;
    serviceStatus.dwWin32ExitCode=error;serviceStatus.dwWaitHint=state==SERVICE_STOP_PENDING?15000:0;serviceStatus.dwCheckPoint=0;SetServiceStatus(statusHandle,&serviceStatus);
}
bool Initialize(uint32_t targets=7,bool effects=false){
    if(mockMode){ready=true;lastMessage=L"SIMULATION — no hardware libraries loaded.";return true;}
    std::wstring rgbMessage,pcbMessage;
    if((targets&4)&&!motherboard.Ready())motherboard.Initialize(pcbMessage);
    bool needRgb=(targets&3)!=0;
    if((needRgb&&(!rgbReady||!rgbDevices))||(!rgbReady&&effects&&(motherboard.Ready()||mooncenter.Ready()||(targets&16u)))){
        rgbReady=needRgb?backend.Initialize(installDir+L"\\vendor",rgbMessage):backend.InitializeEffectsOnly(installDir+L"\\vendor",rgbMessage);
        rgbDevices=rgbReady&&needRgb;
        if(rgbReady&&needRgb){const auto gpu=backend.DescribeLightingEnumeration(1),ram=backend.DescribeLightingEnumeration(2);Log(L"SDK enumeration: targetMask="+std::to_wstring(current.targetMask)+L", RAM enabled="+std::to_wstring(current.ram.enabled)+L", GPU raw/accepted="+std::to_wstring(gpu.rawCount)+L"/"+std::to_wstring(gpu.acceptedCount)+L", RAM raw/accepted="+std::to_wstring(ram.rawCount)+L"/"+std::to_wstring(ram.acceptedCount)+L".");if((targets&2)&&ram.rawCount==0&&!ProcessElevated())rgbMessage+=L" Run service as LocalSystem or Administrator for Lexar RAM CTIIO access.";}
    }
    backend.SetMotherboardActive(motherboard.Ready());
    motherboard.SetFrameSource([](MotherboardBackend::Frame&frame){return rgbReady&&backend.ReadFrame(frame);});
    mooncenter.SetFrameSource([](MooncenterBackend::Frame&frame){return rgbReady&&backend.ReadMoonFrame(frame);});
    mooncenter.SetTemperatureSource([](){return rgbReady?backend.ReadGpuTemperature():-1;});
    ready=rgbReady||motherboard.Ready()||mooncenter.Ready();
    lastMessage=rgbMessage;if(!pcbMessage.empty()){if(!lastMessage.empty())lastMessage+=L" ";lastMessage+=pcbMessage;}
    if(lastMessage.empty())lastMessage=ready?L"Native RGB controllers are connected.":L"No supported RGB controller connected.";
    if(targets&2u)UpdateRamRecoveryState(current);
    AppendRamStatusHint(current);
    Log(lastMessage);return ready;
}
bool WantsImmerse(const Settings&s){
    if(!s.enabled||s.space||!s.synchronized)return false;
    for(int kind:{1,2,4,8,16}){
        if(kind==4&&!motherboard.Ready())continue;
        if(kind==8&&!mooncenter.Ready())continue;
        if(kind==16&&!StrimerUsesHostFrames(s))continue;
        if(DeviceEnabled(s,kind)&&RenderEffect(s,kind)==9)return true;
    }
    return false;
}
bool PcbNeedsFrame(const Settings&s){return MotherboardBackend::NeedsFrame(s);}
bool EnsureSessionHelper(const Settings&s,std::wstring&error){
    if(mockMode||!WantsImmerse(s))return true;
    DWORD ownSession=0;ProcessIdToSessionId(GetCurrentProcessId(),&ownSession);
    DWORD desiredSession=ownSession?ownSession:WTSGetActiveConsoleSessionId();
    if(sessionHelper&&helperSession==desiredSession&&WaitForSingleObject(sessionHelper,0)==WAIT_TIMEOUT)return true;
    if(sessionHelper){CloseHandle(sessionHelper);sessionHelper=nullptr;}
    std::wstring exe=installDir+L"\\"+hoshizora::SessionBinary,command=L"\""+exe+L"\""+(ownSession?L"":L" --service-managed");
    if(GetFileAttributesW(exe.c_str())==INVALID_FILE_ATTRIBUTES){error=L"Missing HoshizoraSession.exe required for Immerse.";return false;}
    DWORD session=0;ProcessIdToSessionId(GetCurrentProcessId(),&session);
    STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION pi{};BOOL ok=FALSE;
    if(session!=0)ok=CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,installDir.c_str(),&si,&pi);
    else {
        DWORD active=WTSGetActiveConsoleSessionId();HANDLE token=nullptr;LPVOID environment=nullptr;
        if(active!=0xFFFFFFFF&&WTSQueryUserToken(active,&token)){
            CreateEnvironmentBlock(&environment,token,FALSE);si.lpDesktop=const_cast<LPWSTR>(L"winsta0\\default");
            ok=CreateProcessAsUserW(token,exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT,environment,installDir.c_str(),&si,&pi);
            if(environment)DestroyEnvironmentBlock(environment);CloseHandle(token);
        }
    }
    if(!ok){error=L"Cannot start the interactive screen-color helper: "+WinError();return false;}
    CloseHandle(pi.hThread);sessionHelper=pi.hProcess;helperSession=desiredSession;return true;
}
bool ApplySettings(const Settings&requested,bool preparingMoon=false){
    Settings s=requested;RefreshRoute(s);
    std::wstring strimerMessage;
    MoonStatus hub;mooncenter.Describe(hub);
    const bool moonFrames=MoonHostMode(s.moon.mode)&&mooncenter.Ready()&&(preparingMoon||hub.streaming);
    if(MoonHostMode(s.moon.mode)&&(!s.synchronized||s.space)){lastMessage=L"Mooncenter streaming requires Link devices in Global mode. Switch the hub to Native or Disconnect before leaving Link.";return false;}
    if(!CenterStrimerActive(s))ApplyStrimerCenter(s,strimerMessage);
    if(!moonFrames)s.moon.mode=0;
    if(!Initialize(s.targetMask|(!s.pcb.enabled?4u:0u)|(StrimerUsesHostFrames(s)?16u:0u),PcbNeedsFrame(s)||moonFrames||StrimerUsesHostFrames(s)))return false;
    backend.SetMoonActive(moonFrames);
    moonProducer=moonFrames;
    bool needsRgb=rgbReady||(s.targetMask&3)||(motherboard.Ready()&&PcbNeedsFrame(s))||moonFrames||StrimerUsesHostFrames(s);
    if(needsRgb&&!rgbReady){lastMessage=L"GPU/RAM effect engine is unavailable. "+lastMessage;return false;}
    if(((s.targetMask&4)||motherboard.Ready())&&!motherboard.Validate(s,lastMessage))return false;
    if(!EnsureSessionHelper(s,lastMessage))return false;
    if(needsRgb&&!backend.Validate(s,lastMessage))return false;
    std::wstring rgbMessage,pcbMessage;
    if(needsRgb&&!backend.Apply(s,rgbMessage)){lastMessage=rgbMessage;return false;}
    if(motherboard.Ready()&&!motherboard.Apply(s,pcbMessage)){
        lastMessage=(needsRgb?L"GPU/RAM request was submitted, but PCB failed: ":L"PCB failed: ")+pcbMessage;return false;
    }
    if(CenterStrimerActive(s))ApplyStrimerCenter(s,strimerMessage);
    lastMessage=rgbMessage;if(!pcbMessage.empty()){if(!lastMessage.empty())lastMessage+=L" ";lastMessage+=pcbMessage;}if(!strimerMessage.empty()){if(!lastMessage.empty())lastMessage+=L" ";lastMessage+=strimerMessage;}
    UpdateRamRecoveryState(s);AppendRamStatusHint(s);return true;
}
bool ApplyStrimerProfile(const StrimerSettings&requested){
    if(!ValidStrimerSettings(requested)){lastMessage=L"Invalid Strimer mode, effect, color or range.";return false;}
    if(mockMode){lastMessage=L"SIMULATION: Strimer settings were not sent to hardware.";return false;}
    Settings next=current;next.strimer=requested;
    if(!ValidSettings(next)){lastMessage=L"Invalid Strimer settings; existing lighting was preserved.";return false;}
    const bool usesHost=StrimerUsesHostFrames(next);
    std::wstring rgbMessage;
    if(usesHost){
        if(!rgbReady&&!Initialize(16u,true)){lastMessage=L"Could not initialize HOSHIZORA effect engine for Strimer host mode.";return false;}
        if(!backend.Validate(next,lastMessage))return false;
        if(!backend.Apply(next,rgbMessage)){lastMessage=rgbMessage;return false;}
    }
    std::wstring strimerMessage;
    const bool applied=ApplyStrimerCenter(next,strimerMessage);
    lastMessage=rgbMessage;if(!strimerMessage.empty()){if(!lastMessage.empty())lastMessage+=L" ";lastMessage+=strimerMessage;}
    if(!applied){Log(lastMessage);return false;}
    current.strimer=requested;haveSaved=true;
    if(!Save())lastMessage+=L" Strimer settings are active, but the profile could not be saved.";
    else lastMessage+=L" Strimer settings saved cleanly.";
    Log(lastMessage);return true;
}
void SessionChanged(){
    if(mockMode||!haveSaved)return;
    if(ProcessElevated()&&ExpectsRamDevices(current)&&backend.DescribeLightingEnumeration(2).rawCount==0){
        backend.Shutdown();rgbReady=false;rgbDevices=false;
        Initialize(current.targetMask|(!current.pcb.enabled?4u:0u)|(StrimerUsesHostFrames(current)?16u:0u),true);
        if(backend.DescribeLightingEnumeration(2).rawCount==0){startupRamRetryCount=0;startupRamNextRetryMs=MonotonicMs()+4000u;}
    }
    const bool moonConnected=mooncenter.Ready();
    const bool applied=ApplySettings(current,moonConnected&&MoonHostMode(current.moon.mode));
    if(moonConnected&&current.moon.mode&&(applied||!MoonHostMode(current.moon.mode))){
        auto runtime=current.moon;if(runtime.mode==1||runtime.mode==3)runtime.enabled&=current.enabled;
        std::wstring hubMsg;mooncenter.Apply(runtime,current.moonExtra,hubMsg);
    }
    if(moonConnected&&current.moonExtra.fan.managed){std::wstring hubMsg;mooncenter.ApplyFan(current.moonExtra.fan,hubMsg);}
    if(moonWantActive&&!mooncenter.Ready())ResetMoonRecovery(1500);Log(lastMessage);
}
std::wstring RestoreMoonRuntime(const Settings&previous){
    // Restore the producer first so resuming a stream cannot send frames from
    // the failed candidate. A lost USB handle stays disconnected for reconnect.
    const bool producerRestored=ApplySettings(previous,MoonHostMode(previous.moon.mode)&&mooncenter.Ready());
    std::wstring failure=producerRestored?L"":L" Producer restoration failed: "+lastMessage;
    if(mooncenter.Ready()&&(producerRestored||!MoonHostMode(previous.moon.mode))){
        auto runtime=previous.moon;if(runtime.mode==1||runtime.mode==3)runtime.enabled&=previous.enabled;
        std::wstring message;if(!mooncenter.Apply(runtime,previous.moonExtra,message))failure+=L" Previous hub mode could not be restored: "+message;
    }
    RefreshRoute(current);
    return failure;
}
void RecoverMoonConnection(){
    if(mockMode||!moonWantActive||mooncenter.Ready())return;
    MoonStatus hub;mooncenter.Describe(hub);
    if(hub.conflict){ClearMoonRecovery();return;}
    if(!moonRecoverAt||GetTickCount64()<moonRecoverAt)return;
    std::wstring hubMessage;
    if(!mooncenter.Initialize(hubMessage)){
        mooncenter.Describe(hub);
        if(hub.conflict){ClearMoonRecovery();return;}
        moonRecoverDelayMs=std::min<DWORD>(10000u,moonRecoverDelayMs*2u);
        moonRecoverAt=GetTickCount64()+moonRecoverDelayMs;
        return;
    }
    mooncenter.SetFrameSource([](MooncenterBackend::Frame&frame){return rgbReady&&backend.ReadMoonFrame(frame);});
    mooncenter.SetTemperatureSource([](){return rgbReady?backend.ReadGpuTemperature():-1;});
    const bool wantStream=MoonHostMode(current.moon.mode);
    const bool producerOk=!wantStream||ApplySettings(current,true);
    bool restored=producerOk;
    if(restored&&current.moon.mode){
        auto runtime=current.moon;if(runtime.mode==1||runtime.mode==3)runtime.enabled&=current.enabled;
        restored=mooncenter.Apply(runtime,current.moonExtra,hubMessage);
    }
    if(restored&&current.moonExtra.fan.managed)mooncenter.ApplyFan(current.moonExtra.fan,hubMessage);
    if(restored){
        ++moonReconnectCount;moonRecoverAt=0;moonRecoverDelayMs=1500;
        lastMessage=L"Coolmoon hub reconnected automatically (#"+std::to_wstring(moonReconnectCount)+L").";
        if(!hubMessage.empty())lastMessage+=L" "+hubMessage;
        Log(lastMessage);
    }else{
        if(wantStream){moonProducer=false;backend.SetMoonActive(false);}
        mooncenter.Shutdown();
        moonRecoverDelayMs=std::min<DWORD>(10000u,moonRecoverDelayMs*2u);
        moonRecoverAt=GetTickCount64()+moonRecoverDelayMs;
    }
}
void TickBackends(){
    if(identifyRgbUntil&&GetTickCount64()>=identifyRgbUntil){identifyRgbUntil=0;ApplySettings(current,true);}
    if(mockMode)return;backend.Tick();motherboard.Tick();mooncenter.Tick();
    if(startupRamNextRetryMs&&MonotonicMs()>=startupRamNextRetryMs){
        startupRamNextRetryMs=0;
        if(ProcessElevated()&&ExpectsRamDevices(current)&&backend.DescribeLightingEnumeration(2).rawCount==0){
            ++startupRamRetryCount;
            backend.Shutdown();rgbReady=false;rgbDevices=false;
            Initialize(current.targetMask|(!current.pcb.enabled?4u:0u)|(StrimerUsesHostFrames(current)?16u:0u),true);
            if(backend.DescribeLightingEnumeration(2).acceptedCount>0){
                ApplySettings(current,moonWantActive&&mooncenter.Ready());
                Log(L"Startup RAM recovery #"+std::to_wstring(startupRamRetryCount)+L" succeeded.");
            }else if(startupRamRetryCount<3){
                static constexpr ULONGLONG retryDelays[]{4000u,8000u,15000u};
                startupRamNextRetryMs=MonotonicMs()+retryDelays[std::min(startupRamRetryCount,2)];
                Log(L"Startup RAM recovery #"+std::to_wstring(startupRamRetryCount)+L": RAM not ready yet; retrying later.");
            }else{
                Log(L"Startup RAM recovery finished without detecting RAM; use Rescan devices once ready.");
            }
        }
    }
    if(strimerConnected){std::wstring conflict;if(StrimerOwnerConflict(conflict)){lastMessage=L"Strimer control released because an external controller process appeared. "+conflict;Log(lastMessage);CloseStrimer();}}
    if(strimerStreaming&&strimerConnected){std::wstring failure;if(strimerFrameWorker.TakeFailure(failure)){lastMessage=L"Strimer background stream stopped after a HID transfer failure; no automatic retry was issued. "+failure;Log(lastMessage);CloseStrimer();}}
    if(strimerStreaming&&strimerConnected){
        const ULONGLONG nowQpc=MonotonicMs();
        const ULONGLONG lastDone=strimerFrameWorker.LastCompletedMs();
        const ULONGLONG minPostRest=(strimerFrameIntervalMs>=32)?16u:6u;
        const ULONGLONG minGapFloor=(strimerFrameIntervalMs>=36u)?37u:strimerFrameIntervalMs;
        const bool mcuReady=(lastDone==0||nowQpc<lastDone||(nowQpc-lastDone)>=minPostRest);
        const bool gapReady=(strimerLastFrame==0||nowQpc<strimerLastFrame||(nowQpc-strimerLastFrame)>=minGapFloor);
        if(nowQpc>=strimerNextDueMs&&gapReady){
            if(strimerFrameWorker.Busy()||!mcuReady){
                ++strimerBusySkips;
            }else{
                const ULONGLONG gap=strimerLastFrame?(nowQpc-strimerLastFrame):0;
                std::array<uint8_t,300>frame{};std::array<pilot::strimer::PortFrame,pilot::strimer::PortCount>ports{};
                if(!backend.ReadStrimerFrame(frame)||!StrimerFramesAll(current,frame,strimerHubs[0].ch2PortCount,ports)||!strimerFrameWorker.PublishAll(ports,strimerActiveMask)){
                    lastMessage=L"Strimer latest-frame queue stopped; no automatic retry was issued.";Log(lastMessage);CloseStrimer();
                }else{
                    strimerLastFrame=nowQpc;
                    // Never compress the following frame below minGapFloor after a delayed tick.
                    strimerNextDueMs=std::max(strimerNextDueMs+strimerFrameIntervalMs,nowQpc+minGapFloor);
                    RecordStrimerTelemetry(nowQpc,gap);
                }
            }
        }
    }
    const bool routeChanged=RefreshRoute(current);
    MoonStatus hub;mooncenter.Describe(hub);
    if(moonProducer&&(!mooncenter.Ready()||!hub.streaming)){
        moonProducer=false;backend.SetMoonActive(false);
        auto detail=std::wstring(hub.detail);if(rgbReady&&!ApplySettings(current))detail+=L" RGB fallback failed: "+lastMessage;
        lastMessage=detail;Log(lastMessage);
        if(hub.conflict)ClearMoonRecovery();
        else if(moonWantActive&&!mooncenter.Ready()&&!moonRecoverAt)ResetMoonRecovery(1500);
    }else if(routeChanged&&moonProducer&&rgbReady){
        std::wstring message;if(!backend.Apply(current,message)){lastMessage=message;Log(lastMessage);}
    }
    if(moonWantActive&&!mooncenter.Ready()){
        mooncenter.Describe(hub);
        if(hub.conflict)ClearMoonRecovery();
        else if(!moonRecoverAt)ResetMoonRecovery(1500);
        RecoverMoonConnection();
    }
    if(!motherboard.LastError().empty())lastMessage=motherboard.LastError();
}
DWORD PollInterval(){
    if(mockMode)return INFINITE;
    const ULONGLONG nowQpc=MonotonicMs();
    DWORD recoverWait=INFINITE,ramWait=INFINITE,strimerWait=strimerConnected?1000u:INFINITE;
    if(strimerStreaming){
        const ULONGLONG minGapFloor=(strimerFrameIntervalMs>=36u)?37u:strimerFrameIntervalMs;
        const ULONGLONG due=strimerLastFrame?std::max(strimerNextDueMs,strimerLastFrame+minGapFloor):strimerNextDueMs;
        strimerWait=due>nowQpc?static_cast<DWORD>(std::min<ULONGLONG>(strimerFrameIntervalMs,due-nowQpc)):1u;
    }
    if(startupRamNextRetryMs){
        ramWait=startupRamNextRetryMs<=nowQpc?1u:static_cast<DWORD>(std::min<ULONGLONG>(15000u,startupRamNextRetryMs-nowQpc));
    }
    if(moonWantActive&&!mooncenter.Ready()&&moonRecoverAt){
        const ULONGLONG now=GetTickCount64();
        recoverWait=moonRecoverAt<=now?1u:static_cast<DWORD>(std::min<ULONGLONG>(30000u,moonRecoverAt-now));
    }
    return std::min<DWORD>({backend.PollIntervalMs(),motherboard.PollIntervalMs(),mooncenter.PollIntervalMs(),identifyRgbUntil?100u:INFINITE,strimerWait,ramWait,recoverWait});
}
struct ScmStartupApi {
    SC_HANDLE service;DWORD error=ERROR_SUCCESS;
    DWORD Error()const{return error;}
    bool Read(hoshizora::StartupState& state){
        DWORD bytes=0;QueryServiceConfigW(service,nullptr,0,&bytes);
        if(!bytes||bytes>65536){error=GetLastError();return false;}
        std::vector<BYTE> buffer(bytes);auto*config=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buffer.data());
        if(!QueryServiceConfigW(service,config,bytes,&bytes)){error=GetLastError();return false;}
        SERVICE_DELAYED_AUTO_START_INFO delayed{};
        if(!QueryServiceConfig2W(service,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,reinterpret_cast<BYTE*>(&delayed),sizeof(delayed),&bytes)){error=GetLastError();return false;}
        state={config->dwStartType,delayed.fDelayedAutostart!=FALSE};error=ERROR_SUCCESS;return true;
    }
    bool SetType(DWORD value){bool ok=ChangeServiceConfigW(service,SERVICE_NO_CHANGE,value,SERVICE_NO_CHANGE,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr)!=FALSE;error=ok?ERROR_SUCCESS:GetLastError();return ok;}
    bool SetDelayed(bool value){SERVICE_DELAYED_AUTO_START_INFO delay{value?TRUE:FALSE};bool ok=ChangeServiceConfig2W(service,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,&delay)!=FALSE;error=ok?ERROR_SUCCESS:GetLastError();return ok;}
};
bool ConfigureStartup(bool enabled,std::wstring& message){
    if(mockMode){message=L"SIMULATION - service startup accepted; no Windows configuration changed.";return true;}
    SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
    SC_HANDLE svc=scm?OpenServiceW(scm,ServiceName,SERVICE_CHANGE_CONFIG|SERVICE_QUERY_CONFIG):nullptr;
    if(!svc){DWORD error=GetLastError();if(scm)CloseServiceHandle(scm);message=L"Cannot update service startup: "+WinError(error);return false;}
    ScmStartupApi api{svc};auto result=hoshizora::ConfigureServiceStartup(api,enabled);
    CloseServiceHandle(svc);CloseServiceHandle(scm);
    if(result.ok)message=enabled?L"Service starts with Windows (delayed). Only successfully saved profiles restore; GUI stays closed.":L"Automatic service startup disabled. Running lighting and saved profiles are unchanged.";
    else message=L"Cannot update service startup: "+WinError(result.error)+(result.rolledBack?L" Previous configuration restored.":L" Configuration needs inspection; rollback was not confirmed.");
    return result.ok;
}
Response Handle(const Request&q){
    RefreshRoute(current);
    Response r{};r.settings=current;
    bool importedDraft=false;MoonSettings draft{};MoonExtended extraDraft{};
    if(q.magic!=Magic||q.version!=Version){Message(r,L"Invalid IPC protocol/version.");return r;}
    if(identifyRgbUntil&&q.command!=Command::Status&&q.command!=Command::Diagnostics&&q.command!=Command::Startup){identifyRgbUntil=0;ApplySettings(current,true);}
    switch(q.command){
    case Command::Status:
        UpdateRamRecoveryState(current);AppendRamStatusHint(current);r.ok=1;break;
    case Command::Diagnostics:r.ok=1;mooncenter.Describe(r.moon);Message(r,backend.Diagnostics()+L"; "+mooncenter.Diagnostics()+L" reconnects="+std::to_wstring(moonReconnectCount));return r;
    case Command::Startup:
        if(q.settings.enabled>1){Message(r,L"Invalid startup value.");return r;}
        r.ok=ConfigureStartup(q.settings.enabled!=0,lastMessage);Log(lastMessage);break;
    case Command::StrimerApply:
        r.ok=ApplyStrimerProfile(q.settings.strimer);break;
    case Command::Rescan:
        if(!mockMode){
            // Both managers retain cached device descriptions while static
            // writers are parked. A real rescan must discard those managers
            // so failed detection can also be retried by the next Apply.
            CloseStrimer();motherboard.Shutdown();backend.Shutdown();
            rgbReady=false;rgbDevices=false;ready=false;
        }
        r.ok=Initialize();
        if(r.ok&&haveSaved&&!mockMode)r.ok=ApplySettings(current);
        break;
    case Command::Apply: {
        // RGB and hub edits have separate Apply actions. Stale GUI snapshots
        // must never detach or overwrite an already running hub mode.
        Settings next=q.settings;next.moon=current.moon;next.moonExtra=current.moonExtra;next.moonRoute=current.moonRoute;
        if(!ValidSettings(next)){Message(r,L"Invalid effect, color, range, or target. Nothing was applied.");return r;}
        r.ok=mockMode||ApplySettings(next);
        if(r.ok&&(next.moon.mode==1||next.moon.mode==3)&&mooncenter.Ready()&&next.enabled!=current.enabled){auto runtime=next.moon;runtime.enabled&=next.enabled;r.ok=mooncenter.Apply(runtime,next.moonExtra,lastMessage);}
        if(r.ok){current=next;haveSaved=true;if(!Save()){r.ok=0;lastMessage+=L" Profile is active, but could not be saved to disk.";}else {
#ifdef HOSHIZORA_PORTABLE_RUNTIME
            lastMessage+=L" Applied profile saved for Beta 12 portable service restore.";
#else
            lastMessage+=L" Applied profile saved for Windows service startup.";
#endif
        }}
        Log(lastMessage);break;
    }
    case Command::MoonConnect:
        r.ok=!mockMode&&mooncenter.Initialize(lastMessage);
        RefreshRoute(current);
        if(mockMode)lastMessage=L"SIMULATION: no hub is connected.";
        mooncenter.SetFrameSource([](MooncenterBackend::Frame&frame){return rgbReady&&backend.ReadMoonFrame(frame);});
        mooncenter.SetTemperatureSource([](){return rgbReady?backend.ReadGpuTemperature():-1;});
        Log(lastMessage);break;
    case Command::MoonImport:
        r.ok=ImportMoonSettings(draft,moonImportInfo,lastMessage,&extraDraft);importedDraft=r.ok!=0;break;
    case Command::MoonApply: {
        Settings next=current;next.moon=q.settings.moon;next.moonExtra=q.settings.moonExtra;next.moonExtra.fan=current.moonExtra.fan;
        if(!ValidMoonSettings(next.moon)||!ValidMoonExtended(next.moonExtra)){lastMessage=L"Invalid hub settings. Nothing was applied.";break;}
        if(MoonHostMode(next.moon.mode)&&(!next.synchronized||next.space)){lastMessage=L"Apply Link devices in Global mode before enabling hub streaming.";break;}
        if(mockMode){lastMessage=L"SIMULATION: hub writes are unavailable.";break;}
        if(!mooncenter.Validate(next.moon,lastMessage))break;
        const bool producerChanged=MoonHostMode(next.moon.mode)||MoonHostMode(current.moon.mode);
        if(producerChanged&&!ApplySettings(next,MoonHostMode(next.moon.mode))){std::wstring failure=lastMessage;lastMessage=failure+RestoreMoonRuntime(current);break;}
        auto runtime=next.moon;if(runtime.mode==1||runtime.mode==3)runtime.enabled&=next.enabled;
        r.ok=mooncenter.Apply(runtime,next.moonExtra,lastMessage);
        if(r.ok){current.moon=next.moon;current.moonExtra=next.moonExtra;haveSaved=true;moonWantActive=(current.moon.mode!=0||current.moonExtra.fan.managed!=0);moonRecoverAt=0;moonRecoverDelayMs=1500;if(!Save()){r.ok=0;lastMessage+=L" Hub is active, but profile could not be saved.";}}
        else if(producerChanged){std::wstring failure=lastMessage;lastMessage=failure+RestoreMoonRuntime(current);}
        Log(lastMessage);break;
    }
    case Command::MoonDisconnect: {
        ClearMoonRecovery();
        if(current.moonExtra.fan.managed&&mooncenter.Ready()){auto fan=current.moonExtra.fan;fan.mode=0;mooncenter.ApplyFan(fan,lastMessage);}
        mooncenter.Shutdown();current.moon.mode=0;current.moonExtra.fan.managed=0;backend.SetMoonActive(false);moonProducer=false;RefreshRoute(current);
        std::wstring producerMessage;if(rgbReady&&!mockMode&&!ApplySettings(current))producerMessage=L" RGB fallback failed: "+lastMessage;
        haveSaved=true;r.ok=Save();lastMessage=L"Hub disconnected. The last runtime color stays; boot memory is unchanged.";
        lastMessage+=producerMessage;if(!r.ok)lastMessage+=L" Could not save disconnected state.";Log(lastMessage);break;
    }
    case Command::MoonControl:{
        r.ok=!mockMode&&mooncenter.Control(q.control,q.settings.moonExtra,lastMessage);
        if(r.ok&&q.control.action==static_cast<uint32_t>(MoonAction::BootMode)&&q.control.value==1){current.moonExtra.boot=q.settings.moonExtra.boot;haveSaved=true;if(!Save()){r.ok=0;lastMessage+=L" Could not save the fixed boot draft locally.";}}
        if(mockMode)lastMessage=L"SIMULATION: no hardware command was sent.";Log(lastMessage);break;}
    case Command::MoonRoute:lastMessage=L"RAM/GPU hub-slot routing has been removed.";break;
    case Command::MoonFan:{
        const auto&fan=q.settings.moonExtra.fan;
        if(!ValidMoonFan(fan)){lastMessage=L"Invalid fan settings.";break;}
        if(!mockMode&&fan.mode==2&&!rgbReady)Initialize(0,true);
        r.ok=!mockMode&&mooncenter.ApplyFan(fan,lastMessage);
        if(r.ok){current.moonExtra.fan=fan;haveSaved=true;moonWantActive=(current.moon.mode!=0||current.moonExtra.fan.managed!=0);moonRecoverAt=0;if(!Save()){r.ok=0;lastMessage+=L" Fan mode active but could not be saved locally.";}}
        if(mockMode)lastMessage=L"SIMULATION: fan control unchanged.";Log(lastMessage);break;}
    case Command::IdentifyRgb:{
        if(q.control.port>2){lastMessage=L"Invalid RGB device selection.";break;}
        Settings preview=current;Profile*profiles[]{&preview.gpu,&preview.ram,&preview.pcb};
        if(current.synchronized||current.space)for(int i=0;i<3;i++)if(current.targetMask&(1u<<i)){int enabled=profiles[i]->enabled;*profiles[i]=current.global;profiles[i]->enabled=enabled;}
        preview.enabled=1;preview.synchronized=0;preview.space=0;preview.moon.mode=0;
        const unsigned selectedMask=1u<<q.control.port;
        for(int i=0;i<3;i++)if(selectedMask&(1u<<i)){auto&selected=*profiles[i];selected.effect=1;selected.enabled=1;selected.red=selected.green=selected.blue=255;selected.brightness=100;}
        r.ok=!mockMode&&ApplySettings(preview);if(r.ok){identifyRgbUntil=GetTickCount64()+4000;lastMessage=L"Selected RGB controller is white for four seconds, then the saved lighting resumes. Hub color pauses during identification.";}else if(!mockMode){auto error=lastMessage;ApplySettings(current,true);lastMessage=error;}break;}
    case Command::MoonSaveMemory:
        r.ok=!mockMode&&mooncenter.SaveMemory(lastMessage);if(mockMode)lastMessage=L"SIMULATION: boot memory was not changed.";Log(lastMessage);break;
    case Command::Stop:r.ok=1;lastMessage=L"Background controller stopping.";SetEvent(stopEvent);break;
    default:Message(r,L"Unknown IPC command.");return r;
    }
    RefreshRoute(current);r.settings=current;r.hardwareReady=ready&&!mockMode;
    const size_t probedStrimer=mockMode?0:(strimerConnected?strimerHubCount:ProbeStrimerCount());
    r.strimerDetected=probedStrimer>0?1u:0u;r.strimerSynchronized=strimerActive?1u:0u;
    r.strimer.detected=r.strimerDetected;r.strimer.synchronized=r.strimerSynchronized;
    r.strimer.controllerCount=static_cast<uint32_t>(probedStrimer);
    r.strimer.mbSyncActive=strimerMbSyncActive?1u:0u;
    r.strimer.ch2PortCount=strimerConnected?strimerHubs[0].ch2PortCount:-1;
    r.strimer.fwMajor=strimerConnected?strimerHubs[0].fwMajor:0;
    r.strimer.fwMinor=strimerConnected?strimerHubs[0].fwMinor:0;
    r.strimer.availableMask=strimerConnected?(strimerHubs[0].ch2PortCount==4?0x03FFu:0x0FFFu):0u;
    if(strimerConnected){
        std::wstring sdet=L"Connected ("+std::to_wstring(strimerHubCount)+L" hub)";
        if(r.strimer.fwMajor||r.strimer.fwMinor)sdet+=L" · FW v"+std::to_wstring(r.strimer.fwMajor)+L"."+std::to_wstring(r.strimer.fwMinor);
        if(r.strimer.ch2PortCount==4||r.strimer.ch2PortCount==6)sdet+=L" · Ch2 "+std::to_wstring(r.strimer.ch2PortCount)+L"-port";
        wcsncpy_s(r.strimer.detail,sdet.c_str(),_TRUNCATE);
    }else if(r.strimerDetected){
        std::wstring conflict;const wchar_t* hint=StrimerOwnerConflict(conflict)?L"Blocked by L-Connect 3":L"Detected · ready to Apply";
        wcsncpy_s(r.strimer.detail,hint,_TRUNCATE);
    }
    if(!mockMode){if(rgbReady)backend.Describe(r);motherboard.Describe(r);r.hardwareReady=r.deviceCount||mooncenter.Ready()||r.strimerDetected?1u:0u;}
    mooncenter.Describe(r.moon);r.moon.imported=moonImportInfo.imported;
    wcsncpy_s(r.moon.source,moonImportInfo.source,_TRUNCATE);
    if(importedDraft){r.settings.moon=draft;r.settings.moonExtra=extraDraft;wcsncpy_s(r.moon.detail,lastMessage.c_str(),_TRUNCATE);}
    Message(r,lastMessage);return r;
}
// All I/O is overlapped and bounded, so an incomplete client cannot hold the service alive.
bool Await(HANDLE pipe,OVERLAPPED&ov,BOOL immediate,DWORD&bytes,DWORD timeout){
    if(immediate)return true;DWORD e=GetLastError();if(e!=ERROR_IO_PENDING)return false;
    HANDLE waits[]{stopEvent,ov.hEvent,sessionEvent};DWORD w;
    do {
        DWORD interval=timeout==INFINITE?PollInterval():timeout;
        w=WaitForMultipleObjects(3,waits,FALSE,interval);
        if(w==WAIT_OBJECT_0+2){ResetEvent(sessionEvent);SessionChanged();continue;}
        if(w==WAIT_TIMEOUT&&timeout==INFINITE)TickBackends();else break;
    }while(true);
    if(w==WAIT_OBJECT_0+1)return GetOverlappedResult(pipe,&ov,&bytes,FALSE)!=FALSE;
    CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&bytes,TRUE);return false;
}
int Serve(){
    HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,FALSE};PSECURITY_DESCRIPTOR sd=nullptr;
    // 0x12019b grants local clients read/write without FILE_CREATE_PIPE_INSTANCE.
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;0x12019b;;;IU)",SDDL_REVISION_1,&sd,nullptr))return 3;
    sa.lpSecurityDescriptor=sd;
    HANDLE mutex=CreateMutexW(&sa,TRUE,mockMode?L"Local\\LumaRgbBeta11.Mock.Owner":L"Global\\LumaRgbBeta11.Owner");
    if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS){if(mutex)CloseHandle(mutex);LocalFree(sd);return 4;}
    if(!PrepareData()){ReleaseMutex(mutex);CloseHandle(mutex);LocalFree(sd);if(SUCCEEDED(com))CoUninitialize();return 5;}
    haveSaved=Load();Log(mockMode?L"Simulation server started.":L"Native controller started. "+ProcessIdentity());
    ReportState(SERVICE_RUNNING);
    if(haveSaved&&!mockMode){
        moonWantActive=(current.moon.mode!=0||current.moonExtra.fan.managed!=0);
        std::wstring hubMessage;bool hubReady=moonWantActive&&mooncenter.Initialize(hubMessage);
        RefreshRoute(current);Initialize();bool applied=ApplySettings(current,hubReady&&MoonHostMode(current.moon.mode));
        if(hubReady&&current.moon.mode&&(applied||!MoonHostMode(current.moon.mode))){auto runtime=current.moon;if(runtime.mode==1||runtime.mode==3)runtime.enabled&=current.enabled;mooncenter.Apply(runtime,current.moonExtra,hubMessage);}
        if(hubReady&&current.moonExtra.fan.managed)mooncenter.ApplyFan(current.moonExtra.fan,hubMessage);
        if(moonWantActive&&!mooncenter.Ready()){MoonStatus st;mooncenter.Describe(st);if(st.conflict)ClearMoonRecovery();else ResetMoonRecovery(1500);}
        if(ProcessElevated()&&ExpectsRamDevices(current)&&backend.DescribeLightingEnumeration(2).rawCount==0){
            startupRamRetryCount=0;startupRamNextRetryMs=MonotonicMs()+4000u;
            Log(L"Lexar RAM not detected on cold-boot scan; scheduled bounded startup retries (+4s, +8s, +15s).");
        }
        if(!hubMessage.empty())lastMessage+=L" "+hubMessage;Log(lastMessage);
    }
    HANDLE ioEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE pipe=CreateNamedPipeW(mockMode?MockPipeName:PipeName,PIPE_ACCESS_DUPLEX|FILE_FLAG_OVERLAPPED|FILE_FLAG_FIRST_PIPE_INSTANCE,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,sizeof(Response),sizeof(Request),3000,&sa);
    if(pipe==INVALID_HANDLE_VALUE)Log(L"Cannot create exclusive pipe: "+WinError());
    while(pipe!=INVALID_HANDLE_VALUE&&WaitForSingleObject(stopEvent,0)==WAIT_TIMEOUT){
        TickBackends();
        OVERLAPPED ov{};ov.hEvent=ioEvent;ResetEvent(ioEvent);DWORD bytes=0;
        BOOL connected=ConnectNamedPipe(pipe,&ov);DWORD ce=connected?ERROR_SUCCESS:GetLastError();
        bool accepted=connected||ce==ERROR_PIPE_CONNECTED;
        if(!accepted&&ce==ERROR_IO_PENDING){SetLastError(ce);accepted=Await(pipe,ov,FALSE,bytes,INFINITE);}
        if(accepted){
            Request q{};ov={};ov.hEvent=ioEvent;ResetEvent(ioEvent);bytes=0;
            BOOL started=ReadFile(pipe,&q,sizeof(q),&bytes,&ov);
            if(Await(pipe,ov,started,bytes,3000)&&bytes==sizeof(q)){
                Response r=Handle(q);ov={};ov.hEvent=ioEvent;ResetEvent(ioEvent);bytes=0;
                // A Stop response is allowed to complete even though the stop event was set.
                BOOL written=WriteFile(pipe,&r,sizeof(r),&bytes,&ov);
                if(!written&&GetLastError()==ERROR_IO_PENDING){if(WaitForSingleObject(ioEvent,3000)==WAIT_OBJECT_0)GetOverlappedResult(pipe,&ov,&bytes,FALSE);else{CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&bytes,TRUE);}}
                // Keep the response available until read; acknowledgement is bounded.
                ov={};ov.hEvent=ioEvent;ResetEvent(ioEvent);uint8_t ack=0;bytes=0;
                BOOL ackRead=ReadFile(pipe,&ack,1,&bytes,&ov);
                if(!ackRead&&GetLastError()==ERROR_IO_PENDING){if(WaitForSingleObject(ioEvent,1500)==WAIT_OBJECT_0)GetOverlappedResult(pipe,&ov,&bytes,FALSE);else{CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&bytes,TRUE);}}
            }
        }
        DisconnectNamedPipe(pipe);
    }
    if(pipe!=INVALID_HANDLE_VALUE)CloseHandle(pipe);
    ReportState(SERVICE_STOP_PENDING);CloseStrimer();mooncenter.Shutdown();motherboard.Shutdown();backend.Shutdown();ready=false;if(sessionHelper){CloseHandle(sessionHelper);sessionHelper=nullptr;}CloseHandle(ioEvent);ReleaseMutex(mutex);CloseHandle(mutex);LocalFree(sd);Log(L"Controller stopped.");if(SUCCEEDED(com))CoUninitialize();return 0;
}
DWORD WINAPI ServiceControl(DWORD code,DWORD eventType,LPVOID,LPVOID){if(code==SERVICE_CONTROL_STOP||code==SERVICE_CONTROL_SHUTDOWN){ReportState(SERVICE_STOP_PENDING);SetEvent(stopEvent);}else if(code==SERVICE_CONTROL_INTERROGATE)SetServiceStatus(statusHandle,&serviceStatus);else if((code==SERVICE_CONTROL_SESSIONCHANGE&&(eventType==WTS_SESSION_LOGON||eventType==WTS_SESSION_UNLOCK||eventType==WTS_CONSOLE_CONNECT))||(code==SERVICE_CONTROL_POWEREVENT&&(eventType==PBT_APMRESUMEAUTOMATIC||eventType==PBT_APMRESUMESUSPEND)))SetEvent(sessionEvent);return NO_ERROR;}
void WINAPI ServiceMain(DWORD,LPWSTR*){statusHandle=RegisterServiceCtrlHandlerExW(ServiceName,ServiceControl,nullptr);if(!statusHandle)return;ReportState(SERVICE_START_PENDING);int rc=Serve();ReportState(SERVICE_STOPPED,rc?ERROR_SERVICE_SPECIFIC_ERROR:0);}
BOOL WINAPI ConsoleControl(DWORD){if(stopEvent)SetEvent(stopEvent);return TRUE;}
int Start(){
    SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);SC_HANDLE svc=scm?OpenServiceW(scm,ServiceName,SERVICE_START|SERVICE_QUERY_STATUS):nullptr;
    if(svc){bool ok=StartServiceW(svc,0,nullptr)||GetLastError()==ERROR_SERVICE_ALREADY_RUNNING;DWORD e=GetLastError();CloseServiceHandle(svc);CloseServiceHandle(scm);if(!ok){fwprintf(stderr,L"%s\n",WinError(e).c_str());return 1;}return 0;}
    if(scm)CloseServiceHandle(scm);
    Request q{};Response r{};if(Exchange(q,r,200))return 0;
    std::wstring cmd=L"\""+installDir+L"\\"+hoshizora::ServiceBinary+L"\" --console";STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    bool ok=CreateProcessW(nullptr,cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,installDir.c_str(),&si,&pi)!=FALSE;
    if(ok){CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}return ok?0:1;
}
#ifndef HOSHIZORA_PORTABLE_RUNTIME
bool AllowInteractiveStart(SC_HANDLE service){
    DWORD needed=0;QueryServiceObjectSecurity(service,DACL_SECURITY_INFORMATION,nullptr,0,&needed);
    if(!needed)return false;std::vector<BYTE> buffer(needed);
    if(!QueryServiceObjectSecurity(service,DACL_SECURITY_INFORMATION,buffer.data(),needed,&needed))return false;
    BOOL present=FALSE,defaulted=FALSE;PACL oldAcl=nullptr;
    if(!GetSecurityDescriptorDacl(buffer.data(),&present,&oldAcl,&defaulted)||!present||!oldAcl)return false;
    BYTE sid[SECURITY_MAX_SID_SIZE]{};DWORD sidSize=sizeof(sid);
    if(!CreateWellKnownSid(WinInteractiveSid,nullptr,sid,&sidSize))return false;
    EXPLICIT_ACCESSW entry{};entry.grfAccessPermissions=SERVICE_START|SERVICE_QUERY_STATUS|SERVICE_QUERY_CONFIG|READ_CONTROL;
    entry.grfAccessMode=GRANT_ACCESS;entry.grfInheritance=NO_INHERITANCE;
    entry.Trustee.TrusteeForm=TRUSTEE_IS_SID;entry.Trustee.TrusteeType=TRUSTEE_IS_WELL_KNOWN_GROUP;entry.Trustee.ptstrName=reinterpret_cast<LPWSTR>(sid);
    PACL acl=nullptr;if(SetEntriesInAclW(1,&entry,oldAcl,&acl)!=ERROR_SUCCESS)return false;
    SECURITY_DESCRIPTOR descriptor{};bool ok=InitializeSecurityDescriptor(&descriptor,SECURITY_DESCRIPTOR_REVISION)&&
        SetSecurityDescriptorDacl(&descriptor,TRUE,acl,FALSE)&&SetServiceObjectSecurity(service,DACL_SECURITY_INFORMATION,&descriptor);
    LocalFree(acl);return ok;
}
int Install(bool remove){
    SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT|SC_MANAGER_CREATE_SERVICE);if(!scm){fwprintf(stderr,L"%s\n",WinError().c_str());return 1;}
    SC_HANDLE svc=OpenServiceW(scm,ServiceName,SERVICE_ALL_ACCESS);bool ok=false;
    if(remove){if(!svc){CloseServiceHandle(scm);return GetLastError()==ERROR_SERVICE_DOES_NOT_EXIST?0:1;}SERVICE_STATUS ss{};ControlService(svc,SERVICE_CONTROL_STOP,&ss);ok=DeleteService(svc)!=FALSE;}
    else {
        DWORD savedStart=SERVICE_DEMAND_START;SERVICE_DELAYED_AUTO_START_INFO savedDelay{FALSE};
        if(svc){
            DWORD needed=0;QueryServiceConfigW(svc,nullptr,0,&needed);std::vector<BYTE> buffer(needed);
            auto* config=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buffer.data());
            if(!needed||!QueryServiceConfigW(svc,config,needed,&needed)||!QueryServiceConfig2W(svc,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,reinterpret_cast<BYTE*>(&savedDelay),sizeof(savedDelay),&needed)){CloseServiceHandle(svc);CloseServiceHandle(scm);return 1;}
            savedStart=config->dwStartType;
        }
        // A SYSTEM service never runs writable workspace executables. Keep the
        // editable project portable, and copy this fixed runtime into Program Files.
        PWSTR folder=nullptr;HRESULT hr=SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&folder);
        if(FAILED(hr)||!folder){if(svc)CloseServiceHandle(svc);CloseServiceHandle(scm);return 1;}
        std::wstring target=std::wstring(folder)+L"\\HoshizoraBeta11";CoTaskMemFree(folder);std::wstring error;
        bool prepared=ProtectedDirectory(target,error)&&ProtectedDirectory(target+L"\\vendor",error)&&ProtectedDirectory(target+L"\\vendor\\iGameAPI",error)&&PrepareData();
        if(!prepared){fwprintf(stderr,L"%s\n",error.empty()?lastMessage.c_str():error.c_str());if(svc)CloseServiceHandle(svc);CloseServiceHandle(scm);return 1;}
        if(svc){
            SERVICE_STATUS ss{};ControlService(svc,SERVICE_CONTROL_STOP,&ss);ULONGLONG deadline=GetTickCount64()+20000;
            do{if(!QueryServiceStatus(svc,&ss)||ss.dwCurrentState==SERVICE_STOPPED)break;Sleep(100);}while(GetTickCount64()<deadline);
            if(ss.dwCurrentState!=SERVICE_STOPPED){CloseServiceHandle(svc);CloseServiceHandle(scm);return 1;}
        }
        const wchar_t* runtime[]={hoshizora::ServiceBinary,hoshizora::SessionBinary,hoshizora::GuiBinary,L"HoshizoraStartup.exe",L"vendor\\License.txt",L"vendor\\manifest.json",L"vendor\\external-dependencies.json",L"vendor\\iGameAPI\\iGameGCard.dll",L"vendor\\iGameAPI\\iGameDRAM.dll",L"vendor\\iGameAPI\\iGameRGBDevice.dll",L"vendor\\iGameAPI\\iGameEasyCalc.dll",L"vendor\\iGameAPI\\iGameSpaceCalc.dll",L"vendor\\iGameAPI\\iGameSpaceCalc.vendor.dll",L"vendor\\iGameAPI\\iGameAPI.NVAPI.dll",L"vendor\\iGameAPI\\msvcp140.dll",L"vendor\\iGameAPI\\vcruntime140.dll",L"vendor\\iGameAPI\\vcruntime140_1.dll",L"vendor\\iGameAPI\\iGameAPI.LED.Immersive.exe"};
        if(_wcsicmp(installDir.c_str(),target.c_str()))for(const wchar_t* relative:runtime){
            std::wstring from=installDir+L"\\"+relative,to=target+L"\\"+relative;
            if(!CopyProtectedFile(from,to)){fwprintf(stderr,L"Cannot stage %s: %s\n",relative,WinError().c_str());if(svc)CloseServiceHandle(svc);CloseServiceHandle(scm);return 1;}
        }
        else for(const wchar_t*relative:runtime)if(GetFileAttributesW((target+L"\\"+relative).c_str())==INVALID_FILE_ATTRIBUTES||!SecureExistingFile(target+L"\\"+relative)){if(svc)CloseServiceHandle(svc);CloseServiceHandle(scm);return 1;}
        std::wstring cmd=L"\""+target+L"\\"+hoshizora::ServiceBinary+L"\" --service";
        if(!svc)svc=CreateServiceW(scm,ServiceName,hoshizora::ServiceDisplayName,SERVICE_ALL_ACCESS,SERVICE_WIN32_OWN_PROCESS,SERVICE_DEMAND_START,SERVICE_ERROR_NORMAL,cmd.c_str(),nullptr,nullptr,nullptr,nullptr,nullptr);
        else if(!ChangeServiceConfigW(svc,SERVICE_NO_CHANGE,savedStart,SERVICE_NO_CHANGE,cmd.c_str(),nullptr,nullptr,nullptr,nullptr,nullptr,hoshizora::ServiceDisplayName)){CloseServiceHandle(svc);CloseServiceHandle(scm);return 1;}
        if(svc){ok=ChangeServiceConfig2W(svc,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,&savedDelay)&&AllowInteractiveStart(svc);SERVICE_DESCRIPTIONW desc{const_cast<LPWSTR>(L"Isolated Hoshizora Beta 12 RGB service. The service is installed for manual start; it does not replace Luma RGB.")};ChangeServiceConfig2W(svc,SERVICE_CONFIG_DESCRIPTION,&desc);if(ok){std::wstring cleanMsg;rgb::SetPortableStartupElevated(false,L"",L"",cleanMsg);}}
    }
    if(!ok)fwprintf(stderr,L"%s\n",WinError().c_str());if(svc)CloseServiceHandle(svc);CloseServiceHandle(scm);return ok?0:1;
}
#endif
int PrintStatus(const wchar_t*file=nullptr){
    Request q{};Response r{};bool connected=Exchange(q,r,1500);FILE*f=file?_wfopen(file,L"w, ccs=UTF-8"):stdout;if(!f)return 1;
    fwprintf(f,L"connected=%d\nready=%u\ndevices=%u\nmessage=%s\n",connected,r.hardwareReady,r.deviceCount,connected?r.message:L"Service is not running.");
    for(uint32_t i=0;i<r.deviceCount&&i<32;i++)fwprintf(f,L"device[%u]=%hs; kind=%d; channels=%d; leds=%d\n",i,r.devices[i].name,r.devices[i].kind,r.devices[i].channels,r.devices[i].leds);
    if(file)fclose(f);return connected?0:1;
}
}
int wmain(int argc,wchar_t**argv){
    installDir=rgb::ExeDir();SetDllDirectoryW(L"");SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_USER_DIRS);
    if(argc==4&&(!wcscmp(argv[1],L"--runtime-mock")||!wcscmp(argv[1],L"--runtime-channel"))){wchar_t*e=nullptr;auto channel=wcstoull(argv[2],&e,10);if(!channel||!e||*e)return ERROR_INVALID_PARAMETER;auto parent=wcstoul(argv[3],&e,10);if(!parent||!e||*e)return ERROR_INVALID_PARAMETER;return hoshizora::pilot::ServeRuntime((HANDLE)(uintptr_t)channel,parent,!wcscmp(argv[1],L"--runtime-mock"));}
    if(argc>1&&!wcscmp(argv[1],L"--pilot-channel"))return ERROR_NOT_SUPPORTED; // Retired: all physical control uses production sessions.
    if(argc==4&&(!wcscmp(argv[1],L"--pilot-preview")||!wcscmp(argv[1],L"--pilot-channel"))){wchar_t*e=nullptr;auto channel=wcstoull(argv[2],&e,10);if(!channel||!e||*e)return ERROR_INVALID_PARAMETER;auto parent=wcstoul(argv[3],&e,10);if(!parent||!e||*e)return ERROR_INVALID_PARAMETER;return hoshizora::pilot::ServeChannel((HANDLE)(uintptr_t)channel,parent,!wcscmp(argv[1],L"--pilot-preview"));}
    stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);sessionEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);SetConsoleCtrlHandler(ConsoleControl,TRUE);
    std::wstring arg=argc>1?argv[1]:L"--help";int rc=0;
#ifdef HOSHIZORA_BETA_SAFE
    // Dormant beta payload: live service activation is outside the approved test boundary.
    // Only the mock process and read-only diagnostic commands can be run in this build.
    if(arg!=L"--mock"&&arg!=L"--help"&&arg!=L"--status"&&arg!=L"--diagnostics"){
        fwprintf(stderr,L"Live service activation and hardware commands are blocked in this beta.\n");
        CloseHandle(sessionEvent);CloseHandle(stopEvent);return ERROR_NOT_SUPPORTED;
    }
#endif

    if(arg==L"--service"){SERVICE_TABLE_ENTRYW entries[]={{const_cast<LPWSTR>(ServiceName),ServiceMain},{nullptr,nullptr}};if(!StartServiceCtrlDispatcherW(entries))rc=1;}
    else if(arg==L"--console"||arg==L"--mock"){mockMode=arg==L"--mock";rc=Serve();}
    else if(arg==L"--install"){
#ifdef HOSHIZORA_PORTABLE_RUNTIME
        fwprintf(stderr,L"Portable runtime cannot install a Windows service. Use the system-service candidate package.\n");rc=ERROR_NOT_SUPPORTED;
#else
        rc=Install(false);
#endif
    }
    else if(arg==L"--uninstall"){
#ifdef HOSHIZORA_PORTABLE_RUNTIME
        fwprintf(stderr,L"Portable runtime cannot remove a Windows service.\n");rc=ERROR_NOT_SUPPORTED;
#else
        rc=Install(true);
#endif
    }
    else if(arg==L"--start")rc=Start();
    else if(arg==L"--status")rc=PrintStatus(argc>2?argv[2]:nullptr);
    else if(arg==L"--apply"&&argc==10){
        Request q{};Response r{};if(!Exchange(q,r,5000)){fwprintf(stderr,L"Service is not running.\n");rc=1;}
        else {q.command=Command::Apply;q.settings=r.settings;q.settings.synchronized=1;q.settings.space=0;q.settings.enabled=1;
            int32_t values[8]{};bool valid=true;for(int i=0;i<8;i++){wchar_t*end=nullptr;long v=wcstol(argv[i+2],&end,10);if(!end||*end)valid=false;values[i]=static_cast<int32_t>(v);}
            q.settings.global.effect=values[0];q.settings.global.red=values[1];q.settings.global.green=values[2];q.settings.global.blue=values[3];q.settings.global.brightness=values[4];q.settings.global.speed=values[5];q.settings.global.sensitivity=values[6];q.settings.targetMask=static_cast<uint32_t>(values[7]);
            if(!valid||!ValidSettings(q.settings)){fwprintf(stderr,L"Invalid --apply values.\n");rc=2;}else{rc=Exchange(q,r,30000)&&r.ok?0:1;wprintf(L"%s\n",r.message);}
        }
    }
    else if(arg==L"--diagnostics"){Request q{};Response r{};q.command=Command::Diagnostics;rc=Exchange(q,r,5000)&&r.ok?0:1;wprintf(L"%s\n",r.message);}
    else if(arg==L"--rescan"||arg==L"--stop"){Request q{};q.command=arg==L"--rescan"?Command::Rescan:Command::Stop;Response r{};rc=Exchange(q,r,20000)&&r.ok?0:1;wprintf(L"%s\n",r.message);}
    else if(arg==L"--probe"||arg==L"--pcb-probe"){
        HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        std::wstring outputPath=argc>2?std::filesystem::absolute(argv[2]).wstring():L"";
        std::wstring error;bool ok=arg!=L"--pcb-probe"&&backend.Initialize(installDir+L"\\vendor",error);Response r{};if(ok)backend.Describe(r);std::wstring pcbError;bool pcbOk=motherboard.Initialize(pcbError);if(pcbOk)motherboard.Describe(r);ok=ok||pcbOk;if(!pcbError.empty())error+=L" "+pcbError;
        FILE*f=argc>2?_wfopen(outputPath.c_str(),L"w, ccs=UTF-8"):stdout;if(f){fwprintf(f,L"initialized=%d\nmessage=%s\ndevices=%u\n",ok,error.c_str(),r.deviceCount);for(uint32_t i=0;i<r.deviceCount;i++)fwprintf(f,L"%hs | kind=%d | index=%d | channels=%d | leds=%d\n",r.devices[i].name,r.devices[i].kind,r.devices[i].index,r.devices[i].channels,r.devices[i].leds);if(argc>2)fclose(f);}motherboard.Shutdown();backend.Shutdown();if(SUCCEEDED(com))CoUninitialize();rc=ok?0:1;
    }
    else {wprintf(L"Hoshizora Beta 12 RGB service\n--start  --console  --service  --install  --uninstall\n--status [file]  --rescan  --stop  --probe [file]  --pcb-probe [file]  --mock\n--apply effect R G B brightness speed sensitivity targets\n");if(arg!=L"--help")rc=2;}
    CloseHandle(sessionEvent);CloseHandle(stopEvent);return rc;
}
