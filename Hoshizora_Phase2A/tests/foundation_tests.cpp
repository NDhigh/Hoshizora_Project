#include "../src/application_foundation.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
using namespace hoshizora::foundation;
int wmain(int argc,wchar_t**argv){
 int checks=0,failures=0;auto check=[&](bool ok,const char*label){++checks;if(!ok)++failures;std::printf("%s %s\n",ok?"PASS":"FAIL",label);};
 if(argc!=2||!AbsoluteLocalRoot(argv[1]))return 2;const std::wstring root=argv[1];
 if(GetFileAttributesW(root.c_str())!=INVALID_FILE_ATTRIBUTES){std::printf("BLOCKED test root already exists\n");return 2;}
 SessionSettings s;check(s.preferred==ControlMode::Preview&&!s.completed,"default Preview, incomplete");
 check(InitialControlMode({true,ControlMode::Live})==ControlMode::Preview,"saved Live preference cannot automatically enable Live on launch");
 ServiceInspection observed;rgb::Response observation{};
 observed.error=ERROR_SERVICE_DOES_NOT_EXIST;check(ObserveConnection(observed,false,observation)==ConnectionStage::NotInstalled,"service not installed separate state");
 observed.installed=observed.queryAllowed=true;check(ObserveConnection(observed,false,observation)==ConnectionStage::Stopped,"stopped service separate state");
 observed.running=true;check(ObserveConnection(observed,false,observation)==ConnectionStage::Running,"running SCM is not IPC readiness");
 observation.version=999;check(ObserveConnection(observed,true,observation)==ConnectionStage::IpcConnected,"transport without compatible protocol is not control");
 observation={};check(ObserveConnection(observed,true,observation)==ConnectionStage::ProtocolCompatible,"protocol compatibility without accepted status");
 observation.ok=1;check(ObserveConnection(observed,true,observation)==ConnectionStage::NoDevice,"no-device state has no fabricated online output");
 observation.deviceCount=1;check(ObserveConnection(observed,true,observation)==ConnectionStage::AdapterNotReady,"reported device is not adapter readiness");
 observation.hardwareReady=1;observation.moon.conflict=1;check(ObserveConnection(observed,true,observation)==ConnectionStage::OwnershipConflict,"ownership conflict blocks control");
 observation.moon.conflict=0;check(ObserveConnection(observed,true,observation,false)==ConnectionStage::SafetyBlocked,"safety blocker overrides ready adapter");
 check(ObserveConnection(observed,true,observation)==ConnectionStage::ControlAvailable,"validated service report grants control availability not optical proof");
 check(CanRequestServiceStart(false,false,false,false)==!BetaSafe,"Beta Safe blocks explicit service start; other builds retain implementation");
 check(!CanRequestServiceStart(true,false,false,false)&&!CanRequestServiceStart(false,true,false,false)&&!CanRequestServiceStart(false,false,true,false)&&!CanRequestServiceStart(false,false,false,true),"forced offline, tests and busy operations cannot request service start");
 auto facts=ReadConnectionFacts(observed,true,true,observation,true);
 check(facts.installed==EvidenceValue::Yes&&facts.running==EvidenceValue::Yes&&facts.ipc==EvidenceValue::Yes&&facts.protocol==EvidenceValue::Yes,"independent observed service transport facts");
 check(facts.adapterAvailable==EvidenceValue::Reported&&facts.adapterReady==EvidenceValue::Reported&&facts.ownership==EvidenceValue::Unknown,"v7 ready does not prove hardware ownership");
 check(facts.live==(BetaSafe?EvidenceValue::No:EvidenceValue::Yes),"Beta Safe refuses authorization even with caller consent");
 auto unknown=ReadConnectionFacts({},false,false,{});
 check(unknown.installed==EvidenceValue::Unknown&&unknown.running==EvidenceValue::Unknown&&unknown.ipc==EvidenceValue::Unknown&&unknown.protocol==EvidenceValue::Unknown,"unchecked readiness is unknown, not a fabricated yes/no");
 rgb::Response accepted{};accepted.ok=1;check(AcceptedSnapshot(accepted),"accepted no-device snapshot may update displayed data without granting control");
 accepted.ok=0;check(!AcceptedSnapshot(accepted),"rejected status with valid settings is not an accepted snapshot");accepted.ok=1;
 accepted.deviceCount=33;check(!AcceptedSnapshot(accepted),"oversized device snapshot rejected before any clamping");accepted.deviceCount=0;
 accepted.settings.ram.speed=900;check(!AcceptedSnapshot(accepted),"invalid hardware draft rejected from snapshot");accepted.settings.ram.speed=5;
 accepted.magic=0;check(!AcceptedSnapshot(accepted),"snapshot protocol identity required");accepted.magic=rgb::Magic;
 std::fill(std::begin(accepted.message),std::end(accepted.message),L'A');std::fill(std::begin(accepted.moon.detail),std::end(accepted.moon.detail),L'B');std::fill(std::begin(accepted.moon.source),std::end(accepted.moon.source),L'C');
 SanitizeResponse(accepted);check(wcslen(accepted.message)==511&&wcslen(accepted.moon.detail)==383&&wcslen(accepted.moon.source)==259,"unterminated response text bounded before GUI string construction");
 accepted.moon.connected=1;check(!CurrentHubConnection(false,true,accepted.moon)&&!CurrentHubConnection(true,false,accepted.moon)&&CurrentHubConnection(true,true,accepted.moon),"cached connected flag is not live hub connection after transport/readiness loss");
 for(bool done:{false,true})for(auto mode:{ControlMode::Preview,ControlMode::Live}){SessionSettings out;check(Parse(Serialize({done,mode}),out)==ParseResult::Valid&&out.completed==done&&out.preferred==mode,"session roundtrip");}
 check(Parse("HOSHIZORA_SESSION\nschema=2\n",s)==ParseResult::FutureSchema,"future schema protected");
 check(Parse("HOSHIZORA_SESSION\nschema=1\ncompleted=1\nmode=live\nextra=1\n",s)==ParseResult::Invalid,"unknown trailing fields rejected");
 check(Parse("HOSHIZORA_SESSION\nschema=-1\n",s)==ParseResult::Invalid,"negative schema rejected");
 check(!AbsoluteLocalRoot(L"\\\\server\\share")&&!AbsoluteLocalRoot(L"relative")&&!AbsoluteLocalRoot(L"E:\\safe\\..\\other"),"override rejects network/relative/traversal");
 SessionStore store(root);std::wstring note;check(!store.Load(s,note)&&s.preferred==ControlMode::Preview,"missing settings stays Preview");
 check(store.Save({true,ControlMode::Preview},note),"save isolated Preview");check(store.Load(s,note)&&s.completed&&s.preferred==ControlMode::Preview,"reload Preview");
 check(store.Save({true,ControlMode::Live},note)&&store.Load(s,note)&&s.preferred==ControlMode::Live,"live preference roundtrip does not connect");
 int calls=0;bool statusOnly=true;ServiceInspection service;service.installed=service.running=service.queryAllowed=true;
 auto exchange=[&](const rgb::Request&q,rgb::Response&r){++calls;statusOnly&=q.command==rgb::Command::Status;r.ok=1;r.hardwareReady=1;r.deviceCount=1;return true;};
 check(!ProbeLive(service,false,exchange).allowed&&calls==0,"Preview zero IPC calls");
 auto stopped=service;stopped.running=false;check(!ProbeLive(stopped,true,exchange).allowed&&calls==0,"stopped service does not start or connect");
 auto denied=service;denied.queryAllowed=false;check(!ProbeLive(denied,true,exchange).allowed&&calls==0,"SCM denied blocks live");
 check(ProbeLive(service,true,exchange).allowed==!BetaSafe&&calls==1&&statusOnly,"explicit live only reads valid Status");
 check(!ProbeLive(service,true,[](const rgb::Request&,rgb::Response&){return false;}).allowed,"transport failure falls back Preview");
 rgb::Response r{};r.ok=1;r.hardwareReady=1;r.deviceCount=1;check(ValidLiveResponse(r),"valid ready response accepted");
 r.hardwareReady=0;check(!ValidLiveResponse(r),"connected not ready cannot authorize writes");r.hardwareReady=1;r.deviceCount=0;check(!ValidLiveResponse(r),"no-device blocks writes");
 r.moon.connected=1;check(ValidLiveResponse(r),"hub-only readiness");r.moon.conflict=1;check(!ValidLiveResponse(r),"hub conflict blocked");r.moon.conflict=0;
 r.version++;check(!ValidLiveResponse(r),"wrong protocol blocked");r.version--;r.settings.global.effect=12;check(!ValidLiveResponse(r),"invalid/Razer profile blocked");
 for(bool ro:{false,true})for(bool connected:{false,true})for(bool ready:{false,true})check(!CanSubmit(ControlMode::Preview,ro,connected,ready),"Preview always rejects IPC");
 check(CanSubmit(ControlMode::Live,true,false,false),"Live permits explicit read-only reconnect");check(!CanSubmit(ControlMode::Live,false,true,false),"stale readiness rejects write");
 check(CanSubmit(ControlMode::Live,false,true,true)==!BetaSafe,"live valid ready write policy");
 for(bool ro:{false,true})check(!CanSubmit(ControlMode::Live,ro,true,true,true),"immutable --offline blocks reads and writes even with a Live preference");
 rgb::Response statusResponse{};statusResponse.ok=1;statusResponse.hardwareReady=1;statusResponse.deviceCount=1;
 check(ReadinessAfterReply(false,rgb::Command::Status,true,statusResponse),"Status can establish adapter readiness");
 rgb::Response diagnostics{};diagnostics.ok=1; // Legacy v7 omits hardwareReady/deviceCount here.
 check(ReadinessAfterReply(true,rgb::Command::Diagnostics,true,diagnostics),"successful Diagnostics cannot revoke Status readiness");
 check(!ReadinessAfterReply(false,rgb::Command::Diagnostics,true,statusResponse),"Diagnostics cannot manufacture readiness");
 statusResponse.hardwareReady=0;statusResponse.deviceCount=0;
 check(!ReadinessAfterReply(true,rgb::Command::Status,true,statusResponse),"Status reporting hardware loss revokes readiness");
 check(!ReadinessAfterReply(true,rgb::Command::Diagnostics,false,diagnostics),"transport loss revokes stale readiness");
 statusResponse.hardwareReady=1;statusResponse.deviceCount=1;statusResponse.version++;
 check(!ReadinessAfterReply(true,rgb::Command::Status,true,statusResponse),"wrong Status protocol revokes readiness");
 rgb::Settings draft{},received{};draft.ram.red=17;draft.moon.ports[2].colors[1]=41;draft.moonExtra.fan.duty=73;received.ram.red=31;
 rgb::Settings before=draft;AdoptStatusDraft(received,true,draft);
 check(memcmp(&before,&draft,sizeof(draft))==0,"reopening control mode preserves complete unsaved RGB, hub and fan drafts");
 AdoptStatusDraft(received,false,draft);check(memcmp(&received,&draft,sizeof(draft))==0,"clean workspace may load service snapshot without applying it");
 {FILE*f=_wfopen(store.Path().c_str(),L"wb");const char*future="HOSHIZORA_SESSION\nschema=2\n";if(f){fwrite(future,1,strlen(future),f);fclose(f);}check(!store.Load(s,note)&&store.Protected(),"future schema loads protected Preview");check(!store.Save({true,ControlMode::Live},note),"future schema not overwritten");std::string raw;ReadSmall(store.Path(),raw);check(raw==future,"future bytes preserved");}
 std::printf("Foundation: %d checks, %d failures. MOCK/OFFLINE only; no SCM mutation or hardware writes.\n",checks,failures);return failures?1:0;
}
