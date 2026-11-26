#include "src/protocol.h"
#include <cstdio>
int main() {
    rgb::Request q{}; rgb::Response r{};
    if (!rgb::Exchange(q, r, 1500)) { std::printf("exchange=0 err=%lu\n", GetLastError()); return 1; }
    std::printf("ok=%u hwReady=%u devCount=%u moonConnected=%u moonConflict=%u moonStream=%u product=[%s] fw=[%s]\n",
        r.ok, r.hardwareReady, r.deviceCount, r.moon.connected, r.moon.conflict, r.moon.streamSupported, r.moon.product, r.moon.firmware);
    const auto& s = r.settings;
    std::printf("ValidSettings=%d enabled=%u perf=%u sync=%u targetMask=%u space=%u pcbZone=%u\n",
        rgb::ValidSettings(s), s.enabled, s.performance, s.synchronized, s.targetMask, s.space, s.pcbZoneMask);
    std::printf("ValidGlobal=%d ValidGpu=%d ValidRam=%d ValidPcb=%d ValidMoon=%d ValidMoonExt=%d ValidMoonRoute=%d ValidStrimer=%d\n",
        rgb::ValidProfile(s.global), rgb::ValidProfile(s.gpu), rgb::ValidProfile(s.ram), rgb::ValidProfile(s.pcb),
        rgb::ValidMoonSettings(s.moon), rgb::ValidMoonExtended(s.moonExtra), rgb::ValidMoonRoute(s.moonRoute), rgb::ValidStrimerSettings(s.strimer));
    std::printf("moon.mode=%u perPort=%u portMask=%u preset=(%d,%d,%d,%d) msg=[%ls]\n",
        s.moon.mode, s.moon.perPort, s.moon.portMask, s.moon.preset.effect, s.moon.preset.speed, s.moon.preset.direction, s.moon.preset.brightness, r.message);
    return 0;
}