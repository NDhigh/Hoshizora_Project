// Opt-in integration test. --exercise sends runtime lighting, never boot save,
// and restores the RGB prefix. Final hub mode is Luma sync with that RGB profile.
#include "../src/protocol.h"
#include <cstdio>
#include <cstring>
#include <cstddef>
using namespace rgb;
int wmain(int argc,wchar_t**argv){
    const bool exercise=argc>1&&!wcscmp(argv[1],L"--exercise");
    int failures=0;Response r{};Request q{};
    auto check=[&](bool value,const wchar_t* label){wprintf(L"%s %s\n",value?L"PASS":L"FAIL",label);if(!value)++failures;};
    auto send=[&](Command cmd,const Settings* settings=nullptr){q={};q.command=cmd;if(settings)q.settings=*settings;bool ok=Exchange(q,r,25000)&&r.ok;wprintf(L"command=%u ok=%u hub=%u streaming=%u | %s\n",static_cast<unsigned>(cmd),r.ok,r.moon.connected,r.moon.streaming,r.message);return ok;};
    if(!send(Command::Status))return 1;const Settings before=r.settings;
    if(!send(Command::MoonConnect))return 1;
    check(r.moon.connected&&r.moon.streamSupported,L"verified hub streaming layout");
    unsigned total=0;for(auto n:r.moon.leds)total+=n;
    wprintf(L"Hub=%hs fw=%hs ports=%u LEDs=%u boot=%u\n",r.moon.product,r.moon.firmware,r.moon.portCount,total,r.moon.bootMode);
    check(!memcmp(&before,&r.settings,sizeof(before)),L"Connect preserves saved settings");
    if(!send(Command::MoonImport))return 1;Settings imported=r.settings;
    check(r.moon.imported&&imported.moon.mode==1,L"PC preset imported as a native draft");
    check(!memcmp(&before,&imported,offsetof(Settings,moon)),L"Import preserves RGB settings");
    check(send(Command::Status)&&!memcmp(&before,&r.settings,sizeof(before)),L"Import does not apply or persist");
    if(!exercise)return failures?1:0;
    if(!before.synchronized||before.space){wprintf(L"Enable Global Link before exercise; no runtime writes attempted.\n");return 2;}
    bool proceed=send(Command::MoonApply,&imported);check(proceed,L"native saved preset submission");
    if(proceed){Sleep(650);Settings local=imported;local.moon.perPort=1;local.moon.portMask=1;local.moon.ports[0].effect=0;local.moon.ports[0].brightness=64;for(auto&c:local.moon.ports[0].colors)c=255;proceed=send(Command::MoonApply,&local);check(proceed,L"individual port static submission");}
    Settings stream=before;stream.moon=imported.moon;stream.moon.mode=2;stream.moon.enabled=1;stream.moon.portMask=1023;
    if(proceed){proceed=send(Command::MoonApply,&stream);check(proceed&&r.moon.streaming,L"hub linked to Luma frames");}
    if(proceed){
        Settings chase=before;chase.global.effect=16;chase.global.brightness=35;chase.global.speed=3;
        check(send(Command::Apply,&chase)&&r.moon.streaming&&r.settings.moon.mode==2,L"RGB Apply keeps hub linked");Sleep(1200);
        send(Command::Diagnostics);
        Settings white=chase;white.global.effect=14;white.global.red=white.global.green=white.global.blue=255;white.global.musicRainbow=0;white.global.sensitivity=50;
        check(send(Command::Apply,&white)&&r.moon.streaming,L"single-white Music uses linked producer");Sleep(800);
        Settings invalid=white;invalid.space=1;check(!send(Command::Apply,&invalid),L"Space rejected while hub linked");
        check(send(Command::Status)&&!r.settings.space&&r.moon.streaming,L"rejected mode leaves stream active");
    }
    check(send(Command::Apply,&before)&&!memcmp(&before,&r.settings,offsetof(Settings,moon)),L"original RGB profiles restored exactly");
    if(proceed){check(send(Command::MoonDisconnect)&&!r.moon.connected,L"disconnect releases hub");check(send(Command::MoonConnect)&&!r.moon.streaming,L"reconnect remains read-only");check(send(Command::MoonApply,&stream)&&r.moon.streaming,L"explicit Apply resumes streaming");}
    send(Command::Diagnostics);
    wprintf(L"Result=%s; runtime submissions only, no optical or power-cycle assertion. Boot save was never called.\n",failures?L"FAIL":L"PASS");return failures?1:0;
}
