#pragma once
#include "lighting_state.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <vector>
#include <memory>

namespace hoshizora::runtime {
// Small dispatch extension, not a second effect engine. The caller supplies
// one rendered logical frame/timestamp; each target translates independently.
// Two fixed worker slots, at most one latest pending frame per target.
class LightingDispatcher {
 static constexpr size_t MaxTargets=32,WorkerCount=2;
 struct Target {
  DeviceRecord record;std::shared_ptr<LightingAdapter> adapter;EffectPlan plan{};
  CommandScheduler scheduler;LightingOutput pending{};bool queued=false,inFlight=false,armed=false,urgent=false;
  uint64_t lastAttempt=0,epoch=0;unsigned attempts=0,accepted=0,coalesced=0,errors=0;
  StateBinding binding;RestoreLevel pendingRestore=RestoreLevel::Unavailable;bool paused=false;
  LightingStateLedger ledger;
 };
 std::vector<Target> targets_;std::array<std::thread,WorkerCount> workers_;
 mutable std::mutex mutex_;std::condition_variable wake_,drained_;bool exiting_=false,started_=false;size_t cursor_=0;
 static uint64_t Now(){return GetTickCount64();}
 void Worker(){
  std::unique_lock<std::mutex> lock(mutex_);
  while(!exiting_){
   size_t chosen=targets_.size();uint64_t delay=1000,now=Now();bool waitingForRate=false;
   for(size_t j=0;j<targets_.size();j++){
    size_t i=(cursor_+j)%targets_.size();auto&t=targets_[i];if(!t.armed||!t.queued||t.inFlight)continue;
    unsigned hz=t.record.lighting.maxUpdatesPerSecond;const uint64_t interval=hz?(1000u+hz-1)/hz:0;
    if(!t.urgent&&t.attempts&&interval&&now-t.lastAttempt<interval){waitingForRate=true;delay=std::min(delay,interval-(now-t.lastAttempt));continue;}
    chosen=i;break;
   }
   if(chosen==targets_.size()){if(waitingForRate)wake_.wait_for(lock,std::chrono::milliseconds(delay));else wake_.wait(lock);continue;}
   cursor_=(chosen+1)%targets_.size();auto&t=targets_[chosen];LightingOutput payload;
   t.queued=false;t.urgent=false;
   auto caps=t.record.lighting;caps.maxUpdatesPerSecond=std::min(caps.maxUpdatesPerSecond,t.plan.updatesPerSecond);
   if(!t.scheduler.Prepare(t.pending,caps,now,payload)){++t.coalesced;drained_.notify_all();continue;}
   const auto generation=t.epoch;const auto restoration=t.pendingRestore;t.pendingRestore=RestoreLevel::Unavailable;auto record=t.record;auto adapter=t.adapter;t.inFlight=true;t.lastAttempt=now;++t.attempts;
   const auto request=t.ledger.Request(payload,now);t.ledger.Planned(request,payload,now);
   lock.unlock();SubmitResult result=SubmitResult::Failed;uint64_t reportedCompletion=0;
   try{adapter->BeginRequest(request);result=adapter->Submit(record,payload);if(result==SubmitResult::Accepted)reportedCompletion=adapter->LastTransportCompletedMs();}catch(...){result=SubmitResult::Failed;}
   const auto returnedAt=Now();
   // Worker timestamps share this host's GetTickCount64 clock. Reject stale or
   // future values; adapters without this evidence keep their return boundary.
   const auto completedAt=reportedCompletion>=now&&reportedCompletion<=returnedAt?reportedCompletion:returnedAt;
   lock.lock();auto&completed=targets_[chosen];completed.inFlight=false;
   if(completed.epoch==generation){
    completed.ledger.Submitted(request,result,completedAt);
    if(result==SubmitResult::Accepted){++completed.accepted;completed.scheduler.Commit(payload,now);}
    else {++completed.errors;completed.armed=false;completed.queued=false;completed.ledger.Invalidate();}
    if(restoration!=RestoreLevel::Unavailable)completed.ledger.RestoreCompleted(restoration,result==SubmitResult::Accepted,false);
   }
   drained_.notify_all();wake_.notify_all();
  }
 }
public:
 struct View {bool armed=false,queued=false,inFlight=false;unsigned attempts=0,accepted=0,coalesced=0,errors=0;LightingState state{};EffectPlan plan{};bool restoreAvailable=false;uint64_t dispatchAtMs=0;};
 ~LightingDispatcher(){Shutdown();}
 bool Add(const DeviceRecord&record,std::shared_ptr<LightingAdapter>adapter,const StateBinding&binding){
  std::lock_guard<std::mutex> lock(mutex_);if(started_||targets_.size()==MaxTargets||!adapter||record.adapterId!=adapter->AdapterId()||!record.ownsLighting||record.connection!=ConnectionState::Available)return false;
  DeviceRegistry registry;for(const auto&t:targets_)if(registry.Add(t.record)!=RegistryResult::Ok)return false;
  if(registry.Add(record)!=RegistryResult::Ok||binding.physicalId!=record.physicalId||binding.adapterId!=record.adapterId)return false;
  Target t;t.record=record;t.adapter=std::move(adapter);if(!t.ledger.Begin(binding))return false;t.binding=binding;t.epoch=binding.ownershipEpoch;t.armed=true;targets_.push_back(std::move(t));return true;
 }
 bool Start(){
  std::unique_lock<std::mutex> lock(mutex_);if(started_||targets_.empty())return false;started_=true;exiting_=false;
  try{for(auto&w:workers_)w=std::thread([this]{Worker();});}catch(...){exiting_=true;wake_.notify_all();lock.unlock();for(auto&w:workers_)if(w.joinable())w.join();lock.lock();started_=false;return false;}
  return true;
 }
 // No generation or transport in the GUI. Called by an existing producer.
 size_t Frame(const ColorStrip&frame,EffectId effect,uint32_t inputs,bool rainbow=true,uint32_t mask=0xffffffffu){
  std::lock_guard<std::mutex> lock(mutex_);if(!started_||exiting_)return 0;size_t count=0;
  for(size_t i=0;i<targets_.size();++i){auto&t=targets_[i];if(!(mask&(1u<<i))||!t.armed)continue;t.plan=PlanEffect(effect,t.record.lighting,inputs,rainbow);
   LightingOutput output;if(!TranslateFrame(frame,t.record.lighting,t.plan,output)){t.queued=false;continue;}
   if(t.queued)++t.coalesced;t.pending=output;t.pendingRestore=RestoreLevel::Unavailable;t.queued=true;t.ledger.StartEffect();++count;
  }wake_.notify_all();return count;
 }
 bool WaitIdle(unsigned timeoutMs=3000){
  std::unique_lock<std::mutex> lock(mutex_);return drained_.wait_for(lock,std::chrono::milliseconds(timeoutMs),[&]{for(const auto&t:targets_)if(t.queued||t.inFlight)return false;return true;});
 }
 // The runtime producer has already stopped. Replace any pending frame with
 // the approved OFF and bypass effect rate limiting; never queue a retry.
 bool DeadlineOff(uint32_t mask){
  std::unique_lock<std::mutex> lock(mutex_);if(!started_||exiting_)return false;bool all=true;
  for(size_t i=0;i<targets_.size();++i){auto&t=targets_[i];t.queued=false;t.armed=false;t.ledger.StopEffect();
   if(!(mask&(1u<<i)))continue;
   if(!t.record.ownsLighting||t.errors||t.inFlight){all=false;continue;}
   LightingOutput output;if(!t.ledger.OffPlan(t.record.lighting,output)){all=false;continue;}
   if(t.paused){auto adapter=t.adapter;auto epoch=t.epoch;lock.unlock();bool resumed=adapter->ResumeEffect();lock.lock();
    if(!resumed||epoch!=t.epoch){all=false;t.record.ownsLighting=false;t.ledger.Release();++t.errors;continue;}}
   t.paused=false;t.pending=output;t.pendingRestore=RestoreLevel::Unavailable;t.scheduler.Reset();
   t.plan={Support::Full,Execution::Host,0,"Approved automatic OFF deadline"};t.urgent=t.queued=t.armed=true;
  }wake_.notify_all();return all;
 }
 bool Resume(uint32_t mask=0xffffffffu){
  std::unique_lock<std::mutex> lock(mutex_);if(!started_||exiting_)return false;
  bool any=false;for(size_t i=0;i<targets_.size();++i){auto&t=targets_[i];if(t.inFlight||t.queued)return false;if((mask&(1u<<i))&&t.record.ownsLighting&&!t.errors){
    auto adapter=t.adapter;auto epoch=t.epoch;lock.unlock();bool ok=adapter->ResumeEffect();lock.lock();
    if(!ok||epoch!=t.epoch){t.armed=false;t.record.ownsLighting=false;t.ledger.Release();if(!t.errors)++t.errors;continue;}
    t.paused=false;t.armed=true;t.scheduler.Reset();any=true;
   }}
  return any;
 }
 // Explicit host-cache replay, never a claim to restore firmware state.
 // The caller must obtain user intent for replay. Identity/lease is unchanged.
 bool Explicit(size_t i,bool restore){
  std::unique_lock<std::mutex> lock(mutex_);if(i>=targets_.size()||!started_||exiting_)return false;
  auto&t=targets_[i];if(!t.record.ownsLighting||t.inFlight||t.queued||t.errors)return false;
  LightingOutput output;RestoreLevel restoration=RestoreLevel::Unavailable;
  if(restore){if(!t.ledger.HostReplayPlan(t.binding,Now(),true,output,restoration))return false;}
  else if(!t.ledger.OffPlan(t.record.lighting,output))return false;
  auto adapter=t.adapter;auto epoch=t.epoch;lock.unlock();bool resumed=adapter->ResumeEffect();lock.lock();
  if(!resumed||epoch!=t.epoch){t.record.ownsLighting=false;t.ledger.Release();if(!t.errors)++t.errors;return false;}t.paused=false;
  t.pending=output;t.pendingRestore=restoration;t.scheduler.Reset();t.plan={Support::Full,Execution::Host,0,restore?"Replay previous host output; physical state unconfirmed":"Explicit OFF"};
  t.armed=true;t.queued=true;wake_.notify_all();return true;
 }
 void Cancel(){
  std::vector<std::shared_ptr<LightingAdapter>> adapters;{std::lock_guard<std::mutex> lock(mutex_);for(auto&t:targets_){++t.epoch;t.armed=false;t.queued=false;t.record.ownsLighting=false;t.ledger.Release();if(t.inFlight&&!t.errors)++t.errors;adapters.push_back(t.adapter);}}
  for(auto&a:adapters)a->Cancel();wake_.notify_all();drained_.notify_all();
 }
 void StopEffect(){
  std::unique_lock<std::mutex> lock(mutex_);for(auto&t:targets_){t.armed=false;t.queued=false;t.ledger.StopEffect();}
  // A transport already entered may complete. On return no command is in flight
  // and no queued callback can issue another command. No OFF/restore is sent.
  auto idle=[&]{for(const auto&t:targets_)if(t.inFlight)return false;return true;};
  if(!drained_.wait_for(lock,std::chrono::milliseconds(3500),idle)){lock.unlock();Cancel();lock.lock();drained_.wait(lock,idle);}
  for(auto&t:targets_)if(!t.paused&&t.record.ownsLighting){auto adapter=t.adapter;t.paused=true;lock.unlock();bool ok=adapter->StopEffect();lock.lock();if(!ok){t.record.ownsLighting=false;t.ledger.Release();if(!t.errors)++t.errors;}}
 }
 void OwnershipLost(size_t i){
  std::unique_lock<std::mutex> lock(mutex_);if(i>=targets_.size())return;
  auto&t=targets_[i];t.armed=false;t.queued=false;++t.epoch;
  drained_.wait(lock,[&]{return !targets_[i].inFlight;});t.record.ownsLighting=false;t.ledger.Release();
 }
 void Release(){StopEffect();std::lock_guard<std::mutex> lock(mutex_);for(auto&t:targets_){t.record.ownsLighting=false;t.ledger.Release();}}
 View Inspect(size_t i)const{std::lock_guard<std::mutex> lock(mutex_);if(i>=targets_.size())return {};const auto&t=targets_[i];return {t.armed,t.queued,t.inFlight,t.attempts,t.accepted,t.coalesced,t.errors,t.ledger.Inspect(),t.plan,t.ledger.HostReplayAvailable(Now())&&t.record.ownsLighting&&!t.errors,t.lastAttempt};}
 void Shutdown(){
  StopEffect();
  {std::lock_guard<std::mutex> lock(mutex_);exiting_=true;for(auto&t:targets_){t.armed=false;t.queued=false;}wake_.notify_all();}
  for(auto&w:workers_)if(w.joinable())w.join();std::lock_guard<std::mutex> lock(mutex_);for(auto&t:targets_)t.ledger.Release();started_=false;
 }
};
}
