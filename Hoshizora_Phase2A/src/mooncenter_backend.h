#pragma once
#include "protocol.h"
#include <array>
#include <functional>
#include <memory>
namespace rgb {
class MooncenterBackend {
public:
    using Frame=std::array<uint8_t,300>;
    using FrameSource=std::function<bool(Frame&)>;
    MooncenterBackend();~MooncenterBackend();
    bool Initialize(std::wstring&);
    bool InitializeExact(const std::wstring& interfacePath,std::wstring&);
    bool Validate(const MoonSettings&,std::wstring&) const;
    bool Apply(const MoonSettings&,std::wstring&);
    bool Apply(const MoonSettings&,const MoonExtended&,std::wstring&);
    bool Control(const MoonControl&,const MoonExtended&,std::wstring&);
    bool ApplyFan(const MoonFanSettings&,std::wstring&);
    void SetTemperatureSource(std::function<int()>);
    bool SaveMemory(std::wstring&);
    void SetFrameSource(FrameSource);
    void Describe(MoonStatus&) const;
    void Tick();DWORD PollIntervalMs() const;bool Ready()const;
    std::wstring Diagnostics() const;
    void Shutdown();
private:
    bool InitializeCore(const std::wstring* interfacePath,std::wstring&);
#ifdef RGB_MOON_LIGHTING_TESTING
    friend struct MoonLightingTestAccess;
#endif
    struct Impl;std::unique_ptr<Impl> p;
};
}
