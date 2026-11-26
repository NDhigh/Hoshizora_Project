#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#ifndef RGB_BACKEND_TESTING
#include <windows.h>
#endif

namespace rgb::direct_gpu {

inline constexpr uint16_t NvidiaVendorId = 0x10DE;
inline constexpr uint16_t ColorfulSubVendorId = 0x7377;
inline constexpr uint8_t ColorfulI2cAddress = 0x61;
inline constexpr uint8_t ColorfulI2cPort = 1;

inline std::array<uint8_t, 11> BuildColorfulV1Packet(uint8_t r, uint8_t g, uint8_t b) {
    std::array<uint8_t, 11> pkt{0xAA, 0xEF, 0x12, 0x03, 0x01, 0xFF, r, g, b, 0x00, 0x00};
    uint16_t sum = 0;
    for (size_t i = 0; i < 9; ++i) sum = static_cast<uint16_t>(sum + pkt[i]);
    pkt[9] = static_cast<uint8_t>(sum & 0xFFu);
    pkt[10] = static_cast<uint8_t>((sum >> 8) & 0xFFu);
    return pkt;
}

inline bool SupportsColorfulV1(uint16_t vendorId, uint16_t subVendorId, uint16_t subDeviceId) {
    if (vendorId != NvidiaVendorId || subVendorId != ColorfulSubVendorId) return false;
    // 122-byte V2 multi-zone variant used on specific 4070 Vulcan / 4090 Neptune SKUs.
    if (subDeviceId == 0x1205 || subDeviceId == 0x1206) return false;
    return true;
}

#ifndef RGB_BACKEND_TESTING

class NvapiColorfulGpuSession {
public:
    struct Device {
        void* handle{};
        std::string name;
        std::string id;
        uint16_t pciDevice{};
        uint16_t subDevice{};
        bool hasLastColor{};
        std::array<uint8_t, 3> lastColor{};
    };

    bool Initialize(std::wstring& detail) {
        Shutdown();
        if (!EnsureNvapiLoaded()) {
            detail = L"System nvapi64.dll unavailable.";
            return false;
        }
        void* handles[64]{};
        uint32_t count = 0;
        if (!nvEnum_ || nvEnum_(handles, &count) != 0 || count == 0 || count > 64) {
            detail = L"No NVIDIA physical GPU detected via nvapi64.dll.";
            return false;
        }
        primaryTempHandle_ = handles[0];
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t devId = 0, subSys = 0, rev = 0, ext = 0;
            if (!nvPci_ || nvPci_(handles[i], &devId, &subSys, &rev, &ext) != 0) continue;
            const uint16_t pciVen = static_cast<uint16_t>(devId & 0xFFFFu);
            const uint16_t pciDev = static_cast<uint16_t>((devId >> 16) & 0xFFFFu);
            const uint16_t subVen = static_cast<uint16_t>(subSys & 0xFFFFu);
            const uint16_t subDev = static_cast<uint16_t>((subSys >> 16) & 0xFFFFu);
            if (!SupportsColorfulV1(pciVen, subVen, subDev)) continue;

            if (!ProbeColorfulMcu(handles[i])) continue;

            char gpuName[64]{};
            if (!nvName_ || nvName_(handles[i], gpuName) != 0 || !gpuName[0]) {
                std::snprintf(gpuName, sizeof(gpuName), "NVIDIA Colorful GPU");
            }
            gpuName[63] = 0;

            char idBuf[64]{};
            std::snprintf(idBuf, sizeof(idBuf), "NVAPI-COLORFUL-%04X-%04X-%u", pciDev, subDev, i);

            Device dev{};
            dev.handle = handles[i];
            dev.name = gpuName;
            dev.id = idBuf;
            dev.pciDevice = pciDev;
            dev.subDevice = subDev;
            devices_.push_back(std::move(dev));
            std::printf("NATIVE_GPU %llu index=%u dev=0x%04X subSys=0x%04X:0x%04X port=%u addr=0x%02X name=%s\n",
                        GetTickCount64(), i, pciDev, subVen, subDev, ColorfulI2cPort, ColorfulI2cAddress, gpuName);
        }
        detail = devices_.empty()
            ? L"No Colorful direct NVAPI I2C GPU matched."
            : (L"Direct NVAPI GPU connected (" + std::to_wstring(devices_.size()) + L" GPU, 0 vendor DLLs).");
        return !devices_.empty();
    }

    const std::vector<Device>& Devices() const { return devices_; }
    bool HasTemperatureSensor() const { return primaryTempHandle_ != nullptr && nvTherm_ != nullptr; }

    bool ReadTemperature(int& outTemp) const {
        if (!primaryTempHandle_ || !nvTherm_) return false;
        NvThermalSettingsV2 ts{};
        ts.version = (2u << 16) | static_cast<uint32_t>(sizeof(ts));
        if (nvTherm_(primaryTempHandle_, 15u, &ts) != 0 || ts.count == 0) return false;
        const int t = ts.sensor[0].currentTemp;
        if (t < 0 || t > 150) return false;
        outTemp = t;
        return true;
    }

    bool SubmitColor(uint8_t r, uint8_t g, uint8_t b, bool force) {
        if (devices_.empty() || !nvI2cWrite_) return false;
        const ULONGLONG now = GetTickCount64();
        if (!force && lastSubmitTick_ && (now - lastSubmitTick_ < 25u)) return true;
        bool allOk = true;
        bool sent = false;
        const auto pkt = BuildColorfulV1Packet(r, g, b);
        for (auto& d : devices_) {
            if (!force && d.hasLastColor && d.lastColor[0] == r && d.lastColor[1] == g && d.lastColor[2] == b) {
                continue;
            }
            NvI2CInfoV3 info{};
            info.version = (3u << 16) | static_cast<uint32_t>(sizeof(info));
            info.isDdcPort = 0;
            info.i2cDevAddress = static_cast<uint8_t>(ColorfulI2cAddress << 1);
            info.i2cRegAddress = nullptr;
            info.regAddrSize = 0;
            info.data = const_cast<uint8_t*>(pkt.data());
            info.size = static_cast<uint32_t>(pkt.size());
            info.i2cSpeed = 0xFFFFu;
            info.i2cSpeedKhz = 0;
            info.portId = ColorfulI2cPort;
            info.isPortIdSet = 1;
            uint32_t unknown = 0;
            const int st = nvI2cWrite_(d.handle, &info, &unknown);
            if (st == 0) {
                d.hasLastColor = true;
                d.lastColor = {r, g, b};
                sent = true;
            } else {
                allOk = false;
            }
        }
        if (sent || force) lastSubmitTick_ = now;
        return allOk;
    }

    void ResetColorCache() {
        for (auto& d : devices_) d.hasLastColor = false;
        lastSubmitTick_ = 0;
    }

    void Shutdown() {
        devices_.clear();
        primaryTempHandle_ = nullptr;
        lastSubmitTick_ = 0;
    }

private:
    struct NvThermalSensor {
        uint32_t controller;
        int32_t defaultMinTemp;
        int32_t defaultMaxTemp;
        int32_t currentTemp;
        uint32_t target;
    };
    struct NvThermalSettingsV2 {
        uint32_t version;
        uint32_t count;
        NvThermalSensor sensor[3];
    };
    struct NvI2CInfoV3 {
        uint32_t version;
        uint32_t displayMask;
        uint8_t isDdcPort;
        uint8_t i2cDevAddress;
        uint8_t* i2cRegAddress;
        uint32_t regAddrSize;
        uint8_t* data;
        uint32_t size;
        uint32_t i2cSpeed;
        uint32_t i2cSpeedKhz;
        uint8_t portId;
        uint32_t isPortIdSet;
    };

    using QueryInterfaceFn = void* (__cdecl*)(uint32_t);
    using NvInitFn = int (__cdecl*)();
    using NvEnumFn = int (__cdecl*)(void**, uint32_t*);
    using NvNameFn = int (__cdecl*)(void*, char*);
    using NvPciFn = int (__cdecl*)(void*, uint32_t*, uint32_t*, uint32_t*, uint32_t*);
    using NvThermFn = int (__cdecl*)(void*, uint32_t, NvThermalSettingsV2*);
    using NvI2CXferFn = int (__cdecl*)(void*, NvI2CInfoV3*, uint32_t*);

    HMODULE nvModule_{};
    bool nvInitialized_{};
    void* primaryTempHandle_{};
    ULONGLONG lastSubmitTick_{};
    NvInitFn nvInit_{};
    NvEnumFn nvEnum_{};
    NvNameFn nvName_{};
    NvPciFn nvPci_{};
    NvThermFn nvTherm_{};
    NvI2CXferFn nvI2cRead_{};
    NvI2CXferFn nvI2cWrite_{};
    std::vector<Device> devices_;

    template <class Fn>
    static bool BindQuery(QueryInterfaceFn qi, uint32_t id, Fn& out) {
        void* ptr = qi(id);
        std::memcpy(&out, &ptr, sizeof(out));
        return out != nullptr;
    }

    bool EnsureNvapiLoaded() {
        if (nvInitialized_) return true;
        if (!nvModule_) {
            nvModule_ = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!nvModule_) return false;
            HMODULE pinned{};
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                               reinterpret_cast<LPCWSTR>(nvModule_), &pinned);
        }
        auto qi = reinterpret_cast<QueryInterfaceFn>(reinterpret_cast<void*>(GetProcAddress(nvModule_, "nvapi_QueryInterface")));
        if (!qi) return false;
        if (!BindQuery(qi, 0x0150E828u, nvInit_) ||
            !BindQuery(qi, 0xE5AC921Fu, nvEnum_) ||
            !BindQuery(qi, 0xCEEE8E9Fu, nvName_) ||
            !BindQuery(qi, 0x2DDFB66Eu, nvPci_) ||
            !BindQuery(qi, 0xE3640A56u, nvTherm_) ||
            !BindQuery(qi, 0x4D7B0709u, nvI2cRead_) ||
            !BindQuery(qi, 0x283AC65Au, nvI2cWrite_)) {
            return false;
        }
        nvInitialized_ = (nvInit_() == 0);
        return nvInitialized_;
    }

    bool ProbeColorfulMcu(void* gpu) const {
        if (!nvI2cRead_ || !nvI2cWrite_) return false;
        uint8_t buf[64]{};
        uint32_t unknown = 0;
        auto setupInfo = [&](uint8_t* ptr, uint32_t sz) {
            NvI2CInfoV3 info{};
            info.version = (3u << 16) | static_cast<uint32_t>(sizeof(info));
            info.isDdcPort = 0;
            info.i2cDevAddress = static_cast<uint8_t>(ColorfulI2cAddress << 1);
            info.data = ptr;
            info.size = sz;
            info.i2cSpeed = 0xFFFFu;
            info.portId = ColorfulI2cPort;
            info.isPortIdSet = 1;
            return info;
        };
        // Check pure read first (verified non-intrusive on RTX 5080).
        {
            NvI2CInfoV3 rd = setupInfo(buf, 4);
            if (nvI2cRead_(gpu, &rd, &unknown) == 0 && buf[0] == 0xAA && buf[1] == 0xEF && buf[2] == 0x81) {
                return true;
            }
        }
        // Fallback: send standard Colorful read-handshake query and inspect reply.
        uint8_t probePkt[6]{0xAA, 0xEF, 0x81, 0x02, 0x1C, 0x02};
        NvI2CInfoV3 wr = setupInfo(probePkt, sizeof(probePkt));
        if (nvI2cWrite_(gpu, &wr, &unknown) != 0) return false;
        std::memset(buf, 0, sizeof(buf));
        NvI2CInfoV3 rd = setupInfo(buf, sizeof(buf));
        if (nvI2cRead_(gpu, &rd, &unknown) != 0) return false;
        return buf[0] == 0xAA && buf[1] == 0xEF && buf[2] == 0x81;
    }
};

#endif // !RGB_BACKEND_TESTING

} // namespace rgb::direct_gpu
