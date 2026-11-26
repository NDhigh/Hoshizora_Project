#include "../src/hoshizora_registry.h"
#include "../src/effect_engine.h"
#include <cstdio>
#include <chrono>
#include <stdexcept>
#include <vector>

namespace {
unsigned checks=0;
void Check(bool result,const char* message){++checks;if(!result)throw std::runtime_error(message);}
hoshizora::LightingCapabilities Rgb(unsigned zones=10){
    hoshizora::LightingCapabilities c;c.flags=hoshizora::OnOff|hoshizora::Rgb|hoshizora::BrightnessContinuous|
        (zones>1?hoshizora::MultiZoneRGB:hoshizora::SingleColor);c.zones=static_cast<uint16_t>(zones);c.maxUpdatesPerSecond=30;return c;
}
hoshizora::LightingCapabilities White(bool discrete=false){
    hoshizora::LightingCapabilities c;c.flags=hoshizora::OnOff|hoshizora::SingleColor|
        (discrete?hoshizora::BrightnessDiscrete:hoshizora::BrightnessContinuous);c.zones=1;c.maxUpdatesPerSecond=discrete?2:30;
    if(discrete){c.stepCount=3;c.brightnessSteps={0,80,255};}return c;
}
class MockAdapter:public hoshizora::LightingAdapter {
public:
    unsigned calls=0;bool fail=false;hoshizora::LightingOutput last{};
    const char* AdapterId()const override{return "mock";}
    hoshizora::SubmitResult Submit(const hoshizora::DeviceRecord&,const hoshizora::LightingOutput& value)override{
        ++calls;if(fail)return hoshizora::SubmitResult::Failed;last=value;return hoshizora::SubmitResult::Accepted;
    }
};
void IdentityTests(){
    using namespace hoshizora;
    for(size_t i=0;i<Effects.size();i++){
        auto& d=Effects[i];EffectId id{};int legacy=-1;
        Check(FromLegacyV7Effect(d.legacyV7,id)&&id==d.id,"legacy to product ID");
        Check(ToLegacyV7Effect(id,legacy)&&legacy==d.legacyV7,"product to legacy ID");
        Check(EffectIndex(id)==static_cast<int>(i)&&FindEffect(id)==&d,"stable lookup");
        for(size_t j=i+1;j<Effects.size();j++)Check(d.id!=Effects[j].id&&d.legacyV7!=Effects[j].legacyV7,"IDs unique");
        rgb::Profile p;p.red=71;p.green=13;p.blue=99;p.enabled=0;p.brightness=31;p.musicRainbow=0;
        auto before=p;before.effect=d.legacyV7;Check(SetLegacyEffect(p,id)&&!memcmp(&before,&p,sizeof(p)),"ID conversion preserves every other profile field");
    }
    for(int invalid:{-1,0,12,18,255}){EffectId keep=EffectId::Pulse;Check(!FromLegacyV7Effect(invalid,keep)&&keep==EffectId::Pulse,"invalid legacy ID rejected without output mutation");}
    int keep=99;Check(!ToLegacyV7Effect(static_cast<EffectId>(4),keep)&&keep==99,"raw vendor value is not product ID");
    EffectSelection selection;Check(ReadLegacySelection(0,selection)&&selection.sleep,"sleep is separate power state");
    Check(WriteLegacySelection(selection,keep)&&keep==0,"sleep roundtrip");
    Check(!ReadLegacySelection(12,selection)&&selection.sleep,"Razer remains rejected");
}
void EquivalenceTests(){
    using namespace hoshizora;
    ColorStrip screen{};for(unsigned i=0;i<screen.size();i++)screen[i]=static_cast<uint8_t>((i*53)%256);
    for(const auto& d:Effects)for(int scenario=0;scenario<8;scenario++){
        rgb::Settings s;s.targetMask=7;s.global.effect=d.legacyV7;s.global.brightness=scenario==0?0:scenario==1?100:43;
        s.global.speed=1+scenario%5;s.global.direction=scenario%2;s.global.sensitivity=scenario%2?0:100;
        s.global.musicRainbow=scenario%2;s.global.red=255;s.global.green=255;s.global.blue=255;
        s.synchronized=scenario<4;s.space=scenario==7;
        s.gpu=s.ram=s.pcb=s.global;
        if(scenario==5){s.gpu.enabled=0;s.ram.blue=0;s.pcb.red=0;}
        s.moon.mode=2;
        rgb::EffectEngine old;EffectRenderer current;old.Reset(0);current.Reset(0);
        for(int tick=0;tick<12;tick++){
            RenderInputs input;input.seconds=tick*.047;input.rms=tick%3==0?0:tick%3==1?.008:.8;
            input.temperature=tick<4?20:tick<8?58:90;input.screen=&screen;input.available=AudioInput|ScreenInput|SensorInput;
            old.Render(s,input.seconds,input.rms,input.temperature,input.screen);
            Check(current.Render(s,input),"valid compatibility render");
            Check(!memcmp(&old.bridge,&current.LegacyBridge(),sizeof(old.bridge)),"all legacy bridge pixels identical");
            Check(current.Strip(2)==old.pcb&&current.Strip(3)==old.moon,"PCB and hub strip identical");
        }
    }
    EffectRenderer r;rgb::Settings s;s.targetMask=7;s.global.effect=13;RenderInputs input;
    Check(!r.Render(s,input),"missing sensor cannot produce a valid Status frame");
    input.available=SensorInput;input.temperature=-1;Check(!r.Render(s,input),"invalid sensor rejected");
    s.global.effect=9;input.available=ScreenInput;Check(!r.Render(s,input),"missing screen rejected");
    s.global.effect=10;input.available=0;Check(!r.Render(s,input),"missing audio rejected");
    input.available=AudioInput;input.rms=0;Check(r.Render(s,input),"silence is available audio, not a missing device");
    auto saved=r.Strip(0);input.rms=std::nan("");Check(!r.Render(s,input)&&r.Strip(0)==saved,"NaN rejected without frame mutation");
    input.rms=0;s.global.effect=1;s.moon.mode=4;Check(!r.Render(s,input),"retired PC Merge stays rejected");
}
void AudioLatencyTests(){
    rgb::Settings settings;settings.enabled=1;settings.synchronized=1;settings.targetMask=1;
    settings.global.effect=10;settings.global.sensitivity=100;settings.global.brightness=100;settings.global.musicRainbow=0;
    rgb::EffectEngine engine;engine.Reset(0);engine.Render(settings,0,0,0);
    engine.Render(settings,.033,.01,0);
    Check(engine.level>=.35,"audio envelope responds within one 33 ms render tick rather than slowly ramping");
}
void CapabilityTests(){
    using namespace hoshizora;
    auto rgb=Rgb(),one=Rgb(1),white=White(),steps=White(true);
    for(const auto& d:Effects){
        auto full=PlanEffect(d.id,rgb,AudioInput|ScreenInput|SensorInput);
        Check(full.support==Support::Full&&full.execution==Execution::Host,"RGB strips retain all 16 definitions");
        auto w=PlanEffect(d.id,white,AudioInput|ScreenInput|SensorInput);
        Check(w.support==(d.brightnessAdaptation?Support::Adapted:Support::Unsupported),"white has only explicit brightness adaptations");
        auto single=PlanEffect(d.id,one,AudioInput|ScreenInput|SensorInput);
        Check(single.support==(d.spatial?Support::Adapted:Support::Full),"single zone does not claim spatial reproduction");
    }
    Check(PlanEffect(EffectId::MusicB,one,AudioInput,false).support==Support::Full,"single-color music B single zone full envelope");
    Check(PlanEffect(EffectId::Rainbow,white,0).support==Support::Unsupported,"white cannot reproduce rainbow");
    Check(PlanEffect(EffectId::MusicA,steps,AudioInput).support==Support::Adapted,"slow discrete audio explicitly adapted");
    steps.maxUpdatesPerSecond=1;Check(PlanEffect(EffectId::MusicA,steps,AudioInput).support==Support::Unsupported,"too slow discrete audio rejected");
    Check(PlanEffect(EffectId::Lightning,steps,0).support==Support::Unsupported,"brief flashes unsupported on slow adapter");
    auto native=rgb;native.flags|=NativeEffects;
    Check(PlanEffect(EffectId::Breath,native,0).execution==Execution::Host,"native capability or same name alone does not establish equivalence");
    native.equivalentNativeEffects=static_cast<uint16_t>(1u<<EffectIndex(EffectId::Breath));
    Check(PlanEffect(EffectId::Breath,native,0).execution==Execution::Native,"explicit equivalent native route preferred");
    Check(PlanEffect(EffectId::MusicA,native,0).support==Support::Unsupported,"missing input rejected");
    auto matrix=rgb;matrix.flags|=Matrix2D;matrix.matrixWidth=5;matrix.matrixHeight=2;
    Check(PlanEffect(EffectId::Tune,matrix,0).support==Support::Adapted,"1D row-major mapping is not a 2D effect");
    matrix.matrixHeight=3;Check(!ValidCapabilities(matrix),"inconsistent matrix rejected");
    auto invalid=White(true);invalid.stepCount=9;Check(!ValidCapabilities(invalid),"step array bounds checked");
    invalid=White(true);invalid.brightnessSteps[1]=0;Check(!ValidCapabilities(invalid),"duplicate levels rejected");
    ColorStrip f{};for(unsigned i=0;i<100;i++){f[i*3]=i;f[i*3+1]=i;f[i*3+2]=i;}
    LightingOutput out;auto plan=PlanEffect(EffectId::Breath,rgb,0);
    Check(TranslateFrame(f,rgb,plan,out)&&out.count==30&&out.bytes[0]==0&&out.bytes[27]==99,"normalized RGB endpoints map exactly");
    plan=PlanEffect(EffectId::Breath,white,0);
    Check(TranslateFrame(f,white,plan,out)&&out.kind==OutputKind::ContinuousBrightness&&out.bytes[0]==99,"white envelope uses brightness only");
    for(auto& v:f)v=0;Check(TranslateFrame(f,white,plan,out)&&out.bytes[0]==0,"silence/black maps off");
}
void SchedulerRegistryTests(){
    using namespace hoshizora;
    auto white=White(true);CommandScheduler scheduler;LightingOutput request,candidate;
    request.kind=OutputKind::DiscreteBrightness;request.count=1;request.bytes[0]=80;
    Check(scheduler.Prepare(request,white,0,candidate)&&candidate.bytes[0]==80,"first supported step");scheduler.Commit(candidate,0);
    request.bytes[0]=255;Check(!scheduler.Prepare(request,white,499,candidate),"2Hz rate cap respected");
    Check(scheduler.Prepare(request,white,500,candidate)&&candidate.bytes[0]==255,"boundary at 500ms accepted");scheduler.Commit(candidate,500);
    Check(!scheduler.Prepare(request,white,1000,candidate),"identical command deduplicated");
    request.bytes[0]=165;Check(!scheduler.Prepare(request,white,1000,candidate),"hysteresis prevents midpoint chatter");
    request.bytes[0]=160;Check(scheduler.Prepare(request,white,1000,candidate)&&candidate.bytes[0]==80,"crossing hysteresis threshold changes level");scheduler.Commit(candidate,1000);
    request.bytes[0]=0;Check(scheduler.Prepare(request,white,1500,candidate)&&candidate.bytes[0]==0,"zero maps exact supported off");
    Check(!scheduler.Prepare(request,white,900,candidate),"backward time does not reset rate cap");
    white=White();scheduler.Reset();request.kind=OutputKind::ContinuousBrightness;request.bytes[0]=100;
    Check(scheduler.Prepare(request,white,0,candidate),"continuous first sample");scheduler.Commit(candidate,0);
    request.bytes[0]=101;Check(!scheduler.Prepare(request,white,100,candidate),"insignificant output suppressed");
    request.bytes[0]=102;Check(scheduler.Prepare(request,white,100,candidate),"cumulative significant change retained");
    DeviceRegistry registry;Check(!registry.NeedsHostWorker(EffectId::MusicA,AudioInput),"no device means no worker");
    DeviceRecord device;device.deviceId="zone0";device.physicalId="physical-hid-1";device.adapterId="mock";device.name="Brightness mock";
    device.connection=ConnectionState::Available;device.lighting=white;device.evidence=EvidenceLevel::MockVerified;
    Check(registry.Add(device)==RegistryResult::Ok&&!registry.NeedsHostWorker(EffectId::MusicA,AudioInput),"unowned discovery does not start worker");
    Check(registry.SetOwnership(0,true)&&registry.NeedsHostWorker(EffectId::MusicA,AudioInput),"owned supported audio may request worker");
    Check(!registry.NeedsHostWorker(EffectId::Lighting,0),"static lighting needs no continuous worker");
    auto duplicate=device;duplicate.adapterId="dynamic-lighting";duplicate.ownsLighting=true;
    Check(registry.Add(duplicate)==RegistryResult::OwnershipConflict,"duplicate physical writer rejected across adapters");
    duplicate.ownsLighting=false;Check(registry.Add(duplicate)==RegistryResult::Ok&&!registry.SetOwnership(1,true),"alternate discovered interface cannot claim occupied device");
    Check(registry.Disconnect(device.physicalId)&&!registry.NeedsHostWorker(EffectId::MusicA,AudioInput),"disconnect releases ownership and worker requirement");
    registry.Clear();device.ownsLighting=true;for(unsigned i=0;i<32;i++){device.deviceId=std::to_string(i);device.physicalId="mock:"+std::to_string(i);Check(registry.Add(device)==RegistryResult::Ok,"bounded snapshot accepts 32 devices");}
    device.deviceId="overflow";device.physicalId="overflow";Check(registry.Add(device)==RegistryResult::Full,"registry capacity enforced");
    MockAdapter adapter;CommandScheduler tx;auto plan=PlanEffect(EffectId::Breath,white,0);device.adapterId="mock";device.lighting=white;
    request.bytes[0]=99;adapter.fail=true;
    Check(SubmitPlanned(device,plan,adapter,tx,request,0)==SubmitResult::Failed&&!tx.HasCommitted(),"adapter failure never commits sent-state");
    adapter.fail=false;Check(SubmitPlanned(device,plan,adapter,tx,request,0)==SubmitResult::Accepted&&adapter.calls==2,"failed send can retry same output");
    Check(SubmitPlanned(device,plan,adapter,tx,request,500)==SubmitResult::Unavailable&&adapter.calls==2,"dedup prevents repeated adapter call");
    device.lighting.maxUpdatesPerSecond=1000;request.bytes[0]=180;
    Check(SubmitPlanned(device,plan,adapter,tx,request,1)==SubmitResult::Unavailable&&adapter.calls==2,"effect plan 30Hz ceiling wins over 1000Hz hardware ceiling");
    Check(SubmitPlanned(device,plan,adapter,tx,request,34)==SubmitResult::Accepted&&adapter.calls==3,"effect rate boundary allows next command");
    device.connection=ConnectionState::Disconnected;request.bytes[0]=0;
    Check(SubmitPlanned(device,plan,adapter,tx,request,1000)==SubmitResult::Unavailable&&adapter.calls==3,"disconnected device receives no commands");
}
void Benchmark(){
    using namespace hoshizora;using Clock=std::chrono::steady_clock;
    constexpr unsigned count=20000;std::vector<double> oldSamples,newSamples;oldSamples.reserve(count);newSamples.reserve(count);
    rgb::Settings s;s.targetMask=7;s.global.effect=4;rgb::EffectEngine old;EffectRenderer renderer;old.Reset(0);renderer.Reset(0);
    auto caps=Rgb(10);auto plan=PlanEffect(EffectId::Rainbow,caps,0);CommandScheduler scheduler;LightingOutput frame,candidate;
    uint64_t commands=0,checksum=0;
    for(unsigned i=0;i<count;i++){
        const double seconds=i*.001;RenderInputs input;input.seconds=seconds;
        auto a=Clock::now();old.Render(s,seconds,0,0);auto b=Clock::now();
        renderer.Render(s,input);TranslateFrame(renderer.Strip(0),caps,plan,frame);
        if(scheduler.Prepare(frame,caps,i,candidate)){scheduler.Commit(candidate,i);++commands;}
        auto c=Clock::now();checksum+=old.bridge.colors[0][0].r+frame.bytes[0];
        oldSamples.push_back(std::chrono::duration<double,std::micro>(b-a).count());
        newSamples.push_back(std::chrono::duration<double,std::micro>(c-b).count());
    }
    auto stats=[](std::vector<double>&v){double sum=0;for(double x:v)sum+=x;std::sort(v.begin(),v.end());return std::pair<double,double>{sum/v.size(),v[(v.size()*95)/100]};};
    auto a=stats(oldSamples),b=stats(newSamples);
    std::printf("{\"scope\":\"pure CPU microbenchmark; no hardware\",\"iterations\":%u,\"simulated_ms\":%u,\"legacy_render_mean_us\":%.4f,\"legacy_render_p95_us\":%.4f,\"wrapped_render_translate_schedule_mean_us\":%.4f,\"wrapped_render_translate_schedule_p95_us\":%.4f,\"prepared_commands\":%llu,\"checksum\":%llu,\"limitations\":\"paired in-process samples; not CPU percentage, resident RAM or real hardware command rate; 10 RGB zones, Rainbow\"}\n",count,count,a.first,a.second,b.first,b.second,static_cast<unsigned long long>(commands),static_cast<unsigned long long>(checksum));
}
}
int main(int argc,char**argv){try{
    if(argc>1&&!std::strcmp(argv[1],"--benchmark")){Benchmark();return 0;}
    IdentityTests();EquivalenceTests();AudioLatencyTests();CapabilityTests();SchedulerRegistryTests();
    std::printf("Effect/capability: %u checks, 0 failures. MOCK/OFFLINE VERIFIED; no hardware I/O.\n",checks);return 0;
}catch(const std::exception&e){std::fprintf(stderr,"FAIL after %u checks: %s\n",checks,e.what());return 1;}}
