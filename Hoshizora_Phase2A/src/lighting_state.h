#pragma once
#include "hoshizora_registry.h"

namespace hoshizora {
enum class StateSource { Unknown,HostCache,SavedProfile,DeviceReadback,OwnerObservation };
enum class StateConfidence { Unknown,Requested,TransportAccepted,DeviceAcknowledged,OpticallyConfirmed };
enum class RestoreLevel { Exact,Equivalent,KnownProfile,ExplicitFallback,Unavailable };
enum class RestoreResult { Succeeded,Partial,Unavailable,Failed,StateUnknown };
struct StateBinding {
 std::string physicalId,adapterId,adapterVersion,firmware;
 uint64_t ownershipEpoch=0;
 bool operator==(const StateBinding&b)const{return physicalId==b.physicalId&&adapterId==b.adapterId&&adapterVersion==b.adapterVersion&&firmware==b.firmware&&ownershipEpoch==b.ownershipEpoch;}
 bool Valid()const{return !physicalId.empty()&&!adapterId.empty()&&!adapterVersion.empty()&&ownershipEpoch!=0;}
};
struct StatePoint {
 LightingOutput output{};uint64_t correlation=0,timestampMs=0;
 StateSource source=StateSource::Unknown;StateConfidence confidence=StateConfidence::Unknown;bool present=false;
};
struct RestoreSnapshot {
 StateBinding binding;StatePoint value;RestoreLevel level=RestoreLevel::Unavailable;
 uint64_t expiresMs=0;bool profileApproved=false,exactPhaseKnown=false;
};
struct LightingState {
 StatePoint requested,planned,submitted,confirmed,lastKnown;
 bool scheduling=false,ownsLighting=false,unknown=true;
 RestoreResult restoration=RestoreResult::Unavailable;
};
// One bounded ledger per device/session. It creates no timer, thread, SDK or I/O.
// A caller must stop/join its producer before recording StopEffect().
class LightingStateLedger {
 StateBinding binding_;LightingState state_;RestoreSnapshot previous_{},hostPrevious_{};
 uint64_t sequence_=0;
public:
 bool Begin(const StateBinding&binding,const RestoreSnapshot&before={}){
  if(!binding.Valid()||state_.ownsLighting)return false;
  binding_=binding;previous_=before;hostPrevious_={};state_={};state_.ownsLighting=true;sequence_=0;return true;
 }
 const LightingState& Inspect()const{return state_;}
 uint64_t Request(const LightingOutput&o,uint64_t now){
  if(!state_.ownsLighting||o.kind==OutputKind::None||!o.count||o.count>o.bytes.size())return 0;
  const auto id=++sequence_;state_.requested={o,id,now,StateSource::HostCache,StateConfidence::Requested,true};state_.planned={};return id;
 }
 bool Planned(uint64_t id,const LightingOutput&o,uint64_t now){
  if(!state_.ownsLighting||!id||id!=state_.requested.correlation||o.kind==OutputKind::None||!o.count||o.count>o.bytes.size())return false;
  state_.planned={o,id,now,StateSource::HostCache,StateConfidence::Requested,true};return true;
 }
 bool Submitted(uint64_t id,SubmitResult result,uint64_t now){
  if(!state_.ownsLighting||!state_.planned.present||id!=state_.planned.correlation||id!=state_.requested.correlation)return false;
  if(result!=SubmitResult::Accepted){state_.unknown=true;state_.scheduling=false;state_.confirmed={};return false;}
  if(state_.submitted.present){hostPrevious_={binding_,state_.submitted,RestoreLevel::ExplicitFallback,now+300000,false,false};}
  state_.submitted=state_.planned;state_.submitted.timestampMs=now;state_.submitted.confidence=StateConfidence::TransportAccepted;
  state_.confirmed={};state_.unknown=true;return true;
 }
 bool Confirm(uint64_t id,StateSource source,StateConfidence confidence,uint64_t now){
  const bool evidence=(source==StateSource::DeviceReadback&&confidence==StateConfidence::DeviceAcknowledged)||(source==StateSource::OwnerObservation&&confidence==StateConfidence::OpticallyConfirmed);
  if(!evidence||!state_.ownsLighting||!state_.submitted.present||id!=state_.submitted.correlation||id!=state_.requested.correlation)return false;
  state_.confirmed=state_.submitted;state_.confirmed.source=source;state_.confirmed.confidence=confidence;state_.confirmed.timestampMs=now;
  state_.lastKnown=state_.confirmed;state_.unknown=false;return true;
 }
 void StartEffect(){if(state_.ownsLighting)state_.scheduling=true;}
 void StopEffect(){state_.scheduling=false;} // No OFF, restore or ownership mutation.
 void Release(){state_.scheduling=false;state_.ownsLighting=false;state_.unknown=true;state_.confirmed={};previous_={};hostPrevious_={};} // No lighting command.
 void Invalidate(){state_.scheduling=false;state_.unknown=true;state_.confirmed={};previous_={};hostPrevious_={};}
 bool OffPlan(const LightingCapabilities&caps,LightingOutput&out)const{
  if(!state_.ownsLighting||!ValidCapabilities(caps)||!Has(caps,OnOff))return false;
  EffectPlan plan{Support::Full,Execution::Host,0,"Explicit OFF"};ColorStrip black{};return TranslateFrame(black,caps,plan,out);
 }
 bool RestorePlan(const StateBinding&current,uint64_t now,LightingOutput&out,RestoreLevel&level){
  return ValidateRestore(previous_,current,now,out,level);
 }
 bool HostReplayAvailable(uint64_t now)const{
  return state_.ownsLighting&&hostPrevious_.binding==binding_&&hostPrevious_.value.present&&hostPrevious_.expiresMs>=now;
 }
 bool HostReplayPlan(const StateBinding&current,uint64_t now,bool explicitlyApproved,LightingOutput&out,RestoreLevel&level){
  auto snapshot=hostPrevious_;snapshot.profileApproved=explicitlyApproved;
  return ValidateRestore(snapshot,current,now,out,level);
 }
 bool ValidateRestore(const RestoreSnapshot&snapshot,const StateBinding&current,uint64_t now,LightingOutput&out,RestoreLevel&level){
  level=RestoreLevel::Unavailable;state_.restoration=RestoreResult::Unavailable;
  if(!state_.ownsLighting||!(current==binding_)||!(snapshot.binding==binding_)||!snapshot.value.present||snapshot.expiresMs<now)return false;
  if(snapshot.level==RestoreLevel::Unavailable)return false;
  const auto confidence=snapshot.value.confidence;
  if(snapshot.level==RestoreLevel::Exact&&(!snapshot.exactPhaseKnown||snapshot.value.source!=StateSource::DeviceReadback||confidence!=StateConfidence::DeviceAcknowledged))return false;
  if(snapshot.level==RestoreLevel::Equivalent&&confidence!=StateConfidence::DeviceAcknowledged&&confidence!=StateConfidence::OpticallyConfirmed)return false;
  if(snapshot.level==RestoreLevel::KnownProfile&&(!snapshot.profileApproved||snapshot.value.source!=StateSource::SavedProfile))return false;
  if(snapshot.level==RestoreLevel::ExplicitFallback&&!snapshot.profileApproved)return false;
  if(snapshot.value.output.kind==OutputKind::None||!snapshot.value.output.count||snapshot.value.output.count>300)return false;
  out=snapshot.value.output;level=snapshot.level;return true;
 }
 void RestoreCompleted(RestoreLevel level,bool transport,bool confirmed){
  if(!transport){state_.restoration=RestoreResult::Failed;state_.unknown=true;return;}
  state_.restoration=confirmed&&level==RestoreLevel::Exact?RestoreResult::Succeeded:RestoreResult::Partial;
  // A successful write/fallback alone cannot provide optical confirmation.
  if(!confirmed)state_.unknown=true;
 }
};
}
