// Explicit --exercise only. Restores all Luma settings and original hub topology.
// Never invokes reset, auto-detect, pairing, boot mode or flash-save commands.
#include "../src/protocol.h"
#include <cstdio>
#include <cstring>
using namespace rgb;
int wmain(int argc,wchar_t**argv){
 bool exercise=argc>1&&!wcscmp(argv[1],L"--exercise");Request q{};Response r{};int failures=0;
 auto check=[&](bool v,const wchar_t*t){wprintf(L"%s %s\n",v?L"PASS":L"FAIL",t);if(!v)failures++;return v;};
 auto send=[&](Command cmd,const Settings&s,MoonControl c=MoonControl{}){q={};q.command=cmd;q.settings=s;q.control=c;bool v=Exchange(q,r,25000)&&r.ok;wprintf(L"command=%u action=%u ok=%d | %s\n",unsigned(cmd),c.action,v,r.message);return v;};
 Settings empty;if(!send(Command::Status,empty))return 1;const Settings before=r.settings;
 if(!send(Command::MoonControl,before,{0,0,0,0}))return 1;const auto topology=r.moon;
 check(!memcmp(&before,&r.settings,sizeof(before)),L"Hardware read preserves all saved settings");
 for(int i=0;i<10;i++)wprintf(L"Fan %d: LEDs=%u order=%u flow=%u type=%u multiplier=%u\n",i+1,r.moon.leds[i],r.moon.order[i]+1,r.moon.direction[i],r.moon.type[i],r.moon.multiplier[i]);
 if(!send(Command::MoonImport,before))return 1;auto native=r.settings;
 check(native.moonExtra.asyncEnabled&&!native.moonExtra.fan.managed,L"Complete PC import remains a draft, including all Async regions");
 if(!exercise)return failures?1:0;
 bool proceeding=true;native.moon.mode=1;native.moon.enabled=1;native.moon.portMask=1023;native.moon.perPort=0;native.moon.preset=native.moonExtra.sync;
 proceeding=check(send(Command::MoonApply,native),L"Sync Effect native submission");
 if(proceeding){native.moon.perPort=1;native.moonExtra.asyncEnabled=1;
  for(auto&p:native.moonExtra.ports){p.category=4;p.regions[5].effect=0;p.regions[5].brightness=64;for(auto&v:p.regions[5].colors)v=255;}
  proceeding=check(send(Command::MoonApply,native),L"Async uses 253 envelope and per-fan whole-region presets");Sleep(800);}
 if(proceeding){native.moon.perPort=2;native.moon.preset=native.moonExtra.merge;
  proceeding=check(send(Command::MoonApply,native),L"Merge Effect uses its own wire index and hub order");Sleep(800);}
 if(proceeding){proceeding=check(send(Command::MoonControl,native,{1,1,0,0}),L"Physical fan2 identification command");
  check(!send(Command::MoonSaveMemory,native),L"Flash save rejected while identification is active; no save packet emitted");
  if(topology.bootMode==255){
   auto writes=[&](){std::wstring text=r.message;auto pos=text.find(L"writes=");return pos==std::wstring::npos?0ull:std::wcstoull(text.c_str()+pos+7,nullptr,10);};
   send(Command::Diagnostics,native);auto initial=writes();check(send(Command::MoonControl,native,{4,0,0,255}),L"Reassert existing Memory mode during identification");send(Command::Diagnostics,native);
   check(writes()>=initial+5,L"Memory toggle sends native restore ownership+preset before boot command and two queries");
  }
  Sleep(4500);check(send(Command::Status,native)&&!memcmp(&r.settings,&native,offsetof(Settings,moonExtra)),L"Identification restores lighting without saving a different profile");}
 // Readback verifies the actual firmware's order swap behavior, then restore it.
 if(proceeding){bool changed=send(Command::MoonControl,native,{2,0,3,topology.order[1]});check(changed,L"Change physical fan1 order and read back");
  if(changed){check(r.moon.order[0]==topology.order[1],L"Requested order reaches firmware");wprintf(L"Firmware assigned fan2 rank=%u (original fan1 rank=%u)\n",r.moon.order[1],topology.order[0]);Sleep(500);}
  check(send(Command::MoonControl,native,{2,0,3,topology.order[0]}),L"Restore fan1 order");
  if(r.moon.order[1]!=topology.order[1])check(send(Command::MoonControl,native,{2,1,3,topology.order[1]}),L"Restore fan2 order");
  check(send(Command::MoonControl,native,{2,0,2,1-topology.direction[0]}),L"Reverse fan1 RGB Flow and read back");
  check(send(Command::MoonControl,native,{2,0,2,topology.direction[0]}),L"Restore fan1 RGB Flow");
  check(send(Command::MoonControl,native,{2,0,0,topology.leds[0]}),L"LED count write/readback at the existing value");}
 if(proceeding){auto fan=before;fan.moonExtra.fan.managed=1;fan.moonExtra.fan.mode=0;
  check(send(Command::MoonFan,fan)&&r.moon.fanApplied&&r.moon.fanMode==0,L"Sync MB applies fan ownership independently");
  fan.moonExtra.fan.mode=1;fan.moonExtra.fan.duty=100;
  check(send(Command::MoonFan,fan)&&r.moon.fanDuty==100,L"Manual fan duty submission at100 percent");
  fan.moonExtra.fan.mode=2;for(auto&percent:fan.moonExtra.fan.percent)percent=100;
  bool gpu=send(Command::MoonFan,fan);check(gpu&&r.moon.gpuTemperature>=0,L"GPU fan curve reads a real temperature sensor");
  if(gpu){Sleep(1300);check(send(Command::Status,fan)&&r.moon.fanMode==2&&r.moon.fanDuty==100&&r.moon.gpuTemperature>=0,L"Automatic fan tick remains active independently of LED effect");}
  check(send(Command::MoonFan,before),L"Restore previous saved fan ownership");}
 check(send(Command::MoonApply,before),L"Restore the exact original hub profile");
 check(send(Command::Apply,before),L"Restore original RGB profiles");
 check(send(Command::MoonControl,before,{0,0,0,0}),L"Final hardware readback");
 check(!memcmp(&before,&r.settings,sizeof(before)),L"All Settings bytes restored");
 check(!memcmp(topology.leds,r.moon.leds,sizeof(topology.leds))&&!memcmp(topology.order,r.moon.order,sizeof(topology.order))&&!memcmp(topology.direction,r.moon.direction,sizeof(topology.direction)),L"LED counts, Order and RGB Flow restored");
 check(r.moon.streaming==(before.moon.mode==2),L"Original live streaming restored");
 if(proceeding){check(send(Command::IdentifyRgb,before,{0,0,0,0}),L"Identify GPU temporarily without persistence");Sleep(4400);check(send(Command::Status,before)&&!memcmp(&before,&r.settings,sizeof(before)),L"GPU identification restores unchanged saved profiles");}
 wprintf(L"%d failures. Runtime USB/readback validation; physical appearance and cold-boot persistence require observation.\n",failures);return failures?1:0;
}
