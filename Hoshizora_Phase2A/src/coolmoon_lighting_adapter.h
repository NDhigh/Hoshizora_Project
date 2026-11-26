#pragma once
#include "hoshizora_registry.h"
#include "mooncenter_backend.h"
namespace hoshizora::pilot {
// Native static RGB only. This bridge never exposes ApplyFan, Control,
// SaveMemory, Tick, frame streaming or temperature-source management.
class CoolmoonLightingAdapter final:public LightingAdapter {
 rgb::MooncenterBackend& backend_;std::string physical_;bool authorized_=false,used_=false;
public:
 explicit CoolmoonLightingAdapter(rgb::MooncenterBackend&b):backend_(b){}
 const char* AdapterId()const override{return "hoshizora.coolmoon.static";}
 static LightingCapabilities Capabilities(){LightingCapabilities c;c.flags=OnOff|SingleColor|Rgb|BrightnessContinuous;c.zones=1;c.maxUpdatesPerSecond=0;return c;}
 static rgb::MoonSettings Command(const LightingOutput&o,bool off=false){
  rgb::MoonSettings s;s.mode=1;s.enabled=off?0:1;s.portMask=1023;s.perPort=0;s.preset.effect=0;s.preset.brightness=255;s.preset.speed=3;s.preset.direction=1;
  for(unsigned i=0;i<12;i++)s.preset.colors[i]=off?0:o.bytes[i%3];return s;
 }
 void AuthorizeOnce(const std::string&id){physical_=id;authorized_=true;used_=false;}
 bool Preview(const DeviceRecord&d,const LightingOutput&o,std::string&why)override{if(d.adapterId!=AdapterId()||o.kind!=OutputKind::RgbFrame||o.count!=3){why="Unsupported static RGB output";return false;}why="Native static RGB for the hub lighting group; planned only, no ownership/PWM/boot operation";return true;}
 SubmitResult Submit(const DeviceRecord&d,const LightingOutput&o)override{
  if(!authorized_||used_||d.physicalId!=physical_||!d.ownsLighting||d.connection!=ConnectionState::Available||!backend_.Ready())return SubmitResult::Unavailable;
  if(o.kind!=OutputKind::RgbFrame||o.count!=3)return SubmitResult::Unsupported;used_=true;authorized_=false;std::wstring why;rgb::MoonExtended lightingOnly{};
  return backend_.Apply(Command(o),lightingOnly,why)?SubmitResult::Accepted:SubmitResult::Failed;
 }
};
}
