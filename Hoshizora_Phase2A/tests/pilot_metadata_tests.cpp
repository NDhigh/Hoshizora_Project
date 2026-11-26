#include "../src/pilot_channel.h"
#include <iostream>
int main(){
 using namespace hoshizora::pilot;unsigned checks=0,fail=0;auto check=[&](bool ok,const char*name){++checks;fail+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<name<<'\n';};
 check(!ProcessConflictsWithScope(L"MoonCenter.exe","hoshizora.asrock.static"),"independent dedicated hub application does not block ASRock scope");
 check(ProcessConflictsWithScope(L"AsrPolychromeRGB.exe","hoshizora.asrock.static")&&ProcessConflictsWithScope(L"MoonCenter.exe","hoshizora.coolmoon.static"),"same-controller applications remain blockers");
 check(!ProcessConflictsWithScope(L"PolychromeLauncher.exe","hoshizora.coolmoon.static"),"motherboard application does not block isolated hub scope");
 check(!ProcessConflictsWithScope(L"MoonCenter.exe","hoshizora.lexar.static",2)&&ProcessConflictsWithScope(L"AsrPolychromeRGB.exe","hoshizora.lexar.static",2),"RAM SDK excludes dedicated hub but retains motherboard RGB ownership ambiguity");
 check(ProcessConflictsWithScope(L"iGameCenter.exe","hoshizora.asrock.static")&&ProcessConflictsWithScope(L"Sync_light.exe","hoshizora.asrock.static")&&ProcessConflictsWithScope(L"LedRgbService.exe","hoshizora.asrock.static"),"shared or scope-unclassified controllers still block PCB writes");
 check(ProcessConflictsWithScope(L"MoonCenter.exe")&&ProcessConflictsWithScope(L"MoonCenter.exe","unknown")&&ProcessConflictsWithScope(L"MoonCenter.exe","hoshizora.lexar.static",8),"default unknown and malformed scopes retain conservative conflicts");
 Reply reply;check(ValidReply(reply)&&reply.version==ChannelVersion&&!reply.controllerMetadataRead&&!reply.portRows&&!reply.samplerReady&&!reply.sampleCount,"fresh reply has no controller-query or performance evidence");
 rgb::MoonStatus fixture;strcpy_s(fixture.product,"Coolmoon V10 / 0000000A");strcpy_s(fixture.firmware,"2.4.9");strcpy_s(fixture.serial,"PRIVATE-SERIAL");fixture.portCount=9;
 for(unsigned i=0;i<10;i++){fixture.leds[i]=i==1?0:10+i;fixture.order[i]=9-i;fixture.direction[i]=i%2;fixture.multiplier[i]=i%3;fixture.type[i]=i;}
 CopyQueriedHubMetadata(reply,fixture);bool all=reply.controllerMetadataRead&&reply.portRows==10&&reply.portsWithConfiguredLEDs==9;
 for(unsigned i=0;i<10;i++)all&=reply.portLEDs[i]==fixture.leds[i]&&reply.portOrder[i]==fixture.order[i]&&reply.portDirection[i]==fixture.direction[i]&&reply.portMultiplier[i]==fixture.multiplier[i]&&reply.portType[i]==fixture.type[i];
 check(all,"all ten queried port rows remain separate including an empty configured port");
 check(!strcmp(reply.controllerProduct,fixture.product)&&!strcmp(reply.firmware,fixture.firmware),"queried product and firmware retained without serial field");
 check(!reply.ok&&!reply.submitted&&!reply.transportAccepted&&!reply.restoreAttempted&&reply.evidence==Evidence::Refused,"copying metadata never promotes lighting/transport/restoration evidence");
 auto corrupt=reply;corrupt.version=2;check(!ValidReply(corrupt),"old worker reply is rejected after bounded telemetry wire-version change");
 corrupt=reply;corrupt.portRows=11;check(!ValidReply(corrupt),"out-of-bounds port row count rejected");
 corrupt=reply;corrupt.controllerProduct[63]='x';check(!ValidReply(corrupt),"unterminated product text rejected");
 Request request;request.version=2;check(!Valid(request),"old request version rejected before backend initialization");
 Reply raw;raw.hidDiagnosticsAvailable=true;raw.hidTransferCount=2;
 auto&tx=raw.hidTransfers[0];tx.write=tx.apiInvoked=true;tx.payloadBytes=65;tx.startedMs=10;tx.completedMs=12;tx.resultError=ERROR_TIMEOUT;tx.timedOut=true;tx.bytes[1]=0x14;
 auto&rx=raw.hidTransfers[1];rx.apiInvoked=rx.transferredKnown=true;rx.transferredBytes=rx.payloadBytes=3;rx.startedMs=12;rx.completedMs=13;rx.bytes[0]=0;rx.bytes[1]=0x14;rx.bytes[2]=2;
 check(ValidReply(raw)&&!tx.success&&!tx.transferredKnown,"submitted TX buffer can be retained after timeout without claiming acceptance or transferred bytes");
 check(ValidReply(raw)&&rx.payloadBytes==3,"short confirmed RX retains only its exact completed span without claiming full report success");
 corrupt=raw;corrupt.hidTransferCount=17;check(!ValidReply(corrupt),"raw HID record bound rejects oversized count before serialization");
 corrupt=raw;corrupt.hidTransfers[1].payloadBytes=65;check(!ValidReply(corrupt),"RX payload cannot expose bytes beyond confirmed completion");
 corrupt=raw;corrupt.hidTransfers[1].bytes[64]=1;check(!ValidReply(corrupt),"unused RX tail must stay zero instead of leaking stale buffer bytes");
 corrupt=raw;corrupt.hidTransfers[1].transferredBytes=66;check(!ValidReply(corrupt),"completed transfer count cannot exceed the fixed HID report length");
 corrupt=raw;corrupt.hidTransfers[0].completedMs=9;check(!ValidReply(corrupt),"raw transfer timestamps reject reversed interval");
 corrupt=raw;corrupt.hidDiagnosticsAvailable=false;check(!ValidReply(corrupt),"unavailable diagnostics cannot carry invented raw records");
 Request read;read.operation=Operation::OpenSession;read.allowWrite=1;read.readControllerState=1;
 check(Valid(read)&&ControllerStateReadScope(read),"explicit ASRock zone6 writable scope can request stored-state diagnostics");
 auto badRead=read;badRead.allowWrite=0;check(!Valid(badRead),"binding-only request cannot silently add GetZone queries");
 badRead=read;badRead.zone=4;check(!Valid(badRead),"stored-state diagnostic cannot scan a different native zone");
 badRead=read;strcpy_s(badRead.adapter,"hoshizora.coolmoon.static");check(!Valid(badRead),"stored-state query cannot reach unrelated HID adapter");
 badRead=read;badRead.vendorMask=2;badRead.targetKind=2;check(!Valid(badRead),"vendor SDK request cannot opt into ASRock read operation");
 badRead=read;badRead.readControllerState=2;check(!Valid(badRead),"nonboolean diagnostic permission rejected");
 Reply state;state.controllerStateReadRequested=true;state.ok=state.submitted=state.transportAccepted=true;state.logicalCommands=1;
 check(ShouldReadControllerState(read,state,false,false)&&!ShouldReadControllerState(read,state,false,true),"first accepted static permits one real query while mock never invokes it");
 state.transportAccepted=false;check(!ShouldReadControllerState(read,state,false,false),"failed Lighting transport cannot trigger a diagnostic query");state.transportAccepted=true;
 state.controllerStateReadCount=1;auto&s=state.controllerStateReads[0];s.correlation=2;s.attempted=true;s.transportCompletedMs=100;s.startedMs=100;s.completedMs=600;s.succeeded=false;wcscpy_s(s.detail,L"Query timeout; lighting transport was accepted");
 check(ValidReply(state)&&state.ok&&state.transportAccepted&&!ShouldReadControllerState(read,state,false,false),"failed read remains separate from accepted Lighting and cannot repeat initial query");
 state.logicalCommands=2;check(ShouldReadControllerState(read,state,true,false)&&!ShouldReadControllerState(read,state,false,false),"only following black/OFF can consume the second query");
 state.controllerStateReadCount=2;state.controllerStateReads[1]=s;state.controllerStateReads[1].correlation=3;state.controllerStateReads[1].afterOff=true;
 check(ValidReply(state)&&!ShouldReadControllerState(read,state,true,false),"two query records survive terminal serialization without allowing a third read");
 corrupt=state;corrupt.controllerStateReadRequested=false;check(!ValidReply(corrupt),"unrequested controller-state evidence rejected");
 corrupt=state;corrupt.controllerStateReads[1].startedMs=99;check(!ValidReply(corrupt),"query cannot precede its Lighting transport boundary");
 corrupt=state;corrupt.controllerStateReads[1].hidTransferCount=3;check(!ValidReply(corrupt),"query cannot reference more than one TX/RX pair");
 std::cout<<checks<<" pilot telemetry fixture checks, "<<fail<<" failures. Pure data tests; no device discovery, handles, queries or writes.\n";return fail?1:0;
}
