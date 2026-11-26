#include "../src/lighting_state.h"
#include "../src/lighting_runtime.h"
#include <iostream>
int main(){using namespace hoshizora;unsigned checks=0,failed=0;auto check=[&](bool b,const char*n){++checks;failed+=!b;std::cout<<(b?"PASS ":"FAIL ")<<n<<'\n';};
 StateBinding binding{"device:a","protocol.adapter","1.0","fw1",42};LightingOutput color;color.kind=OutputKind::RgbFrame;color.count=3;color.bytes[0]=51;
 LightingStateLedger ledger;check(ledger.Begin(binding),"explicit identity/version/ownership epoch starts a session");check(!ledger.Begin(binding),"duplicate ownership cannot replace active state");
 auto id=ledger.Request(color,10);check(id&&ledger.Planned(id,color,11)&&ledger.Submitted(id,SubmitResult::Accepted,12),"requested/planned/submitted stages retain correlation");
 check(ledger.Inspect().unknown&&!ledger.Inspect().confirmed.present,"transport success does not confirm light");
 check(!ledger.Confirm(id,StateSource::HostCache,StateConfidence::OpticallyConfirmed,13),"host cache cannot masquerade as optical evidence");
 check(ledger.Confirm(id,StateSource::OwnerObservation,StateConfidence::OpticallyConfirmed,14),"explicit owner observation can confirm exactly its submitted request");
 ledger.StartEffect();ledger.StopEffect();check(!ledger.Inspect().scheduling&&ledger.Inspect().ownsLighting&&ledger.Inspect().confirmed.output==color,"Stop only changes scheduling, preserving state and ownership");
 auto second=ledger.Request(color,15);check(!ledger.Confirm(id,StateSource::OwnerObservation,StateConfidence::OpticallyConfirmed,16),"late confirmation cannot confirm a newer request");
 ledger.Planned(second,color,17);ledger.Submitted(second,SubmitResult::Failed,18);check(ledger.Inspect().unknown&&!ledger.Inspect().scheduling&&!ledger.Inspect().confirmed.present,"failed submit becomes unknown and disarms scheduling without retry");
 LightingCapabilities caps;caps.flags=OnOff|Rgb|SingleColor;caps.zones=1;LightingOutput off;check(ledger.OffPlan(caps,off)&&off.bytes[0]==0&&ledger.Inspect().submitted.output==color,"OFF planning is explicit and does not submit or restore");
 ledger.Release();check(!ledger.Inspect().ownsLighting&&ledger.Inspect().unknown&&ledger.Inspect().lastKnown.present,"Release invalidates current knowledge but preserves historical confirmed record");
 check(!ledger.Request(color,20),"released session cannot plan more writes");
 RestoreSnapshot previous;previous.binding=binding;previous.value={color,1,1,StateSource::HostCache,StateConfidence::TransportAccepted,true};previous.expiresMs=100;previous.level=RestoreLevel::ExplicitFallback;
 ledger.Begin(binding,previous);RestoreLevel level;LightingOutput restored;check(!ledger.RestorePlan(binding,21,restored,level),"unapproved fallback cannot be restored");ledger.Release();
 previous.profileApproved=true;ledger.Begin(binding,previous);check(ledger.RestorePlan(binding,22,restored,level)&&level==RestoreLevel::ExplicitFallback,"approved fallback remains explicitly labelled, not exact restore");
 for(unsigned i=0;i<4;i++){auto changed=binding;if(i==0)changed.physicalId="device:b";if(i==1)changed.firmware="fw2";if(i==2)changed.adapterVersion="2.0";if(i==3)changed.ownershipEpoch=43;check(!ledger.RestorePlan(changed,23,restored,level),"identity, firmware, adapter version or lease change blocks stale snapshot");}
 check(!ledger.RestorePlan(binding,101,restored,level),"expired snapshot refuses restore");
 ledger.RestoreCompleted(RestoreLevel::ExplicitFallback,true,false);check(ledger.Inspect().restoration==RestoreResult::Partial&&ledger.Inspect().unknown,"fallback transport success is RESTORE_PARTIAL, no confirmation");
 ledger.RestoreCompleted(RestoreLevel::Exact,false,false);check(ledger.Inspect().restoration==RestoreResult::Failed,"restore transport failure is explicit");ledger.Release();
 previous.level=RestoreLevel::Exact;ledger.Begin(binding,previous);check(!ledger.RestorePlan(binding,30,restored,level),"host cache cannot promise exact firmware phase");ledger.Release();
 previous.value.source=StateSource::DeviceReadback;previous.value.confidence=StateConfidence::DeviceAcknowledged;previous.exactPhaseKnown=true;ledger.Begin(binding,previous);check(ledger.RestorePlan(binding,30,restored,level)&&level==RestoreLevel::Exact,"exact plan requires readback, confidence and exact-phase evidence");
 ledger.Invalidate();check(!ledger.RestorePlan(binding,31,restored,level)&&ledger.Inspect().unknown,"offline/ownership uncertainty destroys restore eligibility");
 ledger.Release();ledger.Begin(binding);auto submit=[&](const LightingOutput&o,uint64_t now){auto n=ledger.Request(o,now);return ledger.Planned(n,o,now)&&ledger.Submitted(n,SubmitResult::Accepted,now);};
 check(submit(color,200)&&!ledger.HostReplayAvailable(200),"one accepted host output does not invent a previous state");
 check(submit(off,220)&&ledger.HostReplayAvailable(220),"second accepted output captures the preceding host state in the ledger");
 check(!ledger.HostReplayPlan(binding,221,false,restored,level),"host replay requires explicit intent");
 check(ledger.HostReplayPlan(binding,221,true,restored,level)&&restored==color&&level==RestoreLevel::ExplicitFallback,"host replay uses validated snapshot and remains explicit fallback");
 auto stale=binding;stale.ownershipEpoch++;check(!ledger.HostReplayPlan(stale,221,true,restored,level),"host replay rejects a different lease");
 check(!ledger.HostReplayAvailable(300221)&&!ledger.HostReplayPlan(binding,300221,true,restored,level),"host snapshot expires within five minutes");
 ledger.Release();check(!ledger.HostReplayAvailable(222),"release destroys cached host replay eligibility");
 runtime::LightingRuntime runtime;rgb::Profile profile;profile.effect=1;profile.red=75;profile.green=profile.blue=0;profile.brightness=100;runtime.Start(profile,1);
 std::this_thread::sleep_for(std::chrono::milliseconds(40));profile.red=160;runtime.Start(profile,1);runtime.StopEffect();auto stopped=runtime.Inspect();
 check(!stopped.workerActive&&stopped.devices[0].record.ownsLighting&&stopped.devices[0].output.bytes[0]==160,"production mock runtime Stop keeps current light and ownership");
 std::this_thread::sleep_for(std::chrono::milliseconds(40));check(runtime.SetStaticState(1,false)==1&&runtime.Inspect().devices[0].output.bytes[0]==0,"explicit OFF submits black to selected mock only");
 std::this_thread::sleep_for(std::chrono::milliseconds(40));check(runtime.SetStaticState(1,true)==1&&runtime.Inspect().devices[0].output.bytes[0]==75,"Restore previous replays the preceding mock output, not OFF");
 runtime.SetConnected(0,false);runtime.SetConnected(0,true);runtime.SetClaim(0,true);check(runtime.SetStaticState(1,true)==0,"reconnection invalidates the old restore snapshot");
 runtime.ReleaseControl();check(runtime.SetStaticState(1,false)==0,"Release prevents new OFF operations until a fresh claim");
 std::cout<<checks<<" lifecycle checks, "<<failed<<" failures. State + production mock runtime tests; no hardware or service.\n";return failed?1:0;
}
