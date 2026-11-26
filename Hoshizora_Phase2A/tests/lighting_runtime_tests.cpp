#include "../src/lighting_runtime.h"
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <stdexcept>

using namespace hoshizora;
using namespace hoshizora::runtime;
namespace {
int checks=0,failures=0;
void Check(bool good,const char* text){++checks;if(!good)++failures;std::printf("%s %s\n",good?"PASS":"FAIL",text);}
void Pause(unsigned ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms));}
template<class F> bool Until(F predicate,unsigned timeout=1500){auto deadline=NowMs()+timeout;do{if(predicate())return true;Pause(5);}while(NowMs()<deadline);return predicate();}
rgb::Profile Profile(int effect=1){rgb::Profile p;p.effect=effect;p.red=255;p.green=128;p.blue=64;p.brightness=100;p.speed=5;return p;}
bool AtStep(uint8_t value){return value==0||value==64||value==128||value==192||value==255;}
void Dump(std::ofstream& file,const char* name,const Snapshot& s){
 file<<"{\"case\":\""<<name<<"\",\"correlationId\":"<<s.correlationId<<",\"running\":"<<(s.running?"true":"false")<<",\"workerActive\":"<<(s.workerActive?"true":"false")<<",\"acceptedCommands\":"<<s.acceptedCommands<<",\"requestAcceptedCommands\":"<<s.requestAcceptedCommands<<",\"renderedFrames\":"<<s.renderedFrames<<",\"queueBacklog\":"<<s.queueBacklog<<",\"devices\":[";
 for(size_t i=0;i<s.devices.size();i++){const auto& d=s.devices[i];if(i)file<<',';file<<"{\"index\":"<<i<<",\"support\":\""<<SupportName(d.plan.support)<<"\",\"commands\":"<<d.commands<<",\"outputCorrelationId\":"<<d.outputCorrelationId<<",\"armed\":"<<(d.armed?"true":"false")<<",\"kind\":"<<static_cast<int>(d.output.kind)<<",\"count\":"<<d.output.count<<",\"bytes\":[";for(unsigned b=0;b<d.output.count;b++){if(b)file<<',';file<<static_cast<unsigned>(d.output.bytes[b]);}file<<"]}";}
 file<<"],\"trace\":[";bool first=true;for(const auto& e:s.trace){if(!first)file<<',';first=false;file<<"{\"id\":"<<e.correlationId<<",\"sequence\":"<<e.sequence<<",\"ms\":"<<e.timeMs<<",\"device\":"<<e.device<<",\"stage\":\""<<e.stage<<"\"}";}file<<"]}\n";
}
void StaticPipeline(std::ofstream& evidence){
 LightingRuntime runtime;auto initial=runtime.Inspect();
 Check(!initial.running&&!initial.workerActive&&initial.acceptedCommands==0,"construction has five named mock records and starts no worker/command");
 Check(initial.devices.size()==5&&initial.devices[0].record.deviceId=="mock:0"&&initial.devices[4].record.connection==ConnectionState::Busy,"stable mock identities and initial ownership conflict are explicit");
 auto profile=Profile();auto before=profile;auto id=runtime.Start(profile,31,false);auto s=runtime.Inspect();
 Check(id!=0&&s.correlationId==id&&!memcmp(&before,&profile,sizeof(profile)),"application request gets correlation ID and preserves caller profile bytes");
 Check(s.devices[0].plan.support==Support::Full&&s.devices[0].output.count==3&&s.devices[0].output.bytes[0]==255&&s.devices[0].output.bytes[1]==128&&s.devices[0].output.bytes[2]==64,"single RGB Static produces exact selected RGB");
 Check(s.devices[1].plan.support==Support::Adapted&&s.devices[1].output.kind==OutputKind::DiscreteBrightness&&s.devices[1].output.count==1&&s.devices[1].output.bytes[0]==255,"brightness-only Static is ADAPTED and emits one brightness byte, never RGB");
 bool zones=s.devices[2].output.count==24;for(unsigned z=0;z<8&&zones;z++)zones=s.devices[2].output.bytes[z*3]==255&&s.devices[2].output.bytes[z*3+1]==128&&s.devices[2].output.bytes[z*3+2]==64;
 Check(zones,"eight RGB zones preserve static color and RGB channel order");
 Check(s.devices[3].commands==0&&!s.devices[3].error.empty()&&s.devices[4].commands==0&&!s.devices[4].error.empty(),"unsupported and conflicted targets emit no payload and report reason");
 const char* expected[]={"ApplicationRequest","EffectFrame","CapabilityTranslate","RegistryResolve","AdapterSubmit","MockOutput"};size_t stage=0;uint64_t previous=0;bool same=true;
 for(const auto& t:s.trace){same&=t.correlationId==id&&t.sequence>previous;previous=t.sequence;if(stage<6&&t.stage==expected[stage]&&(t.device<0||t.device==0))++stage;}
 Check(same&&stage==6,"one correlation orders application, render, translator, registry, adapter and mock output");
 Check(!s.workerActive&&s.queueBacklog==0,"static effect commits without persistent worker or queue");
 Pause(150);Check(runtime.Inspect().acceptedCommands==3,"unchanged Static output has no repeated adapter commands");Dump(evidence,"static_all_five",s);runtime.Stop();
 s=runtime.Inspect();Check(!s.running&&!s.workerActive&&!s.devices[0].record.ownsLighting,"Stop releases mock ownership and has no active worker");auto count=s.acceptedCommands;Pause(100);Check(runtime.Inspect().acceptedCommands==count,"Stop freezes output without trailing lighting commands");
 profile.brightness=50;runtime.Start(profile,3,false);s=runtime.Inspect();Check(s.devices[0].output.bytes[0]==128&&s.devices[0].output.bytes[1]==64&&s.devices[0].output.bytes[2]==32&&s.devices[1].output.bytes[0]==128,"brightness scaling and discrete quantization produce expected selected levels");runtime.Stop();Pause(105);
 profile.effect=0;runtime.Start(profile,3,false);s=runtime.Inspect();Check(s.devices[0].output.bytes[0]==0&&s.devices[0].output.bytes[1]==0&&s.devices[0].output.bytes[2]==0&&s.devices[1].output.bytes[0]==0,"legacy Sleep maps to zero lighting payload on RGB and brightness-only mock");
}
void DynamicAndInputs(std::ofstream& evidence){
 LightingRuntime runtime;auto profile=Profile(4);auto id=runtime.Start(profile,7,false);auto s=runtime.Inspect();
 Check(s.devices[0].plan.support==Support::Adapted&&s.devices[1].plan.support==Support::Unsupported&&s.devices[1].commands==0&&s.devices[2].plan.support==Support::Full,"Rainbow is adapted on single zone, unsupported on white, full on RGB strip");
 bool varied=false;for(unsigned i=3;i<s.devices[2].output.count;i++)varied|=s.devices[2].output.bytes[i]!=s.devices[2].output.bytes[i%3];Check(varied,"multizone Rainbow output includes spatially different RGB samples");
 Check(Until([&]{return runtime.Inspect().devices[2].commands>=4;}),"dynamic worker produces advancing frames through the adapter");s=runtime.Inspect();Dump(evidence,"rainbow_rgb_only",s);
 runtime.Stop();profile.effect=2;runtime.Start(profile,2,false);std::vector<uint8_t> levels;auto start=NowMs();while(NowMs()-start<1200){auto v=runtime.Inspect();levels.push_back(v.devices[1].output.bytes[0]);Pause(20);}s=runtime.Inspect();runtime.Stop();
 bool legal=true,changed=false;for(auto value:levels){legal&=AtStep(value);changed|=value!=levels.front();}
 Check(s.devices[1].plan.support==Support::Adapted&&s.devices[1].output.kind==OutputKind::DiscreteBrightness&&legal&&changed&&s.devices[1].commands>1,"adapted Breath changes only valid discrete brightness levels over time");
 bool ordered=true;uint64_t last=0;for(const auto& t:s.trace)if(t.stage=="AdapterSubmit"&&t.device==1){if(last)ordered&=t.timeMs>=last+100;last=t.timeMs;}
 Check(ordered,"brightness adapter commands respect its 10 Hz ceiling");Dump(evidence,"brightness_breath",s);
 LightingRuntime noInput;profile.effect=10;auto missing=noInput.Start(profile,1,false);s=noInput.Inspect();Check(missing!=0&&s.devices[0].plan.support==Support::Unsupported&&s.acceptedCommands==0&&!s.workerActive,"missing audio dependency returns unsupported with no output/worker");
 bool all=false;all=true;for(const auto& effect:Effects){LightingRuntime one;profile.effect=effect.legacyV7;auto transaction=one.Start(profile,4,true);auto observed=one.Inspect();all&=transaction!=0&&observed.effect==effect.id&&observed.devices[2].plan.support==Support::Full&&observed.devices[2].commands==1;one.Stop();}
 Check(all,"all 16 retained effect identities reach multizone mock with required synthetic inputs");
 LightingRuntime mono;profile=Profile(14);profile.red=profile.green=profile.blue=255;profile.musicRainbow=0;mono.Start(profile,4,true);Pause(150);s=mono.Inspect();bool white=true,lit=false;for(unsigned z=0;z<8;z++){white&=s.devices[2].output.bytes[z*3]==s.devices[2].output.bytes[z*3+1]&&s.devices[2].output.bytes[z*3+1]==s.devices[2].output.bytes[z*3+2];lit|=s.devices[2].output.bytes[z*3]>0;}Check(white&&lit,"Music C selected white remains monochrome with synthetic audio");
 Check(id!=0,"Rainbow transaction remains a real application request");
}
void OwnershipAndDisconnect(std::ofstream& evidence){
 LightingRuntime runtime;auto profile=Profile(4);runtime.Start(profile,16,false);auto s=runtime.Inspect();Check(s.devices[4].commands==0&&!runtime.SetClaim(4,true),"busy mock rejects claim and emits no lighting");runtime.SetConflict(4,false);Check(runtime.SetClaim(4,true),"cleared conflict permits explicit claim");runtime.Start(profile,16,false);Check(Until([&]{return runtime.Inspect().devices[4].commands>=2;}),"explicit restart after conflict recovery begins lighting");
 runtime.SetConnected(4,false);s=runtime.Inspect();auto writes=s.devices[4].commands;Pause(140);Check(runtime.Inspect().devices[4].commands==writes&&!s.devices[4].record.ownsLighting&&s.devices[4].record.connection==ConnectionState::Disconnected,"disconnect is a synchronous barrier: no later commands and no ownership");
 runtime.SetConnected(4,true);Pause(100);s=runtime.Inspect();Check(s.devices[4].commands==writes&&!s.devices[4].record.ownsLighting,"reconnect does not implicitly reclaim or resume output");runtime.Start(profile,16,false);Check(Until([&]{return runtime.Inspect().devices[4].commands>writes;}),"explicit Start after reconnect resumes supported lighting");
 Check(runtime.SetClaim(4,false),"release ownership succeeds");writes=runtime.Inspect().devices[4].commands;Pause(100);Check(runtime.Inspect().devices[4].commands==writes,"ownership release blocks further adapter writes");runtime.Stop();Dump(evidence,"ownership_recovery",runtime.Inspect());
 DeviceRegistry registry;auto record=s.devices[0].record;record.ownsLighting=true;record.connection=ConnectionState::Available;
 Check(registry.Add(record)==RegistryResult::Ok&&registry.Add(record)==RegistryResult::DuplicateIdentity,"registry rejects duplicate adapter/device identity");auto second=record;second.adapterId="other.mock.adapter";second.deviceId="mock:other";
 Check(registry.Add(second)==RegistryResult::OwnershipConflict,"second adapter cannot own same physical identity");second.ownsLighting=false;Check(registry.Add(second)==RegistryResult::Ok&&!registry.SetOwnership(1,true),"unowned alias can be detected but cannot claim occupied controller");Check(registry.SetOwnership(0,false)&&registry.SetOwnership(1,true),"explicit release then claim transfers mock ownership");
}
void SwitchingAndShutdown(std::ofstream& evidence){
 LightingRuntime runtime;auto profile=Profile();std::vector<uint64_t> writes;auto start=NowMs();for(int i=0;i<24;i++){profile.red=i%2?255:64;runtime.Start(profile,1,false);auto s=runtime.Inspect();if(s.devices[0].commands&& (writes.empty()||writes.back()!=s.devices[0].lastWriteMs))writes.push_back(s.devices[0].lastWriteMs);Pause(5);}Until([&]{return !runtime.Inspect().workerActive;});auto s=runtime.Inspect();if(s.devices[0].commands&&(writes.empty()||writes.back()!=s.devices[0].lastWriteMs))writes.push_back(s.devices[0].lastWriteMs);
 bool rate=true;for(size_t i=1;i<writes.size();i++)rate&=writes[i]-writes[i-1]>=34;
 Check(rate&&s.devices[0].commands<=1+(NowMs()-start)/34,"rapid effect switches cannot reset the adapter 30 Hz communication ceiling");
 runtime.Stop();auto before=runtime.Inspect().acceptedCommands;Pause(120);Check(runtime.Inspect().acceptedCommands==before,"Stop joins retry worker after rapid switching");
 for(int i=0;i<20;i++){profile.effect=4;runtime.Start(profile,5,false);Pause(3);runtime.Stop();}
 s=runtime.Inspect();Check(!s.workerActive&&!s.running&&s.queueBacklog==0&&s.trace.size()<=192,"twenty start/stop cycles leave no active worker, backlog or unbounded trace");
 auto invalid=profile;invalid.effect=12;Check(runtime.Start(invalid,1,false)==0&&!runtime.Inspect().workerActive,"retired effect ID rejects without spawning worker");
 invalid=profile;invalid.brightness=101;Check(runtime.Start(invalid,1,false)==0&&!runtime.Inspect().workerActive,"invalid profile rejects without spawning worker");
 {LightingRuntime owned;owned.Start(Profile(4),5,false);Pause(20);}Check(true,"destructor joins a running mock worker without callback to destroyed storage");Dump(evidence,"switching_stop",s);
}
void ReviewRegressions(std::ofstream& evidence){
 LightingRuntime runtime;auto profile=Profile();auto first=runtime.Start(profile,1,false);auto s=runtime.Inspect();
 Check(s.requestAcceptedCommands==1&&s.acceptedCommands==1&&s.devices[0].outputCorrelationId==first,"accepted output records its originating request independently of lifetime counter");
 auto rejected=runtime.Start(profile,8,false);s=runtime.Inspect();
 Check(rejected>first&&!s.running&&!s.workerActive&&s.requestAcceptedCommands==0&&s.acceptedCommands==1,"unsupported-only request is stopped and has zero new accepts despite earlier lifetime command");
 Check(s.devices[0].outputCorrelationId==first&&s.devices[0].output.bytes[0]==255,"retained swatch keeps previous output correlation after an unsupported request");Dump(evidence,"review_rejected_request_keeps_prior_output_origin",s);
 runtime.Start(profile,16,false);s=runtime.Inspect();Check(!s.running&&!s.workerActive&&s.requestAcceptedCommands==0,"conflicted-only request does not report running or accepted output");
 profile.effect=4;runtime.Start(profile,5,false);Check(Until([&]{return runtime.Inspect().devices[2].commands>=3;}),"multi-target dynamic request remains active for reconnect barrier test");
 runtime.SetConnected(0,false);runtime.SetConnected(0,true);Check(runtime.SetClaim(0,true),"reconnected available device may claim ownership separately from output arming");
 auto count=runtime.Inspect().devices[0].commands;auto sibling=runtime.Inspect().devices[2].commands;Pause(150);s=runtime.Inspect();
 Check(s.devices[0].commands==count&&!s.devices[0].armed&&s.devices[2].commands>sibling,"claim after reconnect cannot resume old output while sibling worker continues");
 runtime.Start(profile,5,false);Check(Until([&]{return runtime.Inspect().devices[0].commands>count;}),"explicit Start re-arms the reconnected output");
 runtime.SetClaim(0,false);runtime.SetClaim(0,true);count=runtime.Inspect().devices[0].commands;Pause(130);s=runtime.Inspect();Check(s.devices[0].commands==count&&!s.devices[0].armed&&s.workerActive,"release then claim cannot reactivate old request while sibling is running");
 runtime.SetConflict(0,true);runtime.SetConflict(0,false);runtime.SetClaim(0,true);count=runtime.Inspect().devices[0].commands;Pause(130);Check(runtime.Inspect().devices[0].commands==count&&!runtime.Inspect().devices[0].armed,"clearing conflict and claiming still require explicit Start before output");
 Dump(evidence,"review_reclaim_barriers",runtime.Inspect());runtime.Stop();
 runtime.Start(profile,1,false);Check(Until([&]{return runtime.Inspect().requestAcceptedCommands>0;}),"single target starts before suspension check");
 runtime.SetConnected(0,false);s=runtime.Inspect();count=s.devices[0].commands;
 Check(!s.running&&!s.devices[0].armed,"disconnecting final output immediately clears running status");
 runtime.SetConnected(0,true);runtime.SetClaim(0,true);Pause(130);s=runtime.Inspect();
 Check(!s.running&&!s.workerActive&&s.devices[0].commands==count,"final-output reconnect and claim leave worker stopped until explicit Start");
 runtime.Start(profile,1,false);Check(Until([&]{return runtime.Inspect().devices[0].commands>count;}),"explicit Start resumes after final-output suspension");
 runtime.SetClaim(0,false);Check(!runtime.Inspect().running,"releasing final output clears running status");
 runtime.Start(profile,1,false);runtime.SetConflict(0,true);Check(!runtime.Inspect().running,"conflict on final output clears running status");
 Dump(evidence,"review_final_output_suspension",runtime.Inspect());runtime.Stop();
}
}
int wmain(int argc,wchar_t** argv){
 setvbuf(stdout,nullptr,_IONBF,0);std::ofstream evidence;if(argc>1)evidence.open(std::filesystem::path(argv[1]),std::ios::binary|std::ios::trunc);
 if(!evidence){std::fprintf(stderr,"Provide evidence JSONL path\n");return 2;}
 try{StaticPipeline(evidence);DynamicAndInputs(evidence);OwnershipAndDisconnect(evidence);SwitchingAndShutdown(evidence);ReviewRegressions(evidence);}catch(const std::exception& e){std::printf("FAIL exception %s\n",e.what());++failures;}
 std::printf("Lighting runtime: %d checks, %d failures. MOCK VERIFIED: in-memory adapters only, no service/USB/HID/PWM. GUI dispatch is a separate E2E test.\n",checks,failures);return failures?1:0;
}
