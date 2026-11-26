// Read-only integration evidence: use around an explicit SCM restart to verify
// that the service reports the same validated settings it had before stopping.
#include "../src/protocol.h"
#include <cstdio>
int wmain(int argc,wchar_t** argv) {
    rgb::Request q{};rgb::Response r{};
    if(!rgb::Exchange(q,r,10000)||!r.ok||!r.hardwareReady||!rgb::ValidSettings(r.settings))return 1;
    FILE* f=argc>1?_wfopen(argv[1],L"wb"):stdout;if(!f)return 2;
    fprintf(f,"devices=%u\nenabled=%u\nlinked=%u\ntargets=%u\nspace=%u\npcbZones=%u\n",r.deviceCount,r.settings.enabled,r.settings.synchronized,r.settings.targetMask,r.settings.space,r.settings.pcbZoneMask);
    auto profile=[&](const char* name,const rgb::Profile& p){fprintf(f,"%s: effect=%d rgb=%d,%d,%d brightness=%d speed=%d sensitivity=%d direction=%d enabled=%d rainbow=%d\n",name,p.effect,p.red,p.green,p.blue,p.brightness,p.speed,p.sensitivity,p.direction,p.enabled,p.musicRainbow);};
    profile("Global",r.settings.global);profile("GPU",r.settings.gpu);profile("RAM",r.settings.ram);profile("PCB",r.settings.pcb);
    fprintf(f,"settingsBytes=");for(size_t i=0;i<sizeof(r.settings);i++)fprintf(f,"%02x",reinterpret_cast<const unsigned char*>(&r.settings)[i]);fprintf(f,"\n");
    if(argc>1)fclose(f);return 0;
}
