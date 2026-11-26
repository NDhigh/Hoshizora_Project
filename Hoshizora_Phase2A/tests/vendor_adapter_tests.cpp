#define main RetainedBackendMain
#include "backend_tests.cpp"
#undef main
#include "../src/vendor_lighting_adapter.h"
#include "../src/lighting_runtime.h"
#include "../src/lighting_dispatcher.h"
static bool BindVendorControllers(rgb::Backend&sdk,rgb::Response&r){sdk.Describe(r);return r.deviceCount<=32&&hoshizora::pilot::ValidateVendorControllerSet(r.devices,r.deviceCount);}
static hoshizora::SubmitResult SubmitVendorTarget(rgb::Backend&sdk,const rgb::Response&r,unsigned vendorMask,unsigned targetKind,const hoshizora::LightingOutput&out,std::wstring&why){return hoshizora::pilot::SubmitVendorControllers(sdk,r.devices,r.deviceCount,vendorMask,targetKind,out,why);}
int main(){using namespace hoshizora;using namespace hoshizora::pilot;using namespace rgb;unsigned n=0,f=0;auto check=[&](bool v,const char*name){++n;f+=!v;std::cout<<(v?"PASS ":"FAIL ")<<name<<'\n';};
 for(int kind:{1,2}){
  Backend b;BackendTestAccess::Prepare(b);BackendTestAccess::Scoped(b,kind);BackendTestAccess::AddSecond(b,kind);VendorLightingAdapter a(b,kind);runtime::LightingRuntime runtime;
  DeviceRecord d;d.deviceId=d.physicalId="SDK:controller-b";d.adapterId=a.AdapterId();d.adapterVersion="0.1.0";d.lighting=a.Capabilities();d.connection=ConnectionState::Available;d.ownsLighting=true;
  Profile p;p.effect=1;p.red=200;p.green=100;p.blue=50;p.brightness=50;routes.clear();auto preview=runtime.Route(p,d,a,false);
  check(preview.generated&&!preview.submitted&&routes.empty(),"production vendor bridge preview generates no SDK routes");
  auto denied=runtime.Route(p,d,a,true);check(!denied.submitted&&routes.empty(),"unarmed vendor adapter cannot submit");
  a.AuthorizeOnce(d.physicalId,1,"controller-b");auto applied=runtime.Route(p,d,a,true);
  check(applied.submitted&&routes.size()==1&&routes[0].index==1&&!strcmp(routes[0].id,"controller-b"),"only the selected RGB controller receives a retained SDK route");
  const auto color=published.colors[0][kind==1?0:1];check(color.r==100&&color.g==50&&color.b==25,"translated brightness is applied once, exact RGB frame preserved");
  check(routes[0].channels[0].points[0].y==(kind==1?0:1),"GPU/RAM frame row remains separate");
  check(applied.states.submitted.present&&!applied.states.confirmed.present&&applied.states.unknown,"SDK void return is transport evidence, never physical confirmation");
  runtime.Route(p,d,a,true);check(routes.size()==1,"one-shot authorization prevents duplicate writes");
  a.AuthorizeOnce(d.physicalId,0,"wrong-controller");auto wrong=runtime.Route(p,d,a,true);check(!wrong.submitted&&routes.size()==1,"stale or changed RGB controller identity refuses command");
  std::wstring why;Settings legacy;check(!b.Apply(legacy,why)&&routes.size()==1,"combined Apply cannot touch other targets in a scoped SDK session");
  p.effect=4;check(!runtime.Route(p,d,a,true).generated,"dynamic effects refuse a static-only vendor profile");
 }
 {Backend b;BackendTestAccess::Prepare(b);ramCount=0;check(BackendTestAccess::Enumerate(b,2,false)&&b.DescribeLightingEnumeration(2).rawCount==0&&b.DescribeLightingEnumeration(2).zeroChannelCount==0,"diagnostics distinguish SDK count zero from wrapper filtering");ramCount=1;check(BackendTestAccess::Enumerate(b,2,true)&&b.DescribeLightingEnumeration(2).rawCount==1&&b.DescribeLightingEnumeration(2).acceptedCount==0&&b.DescribeLightingEnumeration(2).zeroChannelCount==1,"diagnostics identify a controller filtered for zero LED channels");}
 // Lexar two-DIMM / multi-controller identity disambiguation & validation.
 {
  Backend b;BackendTestAccess::Prepare(b);BackendTestAccess::SetScope(b,2);BackendTestAccess::MutableRawDevices(b,1).clear();
  std::wstring why;Response reply{};LightingOutput out{OutputKind::RgbFrame,3,{12,34,56}};
  // 0 controllers
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 0;},[](int,VendorDevice*){});
  check(BackendTestAccess::RunEnumerate(b,2,why)&&!BindVendorControllers(b,reply)&&reply.deviceCount==0,"zero RAM controllers fail session binding cleanly without phantom targets");
  routes.clear();check(SubmitVendorTarget(b,reply,2,2,out,why)==SubmitResult::Failed&&routes.empty(),"zero RAM controllers reject static target submission");
  // 1 RAM controller with raw ID "DRAM"
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 1;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i;strcpy_s(d->name,"DRAM");strcpy_s(d->id,"DRAM");});
  reply={};routes.clear();
  check(BackendTestAccess::RunEnumerate(b,2,why)&&BindVendorControllers(b,reply)&&reply.deviceCount==1&&!strcmp(reply.devices[0].id,"DRAM")&&reply.devices[0].index==0,"single RAM controller preserves raw DRAM identity without suffix");
  check(SubmitVendorTarget(b,reply,2,2,out,why)==SubmitResult::Accepted&&routes.size()==1&&routes[0].index==0&&!strcmp(routes[0].id,"DRAM"),"single RAM controller routes static color with preserved raw DRAM ID");
  // 2 Lexar RAM controllers both exposing raw vendor ID "DRAM"
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 2;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i;strcpy_s(d->name,"DRAM");strcpy_s(d->id,"DRAM");});
  reply={};routes.clear();
  check(BackendTestAccess::RunEnumerate(b,2,why)&&BackendTestAccess::RawDevices(b,2).size()==2&&!strcmp(BackendTestAccess::RawDevices(b,2)[0].id,"DRAM")&&!strcmp(BackendTestAccess::RawDevices(b,2)[1].id,"DRAM"),"two-DIMM enumeration preserves exact raw DRAM IDs in backend storage");
  check(BindVendorControllers(b,reply)&&reply.deviceCount==2&&reply.devices[0].index==0&&!strcmp(reply.devices[0].id,"DRAM#0")&&reply.devices[1].index==1&&!strcmp(reply.devices[1].id,"DRAM#1"),"runtime server accepts two duplicate-raw-ID DRAM controllers via index-disambiguated logical IDs");
  check(SubmitVendorTarget(b,reply,2,2,out,why)==SubmitResult::Accepted&&routes.size()==2&&routes[0].index==0&&!strcmp(routes[0].id,"DRAM")&&routes[1].index==1&&!strcmp(routes[1].id,"DRAM"),"grouped static submit routes to both RAM controllers while passing exact raw DRAM ID to SDK");
  routes.clear();
  check(!b.ApplyStaticDevice(2,0,"DRAM",{1,2,3},why)&&!b.ApplyStaticDevice(2,0,"DRAM#1",{1,2,3},why)&&!b.ApplyStaticDevice(2,1,"DRAM#0",{1,2,3},why)&&routes.empty(),"ambiguous raw DRAM ID or mismatched controller index/logical ID is rejected without SDK write");
  VendorLightingAdapter adapter(b,2);runtime::LightingRuntime runtime;
  DeviceRecord d;d.deviceId=d.physicalId="sdk:2:DRAM#0:DRAM#1";d.adapterId=adapter.AdapterId();d.adapterVersion="0.2.0";d.lighting=adapter.Capabilities();d.connection=ConnectionState::Available;d.ownsLighting=true;
  Profile p;p.effect=1;p.red=80;p.green=160;p.blue=240;p.brightness=50;
  routes.clear();adapter.AuthorizeOnce(d.physicalId,1,"DRAM#1");auto secondOnly=runtime.Route(p,d,adapter,true);
  check(secondOnly.submitted&&routes.size()==1&&routes[0].index==1&&!strcmp(routes[0].id,"DRAM"),"VendorLightingAdapter disambiguates second DRAM controller and passes raw DRAM ID to SDK");
  // 4 RAM controllers with duplicate raw ID "DRAM"
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 4;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i;strcpy_s(d->name,"DRAM");strcpy_s(d->id,"DRAM");});
  reply={};routes.clear();
  check(BackendTestAccess::RunEnumerate(b,2,why)&&BindVendorControllers(b,reply)&&reply.deviceCount==4&&!strcmp(reply.devices[2].id,"DRAM#2")&&!strcmp(reply.devices[3].id,"DRAM#3"),"four RAM controllers disambiguate deterministically by controller index");
  check(SubmitVendorTarget(b,reply,2,2,out,why)==SubmitResult::Accepted&&routes.size()==4&&routes[3].index==3&&!strcmp(routes[3].id,"DRAM"),"four RAM controllers all receive static route with preserved raw DRAM ID");
  // Reordered enumeration (ordinal 0 -> index 1, ordinal 1 -> index 0), including parked resume
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 2;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=1-i;strcpy_s(d->name,"DRAM");strcpy_s(d->id,"DRAM");});
  reply={};routes.clear();
  check(BackendTestAccess::RunEnumerate(b,2,why)&&BindVendorControllers(b,reply)&&reply.deviceCount==2&&reply.devices[0].index==0&&!strcmp(reply.devices[0].id,"DRAM#0")&&reply.devices[1].index==1&&!strcmp(reply.devices[1].id,"DRAM#1"),"reordered SDK enumeration normalizes controller order and logical IDs by controller index");
  BackendTestAccess::SetParked(b,2,true);routes.clear();
  check(b.ApplyStaticDevice(2,1,"DRAM#1",{9,8,7},why)&&routes.size()==1&&routes[0].index==1&&!strcmp(routes[0].id,"DRAM"),"parked resume under reordered enumeration routes accurately to controller index 1 with raw DRAM ID");
  // Combined GPU + two-DIMM RAM session preserves single GPU identity
  BackendTestAccess::SetScope(b,3);
  BackendTestAccess::SetCustomEnumeration(b,1,[]{return 1;},[](int i,VendorDevice*d){*d=DeviceFor(1);d->index=i;strcpy_s(d->name,"Colorful GPU");strcpy_s(d->id,"GPU");});
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 2;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i;strcpy_s(d->name,"DRAM");strcpy_s(d->id,"DRAM");});
  reply={};routes.clear();
  check(BackendTestAccess::RunEnumerate(b,1,why)&&BackendTestAccess::RunEnumerate(b,2,why)&&BindVendorControllers(b,reply)&&reply.deviceCount==3&&!strcmp(reply.devices[0].id,"GPU")&&!strcmp(reply.devices[1].id,"DRAM#0")&&!strcmp(reply.devices[2].id,"DRAM#1"),"combined GPU+RAM session preserves single GPU raw ID while disambiguating two DRAM controllers");
  check(SubmitVendorTarget(b,reply,3,1,out,why)==SubmitResult::Accepted&&routes.size()==1&&routes[0].type==1&&!strcmp(routes[0].id,"GPU"),"combined session GPU target routes only to GPU with preserved ID");
  routes.clear();
  check(SubmitVendorTarget(b,reply,3,2,out,why)==SubmitResult::Accepted&&routes.size()==2&&routes[0].type==2&&routes[0].index==0&&!strcmp(routes[0].id,"DRAM")&&routes[1].type==2&&routes[1].index==1&&!strcmp(routes[1].id,"DRAM"),"combined session RAM target routes to both DRAM controllers with preserved raw ID");
  // Invalid indices, duplicate indices, empty IDs, and raw/logical collision rejection
  BackendTestAccess::SetScope(b,2);BackendTestAccess::MutableRawDevices(b,1).clear();
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 2;},[](int,VendorDevice*d){*d=DeviceFor(2);d->index=0;strcpy_s(d->id,"DRAM");});
  check(!BackendTestAccess::RunEnumerate(b,2,why)&&BackendTestAccess::RawDevices(b,2).empty(),"duplicate controller index from SDK is rejected and clears partial device list");
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 2;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i==0?-1:1;strcpy_s(d->id,"DRAM");});
  check(!BackendTestAccess::RunEnumerate(b,2,why)&&BackendTestAccess::RawDevices(b,2).empty(),"negative controller index from SDK is rejected");
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 2;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i==0?0:2;strcpy_s(d->id,"DRAM");});
  check(!BackendTestAccess::RunEnumerate(b,2,why)&&BackendTestAccess::RawDevices(b,2).empty(),"out-of-range controller index from SDK is rejected");
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 1;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i;d->id[0]=0;});
  reply={};check(BackendTestAccess::RunEnumerate(b,2,why)&&!BindVendorControllers(b,reply),"empty raw SDK controller ID is rejected by runtime server validation");
  BackendTestAccess::SetCustomEnumeration(b,2,[]{return 3;},[](int i,VendorDevice*d){*d=DeviceFor(2);d->index=i;strcpy_s(d->id,i<2?"DRAM":"DRAM#0");});
  reply={};check(BackendTestAccess::RunEnumerate(b,2,why)&&!BindVendorControllers(b,reply),"collision between disambiguated DRAM#0 and literal raw DRAM#0 is rejected");
  check(!b.ApplyStaticDevice(2,-1,"DRAM#0",{1,2,3},why)&&!b.ApplyStaticDevice(2,32,"DRAM#0",{1,2,3},why),"ApplyStaticDevice rejects out-of-bounds controller indices at entry");
  // Duplicate logical target rejection in DeviceRegistry and LightingDispatcher
  DeviceRegistry reg;check(reg.Add(d)==RegistryResult::Ok&&reg.Add(d)==RegistryResult::DuplicateIdentity,"DeviceRegistry rejects duplicate logical RAM group target");
  DeviceRecord dupPhysical=d;dupPhysical.deviceId="sdk:2:alternate";check(reg.Add(dupPhysical)==RegistryResult::OwnershipConflict,"DeviceRegistry rejects duplicate physical ownership target");
  struct DummyVendorAdapter final:LightingAdapter{const char*AdapterId()const override{return "hoshizora.lexar.static";}SubmitResult Submit(const DeviceRecord&,const LightingOutput&)override{return SubmitResult::Accepted;}};
  runtime::LightingDispatcher dispatcher;auto sink=std::make_shared<DummyVendorAdapter>();StateBinding binding{d.physicalId,d.adapterId,d.adapterVersion,"SDK:readback-unavailable",1};
  check(dispatcher.Add(d,sink,binding)&&!dispatcher.Add(d,sink,binding),"LightingDispatcher rejects duplicate logical target binding");
 }
 std::cout<<n<<" vendor bridge checks, "<<f<<" failures. Production backend methods with ABI stubs; no DLL load or physical I/O.\n";return f?1:0;
}
