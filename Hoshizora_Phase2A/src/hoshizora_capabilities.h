#pragma once
#include "hoshizora_effects.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace hoshizora {
enum LightingCapability : uint32_t {
    OnOff=1, BrightnessDiscrete=2, BrightnessContinuous=4, SingleColor=8,
    MultiZoneRGB=16, PerKeyRGB=32, Matrix2D=64, NativeEffects=128, Rgb=256
};
enum class Support { Full,Adapted,Unsupported };
enum class Execution { None,Host,Native };
struct LightingCapabilities {
    uint32_t flags=0;
    uint16_t zones=0;
    uint16_t matrixWidth=0,matrixHeight=0;
    unsigned maxUpdatesPerSecond=0;
    std::array<uint8_t,8> brightnessSteps{}; // Exact supported levels, inclusive 0..255.
    uint8_t stepCount=0;
    bool readback=false;
    // Adapter-attested equivalence. A shared vendor effect NAME is insufficient.
    // Coolmoon Sync/Async/Merge stays a separate native catalog; default mask=0.
    uint16_t equivalentNativeEffects=0;
};
inline bool Has(const LightingCapabilities& c,LightingCapability flag){return (c.flags&flag)!=0;}
inline bool ValidCapabilities(const LightingCapabilities& c){
    if(!(c.flags&OnOff)||c.zones==0||c.zones>100||c.maxUpdatesPerSecond>1000)return false;
    if(c.stepCount>c.brightnessSteps.size())return false;
    if(Has(c,BrightnessDiscrete)){
        if(c.stepCount<2)return false;
        for(unsigned i=1;i<c.stepCount;i++)if(c.brightnessSteps[i]<=c.brightnessSteps[i-1])return false;
        if(c.brightnessSteps[0]!=0)return false;
    }else if(c.stepCount)return false;
    if(Has(c,Matrix2D)&&(!c.matrixWidth||!c.matrixHeight||c.matrixWidth*c.matrixHeight!=c.zones))return false;
    return !c.equivalentNativeEffects||Has(c,NativeEffects);
}
struct EffectPlan {
    Support support=Support::Unsupported;
    Execution execution=Execution::None;
    unsigned updatesPerSecond=0;
    const char* reason="Unsupported capability or effect";
};
inline EffectPlan PlanEffect(EffectId id,const LightingCapabilities& c,uint32_t inputs,
                             bool musicRainbow=true){
    const auto* d=FindEffect(id);
    if(!d||!ValidCapabilities(c))return {};
    if((inputs&d->inputs)!=d->inputs)return {Support::Unsupported,Execution::None,0,"Required input unavailable or stale"};
    const auto bit=static_cast<uint16_t>(1u<<EffectIndex(id));
    if(Has(c,NativeEffects)&&(c.equivalentNativeEffects&bit))
        return {Support::Full,Execution::Native,0,"Adapter attests equivalent native behavior; one apply, no host animation"};
    const bool rgb=Has(c,Rgb);
    if(!rgb&&!d->brightnessAdaptation)return {Support::Unsupported,Execution::None,0,"Color or spatial behavior has no defined brightness-only adaptation"};
    if(!rgb&&!Has(c,BrightnessContinuous)&&!Has(c,BrightnessDiscrete)&&id!=EffectId::Lighting)
        return {Support::Unsupported,Execution::None,0,"On/off alone cannot reproduce this animation"};
    unsigned minimum=d->recommendedHostHz;
    if(!rgb&&Has(c,BrightnessDiscrete)&&((d->inputs&AudioInput)||id==EffectId::Breath))minimum=2;
    if(d->dynamic&&c.maxUpdatesPerSecond<minimum)
        return {Support::Unsupported,Execution::None,0,"Adapter update limit is below the defined adaptation rate"};
    const bool spatial=d->spatial&&!( !musicRainbow&&(id==EffectId::MusicB||id==EffectId::MusicC));
    if(!rgb)return {Support::Adapted,Execution::Host,d->dynamic?std::min(30u,c.maxUpdatesPerSecond):0,
        "Brightness envelope only; no RGB colors or spatial motion"};
    if((spatial&&c.zones<2)||Has(c,Matrix2D))return {Support::Adapted,Execution::Host,d->dynamic?std::min(30u,c.maxUpdatesPerSecond):0,
        Has(c,Matrix2D)?"Existing 1D effect mapped row-major; not a 2D visualizer":"Single-zone color sample; spatial motion unavailable"};
    return {Support::Full,Execution::Host,d->dynamic?std::min(30u,c.maxUpdatesPerSecond):0,"Host renderer with compatible RGB output"};
}
enum class OutputKind { None,RgbFrame,ContinuousBrightness,DiscreteBrightness,Power };
struct LightingOutput {
    OutputKind kind=OutputKind::None;
    uint16_t count=0;
    std::array<uint8_t,300> bytes{};
    bool operator==(const LightingOutput& other)const {
        return kind==other.kind&&count==other.count&&count<=bytes.size()&&
            std::equal(bytes.begin(),bytes.begin()+count,other.bytes.begin());
    }
};
inline uint8_t EnvelopeBrightness(const ColorStrip& frame){
    // Peak envelope preserves audio volume independently of selected hue.
    // Spatial patterns are explicitly labelled ADAPTED by PlanEffect.
    return *std::max_element(frame.begin(),frame.end());
}
inline bool TranslateFrame(const ColorStrip& source,const LightingCapabilities& caps,
                          const EffectPlan& plan,LightingOutput& out){
    if(!ValidCapabilities(caps)||plan.support==Support::Unsupported||plan.execution!=Execution::Host)return false;
    LightingOutput next;
    if(Has(caps,Rgb)){
        next.kind=OutputKind::RgbFrame;next.count=static_cast<uint16_t>(caps.zones*3);
        for(unsigned i=0;i<caps.zones;i++){
            unsigned p=caps.zones>1?i*99/(caps.zones-1):0;
            for(unsigned channel=0;channel<3;channel++)next.bytes[i*3+channel]=source[p*3+channel];
        }
    }else {
        next.kind=Has(caps,BrightnessContinuous)?OutputKind::ContinuousBrightness:
            Has(caps,BrightnessDiscrete)?OutputKind::DiscreteBrightness:OutputKind::Power;
        next.count=1;next.bytes[0]=EnvelopeBrightness(source);
        if(next.kind==OutputKind::Power)next.bytes[0]=next.bytes[0]?255:0;
        // Discrete quantization is stateful and occurs in CommandScheduler.
    }
    out=next;return true;
}
// Pure command planner. Caller submits then commits only after adapter success.
// No background thread, OS timer, sleep or hardware call is created.
class CommandScheduler {
    LightingOutput committed_{};
    uint64_t lastCommit_=0;
    bool hasCommit_=false;
    uint8_t hysteresis_=4,significantDelta_=2;
public:
    void Reset(){committed_={};lastCommit_=0;hasCommit_=false;}
    explicit CommandScheduler(uint8_t hysteresis=4,uint8_t significantDelta=2)
        :hysteresis_(hysteresis),significantDelta_(significantDelta){}
    bool HasCommitted()const{return hasCommit_;}
    bool Prepare(const LightingOutput& requested,const LightingCapabilities& caps,uint64_t nowMs,
                 LightingOutput& candidate)const {
        if(!ValidCapabilities(caps)||requested.kind==OutputKind::None||requested.count==0||requested.count>300)return false;
        if(requested.kind==OutputKind::RgbFrame&&(!Has(caps,Rgb)||requested.count!=caps.zones*3))return false;
        if(requested.kind!=OutputKind::RgbFrame&&requested.count!=1)return false;
        if(requested.kind==OutputKind::ContinuousBrightness&&!Has(caps,BrightnessContinuous))return false;
        if(requested.kind==OutputKind::DiscreteBrightness&&!Has(caps,BrightnessDiscrete))return false;
        if(requested.kind==OutputKind::Power&&!Has(caps,OnOff))return false;
        LightingOutput next=requested;
        if(next.kind==OutputKind::DiscreteBrightness){
            uint8_t desired=requested.bytes[0];unsigned best=0;
            for(unsigned i=1;i<caps.stepCount;i++)if(std::abs(int(desired)-caps.brightnessSteps[i])<std::abs(int(desired)-caps.brightnessSteps[best]))best=i;
            uint8_t value=caps.brightnessSteps[best];
            if(hasCommit_&&committed_.kind==next.kind&&desired!=0&&desired!=255){
                int old=committed_.bytes[0];int mid=(old+value)/2;
                if((value>old&&desired<mid+hysteresis_)||(value<old&&desired>mid-hysteresis_))value=static_cast<uint8_t>(old);
            }
            next.bytes[0]=value;
        }
        if(hasCommit_){
            if(nowMs<lastCommit_)return false; // Monotonic clock contract.
            if(next==committed_)return false;
            if(next.kind==committed_.kind&&next.count==committed_.count){
                unsigned delta=0;bool exactBoundary=false;
                for(unsigned i=0;i<next.count;i++){
                    delta=std::max(delta,static_cast<unsigned>(std::abs(int(next.bytes[i])-int(committed_.bytes[i]))));
                    exactBoundary|=next.bytes[i]!=committed_.bytes[i]&&(next.bytes[i]==0||next.bytes[i]==255);
                }
                if(!exactBoundary&&delta<significantDelta_)return false;
            }
            // maxUpdatesPerSecond==0 allows one static apply, not an animation.
            if(caps.maxUpdatesPerSecond==0)return false;
            uint64_t interval=(1000u+caps.maxUpdatesPerSecond-1u)/caps.maxUpdatesPerSecond;
            if(nowMs-lastCommit_<interval)return false;
        }
        candidate=next;return true;
    }
    void Commit(const LightingOutput& sent,uint64_t nowMs){committed_=sent;lastCommit_=nowMs;hasCommit_=true;}
};
}
