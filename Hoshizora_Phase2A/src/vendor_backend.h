#pragma once
#include "protocol.h"
#include "frame_bridge.h"
#include "ram_diagnostic_policy.h"
#include <memory>
#include <array>

namespace rgb {
struct LightingEnumeration {int rawCount=-1,acceptedCount=0,zeroChannelCount=0;uint64_t initElapsedMs=0;bool queried=false;};
// Owns the vendor SDK in the service process. Calls are serialized by the host.
class Backend {
public:
    Backend();
    ~Backend();
    Backend(const Backend&) = delete;
    Backend& operator=(const Backend&) = delete;
    bool Initialize(const std::wstring& vendorRoot, std::wstring& error);
    bool InitializeEffectsOnly(const std::wstring& vendorRoot, std::wstring& error);
    // New-runtime scoped path. Initialization itself requires hardware approval.
    // Only one vendor module is initialized; legacy Initialize remains unchanged.
    bool InitializeLightingTarget(const std::wstring& vendorRoot,int kind,std::wstring& error);
    bool InitializeLightingTargets(const std::wstring& vendorRoot,unsigned mask,std::wstring& error);
    void SetRamDiagnosticMode(RamDiagnosticMode mode);
    RamDiagnosticMode GetRamDiagnosticMode() const;
    uint64_t FrameReadCount() const;
    bool WaitForFrameReads(uint64_t baseline,uint32_t requiredReads,uint32_t timeoutMs) const;
    void StopLightingWriters();
    bool ApplyStaticDevice(int kind,int index,const std::string& opaqueId,
        const std::array<uint8_t,3>& color,std::wstring& error);
    void SetMotherboardActive(bool active);
    void SetMoonActive(bool active);
    bool Validate(const Settings&, std::wstring& message);
    bool Apply(const Settings&, std::wstring& message);
    bool ReadFrame(std::array<uint8_t,300>& rgb);
    bool ReadMoonFrame(std::array<uint8_t,300>& rgb);
    bool ReadStrimerFrame(std::array<uint8_t,300>& rgb);
    bool ReadStrimerTelemetry(std::array<uint8_t,300>& palette,double& driveLevel,double& drivePulse,double& audioLevel,double& renderSec) const;
    void ReadAudioLevels(float& rms,float& peak) const;
    void SetStrimerFastPoll(bool enabled);
    int ReadGpuTemperature();
    void Describe(Response&);
    LightingEnumeration DescribeLightingEnumeration(int kind) const;
    std::wstring Diagnostics() const;
    void Tick(); // One-shot static writer parking; one-second Status temperature update.
    DWORD PollIntervalMs() const;
    static bool ProbeAudio(std::wstring& message); // Endpoint validation; no recording or hardware RGB calls.
    void Shutdown();
private:
#ifdef RGB_BACKEND_TESTING
    friend struct BackendTestAccess;
#endif
    struct Impl;
    std::unique_ptr<Impl> p;
    bool InitializeCore(const std::wstring& vendorRoot,std::wstring& error,bool devices,int targetScope=0);
};
}
