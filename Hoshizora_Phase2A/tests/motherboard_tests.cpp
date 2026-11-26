#define RGB_MOTHERBOARD_TESTING
#include "../src/motherboard_backend.cpp"
#include <iostream>
#include <stdexcept>

namespace rgb {
std::vector<Packet> boardWrites;
bool FakeBoard(const Packet& request,Packet& response){
    response.fill(0);
    if(request[1]==0x14){
        if(request[3]==2){for(int i=0;i<8;i++)response[5+i]=0x1e;response[9]=4;response[10]=8;response[11]=12;}
        if(request[3]==3)response[5]=0x40;
        if(request[3]==1)response[5]=0x70;
    }else boardWrites.push_back(request);
    return true;
}
void CheckBoard(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
struct MotherboardTestAccess{
    static void Prepare(MotherboardBackend& b){b.p->fake=FakeBoard;CheckBoard(b.p->LoadConfiguration(),"read-only config parse");b.p->ready=true;}
    static void Expire(MotherboardBackend& b){b.p->lastFrame=0;}
    static void ReadFixture(MotherboardBackend& b,bool ready,uint8_t available,uint8_t count,
                            std::function<bool(const Packet&,Packet&)> fake){
        b.p->ready=ready;b.p->available=available;b.p->counts[6]=count;b.p->fake=std::move(fake);
    }
    static void PreviousError(MotherboardBackend& b){b.p->error=L"prior lighting diagnostic";}
    static bool AppliedSettingsEqual(const MotherboardBackend& b,const Settings& s){return std::memcmp(&b.p->settings,&s,sizeof s)==0;}
};
}
int main(){try{
    using namespace rgb;
    // Synthetic transfer records exercise evidence validity without opening a
    // device or turning a fake backend response into real transport evidence.
    MotherboardBackend::HidDiagnostics diagnostics;MotherboardBackend::HidTransferRecord partial;
    Packet stale;stale.fill(0xaa);partial.startedMs=10;partial.completedMs=11;partial.apiInvoked=true;partial.transferredKnown=true;partial.transferredBytes=3;
    AppendTransfer(diagnostics,partial,stale);
    CheckBoard(diagnostics.count==1&&diagnostics.records[0].payloadBytes==3&&diagnostics.records[0].bytes[2]==0xaa&&diagnostics.records[0].bytes[3]==0,"partial RX captures only confirmed transferred bytes");
    partial.transferredKnown=false;partial.transferredBytes=0;partial.win32Error=ERROR_OPERATION_ABORTED;partial.resultError=ERROR_TIMEOUT;partial.timedOut=true;AppendTransfer(diagnostics,partial,stale);
    CheckBoard(diagnostics.records[1].payloadBytes==0&&!diagnostics.records[1].transferredKnown&&diagnostics.records[1].bytes[0]==0&&diagnostics.records[1].win32Error==ERROR_OPERATION_ABORTED&&diagnostics.records[1].resultError==ERROR_TIMEOUT,"failed RX preserves unknown length and distinct OS error without stale payload");
    partial.write=true;AppendTransfer(diagnostics,partial,stale);
    CheckBoard(diagnostics.records[2].payloadBytes==65&&diagnostics.records[2].bytes[64]==0xaa&&!diagnostics.records[2].success,"failed TX retains submitted bytes without promoting success");
    partial.apiInvoked=false;AppendTransfer(diagnostics,partial,stale);
    CheckBoard(diagnostics.records[3].payloadBytes==0&&!diagnostics.records[3].apiInvoked,"failure before I/O is not a submitted command");
    for(unsigned i=0;i<20;i++)AppendTransfer(diagnostics,partial,stale);
    CheckBoard(diagnostics.count==16&&diagnostics.dropped==8&&diagnostics.records[0].payloadBytes==3,"bounded recorder retains earliest evidence and counts dropped transfers");
    {
        MotherboardBackend readOnly;std::wstring why;unsigned queryCalls=0,lightingWrites=0;
        Packet lastQuery{};bool replyOk=true;uint8_t reportId=0;
        auto fake=[&](const Packet& request,Packet& response){
            response.fill(0);
            if(request[1]==0x10){++lightingWrites;return true;}
            ++queryCalls;lastQuery=request;response[0]=reportId;
            // Deliberately no zone/opcode echo: no such response contract is
            // documented by the OEM. Keep these fields uninterpreted.
            response[4]=0xa5;response[5]=0;response[9]=255;response[10]=255;
            return replyOk;
        };
        MotherboardTestAccess::ReadFixture(readOnly,false,0x40,7,fake);
        CheckBoard(!readOnly.ReadZoneState(6,why)&&queryCalls==0,"unbound zone read refuses I/O");
        MotherboardTestAccess::ReadFixture(readOnly,true,0x40,7,fake);
        for(unsigned zone:{0u,5u,7u,0xffffffffu})CheckBoard(!readOnly.ReadZoneState(zone,why)&&queryCalls==0,"only explicit zone 6 can be queried");
        MotherboardTestAccess::ReadFixture(readOnly,true,0,7,fake);
        CheckBoard(!readOnly.ReadZoneState(6,why)&&queryCalls==0,"unavailable zone 6 refuses I/O");
        MotherboardTestAccess::ReadFixture(readOnly,true,0x40,12,fake);
        CheckBoard(!readOnly.ReadZoneState(6,why)&&queryCalls==0,"changed zone 6 LED count refuses I/O");
        MotherboardTestAccess::ReadFixture(readOnly,true,0x40,7,fake);
        CheckBoard(readOnly.ReadZoneState(6,why)&&queryCalls==1&&lightingWrites==0,"one explicit query succeeds without Lighting or invented echo gate");
        Packet expected{};expected[1]=0x11;expected[3]=6;
        CheckBoard(lastQuery==expected,"GetZone request is exactly 65 bytes with opcode11 zone6 and zero padding");
        reportId=1;
        CheckBoard(!readOnly.ReadZoneState(6,why)&&queryCalls==2&&lightingWrites==0,"unexpected report ID rejected without retry or Lighting");
        reportId=0;
        Settings accepted{};accepted.targetMask=4;accepted.synchronized=0;accepted.pcbZoneMask=0x40;accepted.pcb.effect=1;
        CheckBoard(readOnly.Apply(accepted,why)&&lightingWrites==1,"static Lighting accepted before separate failed query");
        MotherboardTestAccess::PreviousError(readOnly);replyOk=false;
        CheckBoard(!readOnly.ReadZoneState(6,why)&&queryCalls==3&&lightingWrites==1,"failed state transfer neither retries nor resubmits Lighting");
        CheckBoard(readOnly.Ready()&&readOnly.PollIntervalMs()==INFINITE&&MotherboardTestAccess::AppliedSettingsEqual(readOnly,accepted)&&readOnly.LastError()==L"prior lighting diagnostic","state-read failure preserves accepted settings, readiness, writer state and prior Lighting diagnostic");
        CheckBoard(readOnly.Diagnostics().count==0,"fake GetZone response cannot claim physical HID evidence");
    }
    MotherboardBackend b;MotherboardTestAccess::Prepare(b);CheckBoard(b.Diagnostics().count==0,"fake transport cannot claim real HID evidence");
    Response r{};r.deviceCount=1;b.Describe(r);
    CheckBoard(r.deviceCount==4&&r.devices[3].kind==4&&r.devices[3].index==6&&r.devices[3].leds==12,"append actual PCB zones");
    Settings s{};s.targetMask=4;s.pcbZoneMask=0x40;s.synchronized=0;s.pcb.effect=1;s.pcb.red=200;s.pcb.green=100;s.pcb.blue=50;s.pcb.brightness=50;
    std::wstring error;CheckBoard(b.Apply(s,error),"static apply");
    CheckBoard(boardWrites.size()==1&&boardWrites[0][1]==0x10&&boardWrites[0][3]==6&&boardWrites[0][4]==1,"individual PCB zone packet");
    CheckBoard(boardWrites[0][5]==100&&boardWrites[0][6]==50&&boardWrites[0][7]==25,"RGB swap and brightness mapping");
    CheckBoard(boardWrites[0][16]==0&&b.PollIntervalMs()==INFINITE,"no allzone writes or idle polling");
    s.pcbZoneMask=0x10;boardWrites.clear();CheckBoard(b.Apply(s,error),"PCH apply");CheckBoard(boardWrites[0][5]==50&&boardWrites[0][6]==100,"GRB mapping without swap");
    s.pcb.effect=7;boardWrites.clear();CheckBoard(!b.Apply(s,error)&&boardWrites.empty(),"independent streaming requires frame provider");
    s.synchronized=1;s.global.effect=7;s.pcbZoneMask=0x70;
    CheckBoard(!b.Validate(s,error),"missing frame provider preflight");
    b.SetFrameSource([](MotherboardBackend::Frame& f){for(int i=0;i<100;i++){f[i*3]=static_cast<uint8_t>(i);f[i*3+1]=20;f[i*3+2]=30;}return true;});
    CheckBoard(MotherboardBackend::NeedsFrame(s)&&b.Apply(s,error)&&b.PollIntervalMs()==33,"global streaming lifecycle");
    b.Tick();CheckBoard(boardWrites.size()==3,"one color per selected active zone");
    b.Tick();CheckBoard(boardWrites.size()==3,"30FPS throttle");MotherboardTestAccess::Expire(b);b.Tick();CheckBoard(boardWrites.size()==3,"deduplicate identical frames");
    s.synchronized=0;s.pcb.effect=11;CheckBoard(b.Apply(s,error)&&MotherboardBackend::NeedsFrame(s),"independent PCB Music uses the same producer clock");
    s.targetMask=3;CheckBoard(b.Apply(s,error)&&b.PollIntervalMs()==33,"PCB outside Link keeps its independent animated profile");
    s.pcb.enabled=0;boardWrites.clear();CheckBoard(b.Apply(s,error)&&b.PollIntervalMs()==INFINITE,"individual PCB off stops its frame writer");
    CheckBoard(boardWrites.size()==3,"off reaches every selected zone even outside sync group");for(const auto& packet:boardWrites)CheckBoard(packet[4]==0,"individual PCB off writes hardware off mode");
    s.synchronized=1;s.targetMask=7;s.global.effect=11;boardWrites.clear();CheckBoard(b.Apply(s,error)&&!MotherboardBackend::NeedsFrame(s),"linked Music respects individual PCB power gate");for(const auto& packet:boardWrites)CheckBoard(packet[4]==0,"linked disabled PCB stays off");
    s.pcb.enabled=1;CheckBoard(b.Apply(s,error)&&b.PollIntervalMs()==33,"reenabling PCB rejoins global frame source");
    MotherboardBackend absent;s.targetMask=3;CheckBoard(absent.Apply(s,error),"missing unselected PCB must not block GPU RAM changes");s.targetMask=7;CheckBoard(!absent.Apply(s,error),"explicitly selected absent PCB reports failure");
    std::cout<<"PASS: ASRock65-byte protocol, explicit one-shot zone6 state query gates, read failure independent of Lighting, per-device off while linked, independent PCB, zone and RGB mapping, frame throttle/dedup, absent-device preflight. Fake transport only; no hardware called.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
