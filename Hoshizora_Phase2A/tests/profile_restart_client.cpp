#include "../src/protocol.h"
#include <cstdio>
#include <cstring>
int wmain(int argc,wchar_t**argv){
 if(argc!=2)return 2;rgb::Request q{};rgb::Response r{};bool ok=rgb::Exchange(q,r,5000,rgb::MockPipeName)&&r.ok;
 if(!wcscmp(argv[1],L"save")){
  q.command=rgb::Command::Apply;q.settings=r.settings;q.settings.synchronized=0;q.settings.gpu.effect=6;q.settings.ram.effect=14;q.settings.ram.musicRainbow=0;q.settings.ram.red=255;q.settings.ram.blue=244;q.settings.pcb.enabled=0;
  ok=ok&&rgb::Exchange(q,r,5000,rgb::MockPipeName)&&r.ok;
 }else if(!wcscmp(argv[1],L"verify")){
  ok=ok&&r.settings.synchronized==0&&r.settings.gpu.effect==6&&r.settings.ram.effect==14&&r.settings.ram.musicRainbow==0&&r.settings.ram.blue==244&&r.settings.pcb.enabled==0;
  const auto saved=r.settings;q.command=rgb::Command::Startup;q.settings.enabled=1;ok=ok&&rgb::Exchange(q,r,5000,rgb::MockPipeName)&&r.ok&&!memcmp(&saved,&r.settings,sizeof(saved));
 }else return 2;
 q={};q.command=rgb::Command::Stop;ok=rgb::Exchange(q,r,5000,rgb::MockPipeName)&&r.ok&&ok;
 printf("%ls: %s - isolated mock service persistence, never installed service\n",argv[1],ok?"PASS":"FAIL");return ok?0:1;
}
