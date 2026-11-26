#pragma once
#include <cstdint>

namespace rgb {
enum class RamDiagnosticMode:uint32_t { Disabled=0, R1KeepAlive=1, R2Breathing=2, R3KeepAliveWithGpuInit=3 };
enum class FrameReadGateState:uint32_t { Inactive=0, Waiting=1, Confirmed=2, TimedOut=3 };

inline bool CanEnableRamDiagnostic(bool mock,bool vendor,unsigned targetMask,unsigned targetKind,
                                   bool allowWrite,bool captureMetrics,RamDiagnosticMode mode){
    if(mock||!vendor||targetKind!=2||!allowWrite||!captureMetrics)return false;
    if(mode==RamDiagnosticMode::R1KeepAlive||mode==RamDiagnosticMode::R2Breathing)return targetMask==2;
    if(mode==RamDiagnosticMode::R3KeepAliveWithGpuInit)return targetMask==3;
    return false;
}
inline bool KeepRamWriterAlive(RamDiagnosticMode mode,unsigned kind,unsigned targetMask){
    return kind==2&&(((mode==RamDiagnosticMode::R1KeepAlive||mode==RamDiagnosticMode::R2Breathing)&&targetMask==2)||
                     (mode==RamDiagnosticMode::R3KeepAliveWithGpuInit&&targetMask==3));
}
inline uint32_t RamDiagnosticTickMs(RamDiagnosticMode mode){
    return mode==RamDiagnosticMode::R2Breathing?33u:250u;
}

class FrameReadGate {
    uint64_t target_=0,deadline_=0;
    FrameReadGateState state_=FrameReadGateState::Inactive;
public:
    void Begin(uint64_t readsAfterPublish,uint64_t now,uint32_t requiredReads=3,uint32_t timeoutMs=1500){
        target_=readsAfterPublish+requiredReads;
        deadline_=now+timeoutMs;
        state_=FrameReadGateState::Waiting;
    }
    FrameReadGateState Observe(uint64_t reads,uint64_t now){
        if(state_!=FrameReadGateState::Waiting)return state_;
        if(reads>=target_)state_=FrameReadGateState::Confirmed;
        else if(now>=deadline_)state_=FrameReadGateState::TimedOut;
        return state_;
    }
    FrameReadGateState State()const{return state_;}
    uint64_t Target()const{return target_;}
};
}
