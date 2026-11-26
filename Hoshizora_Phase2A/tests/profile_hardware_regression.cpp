// Explicitly invoked real-device regression. Restore the user's saved profile.
#include "../src/protocol.h"
#include <cstdio>
#include <string>
int wmain(int argc,wchar_t**argv){
    using namespace rgb;FILE*f=argc>1?_wfopen(argv[1],L"w, ccs=UTF-8"):stdout;if(!f)return 2;
    Request q{};Response r{};if(!Exchange(q,r,10000)||!r.ok||!r.hardwareReady)return 3;
    const Settings original=r.settings;Settings s=original;int failures=0;
    auto apply=[&](const wchar_t*name){q.command=Command::Apply;q.settings=s;ULONGLONG start=GetTickCount64();bool ok=Exchange(q,r,30000)&&r.ok;fwprintf(f,L"%s: %s, %llu ms | %s\n",name,ok?L"PASS":L"FAIL",GetTickCount64()-start,r.message);fflush(f);if(!ok)++failures;return ok;};
    auto diagnostics=[&](const wchar_t*name){Request d{};d.command=Command::Diagnostics;Response out{};bool ok=Exchange(d,out,5000)&&out.ok;fwprintf(f,L"%s: %s\n",name,ok?out.message:L"FAILED");fflush(f);if(!ok)++failures;};
    s.enabled=1;s.space=0;s.synchronized=0;s.targetMask=7;s.pcbZoneMask=64;
    s.gpu={1,120,0,0,50,3,50,0};s.ram={1,0,100,0,100,3,50,0};s.pcb={1,0,0,80,100,3,50,0};
    if(apply(L"Independent red GPU / green RAM / blue PCB")){Sleep(200);diagnostics(L"Static generated frames");Sleep(1500);
        s.pcb.red=20;apply(L"PCB-only color edit after static parking");diagnostics(L"PCB edit preserves GPU/RAM");
        s.ram.effect=11;apply(L"Independent RAM Music B, GPU stays static");for(int i=0;i<8;i++){Sleep(250);diagnostics(L"RAM Music sample");}
        s.gpu.effect=14;apply(L"Independent GPU Music C + RAM Music B");Sleep(500);diagnostics(L"Two independent Music profiles");
        s.pcb.effect=2;apply(L"PCB Breath uses same host clock");Sleep(500);diagnostics(L"PCB animation");
        s.synchronized=1;s.global={11,240,240,240,50,3,50,0};apply(L"Linked Music B");Sleep(500);diagnostics(L"Linked equal frame intensity");
    }
    s=original;apply(L"Restore user's exact profile");
    q={};bool restored=Exchange(q,r,10000)&&memcmp(&r.settings,&original,sizeof(original))==0;
    fwprintf(f,L"Profile byte-for-byte restored=%d\nFailures=%d\nCommand/frame evidence; physical colors still require visual confirmation.\n",restored,failures);if(argc>1)fclose(f);return failures||!restored?1:0;
}
