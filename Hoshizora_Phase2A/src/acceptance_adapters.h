#pragma once
#include "pilot_channel.h"
#include "asrock_lighting_adapter.h"
#include "coolmoon_lighting_adapter.h"
#include "lianli_strimer_backend.h"
#include "vendor_lighting_adapter.h"
namespace hoshizora::pilot {
// Narrow lifecycle extension for the private acceptance worker. Rendering and
// generic routing depend only on LightingAdapter, not on these vendor classes.
class AcceptanceAdapter:public LightingAdapter {
public:
 virtual bool IdentityMatches(const Identity&)const=0;
 virtual bool Open(const Identity&,Reply&,std::wstring&)=0;
 virtual void Arm(const std::string&,unsigned)=0;
 virtual bool BaselineOff(unsigned,std::wstring&)=0;
 virtual void RefreshDiagnostics(Reply&)const{} // No I/O; unrelated adapters have no raw HID trace.
 virtual bool ReadControllerState(unsigned,std::wstring&why){why=L"Controller state query is unavailable for this adapter.";return false;}
 virtual void Close()=0;
 virtual LightingCapabilities Capabilities()const=0;
};
class AsrockAcceptance final:public AcceptanceAdapter {
 rgb::MotherboardBackend backend_;AsrockLightingAdapter bridge_{backend_};
public:
 const char*AdapterId()const override{return bridge_.AdapterId();}
 bool IdentityMatches(const Identity&id)const override{return id.vid==0x26ce&&id.pid==0x01a2;}
 LightingCapabilities Capabilities()const override{return bridge_.Capabilities();}
 bool Preview(const DeviceRecord&d,const LightingOutput&o,std::string&why)override{return bridge_.Preview(d,o,why);}
 SubmitResult Submit(const DeviceRecord&d,const LightingOutput&o)override{return bridge_.Submit(d,o);}
 bool Open(const Identity&id,Reply&r,std::wstring&why)override{
  const bool opened=backend_.InitializeExact(id.path,why);RefreshDiagnostics(r);if(!opened)return false;rgb::Response info;backend_.Describe(info);
  for(uint32_t i=0;i<info.deviceCount;i++){const auto&d=info.devices[i];if(d.kind==4&&d.index>=0&&d.index<8){r.available|=1u<<d.index;r.counts[d.index]=d.leds;}}return true;
 }
 void Arm(const std::string&id,unsigned region)override{bridge_.AuthorizeOnce(id,1u<<region);}
 bool ReadControllerState(unsigned region,std::wstring&why)override{return backend_.ReadZoneState(region,why);}
 bool BaselineOff(unsigned region,std::wstring&why)override{LightingOutput off;off.kind=OutputKind::RgbFrame;off.count=3;return backend_.Apply(bridge_.Command(off,1u<<region,true),why);}
 void RefreshDiagnostics(Reply&r)const override{
  const auto trace=backend_.Diagnostics();r.hidDiagnosticsAvailable=true;r.hidTransferCount=trace.count;r.hidTransfersDropped=trace.dropped;
  for(unsigned i=0;i<trace.count&&i<16;i++){const auto&s=trace.records[i];auto&d=r.hidTransfers[i];d={};
   d.startedMs=s.startedMs;d.completedMs=s.completedMs;d.requestedBytes=s.requestedBytes;d.transferredBytes=s.transferredBytes;d.payloadBytes=s.payloadBytes;
   d.win32Error=s.win32Error;d.resultError=s.resultError;d.write=s.write;d.apiInvoked=s.apiInvoked;d.transferredKnown=s.transferredKnown;d.success=s.success;d.timedOut=s.timedOut;
   std::copy(s.bytes.begin(),s.bytes.end(),std::begin(d.bytes));
  }
 }
 void Close()override{bridge_.Revoke();backend_.Shutdown();}
};
class CoolmoonAcceptance final:public AcceptanceAdapter {
 rgb::MooncenterBackend backend_;CoolmoonLightingAdapter bridge_{backend_};
public:
 const char*AdapterId()const override{return bridge_.AdapterId();}
 bool IdentityMatches(const Identity&id)const override{return id.vid==0x1a86&&id.pid==0xfe05&&id.usagePage==0xff00;}
 LightingCapabilities Capabilities()const override{return bridge_.Capabilities();}
 bool Preview(const DeviceRecord&d,const LightingOutput&o,std::string&why)override{return bridge_.Preview(d,o,why);}
 SubmitResult Submit(const DeviceRecord&d,const LightingOutput&o)override{return bridge_.Submit(d,o);}
 bool Open(const Identity&id,Reply&r,std::wstring&why)override{
  if(!backend_.InitializeExact(id.path,why))return false;rgb::MoonStatus info;backend_.Describe(info);CopyQueriedHubMetadata(r,info);
  for(auto count:info.leds)r.counts[0]+=count;
  if(!strcmp(info.firmware,"2.4.9")&&r.counts[0])r.available=1;
  else why=L"Hub metadata read, but this firmware/static group is not approved by the current adapter profile.";
  return true;
 }
 void Arm(const std::string&id,unsigned region)override{if(region==0)bridge_.AuthorizeOnce(id);}
 bool BaselineOff(unsigned region,std::wstring&why)override{if(region!=0)return false;LightingOutput off;off.kind=OutputKind::RgbFrame;off.count=3;rgb::MoonExtended lightingOnly{};return backend_.Apply(bridge_.Command(off,true),lightingOnly,why);}
 void Close()override{backend_.Shutdown();}
};
class LianLiStrimerAcceptance final:public AcceptanceAdapter {
 LianLiStrimerHidTransport transport_;StrimerProtocolController protocol_{transport_};StrimerLightingAdapter bridge_{protocol_};
public:
 const char*AdapterId()const override{return bridge_.AdapterId();}
 bool IdentityMatches(const Identity&id)const override{return strimer::ExactIdentity(id);}
 LightingCapabilities Capabilities()const override{return StrimerLightingAdapter::Capabilities();}
 bool Preview(const DeviceRecord&d,const LightingOutput&o,std::string&why)override{return bridge_.Preview(d,o,why);}
 SubmitResult Submit(const DeviceRecord&d,const LightingOutput&o)override{return bridge_.Submit(d,o);}
 bool Open(const Identity&id,Reply&r,std::wstring&why)override{
  if(!IdentityMatches(id)||!transport_.OpenExact(id,why))return false;unsigned channel2=0;
  if(!protocol_.QueryChannel2PortCount(channel2,why)){transport_.Close();return false;}
  r.available=strimer::AvailablePortMask(channel2);if(!r.available){transport_.Close();why=L"Strimer returned no supported output ports.";return false;}
  why=L"Strimer port-count configuration read. Available list describes controller port capacity, not physical cable wiring.";return true;
 }
 void Arm(const std::string&id,unsigned region)override{bridge_.AuthorizeOnce(id,region);}
 bool BaselineOff(unsigned region,std::wstring&why)override{return bridge_.BaselineOff(region,why);}
 void Close()override{bridge_.Revoke();transport_.Close();}
};
// Production bridge preview is available before SDK discovery. This explicit
// blocker prevents a provider row from becoming an invented ready device.
class VendorAcceptance final:public AcceptanceAdapter {
 rgb::Backend backend_;VendorLightingAdapter bridge_;
public:
 explicit VendorAcceptance(int kind):bridge_(backend_,kind){}
 const char* AdapterId()const override{return bridge_.AdapterId();}
 LightingCapabilities Capabilities()const override{return bridge_.Capabilities();}
 bool IdentityMatches(const Identity&id)const override{return id.vid==0&&id.pid==0&&id.instance==L"unbound-provider-preview";}
 bool Preview(const DeviceRecord&d,const LightingOutput&o,std::string&why)override{return bridge_.Preview(d,o,why);}
 SubmitResult Submit(const DeviceRecord&d,const LightingOutput&o)override{return bridge_.Submit(d,o);}
 bool Open(const Identity&,Reply&,std::wstring&why)override{why=L"Vendor RGB controller is not bound. SDK initialization, exact controller identity and scoped acceptance are not yet enabled.";return false;}
 void Arm(const std::string&,unsigned)override{} // Never infer SDK IDs from OS metadata.
 bool BaselineOff(unsigned,std::wstring&)override{return false;}
 void Close()override{backend_.Shutdown();}
};
inline std::unique_ptr<AcceptanceAdapter> CreateAcceptanceAdapter(const char*id){
 if(!strcmp(id,"hoshizora.asrock.static"))return std::make_unique<AsrockAcceptance>();
 if(!strcmp(id,"hoshizora.coolmoon.static"))return std::make_unique<CoolmoonAcceptance>();
 if(!strcmp(id,"hoshizora.lianli.strimer.static"))return std::make_unique<LianLiStrimerAcceptance>();
 if(!strcmp(id,"hoshizora.colorful.static"))return std::make_unique<VendorAcceptance>(1);
 if(!strcmp(id,"hoshizora.lexar.static"))return std::make_unique<VendorAcceptance>(2);
 return {}; // Unknown adapters remain unavailable; no generic HID guessing.
}
}
