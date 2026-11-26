#pragma once
#include "lighting_dispatcher.h"
#include <atomic>

namespace hoshizora::runtime {
enum class SessionPhase {Ready,Active,StopRequested,StopPending,ReleasePending,Released,Unknown};
inline const char* PhaseName(SessionPhase p){switch(p){case SessionPhase::Ready:return "Ready";case SessionPhase::Active:return "Active";case SessionPhase::StopRequested:return "Stop Requested";case SessionPhase::StopPending:return "Stop Pending";case SessionPhase::ReleasePending:return "Release Pending";case SessionPhase::Released:return "Released";default:return "Unknown";}}
struct SessionTiming {
 SessionPhase phase=SessionPhase::Ready;
 uint64_t requestAcceptedMs=0,firstDispatchMs=0,transportCompletedMs=0,deadlineMs=0,deadlineArmedMs=0,deadlineReachedMs=0;
 uint64_t stopRequestedMs=0,offSubmittedMs=0,offCompletedMs=0,releaseRequestedMs=0,releaseCompletedMs=0;
 uint32_t durationMs=0,toleranceMs=250,mask=0;
 bool automatic=false,offAccepted=false,deadlineMet=false,releaseAcknowledged=false,resourcesReleased=false,workerExited=false,terminal=false;
};
// One existing effect producer plus one sleeping deadline supervisor only for
// explicitly timed static sessions. Neither depends on a window timer/message.
// SDK calls remain in bounded process IPC; process exit is NOT an optical OFF.
class LightingSession {
 LightingDispatcher dispatcher_;EffectRenderer renderer_;rgb::Settings settings_{};
 std::vector<DeviceRecord> records_;std::vector<std::shared_ptr<LightingAdapter>> adapters_;
 std::thread producer_,deadlineThread_;std::mutex mutex_,control_,timingMutex_;std::condition_variable wake_,deadlineWake_;
 std::atomic<bool> stop_{true},cancelDeadline_{false};uint64_t startedMs_=0;uint32_t mask_=0,inputs_=0;
 SessionTiming timing_{};bool releaseFinished_=false;
 static uint64_t Now(){return GetTickCount64();}
 static EffectId LegacyEffect(int id){EffectSelection value{};ReadLegacySelection(id,value);return value.id;}
 template<class F> void TimingUpdate(F f){std::lock_guard<std::mutex> lock(timingMutex_);f(timing_);}
 void Tick(){RenderInputs in;in.seconds=(Now()-startedMs_)/1000.0;in.available=inputs_;
  if(renderer_.Render(settings_,in))dispatcher_.Frame(renderer_.Strip(0),LegacyEffect(settings_.global.effect),in.available,settings_.global.musicRainbow!=0,mask_);
 }
 void StopProducer(){stop_=true;wake_.notify_all();if(producer_.joinable())producer_.join();}
 void JoinDeadline(){cancelDeadline_=true;deadlineWake_.notify_all();if(deadlineThread_.joinable())deadlineThread_.join();}
 void CloseOwnership(){
  if(releaseFinished_)return;
  TimingUpdate([](auto&t){t.phase=SessionPhase::ReleasePending;t.releaseRequestedMs=Now();});
  dispatcher_.Release();
  AdapterReleaseEvidence evidence{!adapters_.empty(),!adapters_.empty(),!adapters_.empty()};
  for(auto&a:adapters_){AdapterReleaseEvidence e;try{e=a->ReleaseOwnership();}catch(...){}
   evidence.acknowledged&=e.acknowledged;evidence.resourcesReleased&=e.resourcesReleased;evidence.workerExited&=e.workerExited;}
  dispatcher_.Shutdown();releaseFinished_=true;
  TimingUpdate([&](auto&t){t.releaseCompletedMs=Now();t.releaseAcknowledged=evidence.acknowledged;t.resourcesReleased=evidence.resourcesReleased;t.workerExited=evidence.workerExited;
   t.phase=evidence.acknowledged&&evidence.resourcesReleased&&evidence.workerExited?SessionPhase::Released:SessionPhase::Unknown;});
 }
 void FinishTimed(bool automatic){
  StopProducer();TimingUpdate([&](auto&t){t.automatic=automatic;t.phase=SessionPhase::StopRequested;t.stopRequestedMs=Now();});
  std::vector<unsigned> before;for(size_t i=0;i<records_.size();++i)before.push_back(dispatcher_.Inspect(i).accepted);
  bool accepted=dispatcher_.DeadlineOff(mask_);
  TimingUpdate([](auto&t){t.phase=SessionPhase::StopPending;});
  accepted=dispatcher_.WaitIdle(3000)&&accepted;
  uint64_t submitted=0,completed=0;
  for(size_t i=0;i<records_.size();++i)if(mask_&(1u<<i)){auto v=dispatcher_.Inspect(i);
   const bool offRecorded=v.accepted==before[i]+1&&!v.errors;accepted=accepted&&offRecorded;if(offRecorded){submitted=std::max(submitted,v.dispatchAtMs);completed=std::max(completed,v.state.submitted.timestampMs);}}
  TimingUpdate([&](auto&t){t.offAccepted=accepted;t.offSubmittedMs=submitted;t.offCompletedMs=completed;
   t.deadlineMet=automatic&&accepted&&submitted>=t.deadlineMs&&submitted-t.deadlineMs<=t.toleranceMs;});
  CloseOwnership();
  // Resources may be released successfully even when OFF is unknown/late.
  TimingUpdate([&](auto&t){if(!accepted||(automatic&&!t.deadlineMet))t.phase=SessionPhase::Unknown;t.terminal=true;});
 }
 void Supervise(unsigned duration){
  bool accepted=dispatcher_.WaitIdle(3000);uint64_t first=0,last=0;
  for(size_t i=0;i<records_.size();++i)if(mask_&(1u<<i)){auto v=dispatcher_.Inspect(i);accepted&=v.accepted>0&&!v.errors;
   if(!first||v.dispatchAtMs<first)first=v.dispatchAtMs;last=std::max(last,v.state.submitted.timestampMs);}
  {
   std::unique_lock<std::mutex> lock(timingMutex_);
   timing_.firstDispatchMs=first;timing_.transportCompletedMs=last;timing_.deadlineMs=accepted?last+duration:0;timing_.deadlineArmedMs=accepted?Now():0;
   // wait_for and GetTickCount64 need not have identical timer resolution.
   // Recheck the contract clock after every wake; never dispatch early.
   while(accepted&&!cancelDeadline_){const auto now=Now();if(now>=timing_.deadlineMs){timing_.deadlineReachedMs=now;break;}
    deadlineWake_.wait_for(lock,std::chrono::milliseconds(timing_.deadlineMs-now),[&]{return cancelDeadline_.load();});}
  }
  if(cancelDeadline_)return;
  std::lock_guard<std::mutex> control(control_);if(cancelDeadline_)return;
  FinishTimed(accepted);
 }
public:
 ~LightingSession(){Release();}
 bool Bind(const DeviceRecord&record,std::shared_ptr<LightingAdapter>adapter,const StateBinding&binding){
  if(!dispatcher_.Add(record,adapter,binding))return false;records_.push_back(record);adapters_.push_back(std::move(adapter));return true;
 }
 bool Open(){return !records_.empty()&&dispatcher_.Start();}
 size_t Size()const{return records_.size();}
 SessionTiming Timing(){std::lock_guard<std::mutex> lock(timingMutex_);return timing_;}
 // Deadline origin: last selected target's first accepted transport completion.
 // <=250 ms lateness to OFF dispatch is the published healthy-path contract.
 // No LED readback: these timestamps never represent optical transitions.
 bool Start(const rgb::Profile&profile,uint32_t mask,unsigned durationMs=0){
  std::lock_guard<std::mutex> control(control_);
  if(releaseFinished_||deadlineThread_.joinable()||(durationMs&&(durationMs>240000||profile.effect!=1)))return false;
  StopProducer();dispatcher_.StopEffect();if(!rgb::ValidProfile(profile))return false;bool any=false;
  for(size_t i=0;i<records_.size();++i)if(mask&(1u<<i)){auto p=PlanEffect(LegacyEffect(profile.effect),records_[i].lighting,inputs_,profile.musicRainbow!=0);if(p.support==Support::Unsupported)return false;any=true;}
  if(!any||!dispatcher_.Resume(mask))return false;
  settings_={};settings_.global=settings_.gpu=settings_.ram=settings_.pcb=profile;settings_.targetMask=7;settings_.synchronized=1;settings_.enabled=1;
  startedMs_=Now();mask_=mask;stop_=false;cancelDeadline_=false;
  TimingUpdate([&](auto&t){t={};t.phase=SessionPhase::Active;t.requestAcceptedMs=startedMs_;t.durationMs=durationMs;t.mask=mask;});
  Tick();unsigned hz=0;for(size_t i=0;i<records_.size();++i)if(mask&(1u<<i))hz=std::max(hz,PlanEffect(LegacyEffect(profile.effect),records_[i].lighting,inputs_,profile.musicRainbow!=0).updatesPerSecond);
  try{
   if(hz)producer_=std::thread([this,hz]{std::unique_lock<std::mutex> lock(mutex_);while(!wake_.wait_for(lock,std::chrono::milliseconds((1000+hz-1)/hz),[&]{return stop_.load();})){lock.unlock();Tick();lock.lock();}});
   if(durationMs)deadlineThread_=std::thread([this,durationMs]{Supervise(durationMs);});
  }catch(...){
   // Tick may already have submitted the approved static output. A failed
   // supervisor allocation must not leave that output without its OFF path.
   StopProducer();if(durationMs){dispatcher_.WaitIdle(3000);FinishTimed(false);}else dispatcher_.StopEffect();return false;
  }
  return true;
 }
 // Manual Stop stops generation immediately but retains an approved timed
 // OFF deadline; it cannot extend a timed session indefinitely.
 void Stop(){std::lock_guard<std::mutex> control(control_);StopProducer();dispatcher_.StopEffect();}
 bool Off(size_t i){return Explicit(1u<<i,false)!=0;}
 bool RestorePrevious(size_t i){return Explicit(1u<<i,true)!=0;}
 unsigned Explicit(uint32_t mask,bool restore){
  const bool timed=Timing().durationMs!=0;
  if(timed){if(restore||mask!=mask_)return 0;JoinDeadline();std::lock_guard<std::mutex> control(control_);if(releaseFinished_)return 0;FinishTimed(false);return Timing().offAccepted?1:0;}
  std::lock_guard<std::mutex> control(control_);StopProducer();dispatcher_.StopEffect();unsigned count=0;
  for(size_t i=0;i<records_.size();i++)if(mask&(1u<<i))count+=dispatcher_.Explicit(i,restore);return count;
 }
 void Cancel(){cancelDeadline_=true;deadlineWake_.notify_all();stop_=true;wake_.notify_all();dispatcher_.Cancel();}
 void Release(){JoinDeadline();std::lock_guard<std::mutex> control(control_);StopProducer();CloseOwnership();TimingUpdate([](auto&t){t.terminal=true;});}
 bool WaitIdle(unsigned ms=3000){return dispatcher_.WaitIdle(ms);}
 void OwnershipLost(size_t i){dispatcher_.OwnershipLost(i);}
 LightingDispatcher::View Inspect(size_t i)const{return dispatcher_.Inspect(i);}
};
}
