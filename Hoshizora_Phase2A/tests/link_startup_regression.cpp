// Opt-in hardware/service regression. Restores the user's profile and startup preference.
#include "../src/protocol.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace rgb;
struct ServiceSnapshot {DWORD pid=0,start=0;bool delayed=false;};
bool ServiceState(ServiceSnapshot& out){
    SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
    SC_HANDLE svc=scm?OpenServiceW(scm,ServiceName,SERVICE_QUERY_STATUS|SERVICE_QUERY_CONFIG):nullptr;
    if(!svc){if(scm)CloseServiceHandle(scm);return false;}
    SERVICE_STATUS_PROCESS status{};DWORD needed=0;
    bool ok=QueryServiceStatusEx(svc,SC_STATUS_PROCESS_INFO,reinterpret_cast<BYTE*>(&status),sizeof(status),&needed)&&status.dwCurrentState==SERVICE_RUNNING;
    QueryServiceConfigW(svc,nullptr,0,&needed);std::vector<BYTE> buffer(needed);
    auto* config=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buffer.data());
    ok=ok&&QueryServiceConfigW(svc,config,needed,&needed);
    SERVICE_DELAYED_AUTO_START_INFO delayed{};
    ok=ok&&QueryServiceConfig2W(svc,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,reinterpret_cast<BYTE*>(&delayed),sizeof(delayed),&needed);
    if(ok){out.pid=status.dwProcessId;out.start=config->dwStartType;out.delayed=delayed.fDelayedAutostart!=FALSE;}
    CloseServiceHandle(svc);CloseServiceHandle(scm);return ok;
}
int wmain(int argc,wchar_t** argv){
    FILE* f=argc>1?_wfopen(argv[1],L"w, ccs=UTF-8"):stdout;if(!f)return 2;
    Request q{};Response r{};ServiceSnapshot originalService;
    if(!Exchange(q,r,10000)||!r.ok||!r.hardwareReady||!ServiceState(originalService))return 3;
    const Settings original=r.settings;int failures=0;
    auto check=[&](bool ok,const wchar_t* name){fwprintf(f,L"%s: %s\n",name,ok?L"PASS":L"FAIL");fflush(f);if(!ok)++failures;return ok;};
    auto stable=[&](){ServiceSnapshot now;return ServiceState(now)&&now.pid==originalService.pid;};
    bool statusOk=true;
    for(int i=0;i<12;i++)statusOk=Exchange(q,r,10000)&&r.ok&&!std::memcmp(&r.settings,&original,sizeof(original))&&stable()&&statusOk;
    check(statusOk,L"12 Refresh requests preserve settings and service PID");
    for(bool enabled:{false,true}){
        q.command=Command::Startup;q.settings.enabled=enabled;ServiceSnapshot now;
        bool ok=Exchange(q,r,10000)&&r.ok&&!std::memcmp(&r.settings,&original,sizeof(original))&&ServiceState(now)&&now.pid==originalService.pid&&now.start==(enabled?SERVICE_AUTO_START:SERVICE_DEMAND_START)&&now.delayed==enabled;
        check(ok,enabled?L"Enable Windows startup without restart":L"Disable Windows startup without stopping service");
    }
    q.command=Command::Rescan;check(Exchange(q,r,30000)&&r.ok&&stable()&&!std::memcmp(&r.settings,&original,sizeof(original)),L"Rescan uses same service and restores saved settings");
    Settings s=original;s.enabled=1;s.space=0;s.synchronized=1;s.targetMask=7;s.pcbZoneMask=64;
    s.gpu.enabled=s.ram.enabled=s.pcb.enabled=1;s.global={1,255,255,255,25,3,50,0};
    auto apply=[&](const wchar_t* name){q.command=Command::Apply;q.settings=s;auto time=GetTickCount64();bool ok=Exchange(q,r,30000)&&r.ok;fwprintf(f,L"Apply time=%llu ms | %s\n",GetTickCount64()-time,r.message);return check(ok,name);};
    auto energies=[&](unsigned& gpu,unsigned& ram,unsigned& pcb){Request d{};d.command=Command::Diagnostics;Response out{};bool ok=Exchange(d,out,5000)&&out.ok;fwprintf(f,L"%s\n",out.message);return ok&&swscanf(out.message,L"frameEnergy GPU=%u RAM=%u PCB=%u",&gpu,&ram,&pcb)==3;};
    unsigned gpu=0,ram=0,pcb=0;
    if(apply(L"Linked white baseline")){
        check(energies(gpu,ram,pcb)&&gpu>0&&gpu==ram&&gpu==pcb,L"All linked strips receive equal white intensity");
        s.pcb.enabled=0;
        if(apply(L"Disable PCB only while Link stays enabled"))check(energies(gpu,ram,pcb)&&gpu>0&&gpu==ram&&pcb==0&&r.settings.synchronized==1,L"GPU RAM stay linked; PCB frame is black");
        s.targetMask=3;s.pcb.enabled=1;s.pcb={1,0,0,40,100,3,50,0};
        if(apply(L"PCB independent blue outside linked GPU RAM"))check(energies(gpu,ram,pcb)&&gpu==19200&&ram==19200&&pcb==4000,L"Independent PCB is controlled outside sync group");
        s.gpu.enabled=0;
        if(apply(L"Disable GPU without changing RAM or PCB"))check(energies(gpu,ram,pcb)&&gpu==0&&ram==19200&&pcb==4000,L"Per-device output gate is independent");
        s.gpu.enabled=1;s.pcb.enabled=0;
        for(int effect:{10,11,14,15})for(int rainbow:{0,1}){
            s.global.effect=effect;s.global.musicRainbow=rainbow;
            std::wstring name=L"Music "+std::to_wstring(effect)+(rainbow?L" rainbow":L" single white");
            if(apply(name.c_str())){Sleep(120);energies(gpu,ram,pcb);check(pcb==0,L"PCB stays off during Music");}
        }
    }
    s=original;bool restored=apply(L"Restore exact user profile");
    q={};restored=Exchange(q,r,10000)&&!std::memcmp(&r.settings,&original,sizeof(original))&&restored;
    q.command=Command::Startup;q.settings.enabled=originalService.start==SERVICE_AUTO_START;
    restored=Exchange(q,r,10000)&&r.ok&&stable()&&restored;
    check(restored,L"User profile restored byte-for-byte; startup restored; original service PID retained");
    fwprintf(f,L"Failures=%d\nSoftware frame/HID submission evidence; not an optical measurement.\n",failures);
    if(argc>1)fclose(f);return failures?1:0;
}
