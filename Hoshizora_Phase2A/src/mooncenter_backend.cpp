#include "mooncenter_backend.h"
#include "mooncenter_protocol.h"
#include <hidsdi.h>
#include <hidpi.h>
#include <setupapi.h>
#include <tlhelp32.h>
#include <cstdio>
#include <utility>
namespace rgb {
namespace {
bool MoonProcess(){
#ifdef RGB_MOON_LIGHTING_TESTING
    return false;
#endif
    HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(h==INVALID_HANDLE_VALUE)return true;
    PROCESSENTRY32W e{};e.dwSize=sizeof(e);bool found=false;
    if(Process32FirstW(h,&e))do{if(!_wcsicmp(e.szExeFile,L"Sync_light.exe")||!_wcsicmp(e.szExeFile,L"MoonCenter.exe")){found=true;break;}}while(Process32NextW(h,&e));else found=true;
    CloseHandle(h);return found;
}
bool IsFatalHidError(DWORD err){
    return err==ERROR_DEVICE_NOT_CONNECTED||err==ERROR_NO_SUCH_DEVICE||err==ERROR_FILE_NOT_FOUND||
           err==ERROR_PATH_NOT_FOUND||err==ERROR_BAD_COMMAND||err==ERROR_GEN_FAILURE||
           err==ERROR_INVALID_HANDLE||err==ERROR_NOT_READY||err==ERROR_ACCESS_DENIED;
}
}
struct MooncenterBackend::Impl {
    HANDLE device=INVALID_HANDLE_VALUE;MoonStatus status{};MoonSettings applied{};bool hasApplied=false,streaming=false,fixedPreview=false;
    MoonExtended extended{};MoonFanSettings fan{};std::function<int()> temperature;
    ULONGLONG identifyUntil=0,lastFan=0,cooldownUntil=0;
    FrameSource source;ULONGLONG lastFrame=0,lastSend=0,lastConflict=0;uint64_t writes=0,frames=0,droppedFrames=0;
    uint32_t streamFailures=0;
    std::vector<moon::Packet> previous;uint8_t types[10]{},multiplier[10]{},direction[10]{};
    std::wstring error;
#ifdef RGB_MOON_LIGHTING_TESTING
    std::function<bool(bool,moon::Packet&)> fake;
    DWORD fakeError=ERROR_TIMEOUT;
#endif
    void Release(const std::wstring& reason,bool conflict=false){
        if(device!=INVALID_HANDLE_VALUE){CancelIoEx(device,nullptr);CloseHandle(device);device=INVALID_HANDLE_VALUE;}
        streaming=false;hasApplied=false;status.connected=0;status.streaming=0;status.conflict=conflict;status.fanApplied=0;identifyUntil=0;
        streamFailures=0;cooldownUntil=0;lastSend=0;
        previous.clear();error=reason;wcsncpy_s(status.detail,error.c_str(),_TRUNCATE);
    }
    bool Io(bool writing,moon::Packet& packet,DWORD timeout,DWORD* win32Error=nullptr){
#ifdef RGB_MOON_LIGHTING_TESTING
        if(fake){if(writing)writes++;bool ok=fake(writing,packet);if(win32Error)*win32Error=ok?ERROR_SUCCESS:fakeError;if(!ok)error=fakeError==ERROR_TIMEOUT?L"Coolmoon HID transfer timed out.":L"Coolmoon HID transfer failed.";return ok;}
#endif
        OVERLAPPED ov{};ov.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!ov.hEvent){const DWORD e=GetLastError();if(win32Error)*win32Error=e;error=L"Cannot allocate a Coolmoon HID completion event.";return false;}
        DWORD bytes=0,failure=ERROR_SUCCESS;
        BOOL ok=writing?WriteFile(device,packet.data(),65,&bytes,&ov):ReadFile(device,packet.data(),65,&bytes,&ov);
        if(!ok){
            failure=GetLastError();
            if(failure==ERROR_IO_PENDING){
                const DWORD waitResult=WaitForSingleObject(ov.hEvent,timeout);
                if(waitResult==WAIT_OBJECT_0){ok=GetOverlappedResult(device,&ov,&bytes,FALSE);failure=ok?ERROR_SUCCESS:GetLastError();}
                else{CancelIoEx(device,&ov);GetOverlappedResult(device,&ov,&bytes,TRUE);ok=FALSE;failure=waitResult==WAIT_TIMEOUT?ERROR_TIMEOUT:GetLastError();}
            }
        }
        CloseHandle(ov.hEvent);
        if(!ok||bytes!=65){
            if(!failure)failure=ERROR_WRITE_FAULT;
            if(win32Error)*win32Error=failure;
            error=failure==ERROR_TIMEOUT?L"Coolmoon HID transfer timed out.":L"Coolmoon HID transfer failed (Windows "+std::to_wstring(failure)+L").";
            return false;
        }
        if(win32Error)*win32Error=ERROR_SUCCESS;
        if(writing)writes++;return true;
    }
    bool Write(moon::Packet packet,DWORD timeout=200){if(Io(true,packet,timeout))return true;Release(error);return false;}
    bool Query(uint8_t cmd,const std::vector<uint8_t>&payload,moon::Packet& reply){
        HidD_FlushQueue(device);auto packet=moon::Command(cmd,payload);if(!Io(true,packet,200))return false;
        ULONGLONG deadline=GetTickCount64()+1600;
        for(;;){
            const ULONGLONG now=GetTickCount64();if(now>=deadline)break;
            reply={};if(!Io(false,reply,static_cast<DWORD>(deadline-now)))return false;
            if(moon::QueryReply(reply,cmd))return true;
        }
        error=L"Coolmoon returned an unexpected response.";return false;
    }
    void Metadata(const moon::Packet&info,const moon::Packet&ports){
    const auto oldFan=status;status=MoonStatus{};status.fanMode=oldFan.fanMode;status.fanDuty=oldFan.fanDuty;status.fanApplied=oldFan.fanApplied;status.gpuTemperature=oldFan.gpuTemperature;
    std::snprintf(status.product,64,"Coolmoon V10 / %02X%02X%02X%02X",info[6],info[7],info[8],info[9]);
    std::snprintf(status.firmware,32,"%u.%u.%u",info[18],info[19],info[20]);status.bootMode=info[24];status.stable=info[25];for(int i=0;i<3;i++)status.rf[i]=info[21+i];for(int i=0;i<8;i++)std::snprintf(status.serial+i*2,3,"%02X",info[10+i]);
    bool mapValid=true;
    for(int port=0;port<10;port++){size_t o=7+port*5;status.leds[port]=ports[o];multiplier[port]=ports[o+1];direction[port]=ports[o+2];status.order[port]=ports[o+3];types[port]=ports[o+4];status.direction[port]=direction[port];status.multiplier[port]=multiplier[port];status.type[port]=types[port];if(ports[o])status.portCount++;mapValid&=multiplier[port]==0;}
    // OEM port.py:1415-1426 uses raw LED counts for company10, including
    // recent firmware. Only company1/4 have abstract device-type mapping.
    const bool verifiedFirmware=info[18]==2&&info[19]==4&&info[20]==9;
    status.streamSupported=verifiedFirmware&&mapValid&&moon::ValidLayout(status.leds,status.order,direction);
    error.clear();streamFailures=0;cooldownUntil=0;lastSend=0;status.connected=1;status.streaming=streaming;lastConflict=GetTickCount64();
    wcsncpy_s(status.detail,L"Hub metadata and port layout read. No lighting settings changed.",_TRUNCATE);
    }
    bool Refresh(){moon::Packet info{},ports{};if(!Query(0,{},info)||!Query(1,{255},ports)){Release(error);return false;}Metadata(info,ports);return true;}

};
MooncenterBackend::MooncenterBackend():p(std::make_unique<Impl>()){}MooncenterBackend::~MooncenterBackend(){Shutdown();}
bool MooncenterBackend::Initialize(std::wstring& message){return InitializeCore(nullptr,message);}
bool MooncenterBackend::InitializeExact(const std::wstring& path,std::wstring& message){if(path.empty()||p->fan.managed){message=L"Exact lighting-only target required; a fan-managed backend cannot be reassigned.";return false;}Shutdown();return InitializeCore(&path,message);}
bool MooncenterBackend::InitializeCore(const std::wstring* expectedPath,std::wstring& message){
    if(MoonProcess()){message=L"Close Mooncenter before connecting Luma to the hub.";p->Release(message,true);return false;}
    if(Ready()){message=L"Coolmoon hub already connected.";return true;}Shutdown();
    GUID guid{};HidD_GetHidGuid(&guid);HDEVINFO list=SetupDiGetClassDevsW(&guid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
    if(list==INVALID_HANDLE_VALUE){message=L"Cannot enumerate HID devices.";return false;}
    for(DWORD i=0;;i++){
        SP_DEVICE_INTERFACE_DATA iface{};iface.cbSize=sizeof(iface);if(!SetupDiEnumDeviceInterfaces(list,nullptr,&guid,i,&iface))break;
        DWORD size=0;SetupDiGetDeviceInterfaceDetailW(list,&iface,nullptr,0,&size,nullptr);
        if(size<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||size>65536)continue;
        std::vector<BYTE> data(size);auto* detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(data.data());detail->cbSize=sizeof(*detail);
        if(!SetupDiGetDeviceInterfaceDetailW(list,&iface,detail,size,nullptr,nullptr))continue;
        if(expectedPath&&_wcsicmp(detail->DevicePath,expectedPath->c_str()))continue;
        HANDLE h=CreateFileW(detail->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);if(h==INVALID_HANDLE_VALUE)continue;
        HIDD_ATTRIBUTES attrs{};attrs.Size=sizeof(attrs);HIDP_CAPS caps{};PHIDP_PREPARSED_DATA prepared=nullptr;
        bool match=HidD_GetAttributes(h,&attrs)&&attrs.VendorID==0x1A86&&attrs.ProductID==0xFE05;
        if(match&&HidD_GetPreparsedData(h,&prepared)){match=HidP_GetCaps(prepared,&caps)==HIDP_STATUS_SUCCESS&&caps.UsagePage==0xFF00&&caps.InputReportByteLength==65&&caps.OutputReportByteLength==65;HidD_FreePreparsedData(prepared);}else match=false;
        CloseHandle(h);if(!match)continue;
        p->device=CreateFileW(detail->DevicePath,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        if(p->device==INVALID_HANDLE_VALUE){p->error=L"Coolmoon hub is busy or access was denied.";continue;}
        moon::Packet info{},ports{};
        if(!p->Query(0,{},info)||!p->Query(1,{255},ports)){CloseHandle(p->device);p->device=INVALID_HANDLE_VALUE;continue;}
        const bool company10=info[6]==0&&info[7]==0&&info[8]==0&&info[9]==10;
        if(!company10){p->Release(L"The HID device is not the verified Coolmoon V10 product family.");continue;}
        p->Metadata(info,ports);break;
    }
    SetupDiDestroyDeviceInfoList(list);message=Ready()?p->status.detail:(p->error.empty()?L"Coolmoon V10 HID 1A86:FE05 was not found.":p->error);return Ready();
}
bool MooncenterBackend::Validate(const MoonSettings&s,std::wstring& message)const{
    if(!ValidMoonSettings(s)){message=L"Invalid or unsupported Mooncenter preset.";return false;}if(!s.mode)return true;
    if(!Ready()){message=L"Connect the Coolmoon hub first.";return false;}
    if(MoonProcess()){message=L"Mooncenter is running. Close it before Luma applies hub lighting.";return false;}
    if(s.mode==2&&(!p->status.streamSupported||!p->source)){message=L"Per-LED streaming is not verified for this hub layout/firmware.";return false;}
    if(s.mode==2&&s.portMask!=1023){message=L"Luma streaming controls the whole hub; select all ports.";return false;}
    if(s.mode==1&&s.perPort==2&&s.preset.effect>9){message=L"Merged effects use native IDs 0 through 9.";return false;}
    if(s.mode==1&&s.perPort==2&&s.portMask!=1023){message=L"Merged preset requires all hub ports.";return false;}return true;
}
bool MooncenterBackend::Apply(const MoonSettings&s,std::wstring&message){return Apply(s,p->extended,message);}
bool MooncenterBackend::Apply(const MoonSettings&s,const MoonExtended&extra,std::wstring& message){
    if(!ValidMoonExtended(extra)){message=L"Invalid regional or fan settings.";return false;}
    if(!Validate(s,message))return false;
    p->identifyUntil=0;
    if(!s.mode){Shutdown();message=L"Coolmoon disconnected. Runtime color stays on the hub; boot memory is unchanged.";return true;}
    p->error.clear();p->streaming=false;p->status.streaming=0;p->previous.clear();p->hasApplied=false;p->fixedPreview=false;
    // LED ownership is independent of fan PWM ownership.
    if(!p->Write(moon::Command(0xFD,{static_cast<uint8_t>(s.mode==3&&s.enabled?0:1)}))){message=p->error;return false;}
#ifndef RGB_MOON_LIGHTING_TESTING
    if(s.mode==2)Sleep(20);
#endif
    if(s.mode==3&&!s.enabled&&!p->Write(moon::Command(6))){message=p->error;return false;}
    if(s.mode==1){
        if(s.perPort==1&&extra.asyncEnabled){for(int port=0;port<10;port++)if(s.portMask&(1u<<port))if(!p->Write(moon::Async(extra.ports[port],static_cast<uint8_t>(port),p->types[port],s.enabled))){message=p->error;return false;}}
        else if(s.portMask==1023&&s.perPort!=1){uint8_t order=s.perPort==2?254:255;if(!p->Write(moon::Preset(s.preset,order,order,s.enabled))){message=p->error;return false;}}
        else for(int port=0;port<10;port++)if(s.portMask&(1u<<port))if(!p->Write(moon::Preset(s.perPort==1?s.ports[port]:s.preset,0,static_cast<uint8_t>(port),s.enabled))){message=p->error+L" Some earlier ports may have changed.";return false;}
    }
    p->applied=s;p->extended=extra;p->hasApplied=true;p->streaming=s.mode==2;p->status.streaming=p->streaming;p->lastFrame=0;p->lastSend=0;
    message=s.mode==3?L"Hub lighting follows the motherboard RGB input.":s.mode==2?L"Hub uses Luma frames. Adjust the linked effect in Global; boot-memory phase is not read back.":L"Native hub preset applied. Boot memory is unchanged.";
    wcsncpy_s(p->status.detail,message.c_str(),_TRUNCATE);if(p->streaming)Tick();
    if(!p->error.empty()){message=p->error;return false;}return true;
}
bool MooncenterBackend::SaveMemory(std::wstring&message){
    if(!Ready()||!p->hasApplied||p->applied.mode!=1){message=L"Apply a native hub preset before saving memory. Live Luma frames cannot be saved as an animation.";return false;}
    if(p->identifyUntil){message=L"Wait for fan identification to finish before saving boot memory.";return false;}
    if(MoonProcess()){message=L"Close Mooncenter before saving hub memory.";return false;}
    p->error.clear();
    if(p->fan.managed&&p->fan.mode==0&&!p->Write(moon::Command(8,{0}))){message=p->error;return false;}
    if((p->status.bootMode!=1&&!p->Write(moon::Command(0x0B,{255})))||!p->Write(moon::Command(0xF9))){message=p->error+L" Memory result is unknown; no automatic retry.";return false;}
    if(p->status.bootMode!=1)p->status.bootMode=255;message=L"Boot save command sent, preserving Memory/Fixed selection. Power-cycle persistence has not been verified.";return true;
}
bool MooncenterBackend::Control(const MoonControl&c,const MoonExtended&extra,std::wstring&message){
    if(!moon::ValidControl(c)||!ValidMoonExtended(extra)){message=L"Invalid hub control request.";return false;}
    if(!Ready()||MoonProcess()){message=L"Connect the hub and close Mooncenter first.";return false;}
    const auto action=static_cast<MoonAction>(c.action);
    if(action==MoonAction::Read){bool ok=p->Refresh();message=ok?L"Hardware configuration read from hub.":p->error;return ok;}
    if(action==MoonAction::Restore){p->identifyUntil=0;if(p->hasApplied){if(p->fixedPreview){bool ok=p->Write(moon::Preset(p->extended.boot,254,254,true));message=ok?L"Fixed boot preview restored.":p->error;return ok;}auto settings=p->applied;auto ext=p->extended;return Apply(settings,ext,message);}message=L"No Luma effect is available to restore.";return false;}
    if(action==MoonAction::Identify&&!p->hasApplied){message=L"Apply a Luma hub mode first so identification can restore the running effect.";return false;}
    if(action==MoonAction::BootMode&&c.value==1&&p->streaming){message=L"Apply a native preset before selecting a fixed boot effect.";return false;}
    // Memory mode changes boot policy only. End an identification preview by
    // restoring its actual preceding effect before a later flash save is allowed.
    if(action==MoonAction::BootMode&&c.value==255&&p->identifyUntil){
        if(!Control({static_cast<uint32_t>(MoonAction::Restore),0,0,0},p->extended,message))return false;
    }
    if(action==MoonAction::BootMode&&p->fan.managed&&p->fan.mode==0&&!p->Write(moon::Command(8,{0}))){message=p->error;return false;}
    if(action==MoonAction::Identify&&!p->Write(moon::Command(0xFD,{1}))){message=p->error;return false;}
    if(!p->Write(moon::ControlPacket(c))){message=p->error;return false;}
    if(action==MoonAction::Identify){p->identifyUntil=GetTickCount64()+4000;message=L"Identifying physical fan "+std::to_wstring(c.port+1)+L" for four seconds; the previous Luma effect will resume.";return true;}
    if(action==MoonAction::AutoDetect||action==MoonAction::Reset){p->Release(L"Hub restart command sent. Reconnect after USB re-enumerates, then read Ctrl Settings.");message=p->error;return true;}
    if(action==MoonAction::BootMode&&c.value==1){if(!p->Write(moon::Preset(extra.boot,254,254,true))){message=p->error;return false;}p->identifyUntil=0;p->extended.boot=extra.boot;p->fixedPreview=true;}
    if(!p->Refresh()){message=p->error+L" The write may have succeeded; read back after reconnecting.";return false;}
    if(action==MoonAction::PortSetting){unsigned actual=c.field==0?p->status.leds[c.port]:(c.field==1?p->status.multiplier[c.port]:(c.field==2?p->status.direction[c.port]:p->status.order[c.port]));if(actual!=c.value){message=L"Hub readback differs from the requested value. Displaying the actual hardware configuration.";return false;}
        p->previous.clear();if(p->streaming&&!p->status.streamSupported){p->streaming=false;p->status.streaming=0;message=L"Layout saved to hub. Luma streaming stopped because this layout is not verified.";return true;}}
    message=L"Hardware command sent and configuration read back. Use Save to boot memory for persistence.";return true;
}
bool MooncenterBackend::ApplyFan(const MoonFanSettings&f,std::wstring&message){
    if(!ValidMoonFan(f)){message=L"Invalid fan control settings.";return false;}
    if(!Ready()||MoonProcess()){message=L"Connect the hub and close Mooncenter before applying fan control.";return false;}
    if(!f.managed){if(!p->Write(moon::Command(8,{0}))){message=p->error;return false;}p->fan=f;p->status.fanApplied=0;p->status.fanMode=0;p->status.gpuTemperature=-1;message=L"Fan control released to motherboard PWM.";return true;}
    int temp=-1;if(f.mode==2){temp=p->temperature?p->temperature():-1;if(temp<0){message=L"GPU temperature is unavailable. Existing fan control was preserved.";return false;}}
    const uint8_t duty=static_cast<uint8_t>(f.mode==2?CurveDuty(f,temp):f.duty);
    if(!p->Write(moon::Command(8,{static_cast<uint8_t>(f.mode==0?0:1)}))||(f.mode!=0&&!p->Write(moon::Command(0xFB,{duty})))){message=p->error;return false;}
    p->fan=f;p->lastFan=GetTickCount64();p->status.fanApplied=1;p->status.fanMode=f.mode;p->status.fanDuty=duty;p->status.gpuTemperature=temp;
    message=f.mode==0?L"Fan speed follows motherboard PWM. Lighting is unchanged.":(f.mode==1?L"Manual fan duty applied. Lighting is unchanged.":L"GPU temperature curve active. If the sensor fails, fans use 100% duty.");return true;
}
void MooncenterBackend::SetTemperatureSource(std::function<int()>f){p->temperature=std::move(f);}
void MooncenterBackend::SetFrameSource(FrameSource f){p->source=std::move(f);}
void MooncenterBackend::Describe(MoonStatus& out)const{out=p->status;}
void MooncenterBackend::Tick(){
    if(!Ready())return;ULONGLONG now=GetTickCount64();
    // Also run while connected in native/read-only mode, otherwise an idle
    // exclusive handle would keep the OEM application locked out indefinitely.
    if(now-p->lastConflict>=1000){p->lastConflict=now;if(MoonProcess()){p->Release(L"Mooncenter started. Luma released the hub; reconnect after closing Mooncenter.",true);return;}}
    if(p->fan.managed&&p->fan.mode==2&&now-p->lastFan>=1000){p->lastFan=now;int temp=p->temperature?p->temperature():-1;
        unsigned duty=temp<0?100:static_cast<unsigned>(CurveDuty(p->fan,temp));p->status.gpuTemperature=temp;
        if(duty!=p->status.fanDuty){if(!p->Write(moon::Command(0xFB,{static_cast<uint8_t>(duty)})))return;p->status.fanDuty=duty;}}
    if(p->identifyUntil){if(now<p->identifyUntil)return;std::wstring message;Control({static_cast<uint32_t>(MoonAction::Restore),0,0,0},p->extended,message);return;}
    if(!p->streaming)return;
    if(p->cooldownUntil){if(now<p->cooldownUntil)return;p->cooldownUntil=0;}
    if(p->lastFrame&&now-p->lastFrame<33)return;
    Frame frame{};if(p->applied.enabled&&(!p->source||!p->source(frame)))return;
    auto colors=moon::MapFrame(frame,p->status.leds,p->status.order,p->direction,p->applied.enabled!=0);
    auto packets=moon::Frames(colors);if(packets.empty()){p->Release(L"Coolmoon stream layout became invalid.");return;}
    const ULONGLONG nowSend=GetTickCount64();
    const bool unchanged=(packets==p->previous);
    if(unchanged&&p->lastSend&&nowSend>=p->lastSend&&nowSend-p->lastSend<200){p->lastFrame=nowSend;return;}
    // Bounded stream write with transient-timeout tolerance: never drop the USB
    // handle on a single scheduling spike, and leave >=33ms gap after sends.
    const ULONGLONG deadline=nowSend+250;
    for(auto packet:packets){
        const ULONGLONG stamp=GetTickCount64();
        DWORD ioError=ERROR_SUCCESS;
        if(stamp>=deadline){
            ioError=ERROR_TIMEOUT;
            p->error=L"Coolmoon frame deadline exceeded.";
        }else{
            const DWORD packetTimeout=static_cast<DWORD>(std::min<ULONGLONG>(80,deadline-stamp));
            if(p->Io(true,packet,packetTimeout,&ioError))continue;
        }
        if(IsFatalHidError(ioError)){
            p->Release(L"Coolmoon USB HID connection was lost; waiting to reconnect.");
            return;
        }
        ++p->droppedFrames;
        ++p->streamFailures;
        if(p->streamFailures>=8){
            p->Release(L"Coolmoon HID stream timed out repeatedly; releasing handle for reconnect.");
            return;
        }
        p->cooldownUntil=GetTickCount64()+100;
        p->error.clear();
        return;
    }
    const ULONGLONG doneTick=GetTickCount64();
    p->streamFailures=0;p->previous=std::move(packets);p->frames++;p->lastFrame=doneTick;p->lastSend=doneTick;
}
DWORD MooncenterBackend::PollIntervalMs()const{
    if(!Ready())return INFINITE;
    if(!p->streaming)return 1000;
    const ULONGLONG now=GetTickCount64();
    ULONGLONG target=p->lastFrame?p->lastFrame+33:now;
    if(p->cooldownUntil&&p->cooldownUntil>target)target=p->cooldownUntil;
    return target<=now?1:static_cast<DWORD>(std::min<ULONGLONG>(100,target-now));
}
bool MooncenterBackend::Ready()const{
#ifdef RGB_MOON_LIGHTING_TESTING
    if(p->fake)return p->status.connected!=0;
#endif
    return p->status.connected&&p->device!=INVALID_HANDLE_VALUE;
}
std::wstring MooncenterBackend::Diagnostics()const{
    return L"Mooncenter connected="+std::to_wstring(Ready())+L" streaming="+std::to_wstring(p->streaming)+L" mode="+std::to_wstring(p->hasApplied?p->applied.mode:0)+L" writes="+std::to_wstring(p->writes)+L" frames="+std::to_wstring(p->frames)+L" dropped="+std::to_wstring(p->droppedFrames)+L" stalls="+std::to_wstring(p->streamFailures)+L" "+p->error;
}
void MooncenterBackend::Shutdown(){auto source=std::move(p->source);auto temperature=std::move(p->temperature);if(p->device!=INVALID_HANDLE_VALUE){if(p->fan.managed&&p->fan.mode==2){auto mb=moon::Command(8,{0});p->Io(true,mb,80);}CancelIoEx(p->device,nullptr);CloseHandle(p->device);}p=std::make_unique<Impl>();p->source=std::move(source);p->temperature=std::move(temperature);}
}
