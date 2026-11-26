#include <windows.h>
#include "../src/frame_bridge.h"
#include "../src/ram_diagnostic_policy.h"
#include <cstdio>

int main(){
    int checks=0,failures=0;auto check=[&](bool ok,const char*label){++checks;if(!ok)++failures;std::printf("%s %s\n",ok?"PASS":"FAIL",label);};
    HMODULE dll=LoadLibraryW(L"dist\\vendor\\iGameAPI\\iGameSpaceCalc.dll");check(dll!=nullptr,"load project-owned frame bridge DLL");if(!dll)return 1;
    auto version=reinterpret_cast<uint32_t(*)()>(GetProcAddress(dll,"LumaFrameBridgeVersion"));
    auto publish=reinterpret_cast<void(*)(const rgb::BridgeFrame*)>(GetProcAddress(dll,"LumaPublishFrame"));
    auto read=reinterpret_cast<void(*)(rgb::BridgeFrame*)>(GetProcAddress(dll,"iGameSpaceCalc_Get_RGBList"));
    auto packet=reinterpret_cast<int(*)()>(GetProcAddress(dll,"iGameSpaceCalc_Get_PacketNumber"));
    auto statsFn=reinterpret_cast<void(*)(rgb::FrameBridgeStats*)>(GetProcAddress(dll,"LumaFrameStats"));
    check(version!=nullptr,"legacy bridge-version export exists");check(publish!=nullptr,"legacy publish export exists");
    check(read!=nullptr,"legacy writer-read export exists");check(packet!=nullptr,"legacy packet export exists");
    check(statsFn!=nullptr,"optional S2 stats export exists");if(!version||!publish||!read||!packet||!statsFn){FreeLibrary(dll);return 2;}
    check(version()==rgb::BridgeVersion,"legacy bridge version stays compatible");
    check(sizeof(rgb::BridgeFrame)==30008&&sizeof(rgb::FrameBridgeStats)==64,"frame ABI and separate stats ABI have expected sizes");
    rgb::BridgeFrame a{},b{};check(a.width==100&&a.height==100,"default frame is exactly 100 by 100");
    rgb::FrameBridgeStats initial{};statsFn(&initial);check(initial.publishCount==0&&initial.rejectedPublishCount==0&&initial.readCount==0,"new process starts with zero bridge counters");
    a.colors[0][0]={19,27,35};a.colors[0][1]={21,31,41};a.colors[1][0]={43,53,63};a.colors[1][1]={65,75,85};a.colors[99][1]={41,53,67};
    const int before=packet();publish(&a);check(packet()!=before,"publish advances the legacy packet counter");read(&b);
    check(b.width==100&&b.height==100&&b.colors[0][0].r==19&&b.colors[0][0].g==27&&b.colors[0][0].b==35,"S2 sample [0][0] matches writer-read frame");
    check(b.colors[0][1].r==21&&b.colors[0][1].g==31&&b.colors[0][1].b==41,"S2 sample [0][1] matches writer-read frame");
    check(b.colors[1][0].r==43&&b.colors[1][0].g==53&&b.colors[1][0].b==63,"S2 sample [1][0] matches writer-read frame");
    check(b.colors[1][1].r==65&&b.colors[1][1].g==75&&b.colors[1][1].b==85,"S2 sample [1][1] matches writer-read frame");
    check(b.colors[99][1].r==41&&b.colors[99][1].g==53&&b.colors[99][1].b==67,"S2 sample [99][1] matches writer-read frame");
    rgb::FrameBridgeStats sampled{};statsFn(&sampled);
    check(sampled.schema==1&&sampled.size==64&&sampled.publishCount==1&&sampled.rejectedPublishCount==0&&sampled.readCount==1&&sampled.firstReadTick>0&&sampled.lastReadTick>=sampled.firstReadTick,"S2 counters and first/last reader ticks are coherent");
    a.width=101;publish(&a);rgb::FrameBridgeStats rejected{};statsFn(&rejected);
    check(rejected.publishCount==1&&rejected.rejectedPublishCount==1&&rejected.readCount==1,"malformed frame is counted as rejected without publishing");
    read(&b);check(b.width==100&&b.height==100&&b.colors[99][1].b==67,"rejected frame does not replace the last valid frame");
    check(rgb::CanEnableRamDiagnostic(false,true,2,2,true,true,rgb::RamDiagnosticMode::R1KeepAlive)&&
          rgb::CanEnableRamDiagnostic(false,true,2,2,true,true,rgb::RamDiagnosticMode::R2Breathing)&&
          !rgb::CanEnableRamDiagnostic(true,true,2,2,true,true,rgb::RamDiagnosticMode::R1KeepAlive)&&
          !rgb::CanEnableRamDiagnostic(false,true,3,2,true,true,rgb::RamDiagnosticMode::R1KeepAlive)&&
          rgb::CanEnableRamDiagnostic(false,true,3,2,true,true,rgb::RamDiagnosticMode::R3KeepAliveWithGpuInit)&&
          !rgb::CanEnableRamDiagnostic(false,true,3,2,true,true,rgb::RamDiagnosticMode::R1KeepAlive)&&
          !rgb::CanEnableRamDiagnostic(false,true,2,1,true,true,rgb::RamDiagnosticMode::R1KeepAlive)&&
          !rgb::CanEnableRamDiagnostic(false,true,2,2,false,true,rgb::RamDiagnosticMode::R1KeepAlive)&&
          !rgb::CanEnableRamDiagnostic(false,true,2,2,true,false,rgb::RamDiagnosticMode::R1KeepAlive)&&
          !rgb::KeepRamWriterAlive(rgb::RamDiagnosticMode::R1KeepAlive,1,2)&&rgb::KeepRamWriterAlive(rgb::RamDiagnosticMode::R1KeepAlive,2,2)&&
          rgb::KeepRamWriterAlive(rgb::RamDiagnosticMode::R3KeepAliveWithGpuInit,2,3)&&
          !rgb::KeepRamWriterAlive(rgb::RamDiagnosticMode::R3KeepAliveWithGpuInit,1,3)&&
          !rgb::KeepRamWriterAlive(rgb::RamDiagnosticMode::R3KeepAliveWithGpuInit,2,2)&&
          rgb::RamDiagnosticTickMs(rgb::RamDiagnosticMode::R2Breathing)==33,"S4/S5 diagnostics require mode-matched writable measured RAM and preserve RAM-only output scope");
    rgb::FrameReadGate gate;gate.Begin(10,100);const bool waiting=gate.Observe(12,300)==rgb::FrameReadGateState::Waiting;
    const bool confirmed=gate.Observe(13,301)==rgb::FrameReadGateState::Confirmed;
    rgb::FrameReadGate timeout;timeout.Begin(20,100,3,100);const bool timeoutPending=timeout.Observe(22,199)==rgb::FrameReadGateState::Waiting;
    const bool timedOut=timeout.Observe(22,200)==rgb::FrameReadGateState::TimedOut;
    check(waiting&&confirmed&&timeoutPending&&timedOut&&gate.Target()==13,"mock OFF gate requires three post-publish reads and enforces timeout");
    FreeLibrary(dll);std::printf("Frame bridge and RAM diagnostic policy: %s (%d checks, %d failures); project-owned bridge only, no SDK or hardware.\n",failures?"FAIL":"PASS",checks,failures);return failures?3:0;
}
