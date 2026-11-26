#pragma once
#include "hoshizora_registry.h"
#include "lighting_state.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <vector>

namespace hoshizora::runtime {
inline uint64_t NowMs(){return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
inline const char* SupportName(Support s){return s==Support::Full?"FULL":s==Support::Adapted?"ADAPTED":"UNSUPPORTED";}
struct TraceEntry {uint64_t correlationId=0,sequence=0,timeMs=0;int device=-1;std::string stage,detail;};
struct RouteResult {
 uint64_t correlationId=0;EffectPlan plan{};LightingOutput output{};bool generated=false,submitted=false;
 SubmitResult result=SubmitResult::Unavailable;std::string detail;std::vector<TraceEntry> trace;
 LightingState states{};
};
struct DeviceView {
 DeviceRecord record;EffectPlan plan{};LightingOutput output{};
 LightingOutput previousOutput{};uint64_t connectionEpoch=1,outputEpoch=0,restoreEpoch=0;bool restoreAvailable=false;
 uint64_t commands=0,rejected=0,lastWriteMs=0,outputCorrelationId=0;bool selected=false,ready=false,conflict=false,armed=false;
 std::string error;
};
struct Snapshot {
 bool running=false,workerActive=false,syntheticInputs=true;
 uint64_t correlationId=0,renderedFrames=0,acceptedCommands=0,suppressedCommands=0,requestAcceptedCommands=0;
 EffectId effect=EffectId::Lighting;std::array<DeviceView,5> devices{};
 std::vector<TraceEntry> trace;size_t traceCount=0,queueBacklog=0;
};
// Only in-memory lighting sinks. No vendor DLL, service, HID or PWM access.
// Physical controller adapters retain their independent legacy implementation.
class LightingRuntime {
 mutable std::mutex mutex_;std::recursive_mutex lifecycle_;std::condition_variable wake_;std::thread worker_;
 Snapshot state_{};DeviceRegistry registry_;std::array<CommandScheduler,5> schedulers_{CommandScheduler{},CommandScheduler{},CommandScheduler{},CommandScheduler{},CommandScheduler{}};
 EffectRenderer renderer_;rgb::Settings settings_{};
 bool stopping_=false;uint64_t startMs_=0,nextId_=0,sequence_=0;
 static constexpr size_t TraceLimit=192;
 void Trace(int device,const char* stage,const std::string& detail){
  if(state_.trace.size()==TraceLimit)state_.trace.erase(state_.trace.begin()+32);
  state_.trace.push_back({state_.correlationId,++sequence_,NowMs(),device,stage,detail});state_.traceCount=state_.trace.size();
 }
 void RegistryRefresh(){registry_.Clear();for(const auto& d:state_.devices)registry_.Add(d.record);}
 void ReconcileActive(){
  if(!state_.running)return;
  for(const auto&d:state_.devices)if(d.selected&&d.armed&&d.ready&&!d.conflict&&d.record.ownsLighting&&d.record.connection==ConnectionState::Available&&d.plan.support!=Support::Unsupported)return;
  state_.running=false;Trace(-1,"RequestSuspended","No armed selected targets remain; explicit Start required");wake_.notify_all();
 }
 class MockSink final:public LightingAdapter {
  LightingRuntime& runtime_;size_t index_;
 public:
  MockSink(LightingRuntime& runtime,size_t index):runtime_(runtime),index_(index){}
  const char* AdapterId()const override{return "hoshizora.mock.lighting";}
  SubmitResult Submit(const DeviceRecord& record,const LightingOutput& out)override{
   auto& d=runtime_.state_.devices[index_];
   if(!d.ready||!d.armed||d.conflict||!record.ownsLighting||record.connection!=ConnectionState::Available)return SubmitResult::Unavailable;
   const bool rgb=Has(record.lighting,Rgb);
   if((rgb&&out.kind!=OutputKind::RgbFrame)||(!rgb&&out.kind==OutputKind::RgbFrame)||!out.count||out.count>out.bytes.size())return SubmitResult::Unsupported;
   uint64_t now=NowMs();unsigned hz=record.lighting.maxUpdatesPerSecond;
   // Adapter ceiling persists across effect switches; resetting an effect's
   // dedup scheduler cannot burst past the device's own communication limit.
   if(d.commands&&hz&&now-d.lastWriteMs<(1000u+hz-1)/hz)return SubmitResult::Unavailable;
   d.output=out;d.outputEpoch=d.connectionEpoch;d.outputCorrelationId=runtime_.state_.correlationId;++d.commands;d.lastWriteMs=now;++runtime_.state_.acceptedCommands;++runtime_.state_.requestAcceptedCommands;
   runtime_.Trace(static_cast<int>(index_),"AdapterSubmit","Validated lighting payload; in-memory sink");
   runtime_.Trace(static_cast<int>(index_),"MockOutput","Recorded output bytes; no physical device write");
   return SubmitResult::Accepted;
  }
 };
 void Tick(){
  if(!state_.running||stopping_)return;
  const uint64_t now=NowMs();RenderInputs input;input.seconds=(now-startMs_)/1000.0;
  ColorStrip screen{};
  if(state_.syntheticInputs){input.available=AudioInput|ScreenInput|SensorInput;input.rms=.35+.25*std::sin(input.seconds*3);input.temperature=55;
   for(size_t i=0;i<100;i++){screen[i*3]=static_cast<uint8_t>(i*255/99);screen[i*3+1]=64;screen[i*3+2]=180;}input.screen=&screen;}
  if(!renderer_.Render(settings_,input)){Trace(-1,"RenderRejected","Input or profile invalid; no output");state_.running=false;return;}
  ++state_.renderedFrames;auto frame=renderer_.Strip(0);Trace(-1,"EffectFrame","Legacy renderer reused unchanged");
  for(size_t i=0;i<state_.devices.size();i++){
   auto& d=state_.devices[i];if(!d.selected||!d.ready||!d.armed||d.conflict||!d.record.ownsLighting||d.record.connection!=ConnectionState::Available||d.plan.support==Support::Unsupported)continue;
   const auto* registered=registry_.At(i);if(!registered||registered->deviceId!=d.record.deviceId||!registered->ownsLighting)continue;
   LightingOutput output;if(!TranslateFrame(frame,registered->lighting,d.plan,output))continue;
   Trace(static_cast<int>(i),"CapabilityTranslate",SupportName(d.plan.support));Trace(static_cast<int>(i),"RegistryResolve",registered->deviceId);
   MockSink sink(*this,i);auto result=SubmitPlanned(*registered,d.plan,sink,schedulers_[i],output,now);
   if(result!=SubmitResult::Accepted)++state_.suppressedCommands;
  }
 }
 bool NeedsTicks()const{
  for(size_t i=0;i<state_.devices.size();i++){const auto& d=state_.devices[i];if(d.selected&&d.ready&&d.armed&&!d.conflict&&d.record.ownsLighting&&d.record.connection==ConnectionState::Available&&d.plan.execution==Execution::Host&&d.plan.support!=Support::Unsupported&&(d.plan.updatesPerSecond||!schedulers_[i].HasCommitted()))return true;}
  return false;
 }
 void Worker(){std::unique_lock<std::mutex> lock(mutex_);while(!stopping_&&state_.running&&NeedsTicks()){
   unsigned hz=0;for(const auto&d:state_.devices)if(d.selected&&d.record.ownsLighting)hz=std::max(hz,d.plan.updatesPerSecond);
   wake_.wait_for(lock,std::chrono::milliseconds(hz?(1000+hz-1)/hz:34),[&]{return stopping_;});if(stopping_)break;Tick();
  }state_.workerActive=false;Trace(-1,"WorkerExit","No pending worker callbacks");}
 void Configure(){
  for(size_t i=0;i<5;i++){auto& d=state_.devices[i];d.record.deviceId="mock:"+std::to_string(i);d.record.physicalId=d.record.deviceId;d.record.adapterId="hoshizora.mock.lighting";d.record.evidence=EvidenceLevel::MockVerified;d.record.connection=ConnectionState::Available;d.ready=true;}
  auto& a=state_.devices[0];a.record.name="Mock A / single RGB";a.record.lighting.flags=OnOff|BrightnessContinuous|SingleColor|Rgb;a.record.lighting.zones=1;a.record.lighting.maxUpdatesPerSecond=30;
  auto& b=state_.devices[1];b.record.name="Mock B / white dimmer";b.record.lighting.flags=OnOff|BrightnessDiscrete;b.record.lighting.zones=1;b.record.lighting.maxUpdatesPerSecond=10;b.record.lighting.stepCount=5;b.record.lighting.brightnessSteps={0,64,128,192,255,0,0,0};
  auto& c=state_.devices[2];c.record.name="Mock C / 8 RGB zones";c.record.lighting.flags=OnOff|BrightnessContinuous|MultiZoneRGB|Rgb;c.record.lighting.zones=8;c.record.lighting.maxUpdatesPerSecond=30;
  auto& d=state_.devices[3];d.record.name="Mock D / unsupported";d.record.connection=ConnectionState::DetectedUnsupported;d.ready=false;d.error="No lighting adapter available";
  auto& e=state_.devices[4];e.record.name="Mock E / busy RGB";e.record.lighting=a.record.lighting;e.record.connection=ConnectionState::Busy;e.conflict=true;e.error="Owned by another mock controller";
  RegistryRefresh();
 }
public:
 LightingRuntime(){state_.trace.reserve(TraceLimit);Configure();}
 ~LightingRuntime(){Stop();}
 LightingRuntime(const LightingRuntime&)=delete;LightingRuntime&operator=(const LightingRuntime&)=delete;
 uint64_t Start(const rgb::Profile& profile,uint32_t targetMask=7,bool syntheticInputs=true){
  std::lock_guard<std::recursive_mutex> lifecycle(lifecycle_);
  Stop();std::lock_guard<std::mutex> lock(mutex_);EffectSelection selection;if(!ReadLegacySelection(profile.effect,selection))return 0;
  settings_={};settings_.global=profile;settings_.gpu=profile;settings_.targetMask=1;settings_.synchronized=1;settings_.enabled=1;
  if(!rgb::ValidSettings(settings_))return 0;
  stopping_=false;state_.correlationId=++nextId_;state_.requestAcceptedCommands=0;state_.effect=selection.id;state_.syntheticInputs=syntheticInputs;state_.running=true;state_.trace.clear();state_.traceCount=0;startMs_=NowMs();renderer_.Reset(0);
  for(auto&d:state_.devices){d.previousOutput=d.output;d.restoreEpoch=d.connectionEpoch;d.restoreAvailable=d.commands&&d.outputEpoch==d.connectionEpoch&&d.record.connection==ConnectionState::Available&&!d.conflict;}
  Trace(-1,"ApplicationRequest","Lighting Studio mock request");
  for(size_t i=0;i<5;i++){auto& d=state_.devices[i];d.selected=(targetMask&(1u<<i))!=0;d.plan=PlanEffect(selection.id,d.record.lighting,syntheticInputs?AudioInput|ScreenInput|SensorInput:NoInput,profile.musicRainbow!=0);schedulers_[i].Reset();d.record.ownsLighting=d.selected&&d.ready&&!d.conflict&&d.record.connection==ConnectionState::Available&&d.plan.support!=Support::Unsupported;d.error=d.conflict?"Ownership conflict":!d.ready?"Adapter unavailable":d.plan.support==Support::Unsupported?d.plan.reason:"";Trace(static_cast<int>(i),"Plan",d.selected?(d.error.empty()?d.plan.reason:d.error):"Not selected");}
  bool eligible=false;for(auto&d:state_.devices){d.armed=d.record.ownsLighting;eligible|=d.armed;}RegistryRefresh();
  if(!eligible){state_.running=false;Trace(-1,"RequestRejected","No eligible selected lighting target");return state_.correlationId;}
  Tick();if(NeedsTicks()){
   try{state_.workerActive=true;worker_=std::thread([this]{Worker();});}catch(...){state_.workerActive=false;state_.running=false;for(auto&d:state_.devices)d.record.ownsLighting=false;RegistryRefresh();Trace(-1,"WorkerFailure","Could not start mock worker");return 0;}
  }return state_.correlationId;
 }
 void StopEffect(){
  std::lock_guard<std::recursive_mutex> lifecycle(lifecycle_);
  {std::lock_guard<std::mutex> lock(mutex_);stopping_=true;state_.running=false;wake_.notify_all();}
  if(worker_.joinable())worker_.join();
  std::lock_guard<std::mutex> lock(mutex_);state_.workerActive=false;for(auto&d:state_.devices)d.armed=false;if(state_.correlationId)Trace(-1,"StopEffect","Worker joined; output frozen; ownership retained; no OFF or restore command");
 }
 void Stop(){
  std::lock_guard<std::recursive_mutex> lifecycle(lifecycle_);StopEffect();std::lock_guard<std::mutex> lock(mutex_);
  for(auto&d:state_.devices){d.record.ownsLighting=false;d.armed=false;}RegistryRefresh();if(state_.correlationId)Trace(-1,"Stop","Legacy combined stop/release; no lighting write");
 }
 void ReleaseControl(){Stop();std::lock_guard<std::mutex> lock(mutex_);for(auto&d:state_.devices)d.restoreAvailable=false;Trace(-1,"ReleaseControl","Control released; previous snapshot no longer eligible");}
 unsigned SetStaticState(uint32_t mask,bool restore){
  std::lock_guard<std::recursive_mutex> lifecycle(lifecycle_);StopEffect();std::lock_guard<std::mutex> lock(mutex_);unsigned accepted=0;
  for(size_t i=0;i<state_.devices.size();i++){auto&d=state_.devices[i];if(!(mask&(1u<<i))||!d.record.ownsLighting||!d.ready||d.conflict||d.record.connection!=ConnectionState::Available)continue;
   LightingOutput output;if(restore){if(!d.restoreAvailable||d.restoreEpoch!=d.connectionEpoch){d.error="RESTORE_UNAVAILABLE: no valid previous mock output for this connection";continue;}output=d.previousOutput;}
   else{ColorStrip black{};EffectPlan off{Support::Full,Execution::Host,0,"Explicit OFF"};if(!TranslateFrame(black,d.record.lighting,off,output))continue;}
   d.armed=true;MockSink sink(*this,i);auto result=sink.Submit(d.record,output);d.armed=false;
   if(result==SubmitResult::Accepted){++accepted;d.error.clear();Trace((int)i,restore?"RestoreKnownMockOutput":"TurnOff",restore?"Previous in-memory output restored; not hardware readback":"Explicit zero lighting output; not restore");}
   else d.error="Operation not accepted; no automatic retry";
  }return accepted;
 }
 void SetConnected(size_t i,bool connected){std::lock_guard<std::mutex> lock(mutex_);if(i>=5)return;auto&d=state_.devices[i];++d.connectionEpoch;d.restoreAvailable=false;d.record.ownsLighting=false;d.armed=false;d.record.connection=!connected?ConnectionState::Disconnected:i==3?ConnectionState::DetectedUnsupported:d.conflict?ConnectionState::Busy:ConnectionState::Available;d.error=connected?"Reconnected; explicit Start required":"Disconnected; output frozen";RegistryRefresh();ReconcileActive();Trace(static_cast<int>(i),connected?"Reconnect":"Disconnect",d.error);wake_.notify_all();}
 bool SetClaim(size_t i,bool own){std::lock_guard<std::mutex> lock(mutex_);if(i>=5)return false;auto&d=state_.devices[i];if(own&&(d.conflict||!d.ready||d.record.connection!=ConnectionState::Available))return false;RegistryRefresh();if(!registry_.SetOwnership(i,own))return false;d.record.ownsLighting=own;if(!own)d.armed=false;ReconcileActive();Trace(static_cast<int>(i),own?"Claim":"Release","Mock ownership only; Start required to restart exited worker");return true;}
 void SetConflict(size_t i,bool conflict){std::lock_guard<std::mutex> lock(mutex_);if(i>=5)return;auto&d=state_.devices[i];++d.connectionEpoch;d.restoreAvailable=false;d.conflict=conflict;d.record.ownsLighting=false;d.armed=false;if(d.record.connection!=ConnectionState::Disconnected)d.record.connection=conflict?ConnectionState::Busy:i==3?ConnectionState::DetectedUnsupported:ConnectionState::Available;d.error=conflict?"Ownership conflict":"Conflict cleared; Start required";RegistryRefresh();ReconcileActive();Trace(static_cast<int>(i),"OwnershipChanged",d.error);}
 Snapshot Inspect()const{std::lock_guard<std::mutex> lock(mutex_);return state_;}
 // Manufacturer-independent one-shot route, shared by physical adapter bridges
 // and additional protocol adapters. Continuous mock rendering stays unchanged.
 RouteResult Route(const rgb::Profile& profile,const DeviceRecord& device,LightingAdapter& adapter,bool submit,const RenderInputs& inputs={}){
  RouteResult r;{std::lock_guard<std::mutex> lock(mutex_);r.correlationId=++nextId_;}
  adapter.BeginRequest(r.correlationId);
  auto stage=[&](const char* name,const std::string&detail){r.trace.push_back({r.correlationId,r.trace.size()+1,NowMs(),0,name,detail});};
  stage("ApplicationRequest",submit?"Explicit adapter submission":"Adapter command preview; no ownership or writes");
  EffectSelection selected;if(!ReadLegacySelection(profile.effect,selected)){r.detail="Unknown effect identity";return r;}
  r.plan=PlanEffect(selected.id,device.lighting,inputs.available,profile.musicRainbow!=0);stage("CapabilityPlan",r.plan.reason);
  if(r.plan.support==Support::Unsupported||r.plan.execution!=Execution::Host){r.detail=r.plan.reason;return r;}
  DeviceRegistry registry;if(registry.Add(device)!=RegistryResult::Ok){r.detail="Device registry rejected identity/capability";return r;}
  const auto* bound=registry.At(0);if(!bound||bound->adapterId!=adapter.AdapterId()){r.detail="Adapter binding mismatch";return r;}stage("RegistryResolve",bound->deviceId);
  rgb::Settings settings;settings.global=settings.gpu=settings.ram=settings.pcb=profile;settings.targetMask=7;settings.synchronized=1;settings.enabled=1;
  EffectRenderer renderer;if(!renderer.Render(settings,inputs)){r.detail="Invalid request or required input unavailable";return r;}stage("EffectFrame","Unchanged HOSHIZORA renderer");
  if(!TranslateFrame(renderer.Strip(0),bound->lighting,r.plan,r.output)){r.detail="Capability translation failed";return r;}r.generated=true;stage("CapabilityTranslate","Command generated from declared capability; verification level remains independent");
  if(!submit){r.result=adapter.Preview(*bound,r.output,r.detail)?SubmitResult::Accepted:SubmitResult::Unsupported;stage("AdapterPreview",r.detail);return r;}
  if(bound->connection!=ConnectionState::Available||!bound->ownsLighting){r.detail="Device readiness or exclusive ownership not established";return r;}
  LightingStateLedger ledger;StateBinding binding{bound->physicalId,bound->adapterId,bound->adapterVersion.empty()?"unversioned":bound->adapterVersion,"",r.correlationId};ledger.Begin(binding);
  const auto sequence=ledger.Request(r.output,NowMs());ledger.Planned(sequence,r.output,NowMs());
  CommandScheduler scheduler;r.result=SubmitPlanned(*bound,r.plan,adapter,scheduler,r.output,NowMs());r.submitted=r.result==SubmitResult::Accepted;
  ledger.Submitted(sequence,r.result,NowMs());r.states=ledger.Inspect();
  r.detail=r.submitted?"Adapter accepted the submission; optical confirmation is separate":"Adapter rejected or failed the submission";stage("AdapterResult",r.detail);return r;
 }
};
}
