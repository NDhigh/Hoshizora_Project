#include "../src/lighting_dispatcher.h"
#include <iostream>
#include <atomic>
class Sink final:public hoshizora::LightingAdapter {
public: std::atomic<unsigned> calls{0};std::atomic<bool> hold{false};unsigned delay=0;bool fail=false;hoshizora::LightingOutput last;
 const char*AdapterId()const override{return "fixture.protocol";}
 hoshizora::SubmitResult Submit(const hoshizora::DeviceRecord&,const hoshizora::LightingOutput&o)override{++calls;while(hold)std::this_thread::sleep_for(std::chrono::milliseconds(1));if(delay)std::this_thread::sleep_for(std::chrono::milliseconds(delay));last=o;return fail?hoshizora::SubmitResult::Failed:hoshizora::SubmitResult::Accepted;}
};
int main(){using namespace hoshizora;using namespace hoshizora::runtime;unsigned checks=0,fails=0;auto check=[&](bool ok,const char*n){++checks;fails+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<n<<'\n';};
 LightingDispatcher d;auto slow=std::make_shared<Sink>(),fast=std::make_shared<Sink>(),bad=std::make_shared<Sink>();slow->hold=true;bad->fail=true;
 for(unsigned i=0;i<3;i++){DeviceRecord r;r.deviceId=r.physicalId="target:"+std::to_string(i);r.adapterId="fixture.protocol";r.adapterVersion="1";r.connection=ConnectionState::Available;r.ownsLighting=true;r.lighting.flags=OnOff|(i==1?BrightnessContinuous:Rgb|MultiZoneRGB);r.lighting.zones=i==1?1:8;r.lighting.maxUpdatesPerSecond=20;
  check(d.Add(r,i==0?slow:i==1?fast:bad,{r.physicalId,r.adapterId,"1","",1}),"different capability targets bind to one bounded dispatcher");
 }
 check(d.Start(),"fixed worker pool starts");ColorStrip frame{};frame.fill(100);check(d.Frame(frame,EffectId::Breath,0)==3,"same frame translates independently for RGB and brightness targets");
 for(unsigned wait=0;wait<500&&fast->calls==0;wait++)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(fast->calls==1&&d.Inspect(0).inFlight,"slow adapter does not block other slot from submitting brightness");
 for(unsigned i=0;i<100;i++){frame.fill(101+i%100);d.Frame(frame,EffectId::Breath,0);}check(d.Inspect(0).coalesced>0&&d.Inspect(1).coalesced>0,"latest-only per-target pending slots coalesce backlog");
 slow->hold=false;std::this_thread::sleep_for(std::chrono::milliseconds(220));d.StopEffect();
 check(d.Inspect(2).errors==1&&bad->calls==1,"failed adapter disarms without retries and leaves other targets working");
 check(!d.Inspect(0).queued&&!d.Inspect(0).inFlight&&d.Inspect(0).state.ownsLighting,"Stop drains dispatch without OFF or releasing ownership");
 auto count=fast->calls.load();frame.fill(5);check(d.Frame(frame,EffectId::Breath,0)==0,"Stop prevents further frame scheduling until explicit new session");
 std::this_thread::sleep_for(std::chrono::milliseconds(60));check(fast->calls==count,"no writes occur after Stop returns");
 check(fast->last.kind==OutputKind::ContinuousBrightness&&slow->last.kind==OutputKind::RgbFrame,"capability translation preserves independent output kinds");
 d.OwnershipLost(0);check(!d.Inspect(0).state.ownsLighting&&d.Inspect(0).state.unknown,"ownership loss revokes and marks state unknown");d.Release();check(!d.Inspect(1).state.ownsLighting,"Release is explicit and emits no OFF payload");d.Shutdown();
 std::cout<<checks<<" dispatch checks, "<<fails<<" failures. In-memory adapters; same logical frame, not measured hardware synchronization.\n";return fails?1:0;
}
