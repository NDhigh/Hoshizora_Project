#define RGB_MOON_LIGHTING_TESTING
#include "../src/mooncenter_backend.cpp"
#include "../src/coolmoon_lighting_adapter.h"
#include "../src/lighting_runtime.h"
#include <iostream>
namespace rgb {
struct MoonLightingTestAccess {
 static void Prepare(MooncenterBackend&b,std::vector<moon::Packet>&writes){
  moon::Packet info{},ports{};info[9]=10;info[18]=2;info[19]=4;info[20]=9;for(int p=0;p<10;p++){ports[7+p*5]=10;ports[10+p*5]=(uint8_t)p;}
  b.p->Metadata(info,ports);b.p->fake=[&](bool writing,moon::Packet&packet){if(writing)writes.push_back(packet);return true;};
 }
 static bool FanManaged(const MooncenterBackend&b){return b.p->fan.managed!=0;}
 static void SetFakeError(MooncenterBackend&b,DWORD err){b.p->fakeError=err;}
 static void SetFailFlag(MooncenterBackend&b,bool&failFlag){b.p->fake=[&failFlag](bool,moon::Packet&){return !failFlag;};}
 static bool Streaming(const MooncenterBackend&b){return b.p->streaming;}
 static uint32_t Stalls(const MooncenterBackend&b){return b.p->streamFailures;}
 static uint64_t Dropped(const MooncenterBackend&b){return b.p->droppedFrames;}
 static void AdvanceClock(MooncenterBackend&b){b.p->lastFrame=0;b.p->cooldownUntil=0;}
 static void ExpireSendClock(MooncenterBackend&b){b.p->lastSend=0;}
};
}
int main(){using namespace hoshizora;using namespace hoshizora::pilot;unsigned checks=0,fail=0;auto check=[&](bool ok,const char*name){++checks;fail+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<name<<'\n';};
 std::vector<rgb::moon::Packet>writes;rgb::MooncenterBackend backend;rgb::MoonLightingTestAccess::Prepare(backend,writes);CoolmoonLightingAdapter adapter(backend);runtime::LightingRuntime runtime;
 DeviceRecord d;d.deviceId=d.physicalId="hid:coolmoon-fixture";d.adapterId=adapter.AdapterId();d.lighting=adapter.Capabilities();d.connection=ConnectionState::Available;d.ownsLighting=true;d.capabilitySource=CapabilitySource::BackendImplementation;
 rgb::Profile p;p.effect=1;p.red=255;p.green=p.blue=0;p.brightness=20;auto preview=runtime.Route(p,d,adapter,false);check(preview.generated&&writes.empty(),"native static preview generates no controller writes");
 adapter.AuthorizeOnce(d.physicalId);auto result=runtime.Route(p,d,adapter,true);check(result.submitted&&writes.size()==2,"runtime calls retained Mooncenter Apply for the static lighting group");
 check(writes[0][5]==0xfd&&writes[0][6]==1&&writes[1][5]==3,"only lighting-owner and native-preset commands are emitted");
 auto preset=writes[1];check(preset[6]==255&&preset[7]==255&&preset[8]==0&&preset[11]==255&&preset[12]==51&&preset[13]==0&&preset[14]==0,"native Sync static RGB payload matches translated20percentred without per-port topology edits");
 check(!rgb::MoonLightingTestAccess::FanManaged(backend),"lighting apply does not acquire software fan management");
 runtime.Route(p,d,adapter,true);check(writes.size()==2,"single-use authorization prevents repeated apply");
 LightingOutput off;off.kind=OutputKind::RgbFrame;off.count=3;rgb::MoonExtended lightingOnly{};std::wstring why;check(backend.Apply(adapter.Command(off,true),lightingOnly,why)&&writes.size()==4&&writes.back()[5]==3&&writes.back()[11]==0,"approved OFF baseline is brightness-zero native RGB, not a fan operation");
 bool lightingOnlyCommands=true;for(const auto&packet:writes)lightingOnlyCommands&=packet[5]==0xfd||packet[5]==3;check(lightingOnlyCommands&&!rgb::MoonLightingTestAccess::FanManaged(backend),"no PWM8/FB, bootF9/0B, resetFA, pairing, port count or order command");
 backend.Shutdown();check(writes.size()==4,"shutdown adds no PWM/lighting command for this unmanaged-fan session");
 {
  rgb::MooncenterBackend stream;std::vector<rgb::moon::Packet> streamWrites;rgb::MoonLightingTestAccess::Prepare(stream,streamWrites);
  bool failPacket=false;uint8_t step=10;
  stream.SetFrameSource([&](std::array<uint8_t,300>& frame){++step;frame.fill(step);return true;});
  rgb::MoonLightingTestAccess::SetFakeError(stream,ERROR_TIMEOUT);
  rgb::MoonLightingTestAccess::SetFailFlag(stream,failPacket);
  rgb::MoonSettings ms{};ms.mode=2;ms.enabled=1;ms.portMask=1023;ms.perPort=0;ms.preset.effect=0;ms.preset.brightness=255;ms.preset.speed=3;
  check(stream.Apply(ms,lightingOnly,why)&&stream.Ready()&&rgb::MoonLightingTestAccess::Streaming(stream),"streaming backend initializes and sends initial frame");
  for(int i=0;i<7;++i){failPacket=true;rgb::MoonLightingTestAccess::AdvanceClock(stream);stream.Tick();}
  check(stream.Ready()&&rgb::MoonLightingTestAccess::Streaming(stream)&&rgb::MoonLightingTestAccess::Stalls(stream)==7&&rgb::MoonLightingTestAccess::Dropped(stream)==7&&stream.PollIntervalMs()<=100,"transient ERROR_TIMEOUT up to 7 consecutive frames keeps Coolmoon HID handle open with cooldown");
  failPacket=false;rgb::MoonLightingTestAccess::AdvanceClock(stream);stream.Tick();
  check(stream.Ready()&&rgb::MoonLightingTestAccess::Streaming(stream)&&rgb::MoonLightingTestAccess::Stalls(stream)==0&&rgb::MoonLightingTestAccess::Dropped(stream)==7,"subsequent healthy frame resets transient stall counter");
  for(int i=0;i<7;++i){failPacket=true;rgb::MoonLightingTestAccess::AdvanceClock(stream);stream.Tick();}
  check(stream.Ready()&&rgb::MoonLightingTestAccess::Stalls(stream)==7,"second burst of 7 timeouts stays connected");
  failPacket=true;rgb::MoonLightingTestAccess::AdvanceClock(stream);stream.Tick();
  check(!stream.Ready()&&!rgb::MoonLightingTestAccess::Streaming(stream)&&stream.PollIntervalMs()==INFINITE,"8th consecutive timeout releases HID handle cleanly for service reconnect");
  const auto diag=stream.Diagnostics();
  check(diag.find(L"dropped=")!=std::wstring::npos&&diag.find(L"stalls=")!=std::wstring::npos,"diagnostics report dropped and stall counters");

  rgb::MooncenterBackend fatal;std::vector<rgb::moon::Packet> fatalWrites;rgb::MoonLightingTestAccess::Prepare(fatal,fatalWrites);
  bool fatalFail=false;uint8_t step2=20;
  fatal.SetFrameSource([&](std::array<uint8_t,300>& frame){++step2;frame.fill(step2);return true;});
  rgb::MoonLightingTestAccess::SetFakeError(fatal,ERROR_DEVICE_NOT_CONNECTED);
  rgb::MoonLightingTestAccess::SetFailFlag(fatal,fatalFail);
  check(fatal.Apply(ms,lightingOnly,why)&&fatal.Ready(),"fatal-disconnect test starts streaming cleanly");
  fatalFail=true;rgb::MoonLightingTestAccess::AdvanceClock(fatal);fatal.Tick();
  check(!fatal.Ready()&&!rgb::MoonLightingTestAccess::Streaming(fatal)&&fatal.PollIntervalMs()==INFINITE,"fatal USB HID disconnect error releases handle immediately without waiting 8 stalls");

  rgb::MooncenterBackend keepalive;std::vector<rgb::moon::Packet> kaWrites;rgb::MoonLightingTestAccess::Prepare(keepalive,kaWrites);
  keepalive.SetFrameSource([](std::array<uint8_t,300>& frame){frame.fill(42);return true;});
  check(keepalive.Apply(ms,lightingOnly,why)&&keepalive.Ready(),"keepalive stream starts cleanly on static frame");
  const size_t baseWrites=kaWrites.size();
  rgb::MoonLightingTestAccess::AdvanceClock(keepalive);keepalive.Tick();
  check(kaWrites.size()==baseWrites,"unchanged frame inside keepalive interval skips redundant HID writes");
  rgb::MoonLightingTestAccess::ExpireSendClock(keepalive);
  rgb::MoonLightingTestAccess::AdvanceClock(keepalive);keepalive.Tick();
  check(kaWrites.size()>baseWrites,"unchanged frame after keepalive interval emits 0x88 refresh packet");
 }
 std::cout<<checks<<" Coolmoon lighting bridge checks, "<<fail<<" failures. Actual backend Apply with test-only packet sink; no physical controller access.\n";return fail?1:0;
}
