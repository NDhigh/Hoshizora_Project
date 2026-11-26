#pragma once
#include "pilot_channel.h"
#include <memory>
namespace hoshizora::runtime {
class WorkerAdapter final:public LightingAdapter {
 std::shared_ptr<pilot::Client> client_;pilot::Request request_;
 mutable std::mutex mutex_;pilot::Reply reply_{};bool failed_=false;uint64_t lastTransportCompletedMs_=0;
public:
 WorkerAdapter(std::shared_ptr<pilot::Client>client,pilot::Request request):client_(std::move(client)),request_(request){}
 const char*AdapterId()const override{return request_.adapter;}
 void BeginRequest(uint64_t id)override{std::lock_guard<std::mutex> lock(mutex_);request_.correlation=id;lastTransportCompletedMs_=0;}
 uint64_t LastTransportCompletedMs()const override{std::lock_guard<std::mutex> lock(mutex_);return lastTransportCompletedMs_;}
 void Cancel()override{client_->Abort();}
 bool Control(pilot::Operation operation){
   std::lock_guard<std::mutex> lock(mutex_);if(client_->TerminalReply(reply_)){failed_=true;return false;}if(failed_)return false;auto q=request_;q.operation=operation;++q.correlation;pilot::Reply next;
  if(!client_->Exchange(q,next)||!next.ok){failed_=true;reply_.ok=false;reply_.owns=false;reply_.evidence=pilot::Evidence::Unknown;return false;}reply_=next;return true;
 }
 bool StopEffect()override{return Control(pilot::Operation::Stop);}
 bool ResumeEffect()override{return Control(pilot::Operation::Resume);}
 AdapterReleaseEvidence ReleaseOwnership()override{
  std::lock_guard<std::mutex> lock(mutex_);client_->Close(&reply_);failed_=true;
  return {reply_.releaseAcknowledged,reply_.released,reply_.workerExited};
 }
 SubmitResult Submit(const DeviceRecord&record,const LightingOutput&output)override{
   std::lock_guard<std::mutex> lock(mutex_);lastTransportCompletedMs_=0;if(client_->TerminalReply(reply_)){failed_=true;return SubmitResult::Unavailable;}if(failed_||!record.ownsLighting||record.adapterId!=AdapterId())return SubmitResult::Unavailable;
  auto q=request_;q.operation=pilot::Operation::Frame;q.output=output;pilot::Reply next;
  if(!client_->Exchange(q,next)){failed_=true;reply_.ok=false;reply_.owns=false;reply_.evidence=pilot::Evidence::Unknown;wcscpy_s(reply_.detail,L"Adapter IPC timeout/disconnect/stale reply; isolated process cancelled. Physical state unknown; no retry.");return SubmitResult::Failed;}
  // Exchange validated private channel version, session/epoch and IPC
  // correlation. Never reuse a timestamp from an earlier/failed operation.
  reply_=next;if(!next.ok)failed_=true;else if(next.submitted&&next.transportAccepted)lastTransportCompletedMs_=next.transportCompletedMs;return next.ok?SubmitResult::Accepted:SubmitResult::Failed;
 }
 pilot::Reply Inspect(bool query=false){
   std::lock_guard<std::mutex> lock(mutex_);if(client_->TerminalReply(reply_)){failed_=true;return reply_;}if(query&&!failed_){auto q=request_;q.operation=pilot::Operation::Inspect;++q.correlation;pilot::Reply next;if(client_->Exchange(q,next))reply_=next;else{failed_=true;reply_.ok=false;reply_.owns=false;reply_.evidence=pilot::Evidence::Unknown;}}
  return reply_;
 }
};
}
