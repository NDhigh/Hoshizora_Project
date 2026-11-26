#pragma once
#include "effect_engine.h"
#include <array>
#include <cstdint>

namespace hoshizora {
// Product IDs are deliberately independent of firmware opcodes and v7 wire IDs.
enum class EffectId : uint32_t {
    Lighting=0x48530001, Flicker=0x48530002, Breath=0x48530003,
    Tune=0x48530004, Lightning=0x48530005, MusicA=0x48530006,
    MusicB=0x48530007, MusicC=0x48530008, MusicD=0x48530009,
    Rainbow=0x4853000a, ColorCycle=0x4853000b, Starry=0x4853000c,
    Status=0x4853000d, Immerse=0x4853000e, NewStart=0x4853000f,
    Pulse=0x48530010
};
enum EffectParameter : uint32_t {
    Color=1, Brightness=2, Speed=4, Sensitivity=8, Direction=16, MusicRainbow=32
};
enum EffectInput : uint32_t { NoInput=0, AudioInput=1, ScreenInput=2, SensorInput=4 };
struct EffectDefinition {
    EffectId id;
    int legacyV7;
    const wchar_t* name;
    uint32_t parameters;
    uint32_t inputs;
    bool spatial;
    bool dynamic;
    bool brightnessAdaptation;
    unsigned recommendedHostHz;
};
// Minimum host rates below are conservative product policy, not certified
// controller limits. Native selection additionally requires an explicit match.
inline constexpr std::array<EffectDefinition,16> Effects{{
    {EffectId::Lighting,1,L"Lighting",Color|Brightness,NoInput,false,false,true,0},
    {EffectId::Flicker,6,L"Flicker",Color|Brightness|Speed,NoInput,false,true,true,10},
    {EffectId::Breath,2,L"Breath",Color|Brightness|Speed,NoInput,false,true,true,4},
    {EffectId::Tune,5,L"Tune",Brightness|Speed,NoInput,true,true,false,10},
    {EffectId::Lightning,7,L"Lightning",Color|Brightness|Speed,NoInput,false,true,true,20},
    {EffectId::MusicA,10,L"Music A",Color|Brightness|Sensitivity|MusicRainbow,AudioInput,true,true,true,8},
    {EffectId::MusicB,11,L"Music B",Color|Brightness|Sensitivity|MusicRainbow,AudioInput,true,true,true,8},
    {EffectId::MusicC,14,L"Music C",Color|Brightness|Sensitivity|MusicRainbow,AudioInput,true,true,true,8},
    {EffectId::MusicD,15,L"Music D",Color|Brightness|Sensitivity|MusicRainbow,AudioInput,true,true,true,8},
    {EffectId::Rainbow,4,L"Rainbow",Brightness|Speed|Direction,NoInput,true,true,false,10},
    {EffectId::ColorCycle,3,L"Color Cycle",Brightness|Speed,NoInput,false,true,false,10},
    {EffectId::Starry,8,L"Starry",Color|Brightness|Speed,NoInput,true,true,false,10},
    {EffectId::Status,13,L"Status",Brightness,SensorInput,false,true,false,1},
    {EffectId::Immerse,9,L"Immerse",Brightness,ScreenInput,false,true,false,10},
    {EffectId::NewStart,16,L"New Start",Brightness|Speed,NoInput,true,true,false,10},
    {EffectId::Pulse,17,L"Pulse",Color|Brightness|Speed,NoInput,true,true,true,10}
}};
inline const EffectDefinition* FindEffect(EffectId id) {
    for(const auto& d:Effects)if(d.id==id)return &d;
    return nullptr;
}
inline int EffectIndex(EffectId id) {
    for(size_t i=0;i<Effects.size();++i)if(Effects[i].id==id)return static_cast<int>(i);
    return -1;
}
inline bool FromLegacyV7Effect(int value,EffectId& out) {
    for(const auto& d:Effects)if(d.legacyV7==value){out=d.id;return true;}
    return false; // Sleep is a power state; Razer and unknown IDs are rejected.
}
inline bool ToLegacyV7Effect(EffectId id,int& out) {
    if(const auto* d=FindEffect(id)){out=d->legacyV7;return true;}
    return false;
}
struct EffectSelection { EffectId id=EffectId::Lighting;bool sleep=false; };
inline bool ReadLegacySelection(int value,EffectSelection& out) {
    EffectSelection next;
    if(value==0)next.sleep=true;
    else if(!FromLegacyV7Effect(value,next.id))return false;
    out=next;return true;
}
inline bool WriteLegacySelection(const EffectSelection& value,int& out) {
    if(!FindEffect(value.id))return false;
    if(value.sleep){out=0;return true;}
    return ToLegacyV7Effect(value.id,out);
}
// The legacy profile remains the persistence/wire boundary. Only the requested
// ID is changed; every RGB value, power gate and unrelated profile byte survives.
inline bool SetLegacyEffect(rgb::Profile& profile,EffectId id) {
    int value;if(!ToLegacyV7Effect(id,value))return false;
    profile.effect=value;return true;
}
using ColorStrip=rgb::ColorStrip;
using RgbColor=rgb::BridgeColor;
struct RenderInputs {
    double seconds=0;
    double rms=0;
    int temperature=0;
    const ColorStrip* screen=nullptr;
    uint32_t available=NoInput;
};
// Compatibility adapter: reuse the actual v7 generator until a separately
// verified migration replaces it. No SDK, worker, timer or device I/O is here.
// The caller selects targets and input validity through a capability plan.
class EffectRenderer {
    rgb::EffectEngine engine_;
public:
    void Reset(double seconds){engine_.Reset(seconds);}
    bool Render(const rgb::Settings& settings,const RenderInputs& input) {
        if(!rgb::ValidSettings(settings)||!std::isfinite(input.seconds)||
           !std::isfinite(input.rms)||input.rms<0||input.rms>1)return false;
        for(int kind:{1,2,4,8,16})if(rgb::DeviceEnabled(settings,kind)){
            const int legacy=rgb::RenderEffect(settings,kind);
            if(legacy==0)continue;
            EffectId id;if(!FromLegacyV7Effect(legacy,id))return false;
            const auto& d=*FindEffect(id);
            if((input.available&d.inputs)!=d.inputs)return false;
            if((d.inputs&ScreenInput)&&!input.screen)return false;
            if((d.inputs&SensorInput)&&(input.temperature<0||input.temperature>150))return false;
        }
        engine_.Render(settings,input.seconds,input.rms,input.temperature,input.screen);
        return true;
    }
    const rgb::BridgeFrame& LegacyBridge()const{return engine_.bridge;}
    RgbColor Sample(unsigned group,unsigned index)const {
        if(group>4||index>=100)return {};
        if(group<2)return engine_.bridge.colors[index][group];
        const auto& strip=group==2?engine_.pcb:(group==3?engine_.moon:engine_.strimer);
        return {strip[index*3],strip[index*3+1],strip[index*3+2]};
    }
    ColorStrip Strip(unsigned group)const {
        ColorStrip out{};
        if(group>4)return out;for(unsigned i=0;i<100;i++){const auto c=Sample(group,i);out[i*3]=c.r;out[i*3+1]=c.g;out[i*3+2]=c.b;}
        return out;
    }
};
}
