#include "motherboard_backend.h"
#include "effect_engine.h"
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <tlhelp32.h>
#include <cstring>
#include <vector>

namespace rgb {
namespace {
using Packet=std::array<uint8_t,65>;
constexpr const wchar_t* ZoneNames[]={L"RGB header 1",L"RGB header 2",L"ARGB header 1",L"ARGB header 2",L"PCH",L"IO cover",L"PCB",L"ARGB header 3 / Audio"};
int Preset(int effect){switch(effect){case 0:return 0;case 1:return 1;case 2:return 2;case 3:return 4;case 4:return 14;case 6:return 3;default:return -1;}}
Packet HeaderQuery(uint8_t table){Packet p{};p[1]=0x14;p[3]=table;return p;}
Packet ZoneStateQuery(){Packet p{};p[1]=0x11;p[3]=6;return p;}
Packet ZonePacket(uint8_t zone,uint8_t mode,uint8_t red,uint8_t green,uint8_t blue,uint8_t speed,bool swap){
    Packet p{};p[1]=0x10;p[3]=zone;p[4]=mode;p[5]=swap?red:green;p[6]=swap?green:red;p[7]=blue;p[8]=speed;p[9]=255;
    // Individual zone only: never set all-zone 0xFF or persist/flash commands.
    return p;
}
bool PolychromeBusy(std::wstring& error){
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snap==INVALID_HANDLE_VALUE)return false;
    PROCESSENTRY32W e{};e.dwSize=sizeof(e);bool found=false;
    if(Process32FirstW(snap,&e))do{
        if(!_wcsicmp(e.szExeFile,L"AsrPolychromeRGB.exe")||!_wcsicmp(e.szExeFile,L"PolychromeLauncher.exe")){found=true;break;}
    }while(Process32NextW(snap,&e));
    CloseHandle(snap);if(found)error=L"Close ASRock Polychrome before connecting the motherboard LEDs.";return found;
}
void AppendTransfer(MotherboardBackend::HidDiagnostics& diagnostics,MotherboardBackend::HidTransferRecord record,const Packet& packet){
    // Never retain stale/untransferred RX bytes. TX records the exact supplied
    // buffer separately from the reported completion length.
    record.payloadBytes=record.apiInvoked?(record.write?65u:(record.transferredKnown?std::min(record.transferredBytes,65u):0u)):0u;
    record.bytes.fill(0);std::copy_n(packet.begin(),record.payloadBytes,record.bytes.begin());
    if(diagnostics.count<diagnostics.records.size())diagnostics.records[diagnostics.count++]=record;
    else if(diagnostics.dropped!=UINT32_MAX)++diagnostics.dropped;
}
bool Transfer(HANDLE handle,bool write,Packet& packet,std::wstring& error,MotherboardBackend::HidDiagnostics& diagnostics){
    MotherboardBackend::HidTransferRecord record;record.startedMs=GetTickCount64();record.write=write;
    HANDLE event=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!event){record.win32Error=record.resultError=GetLastError();record.completedMs=GetTickCount64();AppendTransfer(diagnostics,record,packet);error=L"Cannot allocate HID I/O event.";return false;}
    OVERLAPPED ov{};ov.hEvent=event;DWORD done=0;
    record.apiInvoked=true;
    BOOL ok=write?WriteFile(handle,packet.data(),65,&done,&ov):ReadFile(handle,packet.data(),65,&done,&ov);
    DWORD failure=ok?ERROR_SUCCESS:GetLastError();record.win32Error=failure;record.transferredKnown=ok!=FALSE;
    if(!ok&&failure==ERROR_IO_PENDING){
        const DWORD waitResult=WaitForSingleObject(event,250);
        if(waitResult==WAIT_OBJECT_0){ok=GetOverlappedResult(handle,&ov,&done,FALSE);failure=ok?0:GetLastError();record.win32Error=failure;record.transferredKnown=ok!=FALSE;}
        else{CancelIoEx(handle,&ov);BOOL completed=GetOverlappedResult(handle,&ov,&done,TRUE);record.win32Error=completed?0:GetLastError();record.transferredKnown=completed!=FALSE;record.timedOut=waitResult==WAIT_TIMEOUT;failure=ERROR_TIMEOUT;}
    }
    record.transferredBytes=done;record.resultError=failure;record.success=ok&&done==65;record.completedMs=GetTickCount64();AppendTransfer(diagnostics,record,packet);
    CloseHandle(event);
    if(!ok||done!=65){error=L"ASRock HID "+std::wstring(write?L"write":L"read")+L" failed (Windows "+std::to_wstring(failure)+L").";return false;}
    return true;
}
}

struct MotherboardBackend::Impl {
    HANDLE device=INVALID_HANDLE_VALUE;std::wstring path,serial,error;bool ready{},streaming{};
    uint8_t available{},swapMask{};std::array<uint8_t,8> counts{};
    Settings settings{};FrameSource source;
    ULONGLONG lastFrame{};Frame previous{};bool havePrevious{};
    HidDiagnostics diagnostics{};
#ifdef RGB_MOTHERBOARD_TESTING
    std::function<bool(const Packet&,Packet&)> fake;
#endif
    bool Exchange(Packet request,Packet& response,std::wstring& ioError){
#ifdef RGB_MOTHERBOARD_TESTING
        if(fake)return fake(request,response);
#endif
        response.fill(0);
        return Transfer(device,true,request,ioError,diagnostics)&&Transfer(device,false,response,ioError,diagnostics);
    }
    bool Query(uint8_t table,Packet& response){
#ifndef RGB_MOTHERBOARD_TESTING
        // Runtime writes do not wait for an undocumented ACK. Discard any old
        // input reports before the next explicit configuration request.
        HidD_FlushQueue(device);
#endif
        return Exchange(HeaderQuery(table),response,error);
    }
    bool Write(uint8_t zone,uint8_t mode,uint8_t red,uint8_t green,uint8_t blue,uint8_t speed){
        Packet packet=ZonePacket(zone,mode,red,green,blue,speed,(swapMask&(1u<<zone))!=0);
#ifdef RGB_MOTHERBOARD_TESTING
        Packet response{};if(fake)return fake(packet,response);
#endif
        return Transfer(device,true,packet,error,diagnostics);
    }
    bool LoadConfiguration(){
        Packet response{};
        if(!Query(2,response))return false;
        // Windows HID ReadFile retains leading Report ID. OEM disassembly at
        // RVA 33e37c reads counts at raw[5..12], not hidapi's stripped[4..11].
        for(int i=0;i<8;i++){counts[i]=response[5+i];if(counts[i]>100){error=L"Unexpected ASRock LED count; controller protocol may differ.";return false;}}
        if(!Query(3,response))return false;swapMask=response[5];
        if(!Query(1,response))return false;available=response[5];
        for(int i=0;i<8;i++)if(counts[i]==0||counts[i]==0x1e)available&=static_cast<uint8_t>(~(1u<<i));
        if(!available){error=L"The ASRock controller reports no active LED zones.";return false;}
        return true;
    }
};

MotherboardBackend::MotherboardBackend():p(std::make_unique<Impl>()){}
MotherboardBackend::~MotherboardBackend(){Shutdown();}
void MotherboardBackend::SetFrameSource(FrameSource source){p->source=std::move(source);}
bool MotherboardBackend::NeedsFrame(const Settings& s){return DeviceEnabled(s,4)&&OutputProfile(s,4).effect>1;}

bool MotherboardBackend::Initialize(std::wstring& error){return InitializeCore(nullptr,error);}
bool MotherboardBackend::InitializeExact(const std::wstring& path,std::wstring& error){if(path.empty()){error=L"An exact approved HID interface is required.";return false;}return InitializeCore(&path,error);}
bool MotherboardBackend::InitializeCore(const std::wstring* expectedPath,std::wstring& error){
    Shutdown();if(PolychromeBusy(error))return false;
    GUID hidGuid{};HidD_GetHidGuid(&hidGuid);
    HDEVINFO list=SetupDiGetClassDevsW(&hidGuid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
    if(list==INVALID_HANDLE_VALUE){error=L"Cannot enumerate HID controllers.";return false;}
    for(DWORD i=0;;i++){
        SP_DEVICE_INTERFACE_DATA iface{};iface.cbSize=sizeof(iface);
        if(!SetupDiEnumDeviceInterfaces(list,nullptr,&hidGuid,i,&iface))break;
        DWORD size=0;SetupDiGetDeviceInterfaceDetailW(list,&iface,nullptr,0,&size,nullptr);
        if(size<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||size>65536)continue;
        std::vector<uint8_t> storage(size);auto* detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());detail->cbSize=sizeof(*detail);
        if(!SetupDiGetDeviceInterfaceDetailW(list,&iface,detail,size,nullptr,nullptr))continue;
        if(expectedPath&&_wcsicmp(detail->DevicePath,expectedPath->c_str()))continue;
        HANDLE metadata=CreateFileW(detail->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if(metadata==INVALID_HANDLE_VALUE)continue;
        HIDD_ATTRIBUTES attr{};attr.Size=sizeof(attr);bool match=HidD_GetAttributes(metadata,&attr)&&attr.VendorID==0x26ce&&attr.ProductID==0x01a2;
        HIDP_CAPS caps{};PHIDP_PREPARSED_DATA data=nullptr;
        if(match&&HidD_GetPreparsedData(metadata,&data)){match=HidP_GetCaps(data,&caps)==HIDP_STATUS_SUCCESS&&caps.InputReportByteLength==65&&caps.OutputReportByteLength==65;HidD_FreePreparsedData(data);}else match=false;
        wchar_t serial[128]{};if(match)HidD_GetSerialNumberString(metadata,serial,sizeof(serial));CloseHandle(metadata);
        if(!match)continue;
        HANDLE device=CreateFileW(detail->DevicePath,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        if(device==INVALID_HANDLE_VALUE){p->error=L"ASRock controller is busy or access is denied. Close other RGB apps and use the service.";continue;}
        p->device=device;p->path=detail->DevicePath;p->serial=serial;
        if(!p->LoadConfiguration()){CloseHandle(p->device);p->device=INVALID_HANDLE_VALUE;continue;}
        p->ready=true;break;
    }
    SetupDiDestroyDeviceInfoList(list);
    if(!p->ready){error=p->error.empty()?L"No supported ASRock USB LED controller (26CE:01A2) was found.":p->error;return false;}
    error=L"ASRock USB LED controller connected; configuration read without changing LEDs.";return true;
}

bool MotherboardBackend::Validate(const Settings& s,std::wstring& error)const{
    if(!ValidSettings(s)){error=L"Invalid motherboard settings.";return false;}
    if(!p->ready&&!(s.targetMask&4))return true;
    if(!p->ready){error=L"Motherboard LED controller is not connected.";return false;}
    if(!(s.pcbZoneMask&p->available)){error=L"Selected motherboard zones are not available on this board.";return false;}
    const Profile& v=OutputProfile(s,4);
    if(DeviceEnabled(s,4)&&v.effect==12){error=L"Razer is excluded.";return false;}
    if(NeedsFrame(s)&&!p->source){error=L"RGB frame source is not connected to the motherboard.";return false;}
    return true;
}

bool MotherboardBackend::Apply(const Settings& s,std::wstring& message){
    if(!Validate(s,message))return false;
    if(!p->ready){p->streaming=false;message=L"No PCB controller connected; GPU and RAM settings applied.";return true;}
    p->settings=s;p->havePrevious=false;p->lastFrame=0;p->error.clear();
    const Profile& v=OutputProfile(s,4);
    p->streaming=NeedsFrame(s);
    if(p->streaming){message=L"PCB follows the same frame clock (one sampled color per zone).";return true;}
    int mode=DeviceEnabled(s,4)?Preset(v.effect):0;
    if(mode<0){message=L"No native motherboard preset for this effect.";return false;}
    uint8_t red=static_cast<uint8_t>(v.red*v.brightness/100),green=static_cast<uint8_t>(v.green*v.brightness/100),blue=static_cast<uint8_t>(v.blue*v.brightness/100);
    uint8_t speed=static_cast<uint8_t>(255-(std::clamp(v.speed,1,5)-1)*255/4);
    for(uint8_t zone=0;zone<8;zone++)if((p->available&s.pcbZoneMask)&(1u<<zone)){
        if(!p->Write(zone,static_cast<uint8_t>(mode),red,green,blue,speed)){message=p->error+L" Earlier zones may already have accepted the change.";return false;}
    }
    message=L"PCB static/off command applied.";return true;
}

bool MotherboardBackend::ReadZoneState(unsigned zone,std::wstring& message){
    if(!p->ready){message=L"ASRock controller is not bound; no zone-state query sent.";return false;}
    if(zone!=6||!(p->available&0x40)||p->counts[6]!=7){message=L"Only the validated available zone 6 with 7 LEDs supports this diagnostic; no query sent.";return false;}
#ifndef RGB_MOTHERBOARD_TESTING
    // Same old-input discard as configuration queries, checked here so stale
    // data cannot be presented as a successful diagnostic after flush failure.
    if(!HidD_FlushQueue(p->device)){message=L"ASRock zone-state input flush failed (Windows "+std::to_wstring(GetLastError())+L"). No query sent.";return false;}
#endif
    Packet response{};std::wstring ioError;
    if(!p->Exchange(ZoneStateQuery(),response,ioError)){message=ioError.empty()?L"ASRock zone-state query transfer failed; no retry.":ioError;return false;}
    if(response[0]!=0){message=L"Unexpected ASRock zone-state report ID; raw evidence retained, no state interpretation.";return false;}
    // Transfer enforces 65-byte completion. OEM GetZone has no documented echo
    // validation; do not invent one or treat stored settings as optical state.
    // This diagnostic does not change p->error, streaming, applied settings or
    // readiness: a read failure must not reclassify an accepted Lighting write.
    message=L"ASRock zone 6 settings queried; raw HID evidence is logical controller state, not optical confirmation or restoration.";
    return true;
}

void MotherboardBackend::Tick(){
    if(!p->ready||!p->streaming||!p->source)return;
    ULONGLONG now=GetTickCount64();if(p->lastFrame&&now-p->lastFrame<33)return;p->lastFrame=now;
    Frame frame{};if(!p->source(frame))return;
    if(p->havePrevious&&frame==p->previous)return;
    for(uint8_t zone=0;zone<8;zone++)if((p->available&p->settings.pcbZoneMask)&(1u<<zone)){
        size_t index=0; // Global color phase matches the first visible GPU/RAM sample.
        if(p->havePrevious&&frame[index]==p->previous[index]&&frame[index+1]==p->previous[index+1]&&frame[index+2]==p->previous[index+2])continue;
        if(!p->Write(zone,1,frame[index],frame[index+1],frame[index+2],0)){
            p->streaming=false;p->error+=L" Streaming stopped; rescan before retrying.";return;
        }
    }
    p->previous=frame;p->havePrevious=true;
}

void MotherboardBackend::Describe(Response& response){
    if(!p->ready)return;response.hardwareReady=1;
    for(int zone=0;zone<8&&response.deviceCount<32;zone++)if(p->available&(1u<<zone)){
        Device& d=response.devices[response.deviceCount++];d={};d.kind=4;d.index=zone;d.channels=1;d.leds=p->counts[zone];
        std::wstring name=L"ASRock "+std::wstring(ZoneNames[zone]);WideCharToMultiByte(CP_UTF8,0,name.c_str(),-1,d.name,sizeof(d.name),nullptr,nullptr);
        sprintf_s(d.id,"ASROCK:26CE:01A2:ZONE:%d",zone);
    }
}
DWORD MotherboardBackend::PollIntervalMs()const{return p->ready&&p->streaming?33:INFINITE;}
bool MotherboardBackend::Ready()const{return p->ready;}
std::wstring MotherboardBackend::LastError()const{return p->error;}
MotherboardBackend::HidDiagnostics MotherboardBackend::Diagnostics()const{return p->diagnostics;}
void MotherboardBackend::Shutdown(){
    if(!p)return;auto source=std::move(p->source);
    if(p->device!=INVALID_HANDLE_VALUE){CancelIoEx(p->device,nullptr);CloseHandle(p->device);}
    p=std::make_unique<Impl>();p->source=std::move(source);
}
}
