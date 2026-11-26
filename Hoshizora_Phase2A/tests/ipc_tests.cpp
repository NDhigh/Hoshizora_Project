#include "../src/protocol.h"
#include <cstdio>
#include <cstring>
using namespace rgb;
int failures=0;
#define CHECK(x) do{if(!(x)){printf("FAIL line %d: %s [win=%lu]\n",__LINE__,#x,GetLastError());++failures;}}while(0)
bool Send(Request&q,Response&r){return Exchange(q,r,5000,MockPipeName);}
int wmain(){
    Request q{};Response r{};
    CHECK(Send(q,r));CHECK(r.ok==1);CHECK(r.hardwareReady==0);CHECK(r.deviceCount==0);
    Settings original=r.settings;
    q.command=Command::Apply;q.settings.global.red=17;q.settings.gpu.effect=6;q.settings.ram.blue=199;q.settings.pcb.enabled=0;q.settings.global.musicRainbow=0;
    CHECK(Send(q,r));CHECK(r.ok==1);CHECK(r.hardwareReady==0);CHECK(r.settings.global.red==17);
    Settings accepted=r.settings;
    q.settings.moon.mode=2;q.settings.moon.preset.effect=14;
    CHECK(Send(q,r)&&r.ok);CHECK(r.settings.moon.mode==accepted.moon.mode);
    CHECK(memcmp(&r.settings.moon,&accepted.moon,sizeof(MoonSettings))==0);
    q.settings.moonExtra.fan.managed=1;q.settings.moonExtra.fan.mode=1;q.settings.moonExtra.fan.duty=0;
    q.settings.moonExtra.ports[5].regions[3].effect=14;
    q.settings.moonRoute.gpuPort=q.settings.moonRoute.ramPort=1;
    CHECK(Send(q,r)&&r.ok);CHECK(memcmp(&r.settings.moonExtra,&accepted.moonExtra,sizeof(MoonExtended))==0);
    CHECK(memcmp(&r.settings.moonRoute,&accepted.moonRoute,sizeof(MoonRoute))==0);
    Request binding{};binding.command=Command::MoonRoute;binding.control={0,1,3,0};
    CHECK(Send(binding,r)&&!r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    binding.control.field=4;CHECK(Send(binding,r)&&!r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    Request control{};control.command=Command::MoonControl;control.control={8,0,0,0};CHECK(Send(control,r)&&!r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    control.command=Command::MoonFan;control.settings.moonExtra.fan.managed=1;CHECK(Send(control,r)&&!r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    Request hub{};hub.command=Command::MoonApply;hub.settings.moon.mode=1;
    CHECK(Send(hub,r)&&!r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    hub.command=Command::MoonConnect;CHECK(Send(hub,r)&&!r.ok&&!r.moon.connected);
    CHECK(r.settings.pcb.enabled==0&&r.settings.global.musicRainbow==0);
    Request startup{};startup.command=Command::Startup;startup.settings.enabled=0;
    CHECK(Send(startup,r)&&r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    startup.settings.enabled=1;CHECK(Send(startup,r)&&r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    startup.settings.enabled=2;CHECK(Send(startup,r)&&!r.ok);CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    q.settings.global.speed=500;CHECK(Send(q,r));CHECK(r.ok==0);
    q={};CHECK(Send(q,r));CHECK(memcmp(&r.settings,&accepted,sizeof(accepted))==0);
    q.magic=0;CHECK(Send(q,r));CHECK(r.ok==0);q={};q.version=999;CHECK(Send(q,r));CHECK(r.ok==0);
    q={};q.command=static_cast<Command>(999);CHECK(Send(q,r));CHECK(r.ok==0);
    q={};
    for(int i=0;i<40;i++){CHECK(Send(q,r));CHECK(r.ok==1);}
    // Malformed short requests are rejected and don't poison subsequent clients.
    Sleep(25);WaitNamedPipeW(MockPipeName,5000);HANDLE h=CreateFileW(MockPipeName,FILE_READ_DATA|FILE_WRITE_DATA|SYNCHRONIZE,0,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(h!=INVALID_HANDLE_VALUE);if(h!=INVALID_HANDLE_VALUE){DWORD n;uint32_t shortMessage=Magic;WriteFile(h,&shortMessage,4,&n,nullptr);CloseHandle(h);}
    Sleep(50);CHECK(Send(q,r));CHECK(r.ok==1);
    // A silent client is disconnected after the server deadline.
    WaitNamedPipeW(MockPipeName,5000);h=CreateFileW(MockPipeName,FILE_READ_DATA|FILE_WRITE_DATA|SYNCHRONIZE,0,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(h!=INVALID_HANDLE_VALUE);Sleep(3300);if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
    CHECK(Send(q,r));CHECK(r.ok==1);
    q.command=Command::Apply;q.settings=original;CHECK(Send(q,r));CHECK(r.ok==1);
    q.command=Command::Stop;CHECK(Send(q,r));CHECK(r.ok==1);
    printf("IPC integration: %s (%d failures)\n",failures?"FAIL":"PASS",failures);return failures?1:0;
}
