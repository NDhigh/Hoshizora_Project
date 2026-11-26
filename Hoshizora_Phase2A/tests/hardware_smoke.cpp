// Opt-in real device smoke test. Run only after the original RGB owners exit.
#include "../src/protocol.h"
#include <cstdio>
int wmain(int argc,wchar_t**argv){
    using namespace rgb;FILE*f=argc>1?_wfopen(argv[1],L"w, ccs=UTF-8"):stdout;if(!f)return 1;
    auto report=[&](const wchar_t*label,const Response&r){fwprintf(f,L"%s: ok=%u ready=%u count=%u | %s\n",label,r.ok,r.hardwareReady,r.deviceCount,r.message);fflush(f);};
    Request q{};Response r{};q.command=Command::Rescan;
    if(!Exchange(q,r,30000)){fwprintf(f,L"No native service response.\n");return 1;}report(L"Detect",r);
    if(!r.ok||!r.deviceCount)return 1;
    int gpu=0,ram=0,pcb=0;for(uint32_t i=0;i<r.deviceCount;i++){auto&d=r.devices[i];gpu+=d.kind==1;ram+=d.kind==2;pcb+=d.kind==4&&d.index==6;fwprintf(f,L"%hs | kind=%d index=%d leds=%d\n",d.name,d.kind,d.index,d.leds);}
    if(gpu<1||ram<2||pcb<1){fwprintf(f,L"Expected RTX +2 DIMMs + onboard PCB unavailable; refusing test writes.\n");return 1;}
    q.settings=r.settings;q.command=Command::Apply;q.settings.targetMask=7;q.settings.pcbZoneMask=1u<<6;q.settings.synchronized=1;q.settings.space=0;q.settings.enabled=1;
    q.settings.global.effect=1;q.settings.global.red=236;q.settings.global.green=72;q.settings.global.blue=153;q.settings.global.brightness=35;q.settings.global.speed=3;
    bool ok=Exchange(q,r,30000)&&r.ok;report(L"Global static",r);
    if(ok){q.settings.synchronized=0;q.settings.gpu=q.settings.ram=q.settings.pcb=q.settings.global;q.settings.gpu.blue=255;q.settings.ram.green=170;ok=Exchange(q,r,30000)&&r.ok;report(L"Independent static profiles",r);}
    if(ok){q.settings.synchronized=1;q.settings.global.effect=4;ok=Exchange(q,r,30000)&&r.ok;report(L"Global rainbow incl PCB stream",r);Sleep(1400);}
    if(ok){q.settings.space=1;ok=Exchange(q,r,30000)&&r.ok;report(L"Space rainbow incl PCB stream",r);Sleep(1000);}
    // Leave a quiet static profile, including on a partial failure.
    q.settings.space=0;q.settings.synchronized=1;q.settings.global.effect=1;Response final{};
    bool restored=Exchange(q,final,30000)&&final.ok;report(L"Final static profile",final);
    fwprintf(f,L"PASS here means command submission/vendor return/HID exchange, not optical validation.\nResult=%s\n",ok&&restored?L"PASS":L"FAIL");if(argc>1)fclose(f);return ok&&restored?0:1;
}
