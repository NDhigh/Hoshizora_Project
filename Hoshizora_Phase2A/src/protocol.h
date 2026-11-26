#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <algorithm>

namespace rgb {
constexpr uint32_t Magic=0x31424752, Version=11;
constexpr wchar_t PipeName[]=L"\\\\.\\pipe\\Hoshizora.Beta11.v3";
constexpr wchar_t MockPipeName[]=L"\\\\.\\pipe\\Hoshizora.Beta11.Test.v3";
constexpr wchar_t ServiceName[]=L"HoshizoraBeta11Service";
// Startup uses request.settings.enabled as its boolean argument. It never applies lighting.
enum class Command:uint32_t { Status=1, Apply=2, Rescan=3, Stop=4, Diagnostics=5, Startup=6, MoonConnect=7, MoonImport=8, MoonApply=9, MoonDisconnect=10, MoonSaveMemory=11, MoonControl=12,MoonFan=13,IdentifyRgb=14,MoonRoute=15,StrimerApply=16 };
enum class Effect:int32_t { Sleep=0, Static=1, Breath=2, ColorCycle=3, Rainbow=4, Tune=5, Flicker=6, Lightning=7, Starry=8, Immerse=9, MusicA=10, MusicB=11, Razer=12, Status=13, MusicC=14, MusicD=15, NewStart=16, Pulse=17 };
struct Profile {
    int32_t effect=4, red=236, green=72, blue=153, brightness=80, speed=5, sensitivity=10, direction=0;
    int32_t enabled=1, musicRainbow=1;
};
enum class StrimerMode:uint32_t { FollowCenter=0,Studio=1,Native=2,MotherboardSync=3 };
struct StrimerNativePreset {
    uint8_t mode=5,speed=100,brightness=100,direction=0;
    uint8_t colors[18]{255,0,0, 255,105,0, 255,215,0, 0,255,0, 0,0,255, 170,0,255};
    uint8_t reserved[2]{};
};
inline StrimerNativePreset DefaultStrimerCompletePreset(){
    StrimerNativePreset p{};p.mode=39;return p;
}
struct StrimerSettings {
    uint32_t mode=static_cast<uint32_t>(StrimerMode::FollowCenter);
    // In FollowCenter this is a device-only multiplier. In Studio it is the
    // Strimer's own brightness; Center master brightness is not applied.
    Profile studio{4,236,72,153,100,5,10,0,1,1};
    // New Start (meteor) holds its last position during silence and eases back
    // into motion when Windows audio returns. Studio only.
    uint32_t audioReactiveMeteor=0;
    uint32_t channelMask=3; // bit 0=Channel 1 (24-Pin), bit 1=Channel 2 (8-Pin/GPU)
    uint32_t scope[2]{0,0}; // 0=Complete, 1=Individual per channel
    StrimerNativePreset complete[2]{DefaultStrimerCompletePreset(),DefaultStrimerCompletePreset()};
    StrimerNativePreset individual[12]{};
    uint32_t studioMatrixMode=0; // 0 = HOSHIZORA native strip, or L-Connect mode id (e.g. 37 = Drizzling)
};
struct StrimerStatus {
    uint32_t detected=0,synchronized=0,controllerCount=0,mbSyncActive=0;
    int32_t ch2PortCount=-1;
    uint32_t fwMajor=0,fwMinor=0,availableMask=0;
    wchar_t detail[128]{};
};
constexpr int MoonNativeEffectMaximum=14;
struct MoonPreset {
    int32_t effect=1,speed=3,direction=1,brightness=153;
    int32_t colors[12]{255,0,0,0,255,0,0,0,255,255,255,0};
};
struct MoonSettings {
    uint32_t mode=0,enabled=1,portMask=1023,perPort=0; // detached/native/Luma/MB; shared/individual/merged
    MoonPreset preset{},ports[10]{};
};
struct MoonStatus {
    uint32_t connected=0,streamSupported=0,imported=0,conflict=0,portCount=0,bootMode=0,streaming=0;
    uint32_t leds[10]{},order[10]{};
    char product[64]{},firmware[32]{};
    wchar_t source[260]{},detail[384]{};
    uint32_t direction[10]{},multiplier[10]{},type[10]{},stable=0,rf[3]{},fanMode=0,fanDuty=0,fanApplied=0;
    int32_t gpuTemperature=-1;
    char serial[24]{};
};
inline bool ValidMoonPreset(const MoonPreset&p){
    if(p.effect<0||p.effect>MoonNativeEffectMaximum||p.speed<1||p.speed>6||p.direction<0||p.direction>1||p.brightness<0||p.brightness>255)return false;
    for(int c:p.colors)if(c<0||c>255)return false;return true;
}
inline bool MoonHostMode(uint32_t mode){return mode==2;}
inline bool ValidMoonSettings(const MoonSettings&s){if(s.mode>3||s.enabled>1||!s.portMask||s.portMask>1023||s.perPort>2||!ValidMoonPreset(s.preset))return false;for(const auto&p:s.ports)if(!ValidMoonPreset(p))return false;return true;}
struct MoonRoute {
    int32_t gpuPort=-1,ramPort=-1;
    // Retired v7 layout, retained only for disk/IPC compatibility. New runtime
    // profiles clear these fields; they never route RAM/GPU into the hub.
    uint32_t leds[10]{},order[10]{},direction[10]{},layoutValid=0;
};
inline bool ValidMoonRoute(const MoonRoute&r){
    if(r.gpuPort < -1||r.gpuPort>9||r.ramPort < -1||r.ramPort>9||r.layoutValid>1)return false;
    if(r.layoutValid){unsigned seen=0;for(int i=0;i<10;i++){if(r.leds[i]>255||r.order[i]>9||r.direction[i]>1||(seen&(1u<<r.order[i])))return false;seen|=1u<<r.order[i];}}
    return true;
}
}
#include "mooncenter_model.h"
namespace rgb {
struct Settings {
    uint32_t enabled=1, performance=0, synchronized=1, targetMask=3, space=0;
    Profile global{},gpu{},ram{},pcb{};
    int32_t gpuX=50,gpuY=75,ramX=70,ramY=25,pcbX=25,pcbY=40;
    uint32_t pcbZoneMask=1u<<6; // Onboard PCB by default; headers require an explicit selection.
    MoonSettings moon{};
    MoonExtended moonExtra{};
    MoonRoute moonRoute{};
    StrimerSettings strimer{};
};
inline bool StrimerMeteorUsesAudio(const Settings&s){
    return s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)&&
        s.strimer.audioReactiveMeteor!=0&&s.strimer.studio.effect==static_cast<int32_t>(Effect::NewStart);
}
struct Request { uint32_t magic=Magic,version=Version; Command command=Command::Status; Settings settings{};MoonControl control{}; };
struct Device { int32_t kind=0,index=0,channels=0,leds=0; char name[128]{}; char id[128]{}; };
struct Response {
    uint32_t magic=Magic,version=Version,ok=0,hardwareReady=0,deviceCount=0;
    Settings settings{};
    Device devices[32]{};
    wchar_t message[512]{};
    MoonStatus moon{};
    uint32_t strimerDetected=0,strimerSynchronized=0;
    StrimerStatus strimer{};
};
inline bool ValidProfile(const Profile&p){return p.effect>=0&&p.effect<=17&&p.effect!=12&&p.red>=0&&p.red<=255&&p.green>=0&&p.green<=255&&p.blue>=0&&p.blue<=255&&p.brightness>=0&&p.brightness<=100&&p.speed>=1&&p.speed<=5&&p.sensitivity>=0&&p.sensitivity<=100&&p.direction>=0&&p.direction<=1&&p.enabled>=0&&p.enabled<=1&&p.musicRainbow>=0&&p.musicRainbow<=1;}
inline bool ValidStrimerCompleteMode(uint8_t m){return m>=33&&m<=43;}
inline bool ValidStrimerIndividualMode(uint8_t m){return m==1||m==2||m==4||m==5||(m>=24&&m<=32);}
inline bool ValidStrimerPreset(const StrimerNativePreset&p,bool completeScope){
    return (completeScope?ValidStrimerCompleteMode(p.mode):ValidStrimerIndividualMode(p.mode))&&p.speed<=100&&p.brightness<=100&&p.direction<=1;
}
inline bool ValidStrimerSettings(const StrimerSettings&s){
    if(s.mode>static_cast<uint32_t>(StrimerMode::MotherboardSync)||s.audioReactiveMeteor>1||!ValidProfile(s.studio))return false;
    if(s.channelMask<1||s.channelMask>3||s.scope[0]>1||s.scope[1]>1)return false;
    if(s.studioMatrixMode!=0&&(s.studioMatrixMode>255u||(!ValidStrimerCompleteMode(static_cast<uint8_t>(s.studioMatrixMode))&&!ValidStrimerIndividualMode(static_cast<uint8_t>(s.studioMatrixMode)))))return false;
    for(int c=0;c<2;c++)if(!ValidStrimerPreset(s.complete[c],true))return false;
    for(int p=0;p<12;p++)if(!ValidStrimerPreset(s.individual[p],false))return false;
    return true;
}
inline bool ValidSettings(const Settings&s){return s.enabled<=1&&s.performance<=1&&s.synchronized<=1&&s.targetMask>=1&&s.targetMask<=7&&s.space<=1&&ValidProfile(s.global)&&ValidProfile(s.gpu)&&ValidProfile(s.ram)&&ValidProfile(s.pcb)&&s.gpuX>=0&&s.gpuX<=100&&s.gpuY>=0&&s.gpuY<=100&&s.ramX>=0&&s.ramX<=100&&s.ramY>=0&&s.ramY<=100&&s.pcbX>=0&&s.pcbX<=100&&s.pcbY>=0&&s.pcbY<=100&&s.pcbZoneMask!=0&&ValidMoonSettings(s.moon)&&ValidMoonExtended(s.moonExtra)&&ValidMoonRoute(s.moonRoute)&&ValidStrimerSettings(s.strimer);}
inline ULONGLONG MonotonicMs(){
    static const uint64_t freq=[]{LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart>0?static_cast<uint64_t>(f.QuadPart):1000ULL;}();
    static const uint64_t base=[]{LARGE_INTEGER c{};QueryPerformanceCounter(&c);return static_cast<uint64_t>(c.QuadPart);}();
    LARGE_INTEGER now{};QueryPerformanceCounter(&now);
    const uint64_t elapsed=static_cast<uint64_t>(now.QuadPart)>=base?static_cast<uint64_t>(now.QuadPart)-base:0ULL;
    return 10000ULL+(elapsed/freq)*1000ULL+((elapsed%freq)*1000ULL)/freq;
}
inline std::wstring ExeDir(){wchar_t p[32768]{};GetModuleFileNameW(nullptr,p,32768);std::wstring s=p;return s.substr(0,s.find_last_of(L"\\/"));}
inline bool Exchange(const Request&q,Response&r,DWORD timeout=1800,const wchar_t* pipeName=PipeName){
    ULONGLONG deadline=GetTickCount64()+timeout;HANDLE pipe=INVALID_HANDLE_VALUE;
    do {
        pipe=CreateFileW(pipeName,FILE_READ_DATA|FILE_WRITE_DATA|FILE_READ_ATTRIBUTES|FILE_WRITE_ATTRIBUTES|SYNCHRONIZE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED|SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,nullptr);
        if(pipe!=INVALID_HANDLE_VALUE)break;
        DWORD error=GetLastError();if(error!=ERROR_PIPE_BUSY&&error!=ERROR_FILE_NOT_FOUND)return false;
        ULONGLONG now=GetTickCount64();if(now>=deadline)return false;
        if(error==ERROR_PIPE_BUSY)WaitNamedPipeW(pipeName,static_cast<DWORD>(deadline-now));else Sleep(10);
    }while(GetTickCount64()<deadline);
    if(pipe==INVALID_HANDLE_VALUE)return false;
    DWORD mode=PIPE_READMODE_MESSAGE;SetNamedPipeHandleState(pipe,&mode,nullptr,nullptr);
    HANDLE event=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    auto io=[&](bool writing,void* data,DWORD size){
        OVERLAPPED ov{};ov.hEvent=event;ResetEvent(event);DWORD got=0;
        BOOL ok=writing?WriteFile(pipe,data,size,&got,&ov):ReadFile(pipe,data,size,&got,&ov);
        if(!ok&&GetLastError()==ERROR_IO_PENDING){
            ULONGLONG now=GetTickCount64();DWORD remaining=now<deadline?static_cast<DWORD>(deadline-now):0;
            if(WaitForSingleObject(event,remaining)==WAIT_OBJECT_0)ok=GetOverlappedResult(pipe,&ov,&got,FALSE);
            else {CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&got,TRUE);ok=FALSE;}
        }
        return ok&&got==size;
    };
    bool ok=io(true,const_cast<Request*>(&q),sizeof(q))&&io(false,&r,sizeof(r))&&r.magic==Magic&&r.version==Version;
    uint8_t ack=1;if(ok)io(true,&ack,1);
    CloseHandle(event);CloseHandle(pipe);return ok;
}
}
