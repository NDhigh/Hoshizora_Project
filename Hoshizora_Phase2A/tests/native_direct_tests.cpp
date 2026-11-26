#define RGB_BACKEND_TESTING
#include "../src/nvapi_colorful_gpu.h"
#include "../src/pawnio_ene_ram.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

int main() {
    int checks = 0, failed = 0;
    auto check = [&](bool ok, const char* label) {
        ++checks;
        if (!ok) {
            ++failed;
            std::printf("FAIL %s\n", label);
        } else {
            std::printf("PASS %s\n", label);
        }
    };

    using namespace rgb::direct_gpu;
    using namespace rgb::direct_ram;

    const auto pkt = BuildColorfulV1Packet(0x12, 0x34, 0x56);
    const uint16_t expectedCrc = static_cast<uint16_t>(0xAA + 0xEF + 0x12 + 0x03 + 0x01 + 0xFF + 0x12 + 0x34 + 0x56);
    check(pkt[0] == 0xAA && pkt[1] == 0xEF && pkt[2] == 0x12 && pkt[3] == 0x03 && pkt[4] == 0x01 && pkt[5] == 0xFF,
          "Colorful Blackwell V1 packet header matches hardware wire format");
    check(pkt[6] == 0x12 && pkt[7] == 0x34 && pkt[8] == 0x56,
          "Colorful Blackwell V1 packet preserves RGB channel order");
    check(pkt[9] == (expectedCrc & 0xFFu) && pkt[10] == ((expectedCrc >> 8) & 0xFFu),
          "Colorful Blackwell V1 packet embeds 16-bit LE checksum");

    check(SupportsColorfulV1(0x10DE, 0x7377, 0x1501), "RTX 5080 Ultra White OC (0x7377:0x1501) supported directly");
    check(!SupportsColorfulV1(0x1002, 0x7377, 0x1501), "non-NVIDIA vendor excluded from NVAPI direct GPU");
    check(!SupportsColorfulV1(0x10DE, 0x1462, 0x1501), "non-Colorful subvendor excluded from Colorful MCU packet");
    check(!SupportsColorfulV1(0x10DE, 0x7377, 0x1205), "Colorful 122-byte V2 SKU excluded from V1 11-byte write");

    check(SwapReg16(0x1000) == 0x0010 && SwapReg16(0x80F8) == 0xF880,
          "ENE 16-bit register byte swap matches SMBus word order");

    uint8_t cfg[64]{};
    cfg[2] = 8;
    uint16_t reg = 0;
    int leds = 0;
    check(ClassifyEneVersion("AUDA0-E6K5-0101", cfg, reg, leds) && reg == EneRegColorsDirectV2 && leds == 8,
          "DDR5 AUDA0-E6K5 controller maps to V2 direct register 0x8100 with 8 LEDs");
    check(ClassifyEneVersion("DIMM_LED-0102", cfg, reg, leds) && reg == EneRegColorsDirectV1 && leds == 8,
          "DIMM_LED-0102 controller maps to V1 direct register 0x8000");
    cfg[2] = 0;
    check(!ClassifyEneVersion("AUDA0-E6K5-0101", cfg, reg, leds),
          "zero-LED config table rejected before allocation");
    cfg[2] = 8;
    check(!ClassifyEneVersion("UNKNOWN-9999", cfg, reg, leds),
          "unrecognized ENE controller version rejected cleanly");

    rgb::BridgeColor strip[100]{};
    for (int i = 0; i < 100; ++i) {
        strip[i] = {static_cast<uint8_t>(10 + i), static_cast<uint8_t>(110 + i), static_cast<uint8_t>(210 - i)};
    }
    std::vector<uint8_t> packed;
    PackEneDirectColors(strip, 8, packed);
    check(packed.size() == 24, "8-LED ENE DIMM packs exactly 24 bytes");
    // Wire order per LED is R, B, G; LED 0 samples pixel 0, LED 7 samples pixel 99.
    check(packed[0] == 10 && packed[1] == 210 && packed[2] == 110,
          "ENE LED 0 packs R, B, G wire order accurately");
    check(packed[21] == 109 && packed[22] == 111 && packed[23] == 209,
          "ENE LED 7 samples end pixel 99 in R, B, G wire order");

    uint64_t smbusIn[9]{};
    const uint8_t payload[3]{0xAA, 0xBB, 0xCC};
    PackSmbusBlockWrite(0x71, 0x03, payload, 3, smbusIn);
    const auto* rawBytes = reinterpret_cast<const uint8_t*>(&smbusIn[4]);
    check(smbusIn[0] == 0x71 && smbusIn[1] == 0 && smbusIn[2] == 0x03 && smbusIn[3] == 5 &&
              rawBytes[0] == 3 && rawBytes[1] == 0xAA && rawBytes[2] == 0xBB && rawBytes[3] == 0xCC,
          "PawnIO SmbusI801 block write buffer layout matches ioctl_smbus_xfer");

    std::printf("Native direct protocols: %d checks, %d failures. Offline unit checks; no hardware/driver calls.\n",
                checks, failed);
    return failed ? 1 : 0;
}
