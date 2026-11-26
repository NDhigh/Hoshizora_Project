#define main RetainedMotherboardRegressionMain
#include "motherboard_tests.cpp"
#undef main
#include "../src/lighting_runtime.h"
#include "../src/asrock_lighting_adapter.h"
#include "../src/compatibility_report.h"

class LaptopDimmer final:public hoshizora::LightingAdapter {
public:hoshizora::LightingOutput last{};unsigned writes=0;
 const char* AdapterId()const override{return "test.protocol.laptop-dimmer";}
 bool Preview(const hoshizora::DeviceRecord&,const hoshizora::LightingOutput&o,std::string&why)override{why="Brightness fixture preview";return o.kind==hoshizora::OutputKind::DiscreteBrightness;}
 hoshizora::SubmitResult Submit(const hoshizora::DeviceRecord&,const hoshizora::LightingOutput&o)override{last=o;++writes;return o.kind==hoshizora::OutputKind::DiscreteBrightness?hoshizora::SubmitResult::Accepted:hoshizora::SubmitResult::Unsupported;}
};
int main(){using namespace hoshizora;using namespace hoshizora::pilot;int checks=0,failures=0;auto check=[&](bool ok,const char*name){++checks;failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<name<<'\n';};
 rgb::MotherboardBackend board;rgb::MotherboardTestAccess::Prepare(board);rgb::boardWrites.clear();AsrockLightingAdapter adapter(board);runtime::LightingRuntime runtime;
 DeviceRecord d;d.deviceId="hid:test-interface";d.physicalId="private-serial-SECRET";d.adapterId=adapter.AdapterId();d.name="ASRock fixture";d.connection=ConnectionState::DetectedUnsupported;d.lighting=adapter.Capabilities();d.capabilitySource=CapabilitySource::BackendImplementation;d.publicIdentity="USB VID_26CE&PID_01A2";
 rgb::Profile p;p.effect=1;p.red=200;p.green=100;p.blue=50;p.brightness=50;
 auto preview=runtime.Route(p,d,adapter,false);check(preview.generated&&!preview.submitted&&preview.result==SubmitResult::Accepted&&rgb::boardWrites.empty(),"generic pipeline reaches production bridge preview without transport writes");
 auto denied=runtime.Route(p,d,adapter,true);check(!denied.submitted&&rgb::boardWrites.empty(),"unclaimed registry binding refuses submission");
 d.connection=ConnectionState::Available;d.ownsLighting=true;adapter.AuthorizeOnce(d.physicalId,0x40);auto applied=runtime.Route(p,d,adapter,true);
 check(applied.submitted&&rgb::boardWrites.size()==1,"runtime to real adapter to retained backend Apply path executes against isolated transport fixture");
 auto packet=rgb::boardWrites.front();check(packet[1]==0x10&&packet[3]==6&&packet[4]==1&&packet[5]==100&&packet[6]==50&&packet[7]==25,"actual backend packet preserves zone6 RGB swap and translated brightness");
 check(packet[9]==255&&packet[16]==0&&board.PollIntervalMs()==INFINITE,"one-zone static command does not enable all-zone/flash/polling behavior");
 runtime.Route(p,d,adapter,true);check(rgb::boardWrites.size()==1,"one-shot scope prevents a second submit");
 adapter.AuthorizeOnce("different physical",0x40);runtime.Route(p,d,adapter,true);check(rgb::boardWrites.size()==1,"physical identity mismatch prevents write");
 adapter.AuthorizeOnce(d.physicalId,0x60);runtime.Route(p,d,adapter,true);check(rgb::boardWrites.size()==1,"multiple zones cannot be armed by a static single-zone scope");
 p.effect=4;auto unsupported=runtime.Route(p,d,adapter,true);check(!unsupported.generated&&rgb::boardWrites.size()==1,"dynamic Rainbow rejected by static-only declared capability before backend");
 LaptopDimmer laptop;DeviceRecord dimmer;dimmer.deviceId="laptop:opaque-sdk-key";dimmer.physicalId="unrelated-vendor-device";dimmer.adapterId=laptop.AdapterId();dimmer.connection=ConnectionState::Available;dimmer.ownsLighting=true;dimmer.lighting.flags=OnOff|BrightnessDiscrete;dimmer.lighting.zones=1;dimmer.lighting.maxUpdatesPerSecond=10;dimmer.lighting.stepCount=5;dimmer.lighting.brightnessSteps={0,64,128,192,255,0,0,0};
 p.effect=2;RenderInputs input;input.seconds=.35;auto adapted=runtime.Route(p,dimmer,laptop,true,input);check(adapted.plan.support==Support::Adapted&&adapted.submitted&&laptop.last.kind==OutputKind::DiscreteBrightness&&laptop.last.count==1,"new laptop brightness-only adapter uses the same engine translator registry contract without vendor edits");
 DeviceRegistry registry;DeviceRecord unknown;unknown.deviceId="windows:unbound";unknown.physicalId="opaque-device";unknown.support=SupportClass::AdapterUnavailable;unknown.connection=ConnectionState::DetectedUnsupported;check(registry.Add(unknown)==RegistryResult::Ok,"detected devices with no adapter can be represented truthfully");
 auto falseVerified=dimmer;falseVerified.support=SupportClass::Verified;falseVerified.evidence=EvidenceLevel::MockVerified;falseVerified.opticallyVerified=true;check(registry.Add(falseVerified)==RegistryResult::Invalid,"mock verification cannot promote a physical Verified support claim");
 auto report=CompatibilityReport({d,dimmer,unknown});check(report.find("SECRET")==std::string::npos&&report.find("opaque-sdk-key")==std::string::npos&&report.find("USB VID_26CE&PID_01A2")!=std::string::npos,"compatibility export includes public protocol identity but omits raw identifiers");
 check(Effects.size()==16,"sixteen retained effect identities remain available");
 std::cout<<checks<<" adapter/architecture checks, "<<failures<<" failures. Production bridge/backend with fake packet transport; NO physical hardware calls.\n";return failures?1:0;
}
