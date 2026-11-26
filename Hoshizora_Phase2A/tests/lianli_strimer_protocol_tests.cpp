#include "../src/lianli_strimer_backend.h"
#include "../src/pilot_channel.h"
#include "../src/strimer_frame_worker.h"
#include "../src/strimer_matrix_engine.h"
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

using namespace hoshizora;
using namespace hoshizora::pilot;
using namespace hoshizora::pilot::strimer;
namespace {
struct Call {char kind=0;size_t length=0;OutputReport bytes{};};
class FakeTransport final:public StrimerTransport {
public:
 bool open=true,readOk=true;unsigned failAt=0;InputReport input{};std::vector<Call> calls;
 bool Ready()const override{return open;}
 bool SetFeature(const FeatureReport&r)override{calls.push_back({'F',r.size(),{}});std::copy(r.begin(),r.end(),calls.back().bytes.begin());return !failAt||calls.size()!=failAt;}
 bool WriteOutput(const OutputReport&r)override{calls.push_back({'O',r.size(),r});return !failAt||calls.size()!=failAt;}
 bool GetInput(InputReport&r)override{calls.push_back({'I',0,{}});r=input;return readOk;}
 void Close()override{open=false;}
};
class SlowTransport final:public StrimerTransport {
public:
 std::atomic<bool> open{true};std::atomic<unsigned> groupCommits{0};std::atomic<uint8_t> lastPort0Red{0};
 bool Ready()const override{return open.load();}
 bool SetFeature(const FeatureReport&r)override{Sleep(40);if(r[1]==0x2c)++groupCommits;return open.load();}
 bool WriteOutput(const OutputReport&r)override{if(r[1]==0x30)lastPort0Red.store(r[2]);Sleep(40);return open.load();}
 bool GetInput(InputReport&)override{return false;}
 void Close()override{open=false;}
};
std::array<PortFrame,PortsPerChannel> UniformFrame(uint8_t red){
 std::array<PortFrame,PortsPerChannel> frames{};
 for(auto&port:frames)for(size_t i=0;i<port.size();i+=3){port[i]=red;port[i+1]=0;port[i+2]=0;}
 return frames;
}
void Check(bool ok,const char*name);
void WorkerIsolationTests(){
 using Clock=std::chrono::steady_clock;
 SlowTransport transport;StrimerProtocolController controller(transport);StrimerFrameWorker worker(controller);
 Check(worker.Start(),"asynchronous Strimer frame worker starts with the fake transport");
 if(!worker.Publish(UniformFrame(0x11)))return;
 bool fast=true;
 for(unsigned i=0;i<16;i++){
  auto started=Clock::now();fast&=worker.Publish(UniformFrame(static_cast<uint8_t>(0x20+i)));
  fast&=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started).count()<100;
  Sleep(5);
 }
 constexpr uint8_t latest=0x7b;for(unsigned i=0;i<4;i++){fast&=worker.Publish(UniformFrame(latest));Sleep(5);}
 Check(fast,"publishing new RGB frames does not wait for deliberately slow HID reports");
 auto deadline=Clock::now()+std::chrono::seconds(3);
 while(transport.groupCommits.load()<2&&Clock::now()<deadline)Sleep(2);
 Check(transport.groupCommits.load()>=2,"background sender completes multiple grouped frames while producer continues");
 Check(transport.lastPort0Red.load()==latest,"latest-frame queue drops stale pending frames and eventually sends the newest frame");
 Check(worker.Stop(),"background sender releases its worker handles cleanly after completion");
}
unsigned checks=0,failures=0;
void Check(bool ok,const char*name){++checks;if(!ok){++failures;std::cerr<<"FAIL: "<<name<<"\n";}}
}
int main(){
 Identity identity;identity.descriptorVerified=true;identity.vid=VendorId;identity.pid=ProductId;identity.usagePage=UsagePage;identity.usage=Usage;
 identity.inputBytes=InputReportBytes;identity.outputBytes=OutputReportBytes;identity.featureBytes=FeatureReportBytes;
 identity.path=L"\\\\?\\hid#vid_0cf2&pid_a200&mi_01#fixture";identity.instance=L"hid:fixture";identity.parent=L"usb:fixture";
 Check(ExactIdentity(identity),"exact HID identity requires the observed VID/PID, usage and report sizes on MI_01");
 auto wrongIdentity=identity;wrongIdentity.outputBytes=65;Check(!ExactIdentity(wrongIdentity),"unexpected output report size is rejected");
 wrongIdentity=identity;wrongIdentity.usage=0xff71;Check(!ExactIdentity(wrongIdentity),"neighboring HID usage is rejected");
 wrongIdentity=identity;wrongIdentity.path=L"\\\\?\\hid#vid_0cf2&pid_a200&mi_00#fixture";Check(!ExactIdentity(wrongIdentity),"other composite interface is rejected");
 Check(ProcessConflictsWithScope(L"L-Connect 3.exe","hoshizora.lianli.strimer.static")&&ProcessConflictsWithScope(L"L-Connect-Service.exe","hoshizora.lianli.strimer.static"),"L-Connect control processes block exclusive Strimer ownership");
 Check(!ProcessConflictsWithScope(L"L-Connect 3.exe","hoshizora.asrock.static"),"L-Connect process guard is scoped to the Strimer adapter");
 FeatureReport feature{};OutputReport output{};std::array<uint8_t,3> red{0x31,0x42,0x53};
 Check(EffectSetting(5,BrightnessHighest,feature)&&feature[0]==0xe0&&feature[1]==0x15&&feature[2]==1&&feature[3]==0&&feature[4]==0&&feature[5]==0&&feature[6]==0,"static effect packet is padded to the observed 7-byte feature report");
 Check(EffectSetting(5,BrightnessOff,feature)&&feature[5]==255,"OFF uses the vendor Off enum value 255");
 Check(EnableOnePort(5,feature)&&feature[0]==0xe0&&feature[1]==0x25&&feature[2]==0,"enable packet selects one port; it does not construct a multi-port mask");
 Check(EnableChannel1Group(feature)&&feature[0]==0xe0&&feature[1]==0x2c&&feature[2]==0&&feature[3]==0x3f&&feature[4]==0&&feature[5]==0&&feature[6]==0,"Channel 1 uses one vendor multi-port enable report with big-endian mask 0x003F");
 Check(!EffectSetting(12,0,feature)&&!EnableOnePort(12,feature)&&!ColorOutput(12,red,output),"port 12 is rejected before packet generation");
 Check(ColorOutput(5,red,output)&&output.size()==255&&output[0]==0xe0&&output[1]==0x35,"color report uses the exact 255-byte output report envelope");
 bool colorBytes=true;for(unsigned i=0;i<MaxLedsPerPort;i++){size_t p=2+i*3;colorBytes&=output[p]==0x31&&output[p+1]==0x53&&output[p+2]==0x42;}
 bool paddingZero=true;for(size_t i=2+MaxLedsPerPort*3;i<output.size();i++)paddingZero&=output[i]==0;
 Check(colorBytes&&paddingZero,"27 LEDs encode R-B-G and the remaining report bytes are zero padded");
 InputReport input{};input[0]=ReportId;input[1]=4;unsigned count=0;
 Check(Channel2PortCount(input,count)&&count==4&&AvailablePortMask(count)==0x03ff,"channel-2 count 4 exposes six plus four logical ports");
 input[1]=6;Check(Channel2PortCount(input,count)&&count==6&&AvailablePortMask(count)==0x0fff,"channel-2 count 6 exposes all twelve logical ports");
 input[1]=5;Check(!Channel2PortCount(input,count),"unsupported channel-2 port count is refused");input[0]=0;input[1]=6;Check(!Channel2PortCount(input,count),"input report ID must match the Strimer collection");
 Check(RegionAvailable(0x0fff,5)&&RegionAvailable(0x0fff,Channel1GroupRegion),"single port and full Channel 1 group pass capacity gating");
 Check(!RegionAvailable(Channel1PortMask&~(1u<<4),Channel1GroupRegion)&&RegionAvailable(0x03ff,Channel1GroupRegion),"group requires all six Channel 1 ports but does not depend on Channel 2 capacity");
 Check(RegionAvailable(StrimerAdapterId,0x0fff,Channel1GroupRegion),"runtime region gate accepts the Channel 1 group for the Strimer adapter");
 Request groupRequest;strcpy_s(groupRequest.adapter,sizeof(groupRequest.adapter),StrimerAdapterId);groupRequest.zone=Channel1GroupRegion;
 Check(Valid(groupRequest),"private runtime IPC accepts virtual group index 12 for Strimer");
 strcpy_s(groupRequest.adapter,sizeof(groupRequest.adapter),"hoshizora.asrock.static");Check(!Valid(groupRequest),"private runtime IPC rejects virtual group index 12 for other adapters");
 strcpy_s(groupRequest.adapter,sizeof(groupRequest.adapter),StrimerAdapterId);groupRequest.zone=Channel1GroupRegion+1;Check(!Valid(groupRequest),"private runtime IPC rejects group indices beyond Channel 1");

 FakeTransport fake;StrimerProtocolController controller(fake);std::wstring why;unsigned queried=0;fake.input[0]=ReportId;fake.input[1]=4;
 Check(controller.QueryChannel2PortCount(queried,why)&&queried==4&&fake.calls.size()==2&&fake.calls[0].kind=='F'&&fake.calls[0].bytes[1]==0x50&&fake.calls[0].bytes[2]==1&&fake.calls[1].kind=='I',"controller query emits only the read-only port-count feature and input report");
 fake.calls.clear();DeviceRecord d;d.physicalId="hid:fixture";d.adapterId="hoshizora.lianli.strimer.static";d.connection=ConnectionState::Available;d.ownsLighting=true;
 LightingOutput color;color.kind=OutputKind::RgbFrame;color.count=3;color.bytes[0]=0x31;color.bytes[1]=0x42;color.bytes[2]=0x53;
 StrimerLightingAdapter adapter(controller);Check(adapter.Submit(d,color)==SubmitResult::Unavailable&&fake.calls.empty(),"submission without one-shot authorization sends no HID reports");
 adapter.AuthorizeOnce("wrong-device",5);Check(adapter.Submit(d,color)==SubmitResult::Unavailable&&fake.calls.empty(),"physical identity mismatch sends no HID reports");
 adapter.AuthorizeOnce(d.physicalId,13);Check(adapter.Submit(d,color)==SubmitResult::Unavailable&&fake.calls.empty(),"out-of-range authorization region sends no HID reports");
 adapter.AuthorizeOnce(d.physicalId,5);std::string previewWhy;Check(adapter.Preview(d,color,previewWhy)&&fake.calls.empty(),"adapter preview accepts one RGB color without transport activity");
 Check(adapter.Submit(d,color)==SubmitResult::Accepted&&fake.calls.size()==3,"authorized apply sends one effect, one color, then one-port enable");
 Check(fake.calls[0].kind=='F'&&fake.calls[0].bytes[1]==0x15&&fake.calls[0].bytes[5]==BrightnessHighest&&fake.calls[1].kind=='O'&&fake.calls[1].bytes[1]==0x35&&fake.calls[2].kind=='F'&&fake.calls[2].bytes[1]==0x25,"apply order and every packet stay scoped to selected logical port 5");
 Check(adapter.Submit(d,color)==SubmitResult::Unavailable&&fake.calls.size()==3,"one-shot submit cannot replay the RGB command");
 Check(!adapter.BaselineOff(4,why)&&fake.calls.size()==3,"OFF to a different port is rejected");
 Check(adapter.BaselineOff(5,why)&&fake.calls.size()==6&&fake.calls[3].kind=='F'&&fake.calls[3].bytes[1]==0x15&&fake.calls[3].bytes[5]==BrightnessOff&&fake.calls[4].kind=='O'&&fake.calls[4].bytes[1]==0x35&&fake.calls[4].bytes[2]==0&&fake.calls[5].bytes[1]==0x25,"baseline black/OFF reuses the same port and vendor Off code");
 Check(!adapter.BaselineOff(5,why)&&fake.calls.size()==6,"baseline OFF is one-shot");

 FakeTransport grouped;StrimerProtocolController groupedController(grouped);StrimerLightingAdapter groupedAdapter(groupedController);
 groupedAdapter.AuthorizeOnce(d.physicalId,Channel1GroupRegion);
 Check(groupedAdapter.Submit(d,color)==SubmitResult::Accepted&&grouped.calls.size()==13,"one Channel 1 group submit stages six ports then commits them with one group enable report");
 bool orderedApply=true;for(unsigned port=0;port<PortsPerChannel;port++){const size_t at=port*2;orderedApply&=grouped.calls[at].kind=='F'&&grouped.calls[at].bytes[0]==ReportId&&grouped.calls[at].bytes[1]==static_cast<uint8_t>(0x10|port)&&grouped.calls[at].bytes[5]==BrightnessHighest&&grouped.calls[at+1].kind=='O'&&grouped.calls[at+1].bytes[1]==static_cast<uint8_t>(0x30|port)&&grouped.calls[at+1].bytes[2]==color.bytes[0];}
 Check(orderedApply&&grouped.calls[12].kind=='F'&&grouped.calls[12].bytes[1]==0x2c&&grouped.calls[12].bytes[2]==0&&grouped.calls[12].bytes[3]==0x3f,"all per-port red frames precede one Channel 1 multi-port enable");
 Check(groupedAdapter.Submit(d,color)==SubmitResult::Unavailable&&grouped.calls.size()==13,"group color submit is one-shot and cannot be replayed");
 Check(groupedAdapter.BaselineOff(Channel1GroupRegion,why)&&grouped.calls.size()==26,"group baseline OFF stages all six ports then uses one group enable report");
 bool orderedOff=true;for(unsigned port=0;port<PortsPerChannel;port++){const size_t at=13+port*2;orderedOff&=grouped.calls[at].kind=='F'&&grouped.calls[at].bytes[1]==static_cast<uint8_t>(0x10|port)&&grouped.calls[at].bytes[5]==BrightnessOff&&grouped.calls[at+1].kind=='O'&&grouped.calls[at+1].bytes[1]==static_cast<uint8_t>(0x30|port)&&grouped.calls[at+1].bytes[2]==0;}
 Check(orderedOff&&grouped.calls[25].kind=='F'&&grouped.calls[25].bytes[1]==0x2c&&grouped.calls[25].bytes[3]==0x3f,"group OFF stages native brightness-Off for ports 1–6 before one grouped enable");
 Check(!groupedAdapter.BaselineOff(Channel1GroupRegion,why)&&grouped.calls.size()==26,"group OFF is one-shot");
 FakeTransport blackGroup;StrimerProtocolController blackController(blackGroup);StrimerLightingAdapter blackAdapter(blackController);LightingOutput black{};black.kind=OutputKind::RgbFrame;black.count=3;
 blackAdapter.AuthorizeOnce(d.physicalId,Channel1GroupRegion);
 Check(blackAdapter.Submit(d,black)==SubmitResult::Accepted&&blackGroup.calls.size()==13,"runtime zero-frame dispatch stages native OFF then commits all grouped ports together");
 bool nativeOffAll=true;for(unsigned port=0;port<PortsPerChannel;port++){const size_t at=port*2;nativeOffAll&=blackGroup.calls[at].bytes[1]==static_cast<uint8_t>(0x10|port)&&blackGroup.calls[at].bytes[5]==BrightnessOff&&blackGroup.calls[at+1].kind=='O'&&blackGroup.calls[at+1].bytes[1]==static_cast<uint8_t>(0x30|port)&&blackGroup.calls[at+1].bytes[2]==0;}
 Check(nativeOffAll&&blackGroup.calls[12].kind=='F'&&blackGroup.calls[12].bytes[1]==0x2c&&blackGroup.calls[12].bytes[3]==0x3f,"native OFF is issued for each grouped port before the one Channel 1 group enable");

 FakeTransport partial;partial.failAt=4;StrimerProtocolController partialController(partial);StrimerLightingAdapter partialAdapter(partialController);partialAdapter.AuthorizeOnce(d.physicalId,Channel1GroupRegion);
 Check(partialAdapter.Submit(d,color)==SubmitResult::Failed&&partial.calls.size()==17,"partial group apply stops red and attempts one bounded staged OFF plus group commit");
 bool cleanupAll=true;for(unsigned port=0;port<PortsPerChannel;port++){const size_t at=4+port*2;cleanupAll&=partial.calls[at].kind=='F'&&partial.calls[at].bytes[1]==static_cast<uint8_t>(0x10|port)&&partial.calls[at].bytes[5]==BrightnessOff&&partial.calls[at+1].kind=='O'&&partial.calls[at+1].bytes[1]==static_cast<uint8_t>(0x30|port)&&partial.calls[at+1].bytes[2]==0;}
 Check(cleanupAll&&partial.calls[16].kind=='F'&&partial.calls[16].bytes[1]==0x2c&&partial.calls[16].bytes[3]==0x3f,"partial group failure cleanup ends with one bounded Channel 1 multi-port enable");
 Check(partialAdapter.Submit(d,color)==SubmitResult::Unavailable&&partial.calls.size()==17,"partial group failure does not replay red");

 // Channel 2 is represented by logical indices 6 through 11. Exercise every
 // advertised port through the same production packet builder and adapter.
 for(unsigned port=6;port<12;++port){
  FakeTransport channel2;StrimerProtocolController channel2Controller(channel2);StrimerLightingAdapter channel2Adapter(channel2Controller);
  channel2Adapter.AuthorizeOnce(d.physicalId,port);
  Check(channel2Adapter.Submit(d,color)==SubmitResult::Accepted&&channel2.calls.size()==3,"Channel 2 port applies through the one-port production path");
  const uint8_t command=static_cast<uint8_t>(port);
  Check(channel2.calls[0].kind=='F'&&channel2.calls[0].bytes[1]==static_cast<uint8_t>(0x10|command)&&
        channel2.calls[1].kind=='O'&&channel2.calls[1].bytes[1]==static_cast<uint8_t>(0x30|command)&&
        channel2.calls[2].kind=='F'&&channel2.calls[2].bytes[1]==static_cast<uint8_t>(0x20|command),"Channel 2 color packet sequence retains the exact selected logical index");
  Check(channel2Adapter.BaselineOff(port,why)&&channel2.calls.size()==6&&
        channel2.calls[3].bytes[1]==static_cast<uint8_t>(0x10|command)&&channel2.calls[3].bytes[5]==BrightnessOff&&
        channel2.calls[4].kind=='O'&&channel2.calls[4].bytes[1]==static_cast<uint8_t>(0x30|command)&&channel2.calls[4].bytes[2]==0&&
        channel2.calls[5].bytes[1]==static_cast<uint8_t>(0x20|command),"Channel 2 OFF remains bound to the same logical port");
 }

 FakeTransport failing;failing.failAt=2;StrimerProtocolController failureController(failing);StrimerLightingAdapter failureAdapter(failureController);failureAdapter.AuthorizeOnce(d.physicalId,3);
 Check(failureAdapter.Submit(d,color)==SubmitResult::Failed&&failing.calls.size()==2,"failed color transfer stops before enable and is not retried");
 Check(failureAdapter.Submit(d,color)==SubmitResult::Unavailable&&failing.calls.size()==2,"failed one-shot command cannot be replayed");

 // Full L-Connect 3 Strimer Plus V2 parity checks
 unsigned completeCount=0,indivCount=0;
 for(const auto& e : hoshizora::pilot::strimer::NativeEffects){if(e.scope==ScopeComplete)++completeCount;else ++indivCount;}
 Check(std::size(hoshizora::pilot::strimer::NativeEffects)==24&&completeCount==11&&indivCount==13,"all 24 L-Connect 3 Strimer Plus V2 native effects (11 Complete + 13 Individual) exist in catalog");
 Check(SpeedByteFromPercent(0)==SpeedLowest&&SpeedByteFromPercent(25)==SpeedLower&&SpeedByteFromPercent(50)==SpeedNormal&&SpeedByteFromPercent(75)==SpeedFaster&&SpeedByteFromPercent(100)==SpeedFastest,"UI speed 0..100 maps to exact L-Connect wire speed bytes (2,1,0,255,254)");
 Check(BrightnessByteFromPercent(0)==BrightnessOff&&BrightnessByteFromPercent(25)==BrightnessLower&&BrightnessByteFromPercent(50)==BrightnessNormal&&BrightnessByteFromPercent(75)==BrightnessHigher&&BrightnessByteFromPercent(100)==BrightnessHighest,"UI brightness 0..100 maps to exact L-Connect wire brightness bytes (255=Off,3,2,1,0)");

 {
  // Firmware version query/decode + Frame get/set packet encoding
  InputReport fwIn{};fwIn[0]=ReportId;fwIn[1]=0xe0;fwIn[2]=0x52;fwIn[3]=0xff;fwIn[4]=0x40;fwIn[5]=0x17;
  unsigned maj=0,min=0;Check(ParseFirmwareVersion(fwIn,maj,min)&&maj==2&&min==4,"firmware version parser decodes Customer/Project/Major/Minor/FineTune signature cleanly");
  fwIn[2]=0x51;Check(!ParseFirmwareVersion(fwIn,maj,min),"mismatched firmware signature is rejected");
  auto qp=QueryFramePacket();Check(qp[0]==ReportId&&qp[1]==0x55&&qp[2]==0x05,"GetFrame packet matches exact 0x55 0x05 payload");
  FeatureReport sf{};Check(SetFrameFeature(120,sf)&&sf[1]==0x60&&sf[2]==0&&sf[3]==120,"SetFrame encodes valid frame count cleanly");
  Check(!SetFrameFeature(70,sf),"out-of-range SetFrame rate is rejected per vendor bounds");
 }

 {
  // Color normalization: StaticColor brightness scaling, Breathing repeat, Rainbow DefaultPalette6, Mixing 2-stop, Complete 6-stop
  const uint8_t stops[18]{100,200,50, 10,20,30, 1,2,3, 4,5,6, 7,8,9, 11,12,13};
  OutputReport out{};
  Check(NativeColorOutput(2,1,stops,1,50,out)&&out[1]==0x32&&out[2]==50&&out[3]==25&&out[4]==100,"StaticColor scales RGB by 50% and encodes R-B-G across all 27 LEDs");
  Check(NativeColorOutput(2,2,stops,1,50,out)&&out[2]==100&&out[3]==50&&out[4]==200,"Breathing preserves full RGB triplet for firmware brightness scaling");
  Check(NativeColorOutput(0,5,stops,6,100,out)&&out[2]==255&&out[3]==0&&out[4]==0&&out[17]==170&&out[18]==255&&out[19]==0,"Rainbow emits fixed DefaultPalette6 in R-B-G wire order");
  Check(NativeColorOutput(3,26,stops,6,100,out)&&out[2]==100&&out[3]==50&&out[4]==200&&out[5]==10&&out[6]==30&&out[7]==20&&out[8]==0,"Mixing emits only 2 R-B-G color stops");
  Check(NativeColorOutput(6,33,stops,6,100,out)&&out[17]==11&&out[18]==13&&out[19]==12,"ShockWave emits all 6 R-B-G stops");
 }

 {
  // Full Native Apply & MB ARGB Sync through StrimerProtocolController
  FakeTransport nt;StrimerProtocolController ctrl(nt);
  Check(ctrl.SetMotherboardSync(true,why)&&nt.calls.size()==2&&nt.calls[0].bytes[1]==0x10&&nt.calls[0].bytes[2]==64&&nt.calls[0].bytes[3]==1&&nt.calls[1].bytes[1]==0x20,"Motherboard ARGB sync sends [0xE0,0x10,64,1] then [0xE0,0x20]");
  nt.calls.clear();
  rgb::StrimerSettings s{};s.mode=static_cast<uint32_t>(rgb::StrimerMode::Native);
  s.scope[0]=ScopeComplete;s.complete[0].mode=33;s.complete[0].speed=75;s.complete[0].brightness=50;s.complete[0].direction=1;
  s.scope[1]=ScopeIndividual;for(int p=6;p<12;p++){s.individual[p].mode=32;s.individual[p].brightness=25;}
  Check(ctrl.ApplyNativeSettings(s,true,why),"mixed Ch1 Complete + Ch2 Individual native apply succeeds cleanly");
  // Expected: 2 (MB off) + 2*1 (Ch1 Complete port 0) + 2*6 (Ch2 ports 6..11) + 1 (0x2C enable) = 17 calls!
  Check(nt.calls.size()==17&&nt.calls[0].bytes[2]==64&&nt.calls[0].bytes[3]==0&&nt.calls[16].bytes[1]==0x2c&&nt.calls[16].bytes[2]==0x0f&&nt.calls[16].bytes[3]==0xc1,"releases MB sync, stages Ch1 port 0 + Ch2 ports 6..11, and commits exact big-endian mask 0x0FC1");
 }

 {
  // Multi-channel host frames across Ch1 (0..5) + Ch2 (6..9 for 4-port 2x8PIN)
  FakeTransport mf;StrimerProtocolController mc(mf);
  std::array<PortFrame,PortCount> all{};
  for(unsigned p=0;p<PortCount;p++)all[p].fill(static_cast<uint8_t>(10+p));
  const uint16_t mask10=Channel1MultiPortMask|Channel2_4MultiPortMask; // 0x03FF
  Check(mc.ApplyPortsFrameGroup(all,mask10,true,why)&&mf.calls.size()==21&&mf.calls[20].bytes[1]==0x2c&&mf.calls[20].bytes[2]==0x03&&mf.calls[20].bytes[3]==0xff,"Ch1 + Ch2 4-port host frames configure 10 ports and enable with mask 0x03FF");
 }

 {
  // Fast audio responsiveness + Hybrid Studio Music C + L-Connect 3 Drizzling Matrix
  rgb::EffectEngine eng;rgb::Settings hs{};hs.enabled=1;
  hs.strimer.mode=static_cast<uint32_t>(rgb::StrimerMode::Studio);
  hs.strimer.studio.effect=14; // Music C
  hs.strimer.studio.musicRainbow=0;hs.strimer.studio.red=255;hs.strimer.studio.green=0;hs.strimer.studio.blue=0;
  hs.strimer.studio.brightness=100;hs.strimer.studio.sensitivity=80;hs.strimer.studio.speed=5;
  hs.strimer.studioMatrixMode=37; // Drizzling
  eng.Reset(0.0);eng.Render(hs,0.016,0.0,45,nullptr,0.0);
  StrimerMatrixEngine mx;std::array<PortFrame,PortCount> out{};
  auto buildIn=[&](double t,double dt){
   StrimerMatrixInput mi{};mi.matrixMode=37;mi.studioEffect=14;mi.speed=hs.strimer.studio.speed;
   mi.direction=hs.strimer.studio.direction;mi.ch2PortCount=6;mi.dt=dt;mi.time=t;
   mi.driveLevel=eng.strimerDriveLevel;mi.drivePulse=eng.strimerDrivePulse;
   mi.audioLevel=eng.strimerFastAudio;mi.audioDriven=true;return mi;
  };
  mx.Render(eng.strimer,eng.strimerPalette,buildIn(0.016,0.016),out);
  unsigned silentEnergy=0;for(const auto& p:out)for(auto b:p)silentEnergy+=b;
  Check(silentEnergy==0,"Music C + Drizzling remains dark in silence");

  // Single frame beat spikes Strimer fast envelope AND dispatches 1 star cleanly without flooding
  eng.Render(hs,0.032,0.06,45,nullptr,0.40);
  Check(eng.strimerFastAudio>=0.70,"Strimer fast-attack envelope reacts immediately inside one tick");
  mx.Render(eng.strimer,eng.strimerPalette,buildIn(0.032,0.022),out);
  Check(mx.ActiveDropCount(0)==1&&mx.QueuedCount()==0,"first audio beat dispatches exactly 1 sequential shooting star immediately");
  for(int step=1;step<=4;step++)mx.Render(eng.strimer,eng.strimerPalette,buildIn(0.032+step*0.022,0.022),out);
  unsigned beatRed=0,beatBlue=0;
  for(unsigned p=0;p<PortCount;p++)for(unsigned l=0;l<MaxLedsPerPort;l++){beatRed+=out[p][l*3];beatBlue+=out[p][l*3+2];}
  Check(beatRed>0&&beatBlue==0,"Music C + Drizzling beat spawns shooting stars strictly preserving pure single color");

  // Rapid consecutive beats enqueue into the bounded FIFO queue and alternate Ch1 <-> Ch2 by delay
  hs.strimer.studio.speed=3; // LaunchDelaysDual[2] = 105 ms, beatGateCooldown = 91 ms
  StrimerMatrixEngine qmx;
  StrimerMatrixInput qin{};qin.matrixMode=37;qin.studioEffect=14;qin.speed=3;qin.ch2PortCount=6;qin.channelMask=3;qin.audioDriven=true;
  qin.dt=0.020;qin.driveLevel=0.8;qin.drivePulse=0.7;qin.audioLevel=0.8;
  qin.time=0.020;qmx.Render(eng.strimer,eng.strimerPalette,qin,out);
  Check(qmx.ActiveDropCount(0)==1&&qmx.ActiveDropCount(1)==0&&qmx.QueuedCount()==0,"rapid beat #1 launches first wave on Ch1 immediately");
  qin.time=0.115;qin.dt=0.095;qin.audioLevel=0.95;qin.drivePulse=0.85; // 95 ms > 91 ms gate, < 105 ms launch delay
  qmx.Render(eng.strimer,eng.strimerPalette,qin,out);
  Check((qmx.ActiveDropCount(0)+qmx.ActiveDropCount(1))==1&&qmx.QueuedCount()==1,"beat inside 105ms launch delay queues instead of flooding all 12 strips");
  qin.time=0.140;qin.dt=0.025;qin.drivePulse=0.0;qin.audioLevel=0.02;qin.driveLevel=0.02;
  qmx.Render(eng.strimer,eng.strimerPalette,qin,out);
  Check(qmx.ActiveDropCount(0)==1&&qmx.ActiveDropCount(1)==1&&qmx.QueuedCount()==0,"after launch delay expires, queued signal #2 alternates cleanly onto Ch2");
  for(int b=0;b<10;b++){qin.time+=0.080;qin.dt=0.080;qin.speed=5;qin.driveLevel=0.9;qin.drivePulse=0.8;qin.audioLevel=0.9;qmx.Render(eng.strimer,eng.strimerPalette,qin,out);}
  Check(qmx.ActiveDropCount(0)<=StrimerMatrixEngine::MaxActivePerChannel&&qmx.ActiveDropCount(1)<=StrimerMatrixEngine::MaxActivePerChannel,"active shooting stars stay capped per channel so HID dirty ports never saturate all 12");
  qin.driveLevel=0.0;qin.drivePulse=0.0;qin.audioLevel=0.0;
  for(int k=0;k<120;k++){qin.time+=0.040;qin.dt=0.040;qmx.Render(eng.strimer,eng.strimerPalette,qin,out);}
  Check(qmx.ActiveDropCount(0)==0&&qmx.ActiveDropCount(1)==0,"shooting stars finish gliding gracefully and clear back to dark idle");

  // Stale queued beats expire during silence rather than triggering seconds late; matrix=0 clears state
  StrimerMatrixEngine ttlMx;
  StrimerMatrixInput tin{};tin.matrixMode=37;tin.studioEffect=14;tin.speed=1;tin.ch2PortCount=6;tin.channelMask=1;tin.audioDriven=true;
  for(int b=0;b<5;b++){tin.time=0.040+b*0.130;tin.dt=0.040;tin.driveLevel=0.9;tin.drivePulse=0.8;tin.audioLevel=0.9;ttlMx.Render(eng.strimer,eng.strimerPalette,tin,out);}
  Check(ttlMx.QueuedCount()>=1,"rapid burst leaves queued signal(s) awaiting launch window");
  tin.time+=0.45;tin.dt=0.040;tin.driveLevel=0.0;tin.drivePulse=0.0;tin.audioLevel=0.0;
  ttlMx.Render(eng.strimer,eng.strimerPalette,tin,out);
  Check(ttlMx.QueuedCount()==0,"stale queued beats expire cleanly during silence instead of lagging behind music");
  tin.matrixMode=0;ttlMx.Render(eng.strimer,eng.strimerPalette,tin,out);
  Check(ttlMx.QueuedCount()==0&&ttlMx.ActiveDropCount(0)==0,"switching back to matrixMode=0 resets leftover drop/queue state");

  // Differential HID frame writer sends ONLY dirty ports while preserving full multi-port enable mask
  FakeTransport df;StrimerProtocolController dc(df);
  std::array<PortFrame,PortCount> dFrames{};dFrames[2][0]=200;dFrames[7][3]=150;
  Check(dc.ApplyPortsFrameDelta(dFrames,AllPortsMultiMask,0,false,why)&&df.calls.empty(),"zero dirty mask skips HID bus completely");
  const uint16_t twoDirty=static_cast<uint16_t>((1u<<2)|(1u<<7));
  Check(dc.ApplyPortsFrameDelta(dFrames,AllPortsMultiMask,twoDirty,false,why)&&df.calls.size()==3,"2 dirty ports emit only 2 Output reports plus 1 EnableMultiPort");
  Check(df.calls[0].bytes[1]==0x32&&df.calls[1].bytes[1]==0x37&&df.calls[2].bytes[1]==0x2c&&df.calls[2].bytes[2]==0x0f&&df.calls[2].bytes[3]==0xff,"delta update touches only ports 2 and 7 while keeping full 0x0FFF mask active");
  df.calls.clear();
  Check(dc.ApplyPortsFrameDelta(dFrames,AllPortsMultiMask,twoDirty,false,why,false)&&df.calls.size()==2&&df.calls[0].bytes[1]==0x32&&df.calls[1].bytes[1]==0x37,"commitEnable=false writes dirty output ports cleanly without 0x2C re-trigger");

  // Exercise all 24 catalog modes through matrix engine with 4-port Ch2 and brightness=0 safety
  hs.strimer.studio.brightness=0;eng.Render(hs,0.20,0.08,45,nullptr,0.5);
  for(const auto& e : hoshizora::pilot::strimer::NativeEffects){
   StrimerMatrixInput mi=buildIn(0.22,0.016);mi.matrixMode=e.mode;mi.ch2PortCount=4;
   mx.Render(eng.strimer,eng.strimerPalette,mi,out);
   unsigned zSum=0;for(const auto& p:out)for(auto b:p)zSum+=b;
   Check(zSum==0,"matrix engine honors Studio brightness=0 across all L-Connect modes cleanly");
  }
 }

 {
  // Strimer Follow Center and Studio (Matrix=None) Music C match GPU/RAM/PCB/Moon envelope & intensity
  rgb::EffectEngine eng,refEng;rgb::Settings syncSet{};syncSet.enabled=1;syncSet.synchronized=1;syncSet.targetMask=7;
  syncSet.global.effect=14;syncSet.global.musicRainbow=0;syncSet.global.red=255;syncSet.global.green=0;syncSet.global.blue=0;
  syncSet.global.brightness=100;syncSet.global.sensitivity=40;syncSet.global.speed=2;
  syncSet.moon.mode=2;syncSet.moon.enabled=1;
  syncSet.strimer.mode=static_cast<uint32_t>(rgb::StrimerMode::FollowCenter);syncSet.strimer.channelMask=1;
  eng.Reset(0.0);
  bool fcExact=true,anyLit=false;
  for(int step=1;step<=6;++step){
   const double t=step*0.016,rms=(step<=2?0.08:0.0),peak=(step<=2?0.45:0.0);
   eng.Render(syncSet,t,rms,45,nullptr,peak);
   anyLit|=(eng.strimer[0]>0);
   fcExact&=(eng.strimer[0]==eng.bridge.colors[0][0].r&&eng.strimer[1]==eng.bridge.colors[0][0].g&&eng.strimer[2]==eng.bridge.colors[0][0].b);
   for(int i=0;i<100;++i)fcExact&=(eng.strimer[i*3]==eng.pcb[i*3]&&eng.strimer[i*3+1]==eng.pcb[i*3+1]&&eng.strimer[i*3+2]==eng.pcb[i*3+2]&&eng.strimer[i*3]==eng.moon[i*3]&&eng.strimer[i*3+1]==eng.moon[i*3+1]&&eng.strimer[i*3+2]==eng.moon[i*3+2]);
  }
  Check(anyLit&&fcExact,"Strimer Follow Center Music C matches GPU/PCB/Coolmoon pixels identically during attack and decay");

  rgb::Settings studioSet=syncSet;studioSet.strimer.mode=static_cast<uint32_t>(rgb::StrimerMode::Studio);
  studioSet.strimer.studio=syncSet.global;studioSet.strimer.studioMatrixMode=0;
  eng.Reset(0.0);refEng.Reset(0.0);
  bool studioNoneEnvelope=true,studioLit=false;
  for(int step=1;step<=6;++step){
   const double t=step*0.016,rms=(step<=2?0.08:0.0),peak=(step<=2?0.45:0.0);
   eng.Render(studioSet,t,rms,45,nullptr,peak);
   refEng.Render(syncSet,t,rms,45,nullptr,peak);
   studioLit|=(eng.strimer[0]>0);
   studioNoneEnvelope&=(std::fabs(eng.strimerFastAudio-refEng.level)<1e-9);
  }
  Check(studioLit&&studioNoneEnvelope,"Strimer Studio Music C (Matrix=None) uses same smoothed audio envelope as GPU/RAM/PCB/Moon");
 }

 WorkerIsolationTests();
 std::cout<<checks<<" Strimer protocol/adapter checks, "<<failures<<" failures. Fake transport only; no device handle or hardware report sent.\n";
 return failures?1:0;
}
