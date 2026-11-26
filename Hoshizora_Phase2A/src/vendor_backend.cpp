#include "application_identity.h"
#include <winsock2.h>
#include "vendor_backend.h"
#include "vendor_sdk_location.h"
#include "audio_capture.h"
#include "effect_engine.h"
#include "nvapi_colorful_gpu.h"
#include "pawnio_ene_ram.h"
#include <tlhelp32.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <string_view>
#include <vector>

namespace rgb {
namespace {
// ABI reconstructed from iGameAPI.Contracts.dll; checked against native memcpy
// sizes in both iGameGCard.dll and iGameDRAM.dll. See analysis/service/abi_layout.json.
struct Color { uint8_t r,g,b; };
struct Point { int32_t x,y; };
struct Channel {
    char name[128];
    int32_t length,maxLength,index;
    uint8_t enabled, padding[3];
    int32_t rgbIndex[3];
    float calibration[3];
    Point points[100];
};
struct VendorDevice {
    char name[128],id[128];
    int32_t type,index,flag,bus,channelCount;
    Channel channels[16];
    int32_t calcMode,performance,win11Support;
};
struct Parameter {
    int32_t effect;
    Color color;
    uint8_t padding;
    float brightness;
    int32_t sensitivity,speed,ledCount,fps,direction;
};
struct SpaceParameter {
    int32_t xLength,yLength,effect;
    Color color;
    uint8_t padding;
    float brightness;
    int32_t speed,sensitivity,fps,direction;
};
struct TemperatureState {
    int32_t current,minimum,maximum;
    Color low,normal,high;
    uint8_t padding[3];
};
struct ThermalInfo { int32_t minimum,maximum,current; };
struct EasyFrame {Color colors[100];int32_t count;};
struct SpaceFrame {int32_t width,height;Color colors[100][100];};
static_assert(sizeof(Channel)==968 && offsetof(Channel,enabled)==140 && offsetof(Channel,points)==168);
static_assert(sizeof(VendorDevice)==15776 && offsetof(VendorDevice,calcMode)==15764 && offsetof(VendorDevice,performance)==15768);
static_assert(sizeof(Parameter)==32 && offsetof(Parameter,brightness)==8);
static_assert(sizeof(SpaceParameter)==36 && sizeof(TemperatureState)==24);
static_assert(sizeof(EasyFrame)==304&&sizeof(SpaceFrame)==30008);
using VoidFn = void (__cdecl*)();
using GetCountFn = int (__cdecl*)();
using GetInfoFn = void (__cdecl*)(int,VendorDevice*);
using SetDeviceFn = void (__cdecl*)(VendorDevice,Parameter);
using SetRouteFn = void (__cdecl*)(VendorDevice);
using SetFpsFn = void (__cdecl*)(int);
using SetEffectFn = void (__cdecl*)(Parameter);
using SetSpaceFn = void (__cdecl*)(SpaceParameter);
using SetTempFn = void (__cdecl*)(TemperatureState);
using NvLoadFn = bool (__cdecl*)();
using NvHandlesFn = bool (__cdecl*)(void**,uint32_t*);
using NvTempFn = bool (__cdecl*)(void*,ThermalInfo*);
using GetEasyFrameFn = void (__cdecl*)(EasyFrame*);
using GetSpaceFrameFn = void (__cdecl*)(SpaceFrame*);

bool AudioAvailable(std::wstring& error) {
#ifdef RGB_BACKEND_TESTING
    (void)error;
    return true;
#else
    IMMDeviceEnumerator* enumerator=nullptr;IMMDevice* device=nullptr;IAudioClient* client=nullptr;WAVEFORMATEX* format=nullptr;
    HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,__uuidof(IMMDeviceEnumerator),reinterpret_cast<void**>(&enumerator));
    if(SUCCEEDED(hr))hr=enumerator->GetDefaultAudioEndpoint(eRender,eConsole,&device);
    if(SUCCEEDED(hr))hr=device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&client));
    if(SUCCEEDED(hr))hr=client->GetMixFormat(&format);
    // Match the original four Music workers: convert the shared engine's
    // float mix format to signed 16-bit PCM before Initialize. Other source
    // formats are rejected by this SDK instead of silently producing black.
    if(SUCCEEDED(hr)) {
        constexpr GUID floatGuid{3,0,0x0010,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};
        constexpr GUID pcmGuid{1,0,0x0010,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};
        if(format->wFormatTag==WAVE_FORMAT_IEEE_FLOAT)format->wFormatTag=WAVE_FORMAT_PCM;
        else if(format->wFormatTag==WAVE_FORMAT_EXTENSIBLE&&format->cbSize>=22&&
            IsEqualGUID(reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format)->SubFormat,floatGuid)) {
            auto* extended=reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format);
            extended->SubFormat=pcmGuid;extended->Samples.wValidBitsPerSample=16;
        } else hr=AUDCLNT_E_UNSUPPORTED_FORMAT;
        if(SUCCEEDED(hr)) {
            format->wBitsPerSample=16;format->nBlockAlign=format->nChannels*2;
            format->nAvgBytesPerSec=format->nSamplesPerSec*format->nBlockAlign;
            hr=client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,0,0,format,nullptr);
        }
    }
    if(format)CoTaskMemFree(format);if(client)client->Release();if(device)device->Release();if(enumerator)enumerator->Release();
    if(FAILED(hr)){wchar_t code[16]{};swprintf_s(code,L"0x%08X",static_cast<unsigned>(hr));error=L"Default speaker WASAPI loopback is unavailable ("+std::wstring(code)+L"). Check the audio device and Windows Audio service. The previous effect remains active.";return false;}
    return true;
#endif
}

void WakeImmersiveReader() {
#ifndef RGB_BACKEND_TESTING
    // The verified native receiver blocks in recvfrom. Stop() only sets its
    // flag, so one local packet releases it before switching/restarting mode.
    WSADATA data{};
    if(WSAStartup(MAKEWORD(2,2),&data))return;
    SOCKET socketHandle=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(socketHandle!=INVALID_SOCKET){
        sockaddr_in target{};target.sin_family=AF_INET;target.sin_port=htons(12108);target.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        const char wake[4]{};sendto(socketHandle,wake,sizeof(wake),0,reinterpret_cast<sockaddr*>(&target),sizeof(target));
        closesocket(socketHandle);
    }
    WSACleanup();Sleep(150);
#endif
}

bool HasSessionHelper() {
#ifdef RGB_BACKEND_TESTING
    return true; // The offline routing fixture supplies its own producer.
#else
    DWORD ownSession=0;ProcessIdToSessionId(GetCurrentProcessId(),&ownSession);
    DWORD wanted=ownSession?ownSession:WTSGetActiveConsoleSessionId();
    if(wanted==0xFFFFFFFF)return false;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap==INVALID_HANDLE_VALUE)return false;
    PROCESSENTRY32W e{};e.dwSize=sizeof(e);bool found=false;
    if(Process32FirstW(snap,&e))do {
        DWORD session=0;
        if((!_wcsicmp(e.szExeFile,hoshizora::SessionBinary)||!_wcsicmp(e.szExeFile,hoshizora::LegacySessionBinary))&&ProcessIdToSessionId(e.th32ProcessID,&session)&&session==wanted){found=true;break;}
    }while(Process32NextW(snap,&e));
    CloseHandle(snap);return found;
#endif
}

template<class T> bool Proc(HMODULE m,const char* name,T& out,std::wstring& error) {
    FARPROC symbol=GetProcAddress(m,name);
    static_assert(sizeof(symbol)==sizeof(out));
    memcpy(&out,&symbol,sizeof(out));
    if(out) return true;
    error=L"Vendor SDK is missing export: ";
    while(*name) error+=static_cast<wchar_t>(*name++);
    return false;
}
bool VendorBusy(std::wstring& error) {
    SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
    if(scm) {
        SC_HANDLE s=OpenServiceW(scm,L"iGameCenterService",SERVICE_QUERY_STATUS);
        if(s) {
            SERVICE_STATUS_PROCESS st{}; DWORD size=0;
            bool busy=QueryServiceStatusEx(s,SC_STATUS_PROCESS_INFO,reinterpret_cast<BYTE*>(&st),sizeof(st),&size)
                && st.dwCurrentState!=SERVICE_STOPPED;
            CloseServiceHandle(s); CloseServiceHandle(scm);
            if(busy) {error=L"iGameCenterService is running. Stop it before starting LED RAM + GPU to avoid concurrent RGB writes.";return true;}
        } else CloseServiceHandle(scm);
    }
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap!=INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W e{}; e.dwSize=sizeof(e);
        if(Process32FirstW(snap,&e)) do {
            if(!_wcsicmp(e.szExeFile,L"iGameCenter.exe") || !_wcsicmp(e.szExeFile,L"iGameCenter.Service.exe") ||
               !_wcsicmp(e.szExeFile,L"iGC.Lite.exe") || !_wcsicmp(e.szExeFile,L"iGCBootstrapper.exe")) {
                CloseHandle(snap); error=L"Close iGameCenter and its RGB service before connecting this app."; return true;
            }
        } while(Process32NextW(snap,&e));
        CloseHandle(snap);
    }
    return false;
}
Parameter MakeParameter(const Profile& v,bool enabled) {
    // This controls the effect producer. Set_FPS has a native clamp bug in
    // this SDK and cannot lower the hardware writer's wake frequency.
    return {enabled?v.effect:0,{static_cast<uint8_t>(v.red),static_cast<uint8_t>(v.green),static_cast<uint8_t>(v.blue)},0,
        v.brightness/100.0f,std::max(1,v.sensitivity),std::clamp(v.speed,1,5),100,(!enabled||v.effect<=1)?1:20,v.direction};
}
bool StaticProfile(const Settings& s,int kind) {return !DeviceEnabled(s,kind)||RenderEffect(s,kind)<=1;}
std::string LogicalDeviceId(const std::vector<VendorDevice>& devices,const VendorDevice& target) {
    const size_t len=strnlen(target.id,sizeof(target.id)-1);
    if(!len||target.index<0||target.index>=32)return {};
    const std::string_view raw(target.id,len);
    size_t sameRaw=0,sameIndex=0;
    for(const auto& d:devices) {
        if(d.index==target.index)++sameIndex;
        if(std::string_view(d.id,strnlen(d.id,sizeof(d.id)-1))==raw)++sameRaw;
    }
    if(sameIndex!=1)return {};
    if(sameRaw==1)return std::string(raw);
    std::string logical=std::string(raw)+"#"+std::to_string(target.index);
    if(logical.size()>=sizeof(target.id))return {};
    for(const auto& d:devices) {
        if(d.index!=target.index&&std::string_view(d.id,strnlen(d.id,sizeof(d.id)-1))==logical)return {};
    }
    return logical;
}

}

struct Backend::Impl {
    struct DeviceApi {
        HMODULE module{};
        VoidFn init{},uninit{};
        GetCountFn count{};
        GetInfoFn info{};
        SetDeviceFn setDevice{};
        SetRouteFn easy{},space{};
        SetFpsFn fps{};
        bool initialized{},parked{};
        ULONGLONG parkAt{};
        std::vector<VendorDevice> devices;
        LightingEnumeration enumeration;
    } gpu,ram;
    HMODULE easyModule{},spaceModule{},nvModule{};
    VoidFn easyInit{},easyUninit{},easyStop{},spaceInit{},spaceUninit{},spaceStop{};
    SetEffectFn setEffect{}; SetSpaceFn setSpace{}; SetTempFn setTemp{};
    GetEasyFrameFn getEasyFrame{};GetSpaceFrameFn getSpaceFrame{};
    NvLoadFn nvLoad{}; NvHandlesFn nvHandles{}; NvTempFn nvTemp{};
    VoidFn nvUnload{};
    bool easyInitialized{},spaceInitialized{},ready{},statusActive{},nvInitialized{},immersiveActive{};
    bool pendingStatus{},pendingImmerse{},pendingMusic{},effectsOnly{},boardActive{},moonActive{};
    int targetScope=0; // 0: unchanged legacy combined path, 1: GPU, 2: RAM.
    Settings applied{};bool hasApplied{};
    AudioCapture audio;EffectEngine engine;
    using PublishFn=void (__cdecl*)(const BridgeFrame*);
    using FrameStatsFn=void (__cdecl*)(FrameBridgeStats*);
    PublishFn publish{};int (__cdecl* frameReads)(){};FrameStatsFn frameStats{};ULONGLONG lastFrameTick{};int temperature=40;
    RamDiagnosticMode ramDiagnosticMode=RamDiagnosticMode::Disabled;
    bool ramBreathingActive{};std::array<uint8_t,3> ramBreathingColor{};ULONGLONG ramBreathingStarted{};
    bool animated{},strimerFastPoll{};
    double lastRenderSec{};
    SpaceFrame spaceFrame{};
    ULONGLONG lastTemperatureTick{};
    void* temperatureGpu{};
    HANDLE vendorMutex{};
    DLL_DIRECTORY_COOKIE rootCookie{},apiCookie{};
    std::wstring root,oldCwd,detail;
#ifndef RGB_BACKEND_TESTING
    rgb::direct_gpu::NvapiColorfulGpuSession directGpu;
    rgb::direct_ram::PawnIoEneRamSession directRam;
    HMODULE gdiModule{};
    COLORREF (WINAPI* gdiGetPixel)(HDC,int,int){};
#endif
    bool directGpuActive{},directRamActive{},directEffectsOnly{};
    bool forceNextDirectGpu{},forceNextDirectRam{};

    bool SampleScreenFallback(ColorStrip& out) {
#ifdef RGB_BACKEND_TESTING
        (void)out;
        return false;
#else
        if(!gdiModule) {
            gdiModule=LoadLibraryExW(L"gdi32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            if(gdiModule) gdiGetPixel=reinterpret_cast<decltype(gdiGetPixel)>(reinterpret_cast<void*>(GetProcAddress(gdiModule,"GetPixel")));
        }
        const int w=GetSystemMetrics(SM_CXSCREEN),h=GetSystemMetrics(SM_CYSCREEN);
        HDC dc=GetDC(nullptr);
        if(!dc||!gdiGetPixel||w<=0||h<=0) {if(dc)ReleaseDC(nullptr,dc);return false;}
        unsigned r=0,g=0,b=0,cnt=0;
        for(int y=1;y<=3;++y) for(int x=1;x<=3;++x) {
            const COLORREF c=gdiGetPixel(dc,w*x/4,h*y/4);
            if(c!=CLR_INVALID) {r+=GetRValue(c);g+=GetGValue(c);b+=GetBValue(c);++cnt;}
        }
        ReleaseDC(nullptr,dc);
        if(!cnt) return false;
        const uint8_t rr=static_cast<uint8_t>(r/cnt),gg=static_cast<uint8_t>(g/cnt),bb=static_cast<uint8_t>(b/cnt);
        for(int i=0;i<100;++i){out[i*3]=rr;out[i*3+1]=gg;out[i*3+2]=bb;}
        return true;
#endif
    }

    HMODULE LoadAt(const std::wstring& path,const wchar_t* event,std::wstring& error,bool requireExactPath=false) {
        HMODULE m=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        const DWORD loadError=m?ERROR_SUCCESS:GetLastError();
        if(!m) error=L"Cannot load "+path+L" (Windows error "+std::to_wstring(loadError)+L"). Prepare the vendor SDK and its dependencies first.";
        wchar_t actual[32768]{};if(m)GetModuleFileNameW(m,actual,32768);
        if(m&&requireExactPath&&CompareStringOrdinal(path.c_str(),-1,actual,-1,TRUE)!=CSTR_EQUAL){
            FreeLibrary(m);m=nullptr;error=L"Loaded frame bridge path does not match the Beta 12 project bridge: "+std::wstring(actual);
        }
        printf("%ls %llu requested=%ls loaded=%ls win32=%lu\n",event,GetTickCount64(),path.c_str(),actual,loadError);
        // Stop() only signals detached effect workers and UnInit() is a no-op
        // in this SDK build. Pin code until process exit to prevent a worker
        // executing unmapped code when the service rescans hardware.
        if(m){HMODULE pinned{};GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN|GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(m),&pinned);}
        return m;
    }
    HMODULE Load(const wchar_t* file,std::wstring& error) {
        return LoadAt(hoshizora::sdk::VendorModulePath(root,file),L"SDK_LIBRARY",error);
    }
    HMODULE LoadProjectFrameBridge(std::wstring& error) {
        return LoadAt(hoshizora::sdk::ProjectFrameBridgePath(rgb::ExeDir()),L"PROJECT_FRAME_BRIDGE",error,true);
    }
    bool BindDevice(DeviceApi& d,const wchar_t* dll,const char* prefix,std::wstring& error) {
        d.module=Load(dll,error); if(!d.module)return false;
        auto bind=[&](const char* suffix,auto& fn){return Proc(d.module,(std::string(prefix)+suffix).c_str(),fn,error);};
        return bind("_Init",d.init)&&bind("_UnInit",d.uninit)&&bind("_Get_Device_Count",d.count)&&bind("_Get_Device_Info",d.info)&&
            bind("_Set_DeviceCalc",d.setDevice)&&bind("_Set_EasyCalc",d.easy)&&bind("_Set_SpaceCalc",d.space)&&bind("_Set_FPS",d.fps);
    }
    bool Enumerate(DeviceApi& d,std::wstring& error) {
        const char* kind=&d==&ram?"RAM":"GPU";
        d.enumeration={};const auto started=GetTickCount64();
        printf("SDK_LIFECYCLE %llu kind=%s stage=uninit-before-init\n",started,kind);
        printf("SDK_CONTROLLER %llu kind=%s stage=pre-init-uninit-begin\n",started,kind);d.uninit();
        printf("SDK_CONTROLLER %llu kind=%s stage=init-begin returnType=void\n",GetTickCount64(),kind);
        d.init();d.enumeration.initElapsedMs=GetTickCount64()-started; d.initialized=true;d.parked=false;d.parkAt=0;d.devices.clear();
        printf("SDK_CONTROLLER %llu kind=%s stage=init-returned elapsedMs=%llu successStatus=UNAVAILABLE\n",GetTickCount64(),kind,d.enumeration.initElapsedMs);
        int count=d.count();
        d.enumeration.queried=true;d.enumeration.rawCount=count;
        printf("SDK_CONTROLLER %llu kind=%s stage=raw-enumeration count=%d before-wrapper-filter=1\n",GetTickCount64(),kind,count);
        if(count<0||count>32) {error=L"Vendor SDK returned an invalid device count.";return false;}
        d.devices.reserve(count);
        for(int i=0;i<count;i++) {
            VendorDevice dev{}; d.info(i,&dev);
            if(dev.channelCount<0||dev.channelCount>16||dev.index<0||dev.index>=count) {
                d.devices.clear();d.enumeration.acceptedCount=0;d.enumeration.zeroChannelCount=0;
                error=L"Vendor SDK returned an invalid device/channel index.";return false;
            }
            dev.name[127]=0;dev.id[127]=0;
            printf("SDK_DEVICE %llu kind=%s ordinal=%d index=%d type=%d bus=%d flag=%d channels=%d name=%s id=%s\n",GetTickCount64(),kind,i,dev.index,dev.type,dev.bus,dev.flag,dev.channelCount,dev.name,dev.id);
            for(int c=0;c<dev.channelCount;c++) {
                auto& ch=dev.channels[c];
                if(ch.length<0||ch.length>100||ch.maxLength<0||ch.maxLength>10000||ch.index<0||ch.index>=16) {
                    d.devices.clear();d.enumeration.acceptedCount=0;d.enumeration.zeroChannelCount=0;
                    error=L"Vendor SDK returned a channel outside the verified 100-LED ABI.";return false;
                }
                ch.name[127]=0;
            }
            if(dev.channelCount>0){
                if(std::any_of(d.devices.begin(),d.devices.end(),[&](const VendorDevice&x){return x.index==dev.index;})) {
                    d.devices.clear();d.enumeration.acceptedCount=0;d.enumeration.zeroChannelCount=0;
                    error=L"Vendor SDK returned an invalid device/channel index.";return false;
                }
                d.devices.push_back(dev);++d.enumeration.acceptedCount;
            }else ++d.enumeration.zeroChannelCount;
        }
        std::sort(d.devices.begin(),d.devices.end(),[](const VendorDevice&a,const VendorDevice&b){return a.index<b.index;});
        d.fps(20);
        printf("SDK_CONTROLLER %llu kind=%s stage=enumeration-complete raw=%d accepted=%d zeroChannels=%d\n",GetTickCount64(),kind,count,d.enumeration.acceptedCount,d.enumeration.zeroChannelCount);
        return true;
    }
    bool EnsureTemperature(std::wstring& error) {
#ifndef RGB_BACKEND_TESTING
        if(directGpu.ReadTemperature(temperature)) return true;
#endif
        if(temperatureGpu)return true;
        if(root.empty()) {error=L"No GPU temperature sensor is available for Status.";return false;}
        if(!nvModule) nvModule=Load(L"iGameAPI.NVAPI.dll",error);
        if(!nvModule)return false;
        if(!Proc(nvModule,"iGameAPI_NVAPI_Load",nvLoad,error)||!Proc(nvModule,"iGameAPI_NVAPI_Unload",nvUnload,error)||
           !Proc(nvModule,"iGameAPI_NVAPI_GetPhyGpuHandles",nvHandles,error)||!Proc(nvModule,"iGameAPI_NVAPI_GetThermalInfo",nvTemp,error))return false;
        if(!nvInitialized) {nvInitialized=nvLoad();if(!nvInitialized){error=L"NVIDIA temperature API is unavailable.";return false;}}
        void* handles[64]{};uint32_t count=0;
        if(!nvHandles(handles,&count)||count==0||count>64){error=L"No NVIDIA GPU temperature sensor is available for Status.";return false;}
        ThermalInfo temp{};
        if(!nvTemp(handles[0],&temp)||temp.current<0||temp.current>150){error=L"GPU temperature read failed; Status was not applied.";return false;}
        temperature=temp.current;temperatureGpu=handles[0];return true;
    }
};

Backend::Backend():p(std::make_unique<Impl>()){}
Backend::~Backend(){Shutdown();}

bool Backend::Initialize(const std::wstring& vendorRoot,std::wstring& error) {return InitializeCore(vendorRoot,error,true);}
bool Backend::InitializeEffectsOnly(const std::wstring& vendorRoot,std::wstring& error) {return InitializeCore(vendorRoot,error,false);}
bool Backend::InitializeLightingTarget(const std::wstring& root,int kind,std::wstring& error){
    if(kind!=1&&kind!=2){error=L"Unknown vendor lighting target.";return false;}
    return InitializeCore(root,error,true,kind);
}
bool Backend::InitializeLightingTargets(const std::wstring& root,unsigned mask,std::wstring& error){
    if(mask<1||mask>3){error=L"Invalid SDK target scope.";return false;}
#ifndef RGB_BACKEND_TESTING
    if(!hoshizora::sdk::Preflight(root,mask,rgb::ExeDir(),error))return false;
#endif
    return InitializeCore(root,error,true,(int)mask);
}
void Backend::SetRamDiagnosticMode(RamDiagnosticMode mode){
    const bool matchingScope=(mode==RamDiagnosticMode::R1KeepAlive||mode==RamDiagnosticMode::R2Breathing)?p->targetScope==2:
        mode==RamDiagnosticMode::R3KeepAliveWithGpuInit&&p->targetScope==3;
    if(!p->ready||!matchingScope||!p->ram.initialized||p->ramDiagnosticMode!=RamDiagnosticMode::Disabled)return;
    p->ramDiagnosticMode=mode;
    printf("SDK_LIFECYCLE %llu kind=RAM stage=diagnostic-mode mode=%u\n",GetTickCount64(),static_cast<unsigned>(mode));
}
RamDiagnosticMode Backend::GetRamDiagnosticMode()const{return p->ramDiagnosticMode;}
uint64_t Backend::FrameReadCount()const{
    if(p->frameStats){FrameBridgeStats stats{};p->frameStats(&stats);return stats.readCount;}
    return p->frameReads?static_cast<uint64_t>(std::max(0,p->frameReads())):0;
}
bool Backend::WaitForFrameReads(uint64_t baseline,uint32_t requiredReads,uint32_t timeoutMs)const{
    const uint64_t deadline=GetTickCount64()+timeoutMs;
    while(GetTickCount64()<deadline){if(FrameReadCount()>=baseline+requiredReads)return true;Sleep(5);}
    return FrameReadCount()>=baseline+requiredReads;
}
bool Backend::InitializeCore(const std::wstring& vendorRoot,std::wstring& error,bool devices,int targetScope) {
    Shutdown();
    if(VendorBusy(error))return false;
    p->vendorMutex=CreateMutexW(nullptr,FALSE,L"Global\\{E9F75671-12C0-40FB-A7B3-EA13DEF73B02}");
    if(!p->vendorMutex||GetLastError()==ERROR_ALREADY_EXISTS) {
        error=L"Another iGame RGB controller owns the hardware. Stop it before connecting.";Shutdown();return false;
    }
#ifndef RGB_BACKEND_TESTING
    if(targetScope==0) {
        const wchar_t* modeEnv=_wgetenv(L"HOSHIZORA_VENDOR_MODE");
        const bool forceLegacy=modeEnv&&!_wcsicmp(modeEnv,L"vendor");
        if(!forceLegacy) {
            if(!devices) {
                std::wstring ignored;
                p->directGpu.Initialize(ignored);
                p->targetScope=0;p->effectsOnly=true;p->directEffectsOnly=true;p->ready=true;
                p->detail=L"Native effect engine ready (0 vendor DLLs).";
                error=p->detail;return true;
            }
            std::wstring gpuMsg,ramMsg;
            bool ramDenied=false;
            if(p->directGpu.Initialize(gpuMsg)) {
                p->directGpuActive=true;
                p->gpu.enumeration.queried=true;
                p->gpu.enumeration.rawCount=static_cast<int>(p->directGpu.Devices().size());
                p->gpu.enumeration.acceptedCount=p->gpu.enumeration.rawCount;
                for(size_t i=0;i<p->directGpu.Devices().size()&&i<32;++i) {
                    const auto& gd=p->directGpu.Devices()[i];
                    VendorDevice vd{};
                    std::snprintf(vd.name,sizeof(vd.name),"%s",gd.name.c_str());
                    std::snprintf(vd.id,sizeof(vd.id),"%s",gd.id.c_str());
                    vd.type=1;vd.index=static_cast<int>(i);vd.channelCount=1;
                    std::snprintf(vd.channels[0].name,sizeof(vd.channels[0].name),"GPU Direct I2C");
                    vd.channels[0].length=1;vd.channels[0].maxLength=1;vd.channels[0].index=0;vd.channels[0].enabled=1;
                    p->gpu.devices.push_back(vd);
                }
            }
            if(p->directRam.Initialize(ramMsg,ramDenied)) {
                p->directRamActive=true;
                p->ram.enumeration.queried=true;
                p->ram.enumeration.rawCount=static_cast<int>(p->directRam.Devices().size());
                p->ram.enumeration.acceptedCount=p->ram.enumeration.rawCount;
                for(size_t i=0;i<p->directRam.Devices().size()&&i<32;++i) {
                    const auto& rd=p->directRam.Devices()[i];
                    VendorDevice vd{};
                    std::snprintf(vd.name,sizeof(vd.name),"Lexar / ENE DRAM");
                    std::snprintf(vd.id,sizeof(vd.id),"%s",rd.id.c_str());
                    vd.type=2;vd.index=static_cast<int>(i);vd.channelCount=1;
                    std::snprintf(vd.channels[0].name,sizeof(vd.channels[0].name),"ENE Direct");
                    vd.channels[0].length=rd.ledCount;vd.channels[0].maxLength=rd.ledCount;vd.channels[0].index=0;vd.channels[0].enabled=1;
                    p->ram.devices.push_back(vd);
                }
            }else {
                p->ram.enumeration.queried=true;
                p->ram.enumeration.rawCount=0;
                p->ram.enumeration.acceptedCount=0;
            }
            std::error_code legacyEc;
            const auto legacyRoot=std::filesystem::weakly_canonical(std::filesystem::path(vendorRoot),legacyEc);
            const bool legacyAvailable=!legacyEc&&legacyRoot.is_absolute()&&
                std::filesystem::is_regular_file(legacyRoot/L"iGameAPI"/L"iGameEasyCalc.dll",legacyEc)&&
                ((!p->directGpuActive&&std::filesystem::is_regular_file(legacyRoot/L"iGameAPI"/L"iGameGCard.dll",legacyEc))||
                 (!p->directRamActive&&!ramDenied&&std::filesystem::is_regular_file(legacyRoot/L"iGameAPI"/L"iGameDRAM.dll",legacyEc)));
            if(!legacyAvailable||(p->directGpuActive&&p->directRamActive)) {
                p->targetScope=0;p->effectsOnly=false;p->ready=true;
                p->detail=L"Native direct hardware connected (0 vendor DLLs): "+
                    std::to_wstring(p->gpu.devices.size())+L" GPU, "+
                    std::to_wstring(p->ram.devices.size())+L" RAM RGB devices.";
                if(ramDenied&&!p->directRamActive) p->detail+=L" "+ramMsg;
                error=p->detail;
                return true;
            }
        }
    }
#endif
    std::error_code ec;
    auto root=std::filesystem::weakly_canonical(std::filesystem::path(vendorRoot),ec);
    if(ec||!root.is_absolute()||!std::filesystem::is_directory(root/L"iGameAPI")) {
        error=L"Vendor path must be an absolute directory containing iGameAPI.";Shutdown();return false;
    }
    p->root=root.wstring();
    wchar_t cwd[32768]{};GetCurrentDirectoryW(32768,cwd);p->oldCwd=cwd;
    // The legacy native modules explicitly open .\iGameAPI dependencies.
    if(!SetCurrentDirectoryW(p->root.c_str())) {error=L"Cannot set the SDK working directory.";Shutdown();return false;}
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    p->rootCookie=AddDllDirectory(p->root.c_str());
    p->apiCookie=AddDllDirectory((p->root+L"\\iGameAPI").c_str());
    if(!p->rootCookie||!p->apiCookie) {error=L"Cannot register the SDK dependency directories.";Shutdown();return false;}
    if(targetScope)printf("SDK_STAGE %llu dependency-directories-ready; library-and-ABI-begin\n",GetTickCount64());
    // Load the project-owned bridge first so vendor imports of its legacy ABI
    // name bind to the Beta 12 S2 implementation.
    p->spaceModule=p->LoadProjectFrameBridge(error);
    if(!p->spaceModule){Shutdown();return false;}
    p->easyModule=p->Load(L"iGameEasyCalc.dll",error);
    if(!p->easyModule||!p->spaceModule||
       !Proc(p->easyModule,"iGameEasyCalc_Init",p->easyInit,error)||!Proc(p->easyModule,"iGameEasyCalc_UnInit",p->easyUninit,error)||
       !Proc(p->easyModule,"iGameEasyCalc_Stop",p->easyStop,error)||!Proc(p->easyModule,"iGameEasyCalc_Calc_Effects",p->setEffect,error)||
       !Proc(p->easyModule,"iGameEasyCalc_Set_StateReality",p->setTemp,error)||!Proc(p->easyModule,"iGameEasyCalc_Get_RGBList_APP",p->getEasyFrame,error)||
       !Proc(p->spaceModule,"iGameSpaceCalc_Init",p->spaceInit,error)||!Proc(p->spaceModule,"iGameSpaceCalc_UnInit",p->spaceUninit,error)||
       !Proc(p->spaceModule,"iGameSpaceCalc_Stop",p->spaceStop,error)||!Proc(p->spaceModule,"iGameSpaceCalc_Calc_Effects",p->setSpace,error)||
       !Proc(p->spaceModule,"iGameSpaceCalc_Get_RGBList_APP",p->getSpaceFrame,error)||
       (devices&&((!p->directGpuActive&&targetScope!=2&&!p->BindDevice(p->gpu,L"iGameGCard.dll","iGameGCard",error))||(!p->directRamActive&&targetScope!=1&&!p->BindDevice(p->ram,L"iGameDRAM.dll","iGameDRAM",error))))) {
        Shutdown();return false;
    }
    using VersionFn=uint32_t (__cdecl*)();VersionFn version{};
    if(targetScope)printf("SDK_STAGE %llu required-libraries-loaded-and-exports-bound\n",GetTickCount64());
    if(!Proc(p->spaceModule,"LumaFrameBridgeVersion",version,error)||version()!=BridgeVersion||
       !Proc(p->spaceModule,"LumaPublishFrame",p->publish,error)||!Proc(p->spaceModule,"LumaFrameReadCount",p->frameReads,error)){
        error=L"The native frame bridge is missing or incompatible. Rebuild/install the complete Luma runtime.";Shutdown();return false;
    }
    if(!Proc(p->spaceModule,"LumaFrameStats",p->frameStats,error)){
        error=L"Beta 12 project frame bridge is missing the required S2 LumaFrameStats export.";Shutdown();return false;
    }
    if(targetScope)printf("SDK_STAGE %llu bridge-ABI-verified; common-initialization-begin\n",GetTickCount64());
    p->spaceInit();p->spaceInitialized=true;
    p->easyInit();p->easyInitialized=true;
    if(targetScope)printf("SDK_STAGE %llu common-initialization-returned; selected-controller-initialization-begin mask=%d\n",GetTickCount64(),targetScope);
    if(devices&&((!p->directGpuActive&&targetScope!=2&&!p->Enumerate(p->gpu,error))||(!p->directRamActive&&targetScope!=1&&!p->Enumerate(p->ram,error)))){Shutdown();return false;}
    p->targetScope=targetScope;
    p->effectsOnly=!devices;
    p->ready=true;
    p->detail=L"Vendor SDK connected. "+std::to_wstring(p->gpu.devices.size())+L" GPU, "+std::to_wstring(p->ram.devices.size())+L" RAM RGB devices.";
    error=p->detail;
    return true;
}

bool Backend::Validate(const Settings& requested,std::wstring& message) {
    Settings s=requested;if(!p->moonActive)s.moon.mode=0;
    if(!p->ready){message=L"Hardware backend is not initialized.";return false;}
    if(!ValidSettings(s)){message=L"Invalid RGB settings.";return false;}
    const bool boardProducer=p->boardActive;
    if(p->gpu.devices.empty()&&p->ram.devices.empty()&&!boardProducer&&!p->moonActive&&!DeviceEnabled(s,16)){message=L"No supported RGB output was detected.";return false;}
    bool wantsStatus=false,wantsMusic=false,wantsImmerse=false;
    auto inspect=[&](int kind){if(DeviceEnabled(s,kind)){int effect=RenderEffect(s,kind);wantsStatus|=effect==13;wantsMusic|=MusicEffect(effect)||(kind==16&&StrimerMeteorUsesAudio(s));wantsImmerse|=effect==9;}};
    if(!p->gpu.devices.empty())inspect(1);
    if(!p->ram.devices.empty())inspect(2);
    if(boardProducer)inspect(4);
    if(p->moonActive)inspect(8);
    inspect(16);
    if(wantsStatus&&!p->EnsureTemperature(message))return false;
    if(wantsImmerse&&(!s.synchronized||s.space||s.global.effect!=9)){
        message=L"Immerse requires Link devices in Global mode.";return false;
    }
    if(wantsImmerse&&p->easyModule&&!HasSessionHelper()){message=L"The screen-color helper is unavailable.";return false;}
    p->pendingStatus=wantsStatus;p->pendingImmerse=wantsImmerse;p->pendingMusic=wantsMusic;
    return true;
}

bool Backend::ApplyStaticDevice(int kind,int index,const std::string& opaqueId,const std::array<uint8_t,3>& color,std::wstring& error){
    if(!p->ready||!p->targetScope||!(p->targetScope&kind)||(kind!=1&&kind!=2)||index<0||index>=32||opaqueId.empty()||opaqueId.size()>127){error=L"Scoped SDK target/identity is not ready.";return false;}
    auto& selected=kind==1?p->gpu:p->ram;const auto& other=kind==1?p->ram:p->gpu;
    if((other.initialized&&p->targetScope!=3)||!p->publish){error=L"Another SDK target is active outside the approved group.";return false;}
    const bool diagnosticKeepAlive=KeepRamWriterAlive(p->ramDiagnosticMode,kind,static_cast<unsigned>(p->targetScope));
    const bool resumed=selected.parked;
    if(resumed)printf("SDK_LIFECYCLE %llu kind=%s stage=resume-begin index=%d\n",GetTickCount64(),kind==2?"RAM":"GPU",index);
    if(resumed&&!p->Enumerate(selected,error)){if(selected.initialized)selected.uninit();selected.initialized=false;selected.parked=true;selected.parkAt=0;return false;}
    auto matches=std::count_if(selected.devices.begin(),selected.devices.end(),[&](const VendorDevice&d){return d.index==index&&LogicalDeviceId(selected.devices,d)==opaqueId;});
    if(!selected.initialized||matches!=1){if(resumed&&selected.initialized){selected.uninit();selected.initialized=false;selected.parked=true;selected.parkAt=0;}error=L"RGB controller identity changed or is ambiguous. No color submitted.";return false;}
    auto dev=*std::find_if(selected.devices.begin(),selected.devices.end(),[&](const VendorDevice&d){return d.index==index&&LogicalDeviceId(selected.devices,d)==opaqueId;});
    const unsigned row=kind==1?0:1;for(auto& pixel:p->engine.bridge.colors)pixel[row]={color[0],color[1],color[2]};
    // Use the retained ABI/frame bridge. Never invoke combined Apply, audio,
    // temperature, device-calculated effects, or the unselected module.
    const bool black=!color[0]&&!color[1]&&!color[2];
    if(kind==2&&p->ramDiagnosticMode==RamDiagnosticMode::R2Breathing&&!black){
        if(!p->ramBreathingActive){p->ramBreathingColor=color;p->ramBreathingStarted=GetTickCount64();}
        p->ramBreathingActive=true;
    }else if(kind==2&&black)p->ramBreathingActive=false;
    p->publish(&p->engine.bridge);
    const int writerFps=kind==2?20:1;
    selected.fps(writerFps);dev.calcMode=3;
    for(int c=0;c<dev.channelCount;c++){
        auto& ch=dev.channels[c];ch.enabled=1;
        for(int i=0;i<100;i++)ch.points[i]={ch.length>1?std::clamp(i*99/(ch.length-1),0,99):0,static_cast<int32_t>(row)};
    }
    selected.space(dev);
    const bool keepAlive=diagnosticKeepAlive||(kind==2&&!black);
    if(kind==2&&black&&(p->frameStats||p->frameReads)&&p->ramDiagnosticMode==RamDiagnosticMode::Disabled){
        WaitForFrameReads(FrameReadCount(),3u,400u);
    }
    selected.parkAt=(keepAlive||kind==2)?0:GetTickCount64()+1200;
    printf("SDK_SUBMIT %llu kind=%s index=%d calcMode=%d fps=%d color=%02X%02X%02X channels=%d apiReturn=void mode=%u parkAt=%llu\n",
        GetTickCount64(),kind==2?"RAM":"GPU",index,dev.calcMode,writerFps,color[0],color[1],color[2],dev.channelCount,
        static_cast<unsigned>(p->ramDiagnosticMode),selected.parkAt);
    error=L"Scoped static color submitted through SDK void calls; no device ACK or readback available.";return true;
}

bool Backend::Apply(const Settings& requested,std::wstring& message) {
    if(p->targetScope){message=L"Combined legacy Apply is unavailable in a scoped target session.";return false;}
    Settings s=requested;if(!p->moonActive)s.moon.mode=0;
    if(!Validate(s,message))return false;
    auto changed=[&](int kind){return !p->hasApplied||DeviceEnabled(s,kind)!=DeviceEnabled(p->applied,kind)||
        (kind==1&&s.performance!=p->applied.performance)||
        memcmp(&OutputProfile(s,kind),&OutputProfile(p->applied,kind),sizeof(Profile))!=0||
        s.space!=p->applied.space;};
    const bool gpuChanged=changed(1),ramChanged=changed(2);
    // Static/off output is latched in the controllers. Resume the native
    // managers only for a new Apply; cached descriptors stay visible while
    // parked. Never reuse their old indices after a fresh enumeration.
    struct ResumedManager {Impl::DeviceApi* api{};std::vector<VendorDevice> cached;};
    std::array<ResumedManager,2> resumed;
    size_t resumedCount=0;
    auto rollbackResume=[&] {
        // A failed request must not leave newly started idle writers running,
        // nor stop a previously active dynamic writer or cancel its deadline.
        for(size_t i=0;i<resumedCount;i++) {
            auto& entry=resumed[i];auto& d=*entry.api;
            if(d.initialized)d.uninit();
            d.initialized=false;d.parked=true;d.parkAt=0;
            d.devices=std::move(entry.cached);
        }
    };
    for(auto* d:{&p->gpu,&p->ram})if(d->parked&&(d==&p->gpu?gpuChanged:ramChanged)) {
        auto& entry=resumed[resumedCount++];entry.api=d;entry.cached=d->devices;
        if(!p->Enumerate(*d,message)){rollbackResume();return false;}
    }
    if(!Validate(s,message)){rollbackResume();return false;}
    // Only a fully validated request replaces an existing parking deadline.

    const bool wantsStatus=p->pendingStatus,wantsImmerse=p->pendingImmerse,wantsMusic=p->pendingMusic;
    // One audio reader and one frame producer. No vendor Music/DeviceCalc
    // workers are started; they have unsupported enums and detached lifetimes.
    if(wantsMusic){
#ifndef RGB_BACKEND_TESTING
        if(!p->audio.Start()){rollbackResume();message=L"No usable Windows audio output is available. The previous profile is unchanged.";return false;}
#endif
    }else p->audio.Stop();
    if(gpuChanged)p->gpu.parkAt=0;if(ramChanged)p->ram.parkAt=0;
    if(gpuChanged&&p->directGpuActive)p->forceNextDirectGpu=true;
    if(ramChanged&&p->directRamActive)p->forceNextDirectRam=true;
    if(p->immersiveActive&&!wantsImmerse&&p->easyStop){p->easyStop();WakeImmersiveReader();}
    if(wantsImmerse&&!p->immersiveActive&&p->setEffect){Parameter v=MakeParameter(s.global,true);v.brightness=1;p->setEffect(v);}
    p->immersiveActive=wantsImmerse;p->statusActive=wantsStatus;
    p->applied=s;p->hasApplied=true;p->lastFrameTick=0;
    // Preserve phase on setting edits; a single clock keeps all outputs aligned.
    p->animated=false;
    if(p->moonActive&&DeviceEnabled(s,8))p->animated=RenderEffect(s,8)>1;
    for(int kind:{1,2,4,16})if((kind==1&&!p->gpu.devices.empty())||(kind==2&&!p->ram.devices.empty())||(kind==4&&p->boardActive)||(kind==16&&DeviceEnabled(s,16))){
        int effect=DeviceEnabled(s,kind)?RenderEffect(s,kind):0;
        const bool strimerMatrixAnimated=kind==16&&effect!=0&&s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)&&s.strimer.studioMatrixMode!=0;
        p->animated|=effect>1||strimerMatrixAnimated;
    }
    Tick(); // Publish a valid frame before any hardware writer is attached.
    auto route=[&](Impl::DeviceApi& d,int kind){
        if(!d.initialized)return;
        if(d.initialized)d.fps((kind==2||!StaticProfile(s,kind))?20:1);
        for(auto& dev:d.devices){
            dev.calcMode=3;dev.performance=kind==1?static_cast<int>(s.performance):0;
            for(int c=0;c<dev.channelCount;c++){
                auto& ch=dev.channels[c];ch.enabled=1;
                for(int i=0;i<100;i++)ch.points[i]={ch.length>1?std::clamp(i*99/(ch.length-1),0,99):0,kind==1?0:1};
            }
            d.space(dev);
        }
    };
    if(gpuChanged)route(p->gpu,1);if(ramChanged)route(p->ram,2);
    const ULONGLONG now=GetTickCount64();
    if(p->gpu.initialized&&!p->gpu.devices.empty()&&StaticProfile(s,1)&&(gpuChanged||!p->gpu.parkAt))p->gpu.parkAt=now+1200;
    // Lexar DRAM writers tear down HAL COM/threads on UnInit() instead of latching
    // static or black frames; keep the RAM writer alive across Static and Off modes.
    if(p->ram.initialized)p->ram.parkAt=0;
    p->detail=L"Lighting applied with independent native frame profiles.";
    if(wantsMusic)p->detail+=L" Music reads active Windows outputs; sensitivity controls gain, brightness controls LED intensity.";
    if(wantsImmerse)p->detail+=L" Screen ambience uses the active desktop.";
    message=p->detail;return true;
}

void Backend::Tick() {
    if(!p->ready)return;const ULONGLONG now=GetTickCount64();
    for(auto* d:{&p->gpu,&p->ram})if(d->initialized&&d->parkAt&&now>=d->parkAt){
        printf("SDK_LIFECYCLE %llu kind=%s stage=park-uninit-begin due=%llu\n",now,d==&p->ram?"RAM":"GPU",d->parkAt);
        d->uninit();d->initialized=false;d->parked=true;d->parkAt=0;
        printf("SDK_LIFECYCLE %llu kind=%s stage=park-uninit-returned\n",GetTickCount64(),d==&p->ram?"RAM":"GPU");
    }
    if(p->ram.initialized&&p->ramBreathingActive&&now-p->lastFrameTick>=33){
        const double phase=static_cast<double>((now-p->ramBreathingStarted)%2000)/2000.0;
        const double wave=0.1+0.9*(0.5-0.5*cos(phase*6.283185307179586));
        for(auto&pixel:p->engine.bridge.colors)pixel[1]={
            static_cast<uint8_t>(p->ramBreathingColor[0]*wave),
            static_cast<uint8_t>(p->ramBreathingColor[1]*wave),
            static_cast<uint8_t>(p->ramBreathingColor[2]*wave)};
        if(p->publish)p->publish(&p->engine.bridge);p->lastFrameTick=now;
    }
    if(!p->hasApplied)return;
    const ULONGLONG nowQpc=MonotonicMs();
    const DWORD minInterval=p->strimerFastPoll?16u:33u;
    if(p->lastFrameTick&&nowQpc-p->lastFrameTick<minInterval)return;
    if(p->statusActive&&(!p->lastTemperatureTick||now-p->lastTemperatureTick>=1000)){
        bool updated=false;
#ifndef RGB_BACKEND_TESTING
        updated=p->directGpu.ReadTemperature(p->temperature);
#endif
        if(!updated&&p->temperatureGpu&&p->nvTemp){ThermalInfo t{};if(p->nvTemp(p->temperatureGpu,&t)&&t.current>=0&&t.current<=150){p->temperature=t.current;updated=true;}}
        if(updated||p->temperatureGpu)p->lastTemperatureTick=now;
    }
    p->audio.Poll();ColorStrip screen{};const ColorStrip* screenPtr=nullptr;
    if(p->immersiveActive){
        if(p->getEasyFrame){EasyFrame f{};p->getEasyFrame(&f);if(f.count>0&&f.count<=100){for(int i=0;i<100;i++){auto c=f.colors[std::min(i,f.count-1)];screen[i*3]=c.r;screen[i*3+1]=c.g;screen[i*3+2]=c.b;}screenPtr=&screen;}}
        else if(p->SampleScreenFallback(screen))screenPtr=&screen;
    }
    Settings render=p->applied;if(!p->moonActive)render.moon.mode=0;
    p->lastRenderSec=nowQpc/1000.;
    p->engine.Render(render,p->lastRenderSec,p->audio.rms,p->temperature,screenPtr,p->audio.peak);
    if(p->publish)p->publish(&p->engine.bridge);
#ifndef RGB_BACKEND_TESTING
    if(p->directGpuActive){
        const auto& gc=p->engine.bridge.colors[0][0];
        p->directGpu.SubmitColor(gc.r,gc.g,gc.b,p->forceNextDirectGpu);
        p->forceNextDirectGpu=false;
    }
    if(p->directRamActive){
        p->directRam.SubmitFrame(p->engine.bridge.colors,p->forceNextDirectRam);
        p->forceNextDirectRam=false;
    }
#endif
    p->lastFrameTick=nowQpc;
}
void Backend::StopLightingWriters(){
    if(!p->targetScope)return;
    if(p->ramDiagnosticMode==RamDiagnosticMode::R2Breathing)p->ramBreathingActive=false;
    for(auto*d:{&p->gpu,&p->ram})if(d->initialized&&d->parkAt){d->uninit();d->initialized=false;d->parked=true;d->parkAt=0;}
}
DWORD Backend::PollIntervalMs() const {
    if(!p->ready)return INFINITE;DWORD interval=p->animated?(p->strimerFastPoll?16u:33u):INFINITE;
    if(p->animated&&p->strimerFastPoll&&p->lastFrameTick){
        const ULONGLONG nowQpc=MonotonicMs(),due=p->lastFrameTick+16u;
        interval=due>nowQpc?static_cast<DWORD>(due-nowQpc):1u;
    }
    const ULONGLONG now=GetTickCount64();
    if(p->ram.initialized&&p->ramBreathingActive)interval=std::min<DWORD>(interval,33);
    for(const auto* d:{&p->gpu,&p->ram})if(d->initialized&&d->parkAt)interval=std::min(interval,static_cast<DWORD>(d->parkAt>now?d->parkAt-now:1));
    return interval;
}
bool Backend::ReadFrame(std::array<uint8_t,300>& out){if(!p->ready||!p->hasApplied)return false;out=p->engine.pcb;return true;}
bool Backend::ReadMoonFrame(std::array<uint8_t,300>& out){if(!p->ready||!p->hasApplied||!p->moonActive)return false;out=p->engine.moon;return true;}
bool Backend::ReadStrimerFrame(std::array<uint8_t,300>& out){if(!p->ready||!p->hasApplied||!DeviceEnabled(p->applied,16))return false;out=p->engine.strimer;return true;}
bool Backend::ReadStrimerTelemetry(std::array<uint8_t,300>& palette,double& driveLevel,double& drivePulse,double& audioLevel,double& renderSec) const {
    if(!p->ready||!p->hasApplied||!DeviceEnabled(p->applied,16))return false;
    palette=p->engine.strimerPalette;driveLevel=p->engine.strimerDriveLevel;drivePulse=p->engine.strimerDrivePulse;
    audioLevel=p->engine.strimerFastAudio;renderSec=p->lastRenderSec;return true;
}
void Backend::ReadAudioLevels(float& rms,float& peak) const {rms=p->audio.rms;peak=p->audio.peak;}
void Backend::SetStrimerFastPoll(bool enabled){p->strimerFastPoll=enabled;}
int Backend::ReadGpuTemperature(){
#ifndef RGB_BACKEND_TESTING
    int dt=-1;if(p->ready&&p->directGpu.ReadTemperature(dt)&&dt<=110)return dt;
#endif
    std::wstring error;if(!p->ready||!p->EnsureTemperature(error))return -1;ThermalInfo t{};return p->nvTemp(p->temperatureGpu,&t)&&t.current>=0&&t.current<=110?t.current:-1;
}
void Backend::SetMotherboardActive(bool active){p->boardActive=active;}
void Backend::SetMoonActive(bool active){
    const bool wasActive=p->moonActive;p->moonActive=active;
    if(active||!wasActive||!p->hasApplied)return;
    // Losing a hub must release Moon-only producers even when a disconnected
    // sensor or output would make a full Validate/Apply fail.
    bool music=false,status=false,immerse=false,animated=false;Settings fallback=p->applied;fallback.moon.mode=0;
    for(int kind:{1,2,4,16}){
        bool present=kind==1?!p->gpu.devices.empty():(kind==2?!p->ram.devices.empty():(kind==4?p->boardActive:true));
        if(present&&DeviceEnabled(fallback,kind)){int effect=RenderEffect(fallback,kind);music|=MusicEffect(effect)||(kind==16&&StrimerMeteorUsesAudio(fallback));status|=effect==13;immerse|=effect==9;animated|=effect>1||(kind==16&&effect!=0&&fallback.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)&&fallback.strimer.studioMatrixMode!=0);}
    }
    if(!music)p->audio.Stop();p->pendingMusic=music;
    p->statusActive=p->pendingStatus=status;
    if(p->immersiveActive&&!immerse&&p->easyStop){p->easyStop();WakeImmersiveReader();}
    // The active flag describes a running SDK receiver. A restored profile
    // may require one, but Apply must start it before this flag becomes true.
    if(!immerse)p->immersiveActive=false;p->pendingImmerse=immerse;p->animated=animated;
}
std::wstring Backend::Diagnostics()const{
    unsigned energy[3]{};for(int i=0;i<100;i++){auto a=p->engine.bridge.colors[i][0],b=p->engine.bridge.colors[i][1];energy[0]+=a.r+a.g+a.b;energy[1]+=b.r+b.g+b.b;energy[2]+=p->engine.pcb[i*3]+p->engine.pcb[i*3+1]+p->engine.pcb[i*3+2];}
    FrameBridgeStats stats{};if(p->frameStats)p->frameStats(&stats);else stats.readCount=FrameReadCount();
    std::wstring result=L"frameEnergy GPU="+std::to_wstring(energy[0])+L" RAM="+std::to_wstring(energy[1])+L" PCB="+std::to_wstring(energy[2])+L" audioRMS="+std::to_wstring(p->audio.rms)+L" peak="+std::to_wstring(p->audio.peak)+L" outputs="+std::to_wstring(p->audio.activeEndpoints)+L" packets="+std::to_wstring(p->audio.packets)+L" writerReads="+std::to_wstring(stats.readCount);
    if(p->frameStats){
        result+=L" bridgePublish="+std::to_wstring(stats.publishCount)+L" bridgeRejected="+std::to_wstring(stats.rejectedPublishCount)+L" firstReadTick="+std::to_wstring(stats.firstReadTick)+L" lastReadTick="+std::to_wstring(stats.lastReadTick);
        const wchar_t* names[]={L"p00",L"p01",L"p10",L"p11",L"p991"};
        for(unsigned i=0;i<5;i++)result+=L" "+std::wstring(names[i])+L"="+std::to_wstring(stats.lastReadSamples[i].r)+L","+std::to_wstring(stats.lastReadSamples[i].g)+L","+std::to_wstring(stats.lastReadSamples[i].b);
    }else result+=L" bridgeStats=unavailable";
    return result;
}

bool Backend::ProbeAudio(std::wstring& message) {bool ok=AudioAvailable(message);if(ok)message=L"Default render endpoint accepts the vendor's 16-bit PCM WASAPI loopback format. No audio was recorded.";return ok;}

void Backend::Describe(Response& out) {
    out.hardwareReady=p->ready?1:0;out.deviceCount=0;
    auto add=[&](const Impl::DeviceApi& api,int kind){for(const auto& d:api.devices){
        if(out.deviceCount>=32)break;
        Device& target=out.devices[out.deviceCount++];target={};
        target.kind=kind;target.index=d.index;target.channels=d.channelCount;
        for(int i=0;i<d.channelCount;i++)target.leds+=d.channels[i].length;
        memcpy(target.name,d.name,sizeof(target.name));
        const auto logicalId=LogicalDeviceId(api.devices,d);
        memcpy(target.id,logicalId.data(),std::min(logicalId.size(),sizeof(target.id)-1));
        target.name[127]=0;target.id[127]=0;
    }};
    add(p->gpu,1);add(p->ram,2);
}
LightingEnumeration Backend::DescribeLightingEnumeration(int kind)const{
    return kind==1?p->gpu.enumeration:kind==2?p->ram.enumeration:LightingEnumeration{};
}

void Backend::Shutdown() {
    if(!p)return;
#ifndef RGB_BACKEND_TESTING
    p->directRam.Shutdown();
    p->directGpu.Shutdown();
#endif
    if(p->spaceInitialized&&p->spaceStop)p->spaceStop();
    if(p->easyInitialized&&p->easyStop)p->easyStop();
    if(p->immersiveActive&&p->easyStop)WakeImmersiveReader();
    if(p->ram.initialized&&p->ram.uninit)p->ram.uninit();
    if(p->gpu.initialized&&p->gpu.uninit)p->gpu.uninit();
    if(p->easyInitialized&&p->easyUninit)p->easyUninit();
    if(p->spaceInitialized&&p->spaceUninit)p->spaceUninit();
    if(p->nvInitialized&&p->nvUnload)p->nvUnload();
    for(HMODULE m:{p->nvModule,p->ram.module,p->gpu.module,p->easyModule,p->spaceModule})if(m)FreeLibrary(m);
    if(p->apiCookie)RemoveDllDirectory(p->apiCookie);
    if(p->rootCookie)RemoveDllDirectory(p->rootCookie);
    if(!p->oldCwd.empty())SetCurrentDirectoryW(p->oldCwd.c_str());
    if(p->vendorMutex)CloseHandle(p->vendorMutex);
    p=std::make_unique<Impl>();
}
}

