#pragma once
#include "hoshizora_capabilities.h"
#include <array>
#include <string>

namespace hoshizora {
enum class ConnectionState { Disconnected,DetectedUnsupported,Available,Busy };
enum class EvidenceLevel { Unverified,MockVerified,OfflineVerified,HistoricalHardware,HardwareVerified };
enum class SupportClass { Experimental,Verified,CommunityVerified,ProtocolSupported,AdapterUnavailable,Unsupported };
enum class CapabilitySource { Unknown,MockProfile,BackendImplementation,DeviceQuery,ReviewedProtocolProfile };
inline const char* SupportLabel(SupportClass s){switch(s){case SupportClass::Verified:return "Verified support";case SupportClass::CommunityVerified:return "Community verified";case SupportClass::ProtocolSupported:return "Protocol supported";case SupportClass::Experimental:return "Experimental support";case SupportClass::AdapterUnavailable:return "Detected - adapter unavailable";default:return "Unsupported";}}
struct DeviceRecord {
    std::string deviceId,physicalId,adapterId,name;
    ConnectionState connection=ConnectionState::Disconnected;
    EvidenceLevel evidence=EvidenceLevel::Unverified;
    LightingCapabilities lighting{};
    bool ownsLighting=false;
    SupportClass support=SupportClass::Experimental;
    CapabilitySource capabilitySource=CapabilitySource::Unknown;
    std::string adapterVersion,protocolFamily;
    std::string publicIdentity; // Safe model/protocol identity, never a serial/path.
    bool identityVerified=false,opticallyVerified=false;
};
enum class RegistryResult { Ok,Invalid,Full,DuplicateIdentity,OwnershipConflict };
// Discovery updates snapshots only on startup/notifications/manual refresh.
// There is no enumeration thread and no vendor constructor in this registry.
class DeviceRegistry {
    std::array<DeviceRecord,32> devices_{};
    size_t count_=0;
public:
    size_t Size()const{return count_;}
    const DeviceRecord* At(size_t i)const{return i<count_?&devices_[i]:nullptr;}
    void Clear(){for(size_t i=0;i<count_;i++)devices_[i]={};count_=0;}
    RegistryResult Add(const DeviceRecord& device){
        const bool unbound=device.adapterId.empty()&&device.support==SupportClass::AdapterUnavailable&&!device.ownsLighting&&device.connection!=ConnectionState::Available;
        if(device.deviceId.empty()||device.physicalId.empty()||(device.adapterId.empty()&&!unbound)||
           device.deviceId.size()>512||device.physicalId.size()>512||device.adapterId.size()>128||device.name.size()>512)
            return RegistryResult::Invalid;
        if(device.connection==ConnectionState::Available&&!ValidCapabilities(device.lighting))return RegistryResult::Invalid;
        if((device.evidence==EvidenceLevel::MockVerified||device.capabilitySource==CapabilitySource::MockProfile)&&
           (device.support==SupportClass::Verified||device.support==SupportClass::CommunityVerified))return RegistryResult::Invalid;
        if(device.support==SupportClass::Verified&&!device.opticallyVerified)return RegistryResult::Invalid;
        if(device.ownsLighting&&device.connection!=ConnectionState::Available)return RegistryResult::Invalid;
        for(size_t i=0;i<count_;i++){
            if(devices_[i].deviceId==device.deviceId&&devices_[i].adapterId==device.adapterId)return RegistryResult::DuplicateIdentity;
            if(device.ownsLighting&&devices_[i].ownsLighting&&device.physicalId==devices_[i].physicalId)return RegistryResult::OwnershipConflict;
        }
        if(count_==devices_.size())return RegistryResult::Full;
        devices_[count_++]=device;return RegistryResult::Ok;
    }
    bool Disconnect(const std::string& physicalId){
        bool found=false;for(size_t i=0;i<count_;i++)if(devices_[i].physicalId==physicalId){devices_[i].connection=ConnectionState::Disconnected;devices_[i].ownsLighting=false;found=true;}return found;
    }
    bool SetOwnership(size_t index,bool own){
        if(index>=count_)return false;
        auto& target=devices_[index];
        if(own){
            if(target.connection!=ConnectionState::Available)return false;
            for(size_t i=0;i<count_;i++)if(i!=index&&devices_[i].physicalId==target.physicalId&&devices_[i].ownsLighting)return false;
        }
        target.ownsLighting=own;return true;
    }
    bool NeedsHostWorker(EffectId id,uint32_t inputs,bool musicRainbow=true)const{
        for(size_t i=0;i<count_;i++){
            const auto& d=devices_[i];if(d.connection!=ConnectionState::Available||!d.ownsLighting)continue;
            auto plan=PlanEffect(id,d.lighting,inputs,musicRainbow);
            if(plan.execution==Execution::Host&&plan.updatesPerSecond)return true;
        }
        return false;
    }
};
enum class SubmitResult { Accepted,Unavailable,Unsupported,Failed };
struct AdapterReleaseEvidence {bool acknowledged=false,resourcesReleased=false,workerExited=false;};
// Lighting only. Fan/PWM/boot/topology operations deliberately have no method.
class LightingAdapter {
public:
    virtual ~LightingAdapter()=default;
    virtual const char* AdapterId()const=0;
    virtual void BeginRequest(uint64_t){}
    // Optional monotonic timestamp from the just-accepted transport, before
    // diagnostic/readback reply work. Zero means use the adapter return time.
    virtual uint64_t LastTransportCompletedMs()const{return 0;}
    // Non-blocking cancellation. Production IPC adapters terminate only their
    // isolated child job, never a thread inside an arbitrary vendor DLL.
    virtual void Cancel(){}
    virtual bool StopEffect(){return true;}
    virtual bool ResumeEffect(){return true;}
    virtual AdapterReleaseEvidence ReleaseOwnership(){return {};}
    virtual SubmitResult Submit(const DeviceRecord&,const LightingOutput&)=0;
    // Non-mutating translation at the real adapter boundary. Never implies
    // ownership, command submission, transport acceptance or optical output.
    virtual bool Preview(const DeviceRecord&,const LightingOutput&,std::string& why){why="This adapter has no command preview";return false;}
};
inline SubmitResult SubmitPlanned(const DeviceRecord& device,const EffectPlan& plan,
        LightingAdapter& adapter,CommandScheduler& scheduler,const LightingOutput& requested,uint64_t nowMs){
    if(device.connection!=ConnectionState::Available||!device.ownsLighting)return SubmitResult::Unavailable;
    if(device.adapterId!=adapter.AdapterId()||plan.support==Support::Unsupported||plan.execution!=Execution::Host)return SubmitResult::Unsupported;
    LightingOutput candidate;
    auto rateLimited=device.lighting;
    // Both the hardware ceiling and effect plan constrain command frequency.
    // A zero-rate static plan permits only its initial submit until Reset().
    rateLimited.maxUpdatesPerSecond=std::min(rateLimited.maxUpdatesPerSecond,plan.updatesPerSecond);
    if(!scheduler.Prepare(requested,rateLimited,nowMs,candidate))return SubmitResult::Unavailable;
    auto result=adapter.Submit(device,candidate);
    if(result==SubmitResult::Accepted)scheduler.Commit(candidate,nowMs);
    return result;
}
}
