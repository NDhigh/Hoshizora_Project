// Status/readback plus requests which must be rejected before any hardware write.
#include "../src/protocol.h"
#include <cstdio>
#include <cstring>
using namespace rgb;
int wmain(int argc,wchar_t**argv){
    bool verify=argc==2&&!wcscmp(argv[1],L"--verify");Request q{};Response r{};
    if(!Exchange(q,r,15000)||!r.ok)return 1;const auto before=r;int failures=0;
    wprintf(L"mode=%u streaming=%u connected=%u GPU-slot=%d RAM-slot=%d\n",r.settings.moon.mode,r.moon.streaming,r.moon.connected,r.settings.moonRoute.gpuPort,r.settings.moonRoute.ramPort);
    for(int p=0;p<10;p++)wprintf(L"P%d count=%u order=%u flow=%u\n",p+1,r.moon.leds[p],r.moon.order[p]+1,r.moon.direction[p]);
    if(!verify)return 0;
    const MoonRoute inactive{};
    if(!ValidSettings(r.settings)||r.settings.moon.mode>3||memcmp(&r.settings.moonRoute,&inactive,sizeof(inactive)))failures++;
    q.command=Command::MoonRoute;q.control.port=1;q.control.field=3;
    if(!Exchange(q,r,15000)||r.ok||memcmp(&r.settings,&before.settings,sizeof(Settings)))failures++;
    q={};q.command=Command::MoonApply;q.settings=before.settings;q.settings.moon.mode=4;q.settings.moon.perPort=2;q.settings.moon.preset.effect=2;
    if(!Exchange(q,r,15000)||r.ok||memcmp(&r.settings,&before.settings,sizeof(Settings)))failures++;
    if(memcmp(r.moon.leds,before.moon.leds,sizeof(r.moon.leds))||memcmp(r.moon.order,before.moon.order,sizeof(r.moon.order))||memcmp(r.moon.direction,before.moon.direction,sizeof(r.moon.direction)))failures++;
    wprintf(L"Retired modes rejected; profile/topology unchanged: %d failures\n",failures);return failures?1:0;
}
