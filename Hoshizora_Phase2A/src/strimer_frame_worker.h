#pragma once

#include "lianli_strimer_backend.h"
#include <atomic>

namespace hoshizora::pilot {
// Owns the dynamic Strimer write loop with dirty-port diffing and completion flow
// control so USB HID never queues stale frames or congests the controller MCU.
class StrimerFrameWorker {
    using AllFrames=std::array<strimer::PortFrame,strimer::PortCount>;
    using Channel1Frames=std::array<strimer::PortFrame,strimer::PortsPerChannel>;
    std::array<StrimerProtocolController*,4> controllers_{};
    size_t controllerCount_{0};
    CRITICAL_SECTION lock_{};
    HANDLE wake_{},stop_{},thread_{};
    AllFrames latest_{},lastCommitted_{};
    uint16_t latestMask_{strimer::Channel1MultiPortMask},lastCommittedMask_{0};
    bool pending_{},failed_{},hasCommitted_{},commitEnable_{true};
    std::atomic<bool> inFlight_{false};
    std::atomic<ULONGLONG> lastCompletedMs_{0};
    std::atomic<uint32_t> lastHidSendMs_{0},lastDirtyPorts_{0},lastDirtyMask_{0};
    std::wstring failure_;

    static DWORD WINAPI Entry(void* context){return static_cast<StrimerFrameWorker*>(context)->Run();}
    static uint16_t ComputeDirtyMask(const AllFrames& next,const AllFrames& prev,uint16_t mask,uint16_t prevMask,bool hasPrev){
        if(!hasPrev||mask!=prevMask)return mask;
        uint16_t dirty=0;
        for(unsigned p=0;p<strimer::PortCount;++p)if((mask&(1u<<p))&&next[p]!=prev[p])dirty|=static_cast<uint16_t>(1u<<p);
        return dirty;
    }
    static uint32_t PopCount12(uint16_t m){uint32_t c=0;for(unsigned i=0;i<strimer::PortCount;++i)if(m&(1u<<i))++c;return c;}
    DWORD Run(){
        HANDLE waits[]{stop_,wake_};
        for(;;){
            const DWORD result=WaitForMultipleObjects(2,waits,FALSE,INFINITE);
            if(result==WAIT_OBJECT_0)return 0;
            if(result!=WAIT_OBJECT_0+1)return 1;
            AllFrames frame{};
            uint16_t mask=strimer::Channel1MultiPortMask,dirty=0;
            bool rearm=true;
            std::array<StrimerProtocolController*,4> targets{};
            size_t count=0;
            EnterCriticalSection(&lock_);
            if(!pending_){ResetEvent(wake_);LeaveCriticalSection(&lock_);continue;}
            frame=latest_;mask=latestMask_;rearm=commitEnable_;targets=controllers_;count=controllerCount_;
            dirty=ComputeDirtyMask(frame,lastCommitted_,mask,lastCommittedMask_,hasCommitted_);
            pending_=false;ResetEvent(wake_);
            if(dirty!=0)inFlight_.store(true,std::memory_order_release);
            LeaveCriticalSection(&lock_);

            if(dirty==0){lastDirtyPorts_.store(0,std::memory_order_release);lastDirtyMask_.store(0,std::memory_order_release);continue;}
            std::wstring why;
            bool ok=count>0;
            const ULONGLONG t0=rgb::MonotonicMs();
            for(size_t i=0;i<count;++i){
                if(!targets[i])continue;
                if(!targets[i]->ApplyPortsFrameDelta(frame,mask,dirty,false,why,rearm)){ok=false;break;}
            }
            const ULONGLONG t1=rgb::MonotonicMs();
            if(ok){
                EnterCriticalSection(&lock_);
                lastCommitted_=frame;lastCommittedMask_=mask;hasCommitted_=true;
                LeaveCriticalSection(&lock_);
                lastHidSendMs_.store(static_cast<uint32_t>(t1>=t0?t1-t0:0),std::memory_order_release);
                lastDirtyPorts_.store(PopCount12(dirty),std::memory_order_release);
                lastDirtyMask_.store(dirty,std::memory_order_release);
                lastCompletedMs_.store(t1,std::memory_order_release);
            }
            inFlight_.store(false,std::memory_order_release);
            if(!ok){
                EnterCriticalSection(&lock_);failed_=true;failure_=std::move(why);pending_=false;ResetEvent(wake_);LeaveCriticalSection(&lock_);
                return 2;
            }
        }
    }
    void CloseHandles(){
        if(thread_){CloseHandle(thread_);thread_=nullptr;}
        if(wake_){CloseHandle(wake_);wake_=nullptr;}
        if(stop_){CloseHandle(stop_);stop_=nullptr;}
    }
public:
    explicit StrimerFrameWorker(StrimerProtocolController& controller){
        InitializeCriticalSection(&lock_);
        controllers_[0]=&controller;controllerCount_=1;
    }
    ~StrimerFrameWorker(){while(!Stop())Sleep(10);DeleteCriticalSection(&lock_);}
    StrimerFrameWorker(const StrimerFrameWorker&)=delete;
    StrimerFrameWorker& operator=(const StrimerFrameWorker&)=delete;

    bool Busy()const{
        if(inFlight_.load(std::memory_order_acquire))return true;
        return false;
    }
    ULONGLONG LastCompletedMs()const{return lastCompletedMs_.load(std::memory_order_acquire);}
    uint32_t LastHidSendMs()const{return lastHidSendMs_.load(std::memory_order_acquire);}
    uint32_t LastDirtyPorts()const{return lastDirtyPorts_.load(std::memory_order_acquire);}
    uint32_t LastDirtyMask()const{return lastDirtyMask_.load(std::memory_order_acquire);}
    void PrimeCache(const AllFrames& initial,uint16_t mask){
        EnterCriticalSection(&lock_);lastCommitted_=initial;lastCommittedMask_=mask;hasCommitted_=true;LeaveCriticalSection(&lock_);
    }
    void ResetCache(){
        EnterCriticalSection(&lock_);hasCommitted_=false;lastCommittedMask_=0;LeaveCriticalSection(&lock_);
    }
    void SetCommitEnable(bool enable){
        EnterCriticalSection(&lock_);commitEnable_=enable;LeaveCriticalSection(&lock_);
    }
    void SetControllers(StrimerProtocolController* const* items,size_t count){
        EnterCriticalSection(&lock_);
        controllerCount_=std::min<size_t>(count,controllers_.size());
        for(size_t i=0;i<controllers_.size();++i)controllers_[i]=i<controllerCount_?items[i]:nullptr;
        hasCommitted_=false;
        LeaveCriticalSection(&lock_);
    }
    bool Start(){
        if(thread_)return true;
        wake_=CreateEventW(nullptr,TRUE,FALSE,nullptr);stop_=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!wake_||!stop_){CloseHandles();return false;}
        EnterCriticalSection(&lock_);pending_=failed_=false;failure_.clear();LeaveCriticalSection(&lock_);
        inFlight_.store(false,std::memory_order_release);
        thread_=CreateThread(nullptr,0,Entry,this,0,nullptr);
        if(!thread_){CloseHandles();return false;}
        return true;
    }
    bool PublishAll(const AllFrames& frame,uint16_t mask){
        if(!thread_||!wake_)return false;
        EnterCriticalSection(&lock_);
        const bool ok=!failed_;
        if(ok){latest_=frame;latestMask_=mask;pending_=true;SetEvent(wake_);}
        LeaveCriticalSection(&lock_);return ok;
    }
    bool Publish(const Channel1Frames& frame){
        AllFrames all{};
        for(unsigned i=0;i<strimer::PortsPerChannel;++i)all[i]=frame[i];
        return PublishAll(all,strimer::Channel1MultiPortMask);
    }
    bool TakeFailure(std::wstring& why){
        EnterCriticalSection(&lock_);const bool failed=failed_;if(failed)why=failure_;LeaveCriticalSection(&lock_);return failed;
    }
    bool Stop(){
        if(!thread_){CloseHandles();inFlight_.store(false,std::memory_order_release);return true;}
        SetEvent(stop_);
        DWORD wait=WaitForSingleObject(thread_,2000);
        if(wait!=WAIT_OBJECT_0){CancelSynchronousIo(thread_);wait=WaitForSingleObject(thread_,1500);}
        if(wait!=WAIT_OBJECT_0)return false;
        EnterCriticalSection(&lock_);pending_=hasCommitted_=false;lastCommittedMask_=0;LeaveCriticalSection(&lock_);
        inFlight_.store(false,std::memory_order_release);
        CloseHandles();return true;
    }
};
}
