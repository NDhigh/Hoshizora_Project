#pragma once
// Included after MoonPreset. Keep device configuration separate from saved
// lighting and fan profiles: topology is authoritative only after HID readback.
namespace rgb {
struct MoonAsyncPort { uint32_t category=4; MoonPreset regions[6]{}; };
struct MoonFanSettings {
    uint32_t managed=0,mode=0,duty=60; // 0 motherboard PWM,1 manual,2 GPU curve
    int32_t temperature[5]{30,45,60,75,90},percent[5]{30,40,60,80,100};
};
struct MoonCachedPreset {uint8_t speed=3,direction=1,brightness=153,colors[12]{255,0,0,0,255,0,0,0,255,255,255,0};};
inline MoonCachedPreset PackMoonPreset(const MoonPreset&p){MoonCachedPreset c;c.speed=p.speed;c.direction=p.direction;c.brightness=p.brightness;for(int i=0;i<12;i++)c.colors[i]=p.colors[i];return c;}
inline MoonPreset UnpackMoonPreset(const MoonCachedPreset&c,int effect){MoonPreset p;p.effect=effect;p.speed=c.speed;p.direction=c.direction;p.brightness=c.brightness;for(int i=0;i<12;i++)p.colors[i]=c.colors[i];return p;}
inline MoonPreset DefaultMoonBoot(){MoonPreset p;p.effect=10;return p;}
struct MoonExtended {
    uint32_t asyncEnabled=0;
    MoonPreset sync{},merge{},boot=DefaultMoonBoot();
    MoonAsyncPort ports[10]{};
    MoonFanSettings fan{};
    uint32_t cacheEnabled=0;
    MoonCachedPreset syncCache[15]{},mergeCache[10]{},asyncCache[10][6][15]{};
};
inline void InitializeMoonCaches(MoonSettings&m,MoonExtended&e){
    if(e.cacheEnabled)return;
    e.syncCache[std::clamp(e.sync.effect,0,14)]=PackMoonPreset(e.sync);
    e.mergeCache[std::clamp(e.merge.effect,0,9)]=PackMoonPreset(e.merge);
    for(int p=0;p<10;p++){if(!e.asyncEnabled)e.ports[p].regions[5]=m.ports[p];for(int r=0;r<6;r++)e.asyncCache[p][r][std::clamp(e.ports[p].regions[r].effect,0,14)]=PackMoonPreset(e.ports[p].regions[r]);}
    e.cacheEnabled=1;
}
struct MoonControl {uint32_t action=0,port=0,field=0,value=0;};
enum class MoonAction:uint32_t {Read=0,Identify=1,PortSetting=2,AutoDetect=3,BootMode=4,Stable=5,Pair=6,Unpair=7,Reset=8,Restore=9};
inline bool ValidMoonFan(const MoonFanSettings& f){
    if(f.managed>1||f.mode>2||f.duty>100)return false;
    for(int i=0;i<5;i++)if(f.temperature[i]<0||f.temperature[i]>110||f.percent[i]<0||f.percent[i]>100||(i&&f.temperature[i]<=f.temperature[i-1]))return false;return true;
}
inline bool ValidMoonExtended(const MoonExtended&s){
    if(s.asyncEnabled>1||s.cacheEnabled>1||!ValidMoonPreset(s.sync)||!ValidMoonPreset(s.merge)||!ValidMoonPreset(s.boot)||s.boot.effect!=10||!ValidMoonFan(s.fan))return false;
    for(const auto&p:s.ports){if(p.category<1||p.category>4)return false;for(const auto&r:p.regions)if(!ValidMoonPreset(r))return false;}
    if(s.cacheEnabled){auto valid=[](const MoonCachedPreset&p){return p.speed>=1&&p.speed<=6&&p.direction<=1;};for(const auto&p:s.syncCache)if(!valid(p))return false;for(const auto&p:s.mergeCache)if(!valid(p))return false;for(const auto&port:s.asyncCache)for(const auto&region:port)for(const auto&p:region)if(!valid(p))return false;}
    return true;
}
inline int CurveDuty(const MoonFanSettings&f,int temp){
    if(temp<=f.temperature[0])return f.percent[0];for(int i=1;i<5;i++)if(temp<=f.temperature[i])return f.percent[i-1]+(f.percent[i]-f.percent[i-1])*(temp-f.temperature[i-1])/(f.temperature[i]-f.temperature[i-1]);return f.percent[4];
}
}
