#include "src/protocol.h"
#include "src/application_foundation.h"
#include <cstdio>
int main() {
    rgb::Request q{}; q.command = rgb::Command::MoonConnect;
    rgb::Response r{};
    if (!rgb::Exchange(q, r, 5000)) { std::printf("exchange=0 err=%lu\n", GetLastError()); return 1; }
    std::printf("ok=%u AcceptedSnapshot=%d ValidLive=%d hwReady=%u devCount=%u moonConn=%u msg=[%ls]\n",
        r.ok, hoshizora::foundation::AcceptedSnapshot(r), hoshizora::foundation::ValidLiveResponse(r),
        r.hardwareReady, r.deviceCount, r.moon.connected, r.message);
    return 0;
}