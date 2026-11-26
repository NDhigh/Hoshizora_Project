#pragma once
#include <cstdint>
namespace rgb {
struct BridgeColor { uint8_t r,g,b; };
struct BridgeFrame { int32_t width=100,height=100;BridgeColor colors[100][100]{}; };
static_assert(sizeof(BridgeFrame)==30008);
// Project-owned, optional diagnostics export. This does not change the legacy
// frame ABI; hosts must tolerate an older bridge without LumaFrameStats.
struct FrameBridgeStats {
    uint32_t schema=1,size=64;
    uint64_t publishCount=0,rejectedPublishCount=0,readCount=0;
    uint64_t firstReadTick=0,lastReadTick=0;
    BridgeColor lastReadSamples[5]{}; // [0][0], [0][1], [1][0], [1][1], [99][1]
};
static_assert(sizeof(FrameBridgeStats)==64);
constexpr uint32_t BridgeVersion=0x4c554d32;
}
