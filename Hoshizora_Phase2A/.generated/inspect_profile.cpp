#include "src/protocol.h"
#include <cstdio>
int main() {
    rgb::Request q{}; rgb::Response r{};
    if (!rgb::Exchange(q, r, 1500)) return 1;
    const auto& s = r.settings;
    auto pr = [](const char* n, const rgb::Profile& p){
        std::printf("%s: eff=%d rgb=(%d,%d,%d) bri=%d spd=%d sens=%d dir=%d en=%d rainbow=%d\n",
            n, p.effect, p.red, p.green, p.blue, p.brightness, p.speed, p.sensitivity, p.direction, p.enabled, p.musicRainbow);
    };
    std::printf("sync=%u space=%u mask=%u moon.mode=%u moon.perPort=%u moon.en=%u\n", s.synchronized, s.space, s.targetMask, s.moon.mode, s.moon.perPort, s.moon.enabled);
    pr("global", s.global); pr("gpu", s.gpu); pr("ram", s.ram); pr("pcb", s.pcb);
    return 0;
}