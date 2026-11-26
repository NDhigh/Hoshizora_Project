#pragma once
#include "protocol.h"
#include <array>
#include <functional>
#include <memory>

namespace rgb {
class MotherboardBackend {
public:
    using Frame=std::array<uint8_t,300>; // RGB triples from the 100-LED vendor engine.
    using FrameSource=std::function<bool(Frame&)>;
    struct HidTransferRecord {
        uint64_t startedMs=0,completedMs=0;
        uint32_t requestedBytes=65,transferredBytes=0,payloadBytes=0,win32Error=0,resultError=0;
        bool write=false,apiInvoked=false,transferredKnown=false,success=false,timedOut=false;
        std::array<uint8_t,65> bytes{};
    };
    struct HidDiagnostics {
        std::array<HidTransferRecord,16> records{};
        uint32_t count=0,dropped=0;
    };
    MotherboardBackend();
    ~MotherboardBackend();
    MotherboardBackend(const MotherboardBackend&)=delete;
    MotherboardBackend& operator=(const MotherboardBackend&)=delete;
    void SetFrameSource(FrameSource);
    static bool NeedsFrame(const Settings&);
    bool Initialize(std::wstring& error); // HID metadata + read-config commands only.
    bool InitializeExact(const std::wstring& interfacePath,std::wstring& error);
    bool Validate(const Settings&,std::wstring& error) const;
    bool Apply(const Settings&,std::wstring& message);
    // Explicit, separately scoped OEM GetZone diagnostic for validated zone 6
    // with 7 LEDs only. One query; no lighting command, retry or restoration.
    // Raw reply is retained by Diagnostics(), not physical LED readback.
    bool ReadZoneState(unsigned zone,std::wstring& message);
    void Describe(Response&); // Appends detected PCB zones, kind=4.
    void Tick();
    DWORD PollIntervalMs() const;
    bool Ready() const;
    std::wstring LastError() const;
    // Copy before Shutdown: bounded evidence of existing I/O only, no new query.
    // TX bytes are the submitted buffer, not an LED ACK; RX exposes only a
    // confirmed transferred span. Unknown transfer length is never called zero.
    HidDiagnostics Diagnostics() const;
    void Shutdown();
private:
    bool InitializeCore(const std::wstring* interfacePath,std::wstring& error);
#ifdef RGB_MOTHERBOARD_TESTING
    friend struct MotherboardTestAccess;
#endif
    struct Impl;
    std::unique_ptr<Impl> p;
};
}
