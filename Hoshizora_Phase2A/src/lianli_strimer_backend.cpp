#include "lianli_strimer_backend.h"
#include <hidsdi.h>
#include <hidpi.h>

namespace hoshizora::pilot {
void StrimerProtocolController::PaceWrite()const{
 if(transport_.IsHardware())Sleep(2);
}
bool StrimerProtocolController::QueryChannel2PortCount(unsigned&count,std::wstring&why){
 count=0;if(!transport_.Ready()){why=L"Strimer HID interface is not open.";return false;}
 const auto query=strimer::QueryChannel2PortCount();strimer::InputReport reply{};reply[0]=strimer::ReportId;
 if(!transport_.SetFeature(query)){why=L"Strimer channel-2 port-count feature query failed.";return false;}
 if(!transport_.GetInput(reply)){why=L"Strimer channel-2 port-count input report failed.";return false;}
 if(!strimer::Channel2PortCount(reply,count)){why=L"Strimer returned an unsupported channel-2 port count.";return false;}
 why=L"Strimer channel-2 port count read; physical cable-to-port wiring remains unverified.";return true;
}
bool StrimerProtocolController::QueryFirmwareVersion(unsigned&major,unsigned&minor,std::wstring&why){
 major=minor=0;if(!transport_.Ready()){why=L"Strimer HID interface is not open.";return false;}
 const auto query=strimer::QueryFirmwareVersionPacket();strimer::InputReport reply{};reply[0]=strimer::ReportId;
 if(!transport_.SetFeature(query)){why=L"Strimer firmware query feature report failed.";return false;}
 PaceWrite();
 if(!transport_.GetInput(reply)){why=L"Strimer firmware version input report failed.";return false;}
 if(!strimer::ParseFirmwareVersion(reply,major,minor)){why=L"Strimer firmware response signature was not recognized.";return false;}
 why=L"Strimer firmware v"+std::to_wstring(major)+L"."+std::to_wstring(minor)+L" read.";return true;
}
bool StrimerProtocolController::SetMotherboardSync(bool enable,std::wstring&why){
 if(!transport_.Ready()){why=L"Strimer HID interface is not open.";return false;}
 const auto setting=strimer::MotherboardSyncSetting(enable);
 if(!transport_.SetFeature(setting)){why=L"Strimer motherboard sync setting report failed.";return false;}
 PaceWrite();
 strimer::FeatureReport en{};
 if(!strimer::EnableOnePort(0,en)||!transport_.SetFeature(en)){why=L"Strimer motherboard sync enable report failed.";return false;}
 PaceWrite();
 why=enable?L"Strimer Plus V2 switched to Motherboard ARGB Sync.":L"Strimer Plus V2 released Motherboard ARGB Sync.";return true;
}
bool StrimerProtocolController::ApplyNativeSettings(const rgb::StrimerSettings&s,bool clearMbSync,std::wstring&why){
 if(!transport_.Ready()){why=L"Strimer HID interface is not open.";return false;}
 if(clearMbSync&&!SetMotherboardSync(false,why))return false;
 uint16_t enableMask=0;
 auto sendPort=[&](unsigned port,const rgb::StrimerNativePreset&p){
  strimer::FeatureReport feat{};strimer::OutputReport color{};
  const uint8_t speedByte=strimer::SpeedByteFromPercent(p.speed);
  const uint8_t brightByte=strimer::BrightnessByteFromPercent(p.brightness);
  const uint8_t dirByte=p.direction?strimer::LeftDirection:strimer::RightDirection;
  if(!strimer::NativeEffectSetting(port,p.mode,speedByte,dirByte,brightByte,feat)||
     !strimer::NativeColorOutput(port,p.mode,p.colors,6,p.brightness,color)){
   why=L"Invalid Strimer native preset parameter.";return false;
  }
  if(!transport_.SetFeature(feat)){why=L"Strimer native effect feature report failed.";return false;}
  PaceWrite();
  if(!transport_.WriteOutput(color)){why=L"Strimer native color output report failed.";return false;}
  PaceWrite();
  enableMask|=static_cast<uint16_t>(1u<<port);
  return true;
 };
 for(unsigned ch=0;ch<2;ch++){
  if(s.scope[ch]==strimer::ScopeComplete){
   if(!sendPort(ch*strimer::PortsPerChannel,s.complete[ch]))return false;
  }else{
   for(unsigned sub=0;sub<strimer::PortsPerChannel;sub++){
    const unsigned port=ch*strimer::PortsPerChannel+sub;
    if(!sendPort(port,s.individual[port]))return false;
   }
  }
 }
 strimer::FeatureReport en{};
 if(!strimer::EnableMultiPort(enableMask,en)||!transport_.SetFeature(en)){
  why=L"Strimer native multi-port enable failed.";return false;
 }
 why=L"Strimer hardware-native L-Connect presets applied across Channel 1 and Channel 2 (zero host CPU/RAM frame loop).";
 return true;
}
bool StrimerProtocolController::ConfigureColor(unsigned port,const std::array<uint8_t,3>&rgb,uint8_t brightness,std::wstring&why){
 if(port>=strimer::PortCount||!transport_.Ready()){why=L"Invalid Strimer port or closed HID interface.";return false;}
 strimer::FeatureReport setting{};strimer::OutputReport color{};
 if(!strimer::EffectSetting(port,brightness,setting)||!strimer::ColorOutput(port,rgb,color)){why=L"Strimer color configuration is outside its supported port range.";return false;}
 if(!transport_.SetFeature(setting)){why=L"Strimer effect-setting feature report failed; device state is unknown.";return false;}
 PaceWrite();
 if(!transport_.WriteOutput(color)){why=L"Strimer color output report failed; device state is unknown.";return false;}
 PaceWrite();
 why=L"Strimer effect and color configuration accepted; port enable has not been sent.";return true;
}
bool StrimerProtocolController::ApplyStatic(unsigned port,const std::array<uint8_t,3>&rgb,std::wstring&why){
 if(!ConfigureColor(port,rgb,strimer::BrightnessHighest,why))return false;
 strimer::FeatureReport enable{};if(!strimer::EnableOnePort(port,enable)||!transport_.SetFeature(enable)){why=L"Strimer one-port enable report failed; device state is unknown.";return false;}
 why=L"Strimer static color accepted by the HID transport; optical output is not verified.";return true;
}
bool StrimerProtocolController::ApplyOff(unsigned port,std::wstring&why){
 if(!ConfigureColor(port,{0,0,0},strimer::BrightnessOff,why))return false;
 strimer::FeatureReport enable{};if(!strimer::EnableOnePort(port,enable)||!transport_.SetFeature(enable)){why=L"Strimer one-port OFF enable report failed; state is unknown.";return false;}
 why=L"Strimer black/OFF accepted by the HID transport; optical output is not verified.";return true;
}
bool StrimerProtocolController::ApplyStaticPortsGroup(uint16_t portMask,const std::array<uint8_t,3>&rgb,std::wstring&why){
 if(!transport_.Ready()){why=L"Strimer HID interface is not open.";return false;}
 portMask&=strimer::AllPortsMultiMask;if(!portMask)portMask=strimer::Channel1MultiPortMask;
 for(unsigned port=0;port<strimer::PortCount;port++)if(portMask&(1u<<port)){if(!ConfigureColor(port,rgb,strimer::BrightnessHighest,why))return false;}
 strimer::FeatureReport enable{};if(!strimer::EnableMultiPort(portMask,enable)||!transport_.SetFeature(enable)){why=L"Strimer multi-port enable report failed; device state is unknown.";return false;}
 why=L"Strimer selected channels configured and enabled together by one multi-port feature report; optical output is not verified.";return true;
}
bool StrimerProtocolController::ApplyOffPortsGroup(uint16_t portMask,std::wstring&why){
 if(!transport_.Ready()){why=L"Strimer HID interface is not open.";return false;}
 portMask&=strimer::AllPortsMultiMask;if(!portMask)portMask=strimer::Channel1MultiPortMask;
 bool allConfigured=true;std::wstring firstFailure;
 for(unsigned port=0;port<strimer::PortCount;port++)if(portMask&(1u<<port)){std::wstring portWhy;if(!ConfigureColor(port,{0,0,0},strimer::BrightnessOff,portWhy)){allConfigured=false;if(firstFailure.empty())firstFailure=portWhy;}}
 strimer::FeatureReport enable{};const bool groupEnabled=strimer::EnableMultiPort(portMask,enable)&&transport_.SetFeature(enable);
 if(!allConfigured||!groupEnabled){why=firstFailure.empty()?L"Strimer group OFF configuration or multi-port enable failed; device state is unknown.":firstFailure;return false;}
 why=L"Strimer selected ports staged for native OFF and enabled together; optical output is not verified.";return true;
}
bool StrimerProtocolController::ApplyPortsFrameDelta(const std::array<strimer::PortFrame,strimer::PortCount>&frames,uint16_t enableMask,uint16_t dirtyMask,bool configure,std::wstring&why,bool commitEnable){
 if(!transport_.Ready()){why=L"Strimer HID interface is not open.";return false;}
 enableMask&=strimer::AllPortsMultiMask;if(!enableMask)enableMask=strimer::Channel1MultiPortMask;
 dirtyMask&=enableMask;
 if(dirtyMask==0&&!configure){why=L"Strimer ports unchanged; USB transfer skipped.";return true;}
 unsigned sent=0;
 for(unsigned port=0;port<strimer::PortCount;port++)if(dirtyMask&(1u<<port)){
  if(configure){
   strimer::FeatureReport setting{};if(!strimer::EffectSetting(port,strimer::BrightnessHighest,setting)||!transport_.SetFeature(setting)){why=L"Strimer frame-mode configuration failed; device state is unknown.";return false;}
   if(transport_.IsHardware())Sleep(1);
  }
  strimer::OutputReport output{};if(!strimer::ColorFrameOutput(port,frames[port],output)||!transport_.WriteOutput(output)){why=L"Strimer RGB frame report failed; device state is unknown.";return false;}
  ++sent;
  // Brief inter-packet breathing room keeps 0CF2:A200 USB Interrupt OUT FIFO clean on multi-port bursts.
  if(transport_.IsHardware()&&(sent%3u)==0u)Sleep(1);
 }
 if(commitEnable||configure){
  strimer::FeatureReport enable{};if(!strimer::EnableMultiPort(enableMask,enable)||!transport_.SetFeature(enable)){why=L"Strimer group activation failed; device state is unknown.";return false;}
  PaceWrite();
 }
 why=L"Strimer RGB frames were staged and group-activated. Transport accepted; visual timing is not verified.";return true;
}
bool StrimerProtocolController::ApplyPortsFrameGroup(const std::array<strimer::PortFrame,strimer::PortCount>&frames,uint16_t portMask,bool configure,std::wstring&why){
 portMask&=strimer::AllPortsMultiMask;if(!portMask)portMask=strimer::Channel1MultiPortMask;
 return ApplyPortsFrameDelta(frames,portMask,portMask,configure,why);
}
bool StrimerProtocolController::ApplyStaticChannel1Group(const std::array<uint8_t,3>&rgb,std::wstring&why){
 return ApplyStaticPortsGroup(strimer::Channel1MultiPortMask,rgb,why);
}
bool StrimerProtocolController::ApplyOffChannel1Group(std::wstring&why){
 return ApplyOffPortsGroup(strimer::Channel1MultiPortMask,why);
}
bool StrimerProtocolController::ApplyChannel1FrameGroup(const std::array<strimer::PortFrame,strimer::PortsPerChannel>&frames,bool configure,std::wstring&why){
 std::array<strimer::PortFrame,strimer::PortCount> all{};
 for(unsigned i=0;i<strimer::PortsPerChannel;i++)all[i]=frames[i];
 return ApplyPortsFrameGroup(all,strimer::Channel1MultiPortMask,configure,why);
}
bool StrimerLightingAdapter::Preview(const DeviceRecord&d,const LightingOutput&o,std::string&why){
 if(d.adapterId!=AdapterId()||o.kind!=OutputKind::RgbFrame||o.count!=3){why="Strimer adapter accepts one static RGB color only";return false;}
 why="Planned Strimer static RGB (27 LED values per selected port, native R-B-G wire order); no HID command sent.";return true;
}
SubmitResult StrimerLightingAdapter::Submit(const DeviceRecord&d,const LightingOutput&o){
 if(!authorized_||used_||!portMask_||d.physicalId!=physical_||d.adapterId!=AdapterId()||!d.ownsLighting||d.connection!=ConnectionState::Available)return SubmitResult::Unavailable;
 if(o.kind!=OutputKind::RgbFrame||o.count!=3)return SubmitResult::Unsupported;
 used_=true;authorized_=false;std::wstring why;
 const std::array<uint8_t,3>rgb{o.bytes[0],o.bytes[1],o.bytes[2]};
 const bool off=rgb[0]==0&&rgb[1]==0&&rgb[2]==0;
 if(region_==strimer::Channel1GroupRegion){
  const bool ok=off?controller_.ApplyOffChannel1Group(why):controller_.ApplyStaticChannel1Group(rgb,why);
  if(!ok){if(!off){std::wstring cleanupWhy;controller_.ApplyOffChannel1Group(cleanupWhy);}submitted_=false;return SubmitResult::Failed;}
  submitted_=true;return SubmitResult::Accepted;
 }
 for(unsigned port=0;port<strimer::PortCount;port++)if(portMask_&(1u<<port)){
  if((off?controller_.ApplyOff(port,why):controller_.ApplyStatic(port,rgb,why)))continue;
  submitted_=false;return SubmitResult::Failed;
 }
 submitted_=true;return SubmitResult::Accepted;
}
bool StrimerLightingAdapter::BaselineOff(unsigned region,std::wstring&why){
 if(!submitted_||offUsed_||region!=region_||!portMask_){why=L"Strimer baseline OFF is outside the accepted port/group trial scope.";return false;}
 if(region_==strimer::Channel1GroupRegion){offUsed_=true;return controller_.ApplyOffChannel1Group(why);}
 offUsed_=true;bool all=true;std::wstring firstFailure;
 for(unsigned port=0;port<strimer::PortCount;port++)if(portMask_&(1u<<port)){std::wstring portWhy;if(!controller_.ApplyOff(port,portWhy)){all=false;if(firstFailure.empty())firstFailure=portWhy;}}
 if(!all){why=firstFailure.empty()?L"Strimer OFF write failed; state is unknown.":firstFailure;return false;}
 why=L"Strimer black/OFF accepted by the HID transport; optical output is not verified.";return true;
}

namespace {
HANDLE Handle(void*p){return static_cast<HANDLE>(p);}
bool CapsMatch(PHIDP_PREPARSED_DATA prep){
 HIDP_CAPS caps{};return HidP_GetCaps(prep,&caps)==HIDP_STATUS_SUCCESS&&caps.UsagePage==strimer::UsagePage&&caps.Usage==strimer::Usage&&
  caps.InputReportByteLength==strimer::InputReportBytes&&caps.OutputReportByteLength==strimer::OutputReportBytes&&caps.FeatureReportByteLength==strimer::FeatureReportBytes;
}
}
bool LianLiStrimerHidTransport::OpenExact(const Identity&id,std::wstring&why){
 Close();if(!strimer::ExactIdentity(id)){why=L"Strimer identity or report descriptor does not match the reviewed 0CF2:A200 MI_01 interface.";return false;}
 HANDLE h=CreateFileW(id.path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
 if(h==INVALID_HANDLE_VALUE){why=L"Could not open the exact Strimer HID interface exclusively.";return false;}
 HIDD_ATTRIBUTES attributes{};attributes.Size=sizeof(attributes);PHIDP_PREPARSED_DATA prep=nullptr;
 const bool valid=HidD_GetAttributes(h,&attributes)&&attributes.VendorID==strimer::VendorId&&attributes.ProductID==strimer::ProductId&&
  HidD_GetPreparsedData(h,&prep)&&CapsMatch(prep);
 if(prep)HidD_FreePreparsedData(prep);
 HANDLE ev=valid?CreateEventW(nullptr,TRUE,FALSE,nullptr):nullptr;
 if(!valid||!ev){if(ev)CloseHandle(ev);CloseHandle(h);why=valid?L"Could not create Strimer HID I/O event; no report sent.":L"Opened Strimer interface failed its second descriptor check; no report sent.";return false;}
 device_=h;writeEvent_=ev;why=L"Exact Strimer interface opened; no firmware, port settings or lighting changed.";return true;
}
bool LianLiStrimerHidTransport::Ready()const{return device_&&Handle(device_)!=INVALID_HANDLE_VALUE;}
bool LianLiStrimerHidTransport::SetFeature(const strimer::FeatureReport&report){
  if(!Ready()||report[0]!=strimer::ReportId)return false;return HidD_SetFeature(Handle(device_),const_cast<uint8_t*>(report.data()),static_cast<ULONG>(report.size()))!=FALSE;
}
bool LianLiStrimerHidTransport::WriteOutput(const strimer::OutputReport&report){
 if(!Ready()||report[0]!=strimer::ReportId||!writeEvent_)return false;
 HANDLE ev=Handle(writeEvent_);ResetEvent(ev);
 OVERLAPPED ov{};ov.hEvent=ev;
 DWORD written=0;BOOL ok=WriteFile(Handle(device_),report.data(),static_cast<DWORD>(report.size()),&written,&ov);
  if(!ok&&GetLastError()==ERROR_IO_PENDING){const DWORD wait=WaitForSingleObject(ev,150);if(wait==WAIT_OBJECT_0)ok=GetOverlappedResult(Handle(device_),&ov,&written,FALSE);else{CancelIoEx(Handle(device_),&ov);GetOverlappedResult(Handle(device_),&ov,&written,TRUE);ok=FALSE;}}
  return ok&&written==strimer::OutputReportBytes;
}
bool LianLiStrimerHidTransport::GetInput(strimer::InputReport&report){
 if(!Ready())return false;report.fill(0);report[0]=strimer::ReportId;return HidD_GetInputReport(Handle(device_),report.data(),static_cast<ULONG>(report.size()))!=FALSE;
}
void LianLiStrimerHidTransport::Close(){if(Ready()){CancelIoEx(Handle(device_),nullptr);CloseHandle(Handle(device_));}if(writeEvent_){CloseHandle(Handle(writeEvent_));writeEvent_=nullptr;}device_=reinterpret_cast<void*>(static_cast<intptr_t>(-1));}
}
