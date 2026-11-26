#pragma once
#include "hoshizora_registry.h"
#include "vendor_backend.h"
#include <cstdio>
namespace hoshizora::pilot {
class VendorLightingAdapter final:public LightingAdapter {
 rgb::Backend& backend_;int kind_;std::string physical_,sdkId_;int index_=-1;bool armed_=false;
public:
 VendorLightingAdapter(rgb::Backend&b,int kind):backend_(b),kind_(kind){}
 const char* AdapterId()const override{return kind_==1?"hoshizora.colorful.static":"hoshizora.lexar.static";}
 static LightingCapabilities Capabilities(){LightingCapabilities c;c.flags=OnOff|Rgb|SingleColor|BrightnessContinuous;c.zones=1;return c;}
 // Arm only after SDK enumeration in an approved isolated target session. The
 // opaque ID is the RGB controller ID, never a model name or SMBIOS slot.
 bool AuthorizeOnce(const std::string&physical,int index,const std::string&sdkId){
  armed_=!physical.empty()&&index>=0&&index<32&&!sdkId.empty()&&sdkId.size()<128;
  physical_=physical;index_=index;sdkId_=sdkId;return armed_;
 }
 bool Preview(const DeviceRecord&d,const LightingOutput&o,std::string&why)override{
  if((kind_!=1&&kind_!=2)||d.adapterId!=AdapterId()||o.kind!=OutputKind::RgbFrame||o.count!=3){why="Vendor static bridge rejects this output";return false;}
  why="Scoped SDK static bridge planned; no DLL initialization or hardware access. Exact RGB controller identity, dependency audit and authorization required.";return true;
 }
 SubmitResult Submit(const DeviceRecord&d,const LightingOutput&o)override{
  std::string why;if(!Preview(d,o,why))return SubmitResult::Unsupported;
  if(!armed_||!d.ownsLighting||d.connection!=ConnectionState::Available||d.physicalId!=physical_)return SubmitResult::Unavailable;
  armed_=false;std::wstring error;
  return backend_.ApplyStaticDevice(kind_,index_,sdkId_,{o.bytes[0],o.bytes[1],o.bytes[2]},error)?SubmitResult::Accepted:SubmitResult::Failed;
 }
};
inline bool ValidateVendorControllerSet(const rgb::Device*controllers,unsigned count){
 if(!controllers||!count||count>32)return false;
 for(unsigned i=0;i<count;i++){
  const auto&d=controllers[i];
  if((d.kind!=1&&d.kind!=2)||d.index<0||d.index>=32||!d.id[0]||d.id[127]||d.channels<=0||d.leds<=0)return false;
  for(unsigned j=0;j<i;j++)if(d.kind==controllers[j].kind&&(d.index==controllers[j].index||!strcmp(d.id,controllers[j].id)))return false;
 }
 return true;
}
inline SubmitResult SubmitVendorControllers(rgb::Backend&sdk,const rgb::Device*controllers,unsigned count,unsigned vendorMask,unsigned targetKind,const LightingOutput&output,std::wstring&why){
 bool matched=false,ok=controllers&&count<=32&&targetKind&&(vendorMask&targetKind)&&output.kind==OutputKind::RgbFrame&&output.count==3;std::wstring error;
 for(unsigned i=0;i<count&&ok;i++){const auto&d=controllers[i];if((unsigned)d.kind!=targetKind)continue;matched=true;ok=sdk.ApplyStaticDevice(d.kind,d.index,d.id,{output.bytes[0],output.bytes[1],output.bytes[2]},error);}
 if(!error.empty())why=error;
 if(ok&&matched&&targetKind==2&&vendorMask==2&&sdk.GetRamDiagnosticMode()!=rgb::RamDiagnosticMode::Disabled){
  const bool black=!output.bytes[0]&&!output.bytes[1]&&!output.bytes[2];
  const uint64_t baseline=sdk.FrameReadCount();const uint32_t required=black?3u:1u,timeout=black?1500u:2000u;
  const bool observed=sdk.WaitForFrameReads(baseline,required,timeout);
  printf("SDK_FRAME_GATE %llu phase=%s baseline=%llu required=%u observed=%llu timeoutMs=%u result=%s\n",
      GetTickCount64(),black?"off":"frame",baseline,required,sdk.FrameReadCount(),timeout,observed?"confirmed":"timeout");
  if(!observed){why=black?L"RAM OFF frame was published but the bridge read counter did not advance by three; LED state UNKNOWN.":L"RAM frame submission returned, but the bridge writer did not read a newer frame within two seconds; LED state UNKNOWN.";return SubmitResult::Failed;}
 }
 return ok&&matched?SubmitResult::Accepted:SubmitResult::Failed;
}
}
