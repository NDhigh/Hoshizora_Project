// Exercise routing with vendor ABI stubs, and actual production frame generation.
#define RGB_BACKEND_TESTING
#include "../src/vendor_backend.cpp"
#include <iostream>
#include <stdexcept>
namespace rgb {
namespace {
int gpuCount=1,ramCount=1,gpuInits=0,ramInits=0,gpuStops=0,ramStops=0,screenStarts=0;std::vector<VendorDevice> routes;BridgeFrame published;
void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
VendorDevice DeviceFor(int kind){VendorDevice d{};d.type=kind;d.channelCount=1;d.channels[0].length=kind==1?1:8;return d;}
void Gi(){gpuInits++;}void Ri(){ramInits++;}void Gu(){gpuStops++;}void Ru(){ramStops++;}
int Gc(){return gpuCount;}int Rc(){return ramCount;}
void GInfo(int,VendorDevice* d){*d=DeviceFor(1);}void RInfo(int,VendorDevice* d){*d=DeviceFor(2);}
void Rate(int){}void Route(VendorDevice d){routes.push_back(d);}void Publish(const BridgeFrame* f){published=*f;}
void Noop(){}void Screen(Parameter){screenStarts++;}bool Temp(void*,ThermalInfo* t){t->current=60;return true;}
}
struct BackendTestAccess {
static void Scoped(Backend&b,int kind){b.p->targetScope=kind;if(kind==1)b.p->ram.initialized=false;else b.p->gpu.initialized=false;auto&api=kind==1?b.p->gpu:b.p->ram;strcpy_s(api.devices[0].id,"controller-a");}
static void AddSecond(Backend&b,int kind){auto&api=kind==1?b.p->gpu:b.p->ram;auto d=api.devices[0];d.index=1;strcpy_s(d.id,"controller-b");api.devices.push_back(d);}
static bool Enumerate(Backend&b,int kind,bool zeroChannel){auto&api=kind==1?b.p->gpu:b.p->ram;if(zeroChannel)api.info=[](int i,VendorDevice*d){*d={};d->index=i;};std::wstring error;return b.p->Enumerate(api,error);}
static void Prepare(Backend& b){auto& p=*b.p;p.ready=true;p.publish=Publish;p.easyStop=Noop;p.setEffect=Screen;
 p.temperatureGpu=reinterpret_cast<void*>(1);p.nvTemp=Temp;
 p.gpu.init=Gi;p.ram.init=Ri;p.gpu.uninit=Gu;p.ram.uninit=Ru;p.gpu.count=Gc;p.ram.count=Rc;p.gpu.info=GInfo;p.ram.info=RInfo;p.gpu.fps=p.ram.fps=Rate;p.gpu.space=p.ram.space=Route;
 p.gpu.initialized=p.ram.initialized=true;p.gpu.devices.push_back(DeviceFor(1));p.ram.devices.push_back(DeviceFor(2));}
static void Expire(Backend& b){if(b.p->gpu.parkAt)b.p->gpu.parkAt=1;if(b.p->ram.parkAt)b.p->ram.parkAt=1;}
static bool GpuParked(const Backend& b){return b.p->gpu.parked&&!b.p->gpu.initialized;}
static bool RamParked(const Backend& b){return b.p->ram.parked&&!b.p->ram.initialized;}
static bool Parked(Backend& b){return GpuParked(b)&&RamParked(b);}
static bool Music(Backend& b){return b.p->pendingMusic;}
static bool Status(Backend& b){return b.p->pendingStatus;}
static bool Immerse(Backend& b){return b.p->pendingImmerse;}
static void SetScope(Backend&b,int mask){b.p->targetScope=mask;b.p->gpu.initialized=(mask&1)!=0;b.p->ram.initialized=(mask&2)!=0;}
static void SetCustomEnumeration(Backend&b,int kind,GetCountFn countFn,GetInfoFn infoFn){auto&api=kind==1?b.p->gpu:b.p->ram;api.count=countFn;api.info=infoFn;}
static bool RunEnumerate(Backend&b,int kind,std::wstring&error){return b.p->Enumerate(kind==1?b.p->gpu:b.p->ram,error);}
static void SetParked(Backend&b,int kind,bool parked){auto&api=kind==1?b.p->gpu:b.p->ram;api.parked=parked;api.initialized=!parked;}
static const std::vector<VendorDevice>& RawDevices(const Backend&b,int kind){return (kind==1?b.p->gpu:b.p->ram).devices;}
static std::vector<VendorDevice>& MutableRawDevices(Backend&b,int kind){return (kind==1?b.p->gpu:b.p->ram).devices;}
};
}
int main(){try{
 using namespace rgb;Backend b;BackendTestAccess::Prepare(b);Settings s{};s.synchronized=0;s.gpu.effect=s.ram.effect=1;s.gpu.red=200;s.gpu.green=0;s.gpu.blue=0;s.gpu.brightness=50;s.ram.red=0;s.ram.green=160;s.ram.blue=0;s.ram.brightness=100;
 std::wstring message;Check(b.Apply(s,message),"independent static apply");Check(published.colors[0][0].r==100&&published.colors[0][1].g==160,"GPU/RAM frames must independently contain chosen colors and brightness");
 Check(routes.size()==2&&routes[0].calcMode==3&&routes[1].channels[0].points[7].x==99&&routes[1].channels[0].points[7].y==1,"hardware writers must sample separate normalized rows");
 for(int effect:{2,3,4,5,6,7,8,10,11,13,14,15,16,17}){s.ram.effect=effect;Check(b.Apply(s,message),"all non-screen independent effects must be supported by our producer");}
 routes.clear();s.ram.effect=12;Check(!b.Apply(s,message)&&routes.empty(),"Razer rejected before routing");
 s.ram.effect=1;s.enabled=0;Check(b.Apply(s,message),"off apply");Check(published.colors[0][0].r==0&&published.colors[0][1].g==0,"off frame black");
 BackendTestAccess::Expire(b);b.Tick();Check(BackendTestAccess::GpuParked(b)&&!BackendTestAccess::RamParked(b)&&b.PollIntervalMs()==INFINITE,"GPU static/off writer parks while RAM writer stays open for keep-alive");Response r{};b.Describe(r);Check(r.deviceCount==2,"parked descriptors retained");
 s.enabled=1;gpuCount=-1;routes.clear();Check(!b.Apply(s,message)&&routes.empty()&&BackendTestAccess::GpuParked(b),"failed GPU resume rolls back cleanly");
 gpuCount=1;BackendTestAccess::SetParked(b,2,true);ramCount=-1;routes.clear();Check(!b.Apply(s,message)&&routes.empty()&&BackendTestAccess::Parked(b),"failed second resume rolls back new writers");b.Describe(r);Check(r.deviceCount==2,"rollback retains descriptions");
 ramCount=1;s.enabled=1;s.ram.effect=10;Check(b.Apply(s,message)&&b.PollIntervalMs()==33,"Music resumes a deterministic frame clock");
 EffectEngine engine;Settings x{};x.synchronized=0;x.gpu.effect=1;x.gpu.brightness=100;x.ram.effect=11;x.ram.musicRainbow=0;x.ram.brightness=100;x.ram.sensitivity=50;engine.Reset(0);
 for(int i=0;i<30;i++)engine.Render(x,(i+1)*.033,.02,50);
 auto quiet=engine.bridge.colors[0][1];Check(quiet.r>0&&quiet.r<x.ram.red,"quiet music must produce proportional light without a hard 50 percent threshold");
 x.ram.brightness=25;engine.Render(x,1.023,.02,50);auto dim=engine.bridge.colors[0][1];Check(dim.r<quiet.r/2,"music brightness independent of sensitivity");
 Check(EffectEngine::AudioLevel(.01,20)<EffectEngine::AudioLevel(.01,80),"sensitivity monotonically increases gain");
 x.ram.brightness=100;engine.Render(x,1.056,.02,50);auto peakQuiet=engine.bridge.colors[0][1];for(int i=1;i<=3;i++)engine.Render(x,1.056+i*.033,0,50);Check(engine.bridge.colors[0][1].r>peakQuiet.r*60/100,"music audio release matches smooth 240 ms LumaRGB decay");
 for(int i=0;i<100;i++)engine.Render(x,1.2+i*.033,0,50);Check(engine.bridge.colors[0][1].r==0,"silence decays to black");Check(engine.bridge.colors[0][0].r==x.gpu.red,"music never overwrites static GPU profile");
 x.synchronized=1;x.targetMask=7;x.global.effect=4;engine.Render(x,5,0,50);Check(engine.bridge.colors[25][0].r==engine.bridge.colors[25][1].r&&engine.pcb[75]==engine.bridge.colors[25][0].r,"linked GPU RAM PCB share the same phase");
 x.global.effect=1;x.global.brightness=0;engine.Render(x,6,0,50);Check(engine.bridge.colors[0][0].r==0&&engine.pcb[0]==0,"brightness zero is truly black");

 for(int effect:{10,11,14,15}){EffectEngine e;Settings v{};v.targetMask=7;v.global.effect=effect;v.global.brightness=100;v.global.sensitivity=50;e.Reset(0);for(int i=0;i<50;i++)e.Render(v,(i+1)*.033,.03,50);unsigned energy=0;for(auto z:e.pcb)energy+=z;Check(energy>0,"every Music pattern responds to quiet audio");}
 EffectEngine e1,e2;Settings v1{};v1.global.effect=10;v1.global.direction=0;auto v2=v1;v2.global.direction=1;e1.Reset(0);e2.Reset(0);for(int i=0;i<40;i++){e1.Render(v1,(i+1)*.033,.02,50);e2.Render(v2,(i+1)*.033,.02,50);}Check(e1.pcb==e2.pcb,"disabled Music direction must not affect output");
 for(int effect:{10,11,14,15}){
   EffectEngine music;Settings v{};v.targetMask=7;v.global.effect=effect;v.global.red=v.global.green=v.global.blue=255;v.global.brightness=100;v.global.sensitivity=50;v.global.musicRainbow=0;
   music.Reset(0);for(int i=0;i<50;i++)music.Render(v,(i+1)*.033,.03,50);
   unsigned whiteEnergy=0;for(int i=0;i<100;i++){auto c=music.bridge.colors[i][0];Check(c.r==c.g&&c.g==c.b,"single white Music must never introduce rainbow colors");Check(c.r==music.bridge.colors[i][1].r&&c.r==music.pcb[i*3],"linked Music reaches every selected output");whiteEnergy+=c.r;}
   Check(whiteEnergy>0,"single white Music responds to audio");
   v.global.green=v.global.blue=0;music.Render(v,1.683,.03,50);
   for(int i=0;i<100;i++){auto c=music.bridge.colors[i][0];Check(c.g==0&&c.b==0,"single selected red remains red for every Music pattern");}
   v.global.musicRainbow=1;music.Render(v,1.716,.03,50);bool chromatic=false;for(int i=0;i<100;i++){auto c=music.bridge.colors[i][0];chromatic|=c.g>0||c.b>0;}Check(chromatic,"rainbow mode colors all four Music patterns");
   v.pcb.enabled=0;music.Render(v,1.749,.03,50);unsigned gpuEnergy=0,boardEnergy=0;for(int i=0;i<100;i++){auto c=music.bridge.colors[i][0];gpuEnergy+=c.r+c.g+c.b;boardEnergy+=music.pcb[i*3]+music.pcb[i*3+1]+music.pcb[i*3+2];}Check(gpuEnergy>0&&boardEnergy==0,"PCB off leaves GPU RAM link active");
 }
 EffectEngine link;Settings joined{};joined.targetMask=3;joined.global.effect=4;joined.pcb.effect=2;link.Reset(0);for(int i=0;i<30;i++)link.Render(joined,(i+1)*.033,0,50);joined.targetMask=7;link.Render(joined,1.023,0,50);
 for(int i=0;i<100;i++){auto c=link.bridge.colors[i][0];Check(c.r==link.pcb[i*3]&&c.g==link.pcb[i*3+1]&&c.b==link.pcb[i*3+2],"rejoining a running link must adopt its current phase");}
 Settings gated{};gated.targetMask=7;gated.global.effect=1;gated.global.brightness=100;gated.pcb.enabled=0;b.SetMotherboardActive(true);Check(b.Apply(gated,message),"linked per-device power apply");ColorStrip board{};Check(b.ReadFrame(board),"read PCB frame");for(auto c:board)Check(c==0,"disabled PCB generated frame is black");Check(published.colors[0][0].r>0&&published.colors[0][1].r>0,"other linked devices stay enabled");
 routes.clear();gated.pcb.enabled=1;Check(b.Apply(gated,message)&&routes.empty(),"PCB-only power change must not reroute active GPU RAM writers");
 gated.targetMask=3;gated.pcb.effect=11;Check(b.Apply(gated,message)&&BackendTestAccess::Music(b),"independent connected PCB Music owns an audio producer");
 b.SetMotherboardActive(false);Check(b.Apply(gated,message)&&!BackendTestAccess::Music(b),"absent PCB must not start background audio capture");
 gated.gpu.enabled=gated.ram.enabled=gated.pcb.enabled=0;gated.strimer.mode=static_cast<uint32_t>(StrimerMode::Studio);gated.strimer.studio.enabled=0;b.SetMotherboardActive(true);
 for(int effect:{9,10,13}){gated.global.effect=effect;Check(b.Apply(gated,message),"disabled outputs accept inactive effect settings");Check(!BackendTestAccess::Music(b)&&!BackendTestAccess::Status(b)&&!BackendTestAccess::Immerse(b),"disabled outputs do not start audio temperature or screen producers");}
 BackendTestAccess::Expire(b);b.Tick();Check(BackendTestAccess::GpuParked(b)&&!BackendTestAccess::RamParked(b)&&b.PollIntervalMs()==INFINITE,"all individually disabled devices stop polling while GPU parks and RAM writer stays open");
 // Hub frame source remains independent from per-device LED power gates.
 Settings hub{};hub.targetMask=7;hub.moon.mode=2;hub.global.effect=16;hub.strimer.mode=static_cast<uint32_t>(StrimerMode::Studio);hub.strimer.studio.enabled=0;EffectEngine he;he.Reset(0);
 for(int i=0;i<30;i++)he.Render(hub,(i+1)*.033,0,50);
 for(int i=0;i<100;i++){auto c=he.bridge.colors[i][0];Check(c.r==he.moon[i*3]&&c.g==he.moon[i*3+1]&&c.b==he.moon[i*3+2],"hub chase must use the linked frame phase");}
 hub.gpu.enabled=hub.ram.enabled=hub.pcb.enabled=0;he.Render(hub,1.023,0,50);unsigned hubEnergy=0;for(auto c:he.moon)hubEnergy+=c;Check(hubEnergy>0,"other devices off must not blank the hub");
 b.SetMoonActive(true);hub.global.effect=11;hub.global.musicRainbow=0;hub.global.red=hub.global.green=hub.global.blue=255;
 Check(b.Apply(hub,message)&&BackendTestAccess::Music(b)&&b.PollIntervalMs()==33,"hub alone owns audio and dynamic frame producer");
 ColorStrip hf;Check(b.ReadMoonFrame(hf),"hub frame can be read independently of PCB");
 for(int i=0;i<50;i++)he.Render(hub,1.1+i*.033,.04,50);
 for(int i=0;i<100;i++)Check(he.moon[i*3]==he.moon[i*3+1]&&he.moon[i*3+1]==he.moon[i*3+2],"single-white Music stays white on hub");
 hub.moon.enabled=0;Check(b.Apply(hub,message)&&!BackendTestAccess::Music(b),"hub off releases otherwise idle audio producer");
 hub.moon.enabled=1;Check(b.Apply(hub,message)&&BackendTestAccess::Music(b),"hub audio producer resumes");b.SetMoonActive(false);Check(!BackendTestAccess::Music(b),"lost hub releases audio without depending on another Apply");BackendTestAccess::Expire(b);b.Tick();Check(b.PollIntervalMs()==INFINITE,"lost hub stops animation after hardware writers park");Check(b.Apply(hub,message)&&!BackendTestAccess::Music(b),"lost hub remains inactive after Apply");
 // Retired slot metadata cannot alter shared Luma Sync output or device power.
 Settings retired{};retired.moon.mode=2;retired.targetMask=3;retired.pcb.enabled=0;retired.global.effect=4;
 retired.moonRoute.gpuPort=retired.moonRoute.ramPort=1;retired.moonRoute.layoutValid=1;
 for(int i=0;i<10;i++){retired.moonRoute.leds[i]=10;retired.moonRoute.order[i]=9-i;}
 EffectEngine cleanEngine,legacyEngine;cleanEngine.Reset(0);legacyEngine.Reset(0);Settings clean=retired;clean.moonRoute={};
 legacyEngine.Render(retired,1.,0,50);cleanEngine.Render(clean,1.,0,50);
 Check(!memcmp(&legacyEngine.bridge,&cleanEngine.bridge,sizeof(BridgeFrame))&&legacyEngine.moon==cleanEngine.moon,"legacy hub-slot data cannot reroute RAM/GPU or Luma Sync");
 retired.moon.enabled=0;legacyEngine.Render(retired,1.033,0,50);
 unsigned rgbEnergy=0;for(const auto& row:legacyEngine.bridge.colors)rgbEnergy+=row[0].r+row[0].g+row[0].b+row[1].r+row[1].g+row[1].b;
 Check(rgbEnergy>0&&std::all_of(legacyEngine.moon.begin(),legacyEngine.moon.end(),[](auto c){return c==0;}),"turning the hub off leaves RAM/GPU independent");
 b.SetMoonActive(true);retired.moon.mode=4;retired.moon.perPort=2;retired.moon.preset.effect=2;
 Check(!b.Apply(retired,message),"retired PC Merge mode is rejected by the active producer");
 float f=.25f;Check(std::abs(AudioCapture::Decode(reinterpret_cast<uint8_t*>(&f),32,true)-.25f)<.0001,"float32 decoding");uint8_t pcm24[]={0,0,0xc0};Check(std::abs(AudioCapture::Decode(pcm24,24,false)+.5f)<.0001,"signed PCM24 decoding");
 std::cout<<"PASS: independent frames, per-device power, single/rainbow Music, link rejoin phase, idle producer gates, brightness, audio decoding, parking and rollback.\n";return 0;
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
