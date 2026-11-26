#include "../src/lighting_session.h"
#include <cstdio>
using namespace hoshizora;using namespace hoshizora::runtime;
struct Sink:LightingAdapter {
 std::atomic<unsigned> calls{0};bool fail=false;LightingOutput last{};
 unsigned replyDelayMs=0,completionMode=0;uint64_t completed=0,firstCompleted=0,returned=0;
 const char*AdapterId()const override{return "fixture.deadline";}
 SubmitResult Submit(const DeviceRecord&,const LightingOutput&o)override{last=o;++calls;completed=GetTickCount64();if(!firstCompleted)firstCompleted=completed;if(replyDelayMs)Sleep(replyDelayMs);returned=GetTickCount64();return fail?SubmitResult::Failed:SubmitResult::Accepted;}
 uint64_t LastTransportCompletedMs()const override{return completionMode==1?completed:completionMode==2?1:completionMode==3?UINT64_MAX:0;}
 AdapterReleaseEvidence ReleaseOwnership()override{return {true,true,true};} // explicit model, not a physical ACK
};
int main(){
 unsigned checks=0,failures=0;auto check=[&](bool ok,const char*s){++checks;failures+=!ok;printf("%s %s\n",ok?"PASS":"FAIL",s);};
 auto bind=[](LightingSession&s,std::shared_ptr<Sink> sink,unsigned id){DeviceRecord d;d.deviceId=d.physicalId="fixture:"+std::to_string(id);d.adapterId=sink->AdapterId();d.adapterVersion="1";d.connection=ConnectionState::Available;d.ownsLighting=true;d.lighting.flags=OnOff|Rgb|SingleColor|BrightnessContinuous;d.lighting.zones=1;return s.Bind(d,sink,{d.physicalId,d.adapterId,"1","mock",id+1});};
 auto wait=[](LightingSession&s){auto end=GetTickCount64()+5000;while(!s.Timing().terminal&&GetTickCount64()<end)Sleep(5);return s.Timing();};
 rgb::Profile p;p.effect=1;p.red=255;p.green=p.blue=0;p.brightness=20;
 for(bool manualStop:{false,true}){
  LightingSession s;auto a=std::make_shared<Sink>(),b=std::make_shared<Sink>();
  check(bind(s,a,0)&&bind(s,b,1)&&s.Open(),"two independent targets bind");
  check(s.Start(p,2,300)&&s.WaitIdle(),"timed static starts through production dispatcher");
  if(manualStop)s.Stop();
  auto t=wait(s);
  check(t.terminal&&t.automatic&&t.deadlineMet&&t.offAccepted,"automatic OFF dispatch meets predeclared 250 ms tolerance");
  check(b->calls==2&&a->calls==0&&!b->last.bytes[0]&&!b->last.bytes[1]&&!b->last.bytes[2],"one initial frame and one OFF, no unselected output");
  check(t.deadlineMs==t.transportCompletedMs+300&&t.offSubmittedMs>=t.deadlineMs,"deadline is anchored to accepted transport completion");
  check(t.releaseAcknowledged&&t.resourcesReleased&&t.workerExited&&t.phase==SessionPhase::Released,"modeled release evidence is separate from OFF");
  auto count=b->calls.load();Sleep(60);check(count==b->calls&&!s.Start(p,2,300),"terminal generation rejects restart and produces no late frames");
  printf("TIMING manualStop=%d requested=%llu dispatch=%llu completed=%llu deadline=%llu stop=%llu off=%llu release=%llu end=%llu\n",manualStop,t.requestAcceptedMs,t.firstDispatchMs,t.transportCompletedMs,t.deadlineMs,t.stopRequestedMs,t.offSubmittedMs,t.releaseRequestedMs,t.releaseCompletedMs);
 }
 {LightingSession s;auto a=std::make_shared<Sink>();a->fail=true;check(bind(s,a,0)&&s.Open()&&s.Start(p,1,300),"failing transport starts as a bounded attempt");
  auto t=wait(s);check(a->calls==1&&t.terminal&&!t.offAccepted&&!t.offSubmittedMs&&!t.offCompletedMs&&!t.deadlineMs&&!t.deadlineArmedMs&&t.phase==SessionPhase::Unknown,"ambiguous initial write is not retried and cannot become OFF success");}
 {LightingSession s;auto a=std::make_shared<Sink>();check(bind(s,a,0)&&s.Open()&&s.Start(p,1,1000)&&s.WaitIdle(),"early explicit OFF fixture starts");
  check(s.Explicit(1,false)&&s.Timing().terminal&&!s.Timing().automatic&&a->calls==2,"explicit OFF ends timed session once and releases");
  Sleep(1100);check(a->calls==2,"cancelled deadline never repeats OFF");}
 {LightingSession s;auto a=std::make_shared<Sink>();a->replyDelayMs=120;a->completionMode=1;
  bool started=bind(s,a,0)&&s.Open()&&s.Start(p,1,300)&&s.WaitIdle();auto t=wait(s);
  check(started&&t.terminal&&t.transportCompletedMs==a->firstCompleted&&t.deadlineMs==a->firstCompleted+300,"120ms post-transport query/reply delay does not move deadline origin");
  check(t.offAccepted&&t.offSubmittedMs>=t.deadlineMs&&t.offSubmittedMs-t.deadlineMs<=t.toleranceMs,"OFF remains scheduled against accepted transport despite delayed diagnostic reply");
 }
 for(unsigned mode:{2u,3u}){LightingSession s;auto a=std::make_shared<Sink>();a->completionMode=mode;
  bool started=bind(s,a,0)&&s.Open()&&s.Start(p,1)&&s.WaitIdle();auto view=s.Inspect(0);
  check(started&&view.accepted==1&&view.state.submitted.timestampMs>=a->returned&&view.state.submitted.timestampMs<=GetTickCount64(),mode==2?"stale transport timestamp is rejected in favor of adapter return boundary":"future transport timestamp is rejected in favor of adapter return boundary");s.Release();
 }
 printf("%u deadline checks, %u failures; in-memory transport only, not physical timing.\n",checks,failures);return failures?1:0;
}
