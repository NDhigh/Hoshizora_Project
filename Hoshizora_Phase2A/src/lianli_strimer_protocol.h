#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Independently implemented Strimer Plus V2 HID protocol, derived from
// documented USB HID descriptors and L-Connect 3 wire behavior inspection.
namespace hoshizora::pilot::strimer {
constexpr uint16_t VendorId=0x0cf2,ProductId=0xa200;
constexpr uint16_t UsagePage=0xff72,Usage=0x00a1;
constexpr uint16_t InputReportBytes=65,OutputReportBytes=255,FeatureReportBytes=7;
constexpr uint8_t ReportId=0xe0;
constexpr unsigned PortCount=12,PortsPerChannel=6,MaxLedsPerPort=27;
constexpr unsigned Channel1GroupRegion=PortCount;
constexpr uint32_t Channel1PortMask=(1u<<PortsPerChannel)-1u;
constexpr uint16_t Channel1MultiPortMask=0x003f;
constexpr uint16_t Channel2_4MultiPortMask=0x03c0;
constexpr uint16_t Channel2_6MultiPortMask=0x0fc0;
constexpr uint16_t AllPortsMultiMask=0x0fff;
constexpr uint8_t StaticColorMode=1,NormalSpeed=0,RightDirection=0,LeftDirection=1;
constexpr uint8_t SpeedNormal=0,SpeedLower=1,SpeedLowest=2,SpeedFastest=254,SpeedFaster=255;
constexpr uint8_t BrightnessHighest=0,BrightnessHigher=1,BrightnessNormal=2,BrightnessLower=3,BrightnessLowest=4,BrightnessOff=255;
constexpr uint8_t ScopeComplete=0,ScopeIndividual=1;
constexpr uint8_t MotherboardSyncMode=64;

using FeatureReport=std::array<uint8_t,FeatureReportBytes>;
using InputReport=std::array<uint8_t,InputReportBytes>;
using OutputReport=std::array<uint8_t,OutputReportBytes>;
using PortFrame=std::array<uint8_t,MaxLedsPerPort*3>;

inline constexpr uint8_t DefaultPalette6[18]{
 255,0,0, 255,105,0, 255,215,0, 0,255,0, 0,0,255, 170,0,255
};

struct NativeEffectInfo {
 uint8_t mode;
 const wchar_t* name;
 uint8_t scope; // 0 = Complete (channel), 1 = Individual (per-port)
 uint8_t colorCount; // 0, 1, 2, or 6
 bool speed;
 bool brightness;
 bool direction;
 uint8_t defaultSpeedPct;
 uint8_t defaultBrightnessPct;
 uint8_t defaultDirection;
};

inline constexpr NativeEffectInfo NativeEffects[24]{
 // Complete effects (11)
 {39, L"Color Transfer", 0, 6, true,  true, true,  100, 100, 0},
 {38, L"Fade Out",       0, 6, true,  true, false, 100, 100, 0},
 {42, L"Contest",        0, 6, true,  true, true,  100, 100, 0},
 {40, L"Cross Over",     0, 6, true,  true, true,  100, 100, 0},
 {36, L"Bullet Stack",   0, 0, true,  true, true,  100, 100, 0},
 {41, L"Twinkle",        0, 0, true,  true, false, 100, 100, 0},
 {43, L"Parallel",       0, 6, true,  true, true,  100, 100, 0},
 {33, L"Shock Wave",     0, 6, true,  true, true,  100, 100, 0},
 {34, L"Ripple",         0, 6, true,  true, false, 100, 100, 0},
 {35, L"Voice",          0, 6, true,  true, false, 100, 100, 0},
 {37, L"Drizzling",      0, 6, true,  true, true,  100, 100, 0},
 // Individual effects (13)
 { 5, L"Rainbow",        1, 0, true,  true, true,  100, 100, 0},
 {24, L"Wave",           1, 6, true,  true, true,  100, 100, 0},
 { 1, L"Static Color",   1, 1, false, true, false, 100, 100, 0},
 { 2, L"Breathing",      1, 1, true,  true, false, 100, 100, 0},
 { 4, L"Rainbow Morph",  1, 0, true,  true, false, 100, 100, 0},
 {25, L"Snooker",        1, 6, true,  true, false, 100, 100, 0},
 {26, L"Mixing",         1, 2, true,  true, false,  50, 100, 0},
 {27, L"Ping-Pong",      1, 6, true,  true, false, 100, 100, 0},
 {29, L"Paint",          1, 6, true,  true, false, 100, 100, 0},
 {28, L"Runway",         1, 2, true,  true, false, 100, 100, 0},
 {30, L"Tide",           1, 6, true,  true, false, 100, 100, 0},
 {31, L"Blow Up",        1, 6, true,  true, false, 100, 100, 0},
 {32, L"Meteor",         1, 6, true,  true, true,  100, 100, 0},
};

inline const NativeEffectInfo* FindNativeEffect(uint8_t mode){
 for(const auto& e : NativeEffects) if(e.mode==mode) return &e;
 return nullptr;
}
inline bool IsValidNativeMode(uint8_t mode){return FindNativeEffect(mode)!=nullptr;}
inline bool IsCompleteMode(uint8_t mode){const auto* e=FindNativeEffect(mode); return e && e->scope==ScopeComplete;}
inline bool IsIndividualMode(uint8_t mode){const auto* e=FindNativeEffect(mode); return e && e->scope==ScopeIndividual;}

inline uint8_t SpeedByteFromPercent(int pct){
 pct=std::clamp(pct,0,100);
 if(pct<13)return SpeedLowest;
 if(pct<38)return SpeedLower;
 if(pct<63)return SpeedNormal;
 if(pct<88)return SpeedFaster;
 return SpeedFastest;
}
inline uint8_t BrightnessByteFromPercent(int pct){
 pct=std::clamp(pct,0,100);
 if(pct<13)return BrightnessOff;
 if(pct<38)return BrightnessLower;
 if(pct<63)return BrightnessNormal;
 if(pct<88)return BrightnessHigher;
 return BrightnessHighest;
}
inline int SnapSteppedPercent(int pct){
 pct=std::clamp(pct,0,100);
 if(pct<13)return 0;
 if(pct<38)return 25;
 if(pct<63)return 50;
 if(pct<88)return 75;
 return 100;
}

inline bool NativeEffectSetting(unsigned port,uint8_t mode,uint8_t speedByte,uint8_t directionByte,uint8_t brightnessByte,FeatureReport&out){
 if(port>=PortCount)return false;out.fill(0);out[0]=ReportId;out[1]=static_cast<uint8_t>(0x10|port);
 out[2]=mode;out[3]=speedByte;out[4]=directionByte;out[5]=brightnessByte;return true;
}
inline FeatureReport MotherboardSyncSetting(bool enable){
 FeatureReport out{};out[0]=ReportId;out[1]=0x10;out[2]=MotherboardSyncMode;out[3]=enable?1:0;return out;
}
inline bool EffectSetting(unsigned port,uint8_t brightness,FeatureReport&out){
 return NativeEffectSetting(port,StaticColorMode,NormalSpeed,RightDirection,brightness,out);
}
inline bool EnableOnePort(unsigned port,FeatureReport&out){
 if(port>=PortCount)return false;out.fill(0);out[0]=ReportId;out[1]=static_cast<uint8_t>(0x20|port);return true;
}
inline bool EnableMultiPort(uint16_t mask,FeatureReport&out){
 if((mask&~AllPortsMultiMask)!=0)return false;
 out.fill(0);out[0]=ReportId;out[1]=0x2c;
 out[2]=static_cast<uint8_t>((mask>>8)&0xff);
 out[3]=static_cast<uint8_t>(mask&0xff);
 return true;
}
inline bool EnableChannel1Group(FeatureReport&out){
 // L-Connect's Strimer API emits one multiPort enable report with selector
 // 0x2C and a big-endian 16-bit PortFlags mask. Channel 1 is ports 0–5.
 return EnableMultiPort(Channel1MultiPortMask,out);
}
inline FeatureReport QueryFirmwareVersionPacket(){FeatureReport out{};out[0]=ReportId;out[1]=0x50;out[2]=0x00;return out;}
inline FeatureReport QueryChannel2PortCount(){FeatureReport out{};out[0]=ReportId;out[1]=0x50;out[2]=0x01;return out;}
inline FeatureReport QueryFramePacket(){FeatureReport out{};out[0]=ReportId;out[1]=0x55;out[2]=0x05;return out;}
inline bool SetFrameFeature(uint16_t frame,FeatureReport&out){
 const uint8_t hi=static_cast<uint8_t>((frame>>8)&0xff),lo=static_cast<uint8_t>(frame&0xff);
 if(hi==0&&!((lo>=15&&lo<=60)||(lo>=80&&lo<=235)))return false;
 out.fill(0);out[0]=ReportId;out[1]=0x60;out[2]=hi;out[3]=lo;return true;
}
inline bool ColorOutput(unsigned port,const std::array<uint8_t,3>&rgb,OutputReport&out){
 if(port>=PortCount)return false;out.fill(0);out[0]=ReportId;out[1]=static_cast<uint8_t>(0x30|port);
 // L-Connect's Strimer color report is R-B-G; repeat the static color across
 // the product's documented 27-LED per-port frame and leave padding zeroed.
 for(unsigned i=0;i<MaxLedsPerPort;i++){const size_t p=2+i*3;out[p]=rgb[0];out[p+1]=rgb[2];out[p+2]=rgb[1];}
 return true;
}
inline bool NativeColorOutput(unsigned port,uint8_t mode,const uint8_t*colorsRgb,size_t colorCount,int brightnessPct,OutputReport&out){
 if(port>=PortCount)return false;
 out.fill(0);out[0]=ReportId;out[1]=static_cast<uint8_t>(0x30|port);
 const auto* info=FindNativeEffect(mode);
 // StaticColor (1) and Breathing (2) normalize to 27 identical RGB stops;
 // StaticColor additionally scales RGB by brightnessPct / 100.0 (floor).
 if(mode==1||mode==2){
  const uint8_t r0=(colorsRgb&&colorCount>=1)?colorsRgb[0]:255;
  const uint8_t g0=(colorsRgb&&colorCount>=1)?colorsRgb[1]:0;
  const uint8_t b0=(colorsRgb&&colorCount>=1)?colorsRgb[2]:0;
  const double scale=mode==1?(std::clamp(brightnessPct,0,100)/100.0):1.0;
  const std::array<uint8_t,3> scaled{
   static_cast<uint8_t>(std::floor(r0*scale)),
   static_cast<uint8_t>(std::floor(g0*scale)),
   static_cast<uint8_t>(std::floor(b0*scale))};
  return ColorOutput(port,scaled,out);
 }
 // RainbowMorph (4), Rainbow (5), BulletStack (36), Twinkle (41) always emit
 // StrimerPlusController.defaultColors (6 fixed stops in R-B-G order).
 if(mode==4||mode==5||mode==36||mode==41){
  for(unsigned i=0;i<6;i++){
   const size_t p=2+i*3;
   out[p]=DefaultPalette6[i*3];out[p+1]=DefaultPalette6[i*3+2];out[p+2]=DefaultPalette6[i*3+1];
  }
  return true;
 }
 size_t emit=info&&info->colorCount>0?std::min<size_t>(info->colorCount,MaxLedsPerPort):colorCount;
 emit=std::clamp<size_t>(emit,1,MaxLedsPerPort);
 for(size_t i=0;i<emit;i++){
  const size_t src=(colorsRgb&&i<colorCount)?i*3:(i%6)*3;
  const uint8_t* srcPtr=(colorsRgb&&i<colorCount)?colorsRgb:DefaultPalette6;
  const size_t p=2+i*3;
  out[p]=srcPtr[src];out[p+1]=srcPtr[src+2];out[p+2]=srcPtr[src+1];
 }
 return true;
}
inline bool ColorFrameOutput(unsigned port,const PortFrame&rgb,OutputReport&out){
 if(port>=PortCount)return false;out.fill(0);out[0]=ReportId;out[1]=static_cast<uint8_t>(0x30|port);
 // Wire order is R-B-G, matching the static report and observed SDK layout.
 for(unsigned i=0;i<MaxLedsPerPort;i++){const size_t p=2+i*3;out[p]=rgb[i*3];out[p+1]=rgb[i*3+2];out[p+2]=rgb[i*3+1];}
 return true;
}
inline bool ParseFirmwareVersion(const InputReport&in,unsigned&major,unsigned&minor){
 major=0;minor=0;
 if(in[0]!=ReportId||in[1]!=0xe0||in[2]!=0x52||in[3]!=0xff||in[4]!=0x40)return false;
 const unsigned fineTune=in[5];
 const unsigned hi=(fineTune>>4)&0x0fu,lo=fineTune&0x0fu;
 if(lo>9)return true; // Device matched signature, minor nibble >9 yields 0.0 per L-Connect.
 const int combined=static_cast<int>(10u*(hi+1u)+lo)-3;
 if(combined>0){major=static_cast<unsigned>(combined/10);minor=static_cast<unsigned>(combined%10);}
 return true;
}
inline bool Channel2PortCount(const InputReport&in,unsigned&count){
 if(in[0]!=ReportId||(in[1]!=4&&in[1]!=6))return false;count=in[1];return true;
}
inline bool ParseFrame(const InputReport&in,uint16_t&frame){
 if(in[0]!=ReportId)return false;frame=static_cast<uint16_t>((static_cast<uint16_t>(in[1])<<8)|in[2]);return true;
}
inline uint32_t AvailablePortMask(unsigned channel2Count){
 if(channel2Count!=4&&channel2Count!=6)return 0;
 return ((1u<<PortsPerChannel)-1u)|(((1u<<channel2Count)-1u)<<PortsPerChannel);
}
inline uint16_t Channel2PortMaskForCount(int channel2Count){
 return channel2Count==4?Channel2_4MultiPortMask:Channel2_6MultiPortMask;
}
inline uint32_t PortMaskForRegion(unsigned region){
 if(region<PortCount)return 1u<<region;
 return region==Channel1GroupRegion?Channel1PortMask:0;
}
inline bool RegionAvailable(uint32_t available,unsigned region){
 const uint32_t mask=PortMaskForRegion(region);
 return mask&&(available&mask)==mask;
}
}
