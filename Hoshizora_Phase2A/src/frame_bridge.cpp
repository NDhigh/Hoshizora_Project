// Our frame transport, not an edited vendor DLL. The hardware writer loads
// these two documented-by-disassembly getter exports by their legacy names.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include <climits>
#include "frame_bridge.h"
namespace {
SRWLOCK lock=SRWLOCK_INIT;rgb::BridgeFrame frame;
volatile LONG packet=1;
volatile LONG64 reads=0,publishes=0,rejected=0,firstRead=0,lastRead=0;
volatile LONG lastReadSamples[5]{};
}
#define API extern "C" __declspec(dllexport)
API uint32_t LumaFrameBridgeVersion(){return rgb::BridgeVersion;}
API int LumaFrameReadCount(){const LONG64 value=InterlockedCompareExchange64(&reads,0,0);return value>INT_MAX?INT_MAX:static_cast<int>(value);}
API void LumaPublishFrame(const rgb::BridgeFrame* input){
    if(!input||input->width!=100||input->height!=100){InterlockedIncrement64(&rejected);return;}
    AcquireSRWLockExclusive(&lock);frame=*input;InterlockedIncrement(&packet);ReleaseSRWLockExclusive(&lock);
    InterlockedIncrement64(&publishes);
}
API void iGameSpaceCalc_Get_RGBList(rgb::BridgeFrame* output){
    if(!output)return;
    AcquireSRWLockShared(&lock);*output=frame;ReleaseSRWLockShared(&lock);
    const LONG64 count=InterlockedIncrement64(&reads),tick=static_cast<LONG64>(GetTickCount64());
    InterlockedCompareExchange64(&firstRead,tick,0);InterlockedExchange64(&lastRead,tick);
    const rgb::BridgeColor samples[5]={output->colors[0][0],output->colors[0][1],output->colors[1][0],output->colors[1][1],output->colors[99][1]};
    for(int i=0;i<5;i++){const LONG packed=(static_cast<LONG>(samples[i].r)<<16)|(static_cast<LONG>(samples[i].g)<<8)|samples[i].b;InterlockedExchange(&lastReadSamples[i],packed);}
    (void)count;
}
API void iGameSpaceCalc_Get_RGBList_APP(rgb::BridgeFrame* output){iGameSpaceCalc_Get_RGBList(output);}
API int iGameSpaceCalc_Get_PacketNumber(){return InterlockedCompareExchange(&packet,0,0);}
API void LumaFrameStats(rgb::FrameBridgeStats* output){
    if(!output)return;
    rgb::FrameBridgeStats value{};
    value.publishCount=static_cast<uint64_t>(InterlockedCompareExchange64(&publishes,0,0));
    value.rejectedPublishCount=static_cast<uint64_t>(InterlockedCompareExchange64(&rejected,0,0));
    value.readCount=static_cast<uint64_t>(InterlockedCompareExchange64(&reads,0,0));
    value.firstReadTick=static_cast<uint64_t>(InterlockedCompareExchange64(&firstRead,0,0));
    value.lastReadTick=static_cast<uint64_t>(InterlockedCompareExchange64(&lastRead,0,0));
    for(int i=0;i<5;i++){const LONG packed=InterlockedCompareExchange(&lastReadSamples[i],0,0);value.lastReadSamples[i]={static_cast<uint8_t>(packed>>16),static_cast<uint8_t>(packed>>8),static_cast<uint8_t>(packed)};}
    *output=value;
}
API void iGameSpaceCalc_Init(){}
API void iGameSpaceCalc_UnInit(){}
API void iGameSpaceCalc_Stop(){}
API void iGameSpaceCalc_Start(){}
struct SpaceParameter {int32_t x,y,effect;uint8_t color[4];float brightness;int32_t speed,sensitivity,fps,direction;};
API void iGameSpaceCalc_Calc_Effects(SpaceParameter){}
API SpaceParameter iGameSpaceCalc_Get_Effects(){return {};}
