#pragma once
#include "hoshizora_registry.h"
#include "motherboard_backend.h"

namespace hoshizora::pilot {
class AsrockLightingAdapter final:public LightingAdapter {
 rgb::MotherboardBackend& backend_;std::string physical_;uint32_t zoneMask_=0;bool authorized_=false,used_=false;
 static bool Valid(const LightingOutput&o){return o.kind==OutputKind::RgbFrame&&o.count==3;}
public:
 static constexpr const char* Version="0.1.0";
 explicit AsrockLightingAdapter(rgb::MotherboardBackend&b):backend_(b){}
 const char* AdapterId()const override{return "hoshizora.asrock.static";}
 static LightingCapabilities Capabilities(){LightingCapabilities c;c.flags=OnOff|SingleColor|Rgb|BrightnessContinuous;c.zones=1;c.maxUpdatesPerSecond=0;return c;}
 void AuthorizeOnce(const std::string&physical,uint32_t singleZone){physical_=physical;zoneMask_=singleZone;authorized_=singleZone&&!(singleZone&(singleZone-1))&&singleZone<=128;used_=false;}
 void Revoke(){authorized_=false;}
 static rgb::Settings Command(const LightingOutput&output,uint32_t zone,bool off=false){
  rgb::Settings s;s.targetMask=4;s.synchronized=0;s.space=0;s.enabled=1;s.gpu.enabled=s.ram.enabled=0;s.pcbZoneMask=zone;s.moon.mode=0;
  s.pcb.effect=off?0:1;s.pcb.enabled=off?0:1;s.pcb.red=output.bytes[0];s.pcb.green=output.bytes[1];s.pcb.blue=output.bytes[2];s.pcb.brightness=100;s.pcb.speed=5;return s;
 }
 bool Preview(const DeviceRecord&record,const LightingOutput&output,std::string&why)override{
  if(record.adapterId!=AdapterId()||!Valid(output)){why="Unsupported ASRock static output";return false;}
  why="ASRock bridge planned one-zone static RGB. Query/ownership/authorization required before MotherboardBackend::Apply; no HID command sent.";return true;
 }
 SubmitResult Submit(const DeviceRecord&record,const LightingOutput&output)override{
  if(!authorized_||used_||record.physicalId!=physical_||!record.ownsLighting||record.connection!=ConnectionState::Available||!backend_.Ready())return SubmitResult::Unavailable;
  if(!Valid(output))return SubmitResult::Unsupported;used_=true;authorized_=false;
  std::wstring why;return backend_.Apply(Command(output,zoneMask_),why)?SubmitResult::Accepted:SubmitResult::Failed;
 }
};
}
