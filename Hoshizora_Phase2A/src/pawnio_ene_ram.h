#pragma once
#include "frame_bridge.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifndef RGB_BACKEND_TESTING
#include <windows.h>
#include <winioctl.h>
#include "vendor_sdk_location.h"
#endif

namespace rgb::direct_ram {

inline constexpr uint16_t EneRegDeviceName = 0x1000;
inline constexpr uint16_t EneRegMicronCheck = 0x1030;
inline constexpr uint16_t EneRegConfigTable = 0x1C00;
inline constexpr uint16_t EneRegColorsDirectV1 = 0x8000;
inline constexpr uint16_t EneRegDirectMode = 0x8020;
inline constexpr uint16_t EneRegApply = 0x80A0;
inline constexpr uint16_t EneRegSlotIndex = 0x80F8;
inline constexpr uint16_t EneRegI2cAddress = 0x80F9;
inline constexpr uint16_t EneRegColorsDirectV2 = 0x8100;
inline constexpr uint8_t EneApplyVal = 0x01;

inline constexpr uint16_t SwapReg16(uint16_t reg) {
    return static_cast<uint16_t>(((reg << 8) & 0xFF00u) | ((reg >> 8) & 0x00FFu));
}

inline bool ClassifyEneVersion(const char* version, const uint8_t config[64], uint16_t& outDirectReg, int& outLedCount) {
    if (!version || !config) return false;
    if (!std::isprint(static_cast<unsigned char>(version[0]))) return false;
    const int ledCount = static_cast<int>(config[2]);
    if (ledCount <= 0 || ledCount > 32) return false;

    if (std::strncmp(version, "DIMM_LED-", 9) == 0 ||
        std::strncmp(version, "LED-0116", 8) == 0 ||
        std::strncmp(version, "AUMA0-E8K4-", 11) == 0) {
        outDirectReg = EneRegColorsDirectV1;
        outLedCount = ledCount;
        return true;
    }
    if (std::strncmp(version, "AUDA0-", 6) == 0 ||
        std::strncmp(version, "AUMA0-", 6) == 0) {
        outDirectReg = EneRegColorsDirectV2;
        outLedCount = ledCount;
        return true;
    }
    return false;
}

inline void PackEneDirectColors(const rgb::BridgeColor pixels[100], int ledCount, std::vector<uint8_t>& outBytes) {
    outBytes.clear();
    if (!pixels || ledCount <= 0 || ledCount > 32) return;
    outBytes.resize(static_cast<size_t>(ledCount) * 3);
    for (int i = 0; i < ledCount; ++i) {
        const int x = (ledCount > 1) ? std::clamp(i * 99 / (ledCount - 1), 0, 99) : 0;
        const auto c = pixels[x];
        // ENE direct color registers expect Red, Blue, Green byte order.
        outBytes[static_cast<size_t>(i) * 3 + 0] = c.r;
        outBytes[static_cast<size_t>(i) * 3 + 1] = c.b;
        outBytes[static_cast<size_t>(i) * 3 + 2] = c.g;
    }
}

inline void PackSmbusBlockWrite(uint8_t addr, uint8_t cmd, const uint8_t* data, uint8_t len, uint64_t outIn[9]) {
    std::memset(outIn, 0, sizeof(uint64_t) * 9);
    outIn[0] = addr;
    outIn[1] = 0; // I2C_SMBUS_WRITE
    outIn[2] = cmd;
    outIn[3] = 5; // I2C_SMBUS_BLOCK_DATA
    const uint8_t clamped = std::min<uint8_t>(len, 32);
    auto* raw = reinterpret_cast<uint8_t*>(&outIn[4]);
    raw[0] = clamped;
    if (clamped > 0 && data) std::memcpy(raw + 1, data, clamped);
}

#ifndef RGB_BACKEND_TESTING

class PawnIoEneRamSession {
public:
    struct Device {
        uint8_t addr{};
        uint16_t directReg{};
        int ledCount{};
        std::string version;
        std::string id;
        bool directEntered{};
        std::vector<uint8_t> lastBytes;
    };

    bool Initialize(std::wstring& detail, bool& outAccessDenied) {
        Shutdown();
        outAccessDenied = false;

        const std::wstring exeDir = rgb::ExeDir();
        const std::wstring candidates[] = {
            exeDir + L"\\SmbusI801.bin",
            exeDir + L"\\third_party\\pawnio\\SmbusI801.bin"
        };
        std::vector<uint8_t> blob;
        std::wstring loadedBinPath;
        for (const auto& cand : candidates) {
            if (ReadBinaryFile(cand, blob)) {
                loadedBinPath = cand;
                break;
            }
        }
        if (blob.empty()) {
            detail = L"PawnIO SMBus module SmbusI801.bin was not found.";
            return false;
        }

        pawn_ = CreateFileW(L"\\\\.\\PawnIO", GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (pawn_ == INVALID_HANDLE_VALUE) {
            const DWORD err = GetLastError();
            pawn_ = nullptr;
            outAccessDenied = (err == ERROR_ACCESS_DENIED);
            detail = outAccessDenied
                ? L"PawnIO SMBus access denied (Run service as Administrator or LocalSystem for Lexar RAM)."
                : (L"Cannot open \\\\.\\PawnIO (Windows error " + std::to_wstring(err) + L").");
            return false;
        }

        DWORD bytes = 0;
        if (!DeviceIoControl(pawn_, kIoctlLoadBinary, blob.data(), static_cast<DWORD>(blob.size()),
                             nullptr, 0, &bytes, nullptr)) {
            const DWORD err = GetLastError();
            detail = L"PawnIO failed to load SmbusI801.bin (Windows error " + std::to_wstring(err) + L").";
            Shutdown();
            return false;
        }

        uint64_t idOut[3]{};
        if (!Execute("ioctl_identity", nullptr, 0, idOut, 3)) {
            detail = L"PawnIO SmbusI801 ioctl_identity failed.";
            Shutdown();
            return false;
        }
        const uint32_t pciId = static_cast<uint32_t>(idOut[2] & 0xFFFFFFFFu);
        const uint16_t pciVen = static_cast<uint16_t>(pciId & 0xFFFFu);
        const uint16_t pciDev = static_cast<uint16_t>((pciId >> 16) & 0xFFFFu);
        if (pciVen != 0x8086) {
            detail = L"Non-Intel SMBus controller detected; skipping SmbusI801.";
            Shutdown();
            return false;
        }

        // Match OpenRGB sleep mode (AlwaysSleep = 0) so driver never hogs CPU.
        const uint64_t sleepArg = 0;
        Execute("ioctl_set_sleep_mode", &sleepArg, 1, nullptr, 0);

        smbusMutex_ = CreateMutexW(nullptr, FALSE, L"Global\\Access_SMBUS.HTP.Method");

        static constexpr uint8_t mappedAddrs[] = {
            0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x66, 0x67, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x4F
        };
        std::vector<uint8_t> foundAddrs;
        for (uint8_t a : mappedAddrs) {
            if (TestEneController(a)) foundAddrs.push_back(a);
        }

        // Cold boot fallback: remap uninitialized sticks sitting on broadcast slot 0x77.
        if (foundAddrs.empty() && TestEneController(0x77)) {
            RemapFrom0x77();
            for (uint8_t a = 0x70; a <= 0x76; ++a) {
                if (TestEneController(a)) foundAddrs.push_back(a);
            }
        }

        for (uint8_t addr : foundAddrs) {
            char version[16]{};
            for (int i = 0; i < 15; ++i) {
                uint8_t ch = 0;
                if (!EneReadReg(addr, static_cast<uint16_t>(EneRegDeviceName + i), ch)) break;
                version[i] = static_cast<char>(ch);
            }
            version[15] = 0;

            uint8_t cfg[64]{};
            for (int i = 0; i < 64; ++i) {
                EneReadReg(addr, static_cast<uint16_t>(EneRegConfigTable + i), cfg[i]);
            }

            uint16_t directReg = 0;
            int ledCount = 0;
            if (!ClassifyEneVersion(version, cfg, directReg, ledCount)) {
                std::printf("NATIVE_RAM_SKIP %llu addr=0x%02X version=%s cfg2=%u\n",
                            GetTickCount64(), addr, version, static_cast<unsigned>(cfg[2]));
                continue;
            }

            char idBuf[64]{};
            std::snprintf(idBuf, sizeof(idBuf), "PAWNIO-ENE-0x%02X", addr);
            Device dev{};
            dev.addr = addr;
            dev.directReg = directReg;
            dev.ledCount = ledCount;
            dev.version = version;
            dev.id = idBuf;
            devices_.push_back(std::move(dev));
            std::printf("NATIVE_RAM %llu pci=%04X:%04X addr=0x%02X version=%s directReg=0x%04X leds=%d bin=%ls\n",
                        GetTickCount64(), pciVen, pciDev, addr, version, directReg, ledCount, loadedBinPath.c_str());
        }

        detail = devices_.empty()
            ? L"No ENE SMBus RAM detected via PawnIO."
            : (L"Direct PawnIO ENE RAM connected (" + std::to_wstring(devices_.size()) + L" modules, 0 vendor DLLs).");
        return !devices_.empty();
    }

    const std::vector<Device>& Devices() const { return devices_; }

    bool SubmitFrame(const rgb::BridgeColor grid[100][100], bool force) {
        if (devices_.empty() || !pawn_) return false;
        const ULONGLONG now = GetTickCount64();
        if (!force && lastSubmitTick_ && (now - lastSubmitTick_ < 38u)) {
            return true; // Pace dynamic RAM SMBus updates around ~25 Hz cleanly.
        }
        rgb::BridgeColor ramRow[100]{};
        for (int i = 0; i < 100; ++i) ramRow[i] = grid[i][1];
        bool anyWritten = false;
        bool okAll = true;
        std::vector<uint8_t> newBytes;
        for (auto& d : devices_) {
            PackEneDirectColors(ramRow, d.ledCount, newBytes);
            if (newBytes.empty()) continue;
            if (!force && d.directEntered && d.lastBytes == newBytes) continue;

            if (!d.directEntered) {
                if (!EneWriteReg(d.addr, EneRegDirectMode, 1) ||
                    !EneWriteReg(d.addr, EneRegApply, EneApplyVal)) {
                    okAll = false;
                    continue;
                }
                d.directEntered = true;
            }

            bool stickOk = true;
            for (size_t offset = 0; offset < newBytes.size(); offset += 3) {
                const uint8_t chunk = static_cast<uint8_t>(std::min<size_t>(3, newBytes.size() - offset));
                if (!EneWriteBlock(d.addr, static_cast<uint16_t>(d.directReg + offset), &newBytes[offset], chunk)) {
                    stickOk = false;
                    break;
                }
            }
            if (stickOk) {
                d.lastBytes = newBytes;
                anyWritten = true;
            } else {
                okAll = false;
            }
        }
        if (anyWritten || force) lastSubmitTick_ = now;
        return okAll;
    }

    void ResetModeCache() {
        for (auto& d : devices_) {
            d.directEntered = false;
            d.lastBytes.clear();
        }
    }

    void Shutdown() {
        devices_.clear();
        lastSubmitTick_ = 0;
        if (smbusMutex_) {
            CloseHandle(smbusMutex_);
            smbusMutex_ = nullptr;
        }
        if (pawn_) {
            CloseHandle(pawn_);
            pawn_ = nullptr;
        }
    }

private:
    static constexpr ULONG kDeviceType = 41394;
    static constexpr ULONG kIoctlLoadBinary = CTL_CODE(kDeviceType, 0x821, METHOD_BUFFERED, FILE_ANY_ACCESS);
    static constexpr ULONG kIoctlExecuteFn = CTL_CODE(kDeviceType, 0x841, METHOD_BUFFERED, FILE_ANY_ACCESS);

    HANDLE pawn_{};
    HANDLE smbusMutex_{};
    ULONGLONG lastSubmitTick_{};
    std::vector<Device> devices_;

    static bool ReadBinaryFile(const std::wstring& path, std::vector<uint8_t>& out) {
        out.clear();
        std::ifstream ifs(path.c_str(), std::ios::binary | std::ios::ate);
        if (!ifs) return false;
        const auto sz = ifs.tellg();
        if (sz <= 0 || sz > 8 * 1024 * 1024) return false;
        out.resize(static_cast<size_t>(sz));
        ifs.seekg(0);
        return ifs.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size())).good();
    }

    bool Execute(const char* name, const uint64_t* in, size_t inCount, uint64_t* out, size_t outCount) const {
        if (!pawn_) return false;
        std::vector<uint8_t> buf(32 + inCount * sizeof(uint64_t), 0);
        std::strncpy(reinterpret_cast<char*>(buf.data()), name, 31);
        if (inCount > 0 && in) std::memcpy(buf.data() + 32, in, inCount * sizeof(uint64_t));
        DWORD outBytes = 0;
        return DeviceIoControl(
            pawn_, kIoctlExecuteFn,
            buf.data(), static_cast<DWORD>(buf.size()),
            out, static_cast<DWORD>(outCount * sizeof(uint64_t)),
            &outBytes, nullptr) != FALSE;
    }

    bool LockBus() const {
        if (!smbusMutex_) return true;
        const DWORD w = WaitForSingleObject(smbusMutex_, 1000);
        return w == WAIT_OBJECT_0 || w == WAIT_ABANDONED;
    }

    void UnlockBus() const {
        if (smbusMutex_) ReleaseMutex(smbusMutex_);
    }

    bool SmbusReadByte(uint8_t addr, uint8_t& val) const {
        if (!LockBus()) return false;
        const uint64_t in[4]{addr, 1 /*READ*/, 0, 1 /*I2C_SMBUS_BYTE*/};
        uint64_t out[5]{};
        const bool ok = Execute("ioctl_smbus_xfer", in, 4, out, 5);
        UnlockBus();
        if (ok) val = static_cast<uint8_t>(out[0] & 0xFFu);
        return ok;
    }

    bool SmbusReadByteData(uint8_t addr, uint8_t reg, uint8_t& val) const {
        if (!LockBus()) return false;
        const uint64_t in[4]{addr, 1 /*READ*/, reg, 2 /*I2C_SMBUS_BYTE_DATA*/};
        uint64_t out[5]{};
        const bool ok = Execute("ioctl_smbus_xfer", in, 4, out, 5);
        UnlockBus();
        if (ok) val = static_cast<uint8_t>(out[0] & 0xFFu);
        return ok;
    }

    bool SmbusWriteByteData(uint8_t addr, uint8_t reg, uint8_t val) const {
        if (!LockBus()) return false;
        const uint64_t in[5]{addr, 0 /*WRITE*/, reg, 2 /*I2C_SMBUS_BYTE_DATA*/, val};
        uint64_t out[5]{};
        const bool ok = Execute("ioctl_smbus_xfer", in, 5, out, 5);
        UnlockBus();
        return ok;
    }

    bool SmbusWriteWordData(uint8_t addr, uint8_t reg, uint16_t val) const {
        if (!LockBus()) return false;
        const uint64_t in[5]{addr, 0 /*WRITE*/, reg, 3 /*I2C_SMBUS_WORD_DATA*/, val};
        uint64_t out[5]{};
        const bool ok = Execute("ioctl_smbus_xfer", in, 5, out, 5);
        UnlockBus();
        return ok;
    }

    bool SmbusWriteBlockData(uint8_t addr, uint8_t cmd, const uint8_t* data, uint8_t len) const {
        if (!LockBus()) return false;
        uint64_t in[9]{};
        PackSmbusBlockWrite(addr, cmd, data, len, in);
        uint64_t out[5]{};
        const bool ok = Execute("ioctl_smbus_xfer", in, 9, out, 5);
        UnlockBus();
        return ok;
    }

    bool EneReadReg(uint8_t addr, uint16_t reg, uint8_t& out) const {
        if (!SmbusWriteWordData(addr, 0x00, SwapReg16(reg))) return false;
        return SmbusReadByteData(addr, 0x81, out);
    }

    bool EneWriteReg(uint8_t addr, uint16_t reg, uint8_t val) const {
        if (!SmbusWriteWordData(addr, 0x00, SwapReg16(reg))) return false;
        return SmbusWriteByteData(addr, 0x01, val);
    }

    bool EneWriteBlock(uint8_t addr, uint16_t reg, const uint8_t* data, uint8_t len) const {
        if (!SmbusWriteWordData(addr, 0x00, SwapReg16(reg))) return false;
        if (SmbusWriteBlockData(addr, 0x03, data, len)) return true;
        for (uint8_t i = 0; i < len; ++i) {
            if (!SmbusWriteByteData(addr, 0x01, data[i])) return false;
        }
        return true;
    }

    bool TestEneController(uint8_t addr) const {
        uint8_t dummy = 0;
        if (!SmbusReadByte(addr, dummy) && !SmbusReadByteData(addr, 0x00, dummy)) return false;
        for (int i = 0xA0; i < 0xB0; ++i) {
            uint8_t val = 0;
            if (!SmbusReadByteData(addr, static_cast<uint8_t>(i), val) || val != static_cast<uint8_t>(i - 0xA0)) {
                return false;
            }
        }
        char micron[16]{};
        for (int i = 0; i < 16; ++i) {
            uint8_t ch = 0;
            if (!EneReadReg(addr, static_cast<uint16_t>(EneRegMicronCheck + i), ch)) break;
            micron[i] = static_cast<char>(ch);
        }
        micron[15] = 0;
        return std::strcmp(micron, "Micron") != 0;
    }

    void RemapFrom0x77() const {
        static constexpr uint8_t remapTargets[] = {0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76};
        size_t idx = 0;
        for (uint8_t slot = 0; slot < 8 && idx < std::size(remapTargets); ++slot) {
            uint8_t probe = 0;
            if (!SmbusReadByte(0x77, probe)) break;
            while (idx < std::size(remapTargets) && SmbusReadByte(remapTargets[idx], probe)) {
                ++idx;
            }
            if (idx >= std::size(remapTargets)) break;
            EneWriteReg(0x77, EneRegSlotIndex, slot);
            EneWriteReg(0x77, EneRegI2cAddress, static_cast<uint8_t>(remapTargets[idx] << 1));
            ++idx;
        }
    }
};

#endif // !RGB_BACKEND_TESTING

} // namespace rgb::direct_ram
