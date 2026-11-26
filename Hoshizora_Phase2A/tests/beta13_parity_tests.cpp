#define HOSHIZORA_UI_INTEGRATION
#define wWinMain HoshizoraUiOriginalMain
#include "../src/ui.cpp"
#undef wWinMain
#include <atomic>
#include <cstring>
#include <iostream>
#include <thread>

namespace {
rgb::Response MakeReadyResponse() {
    rgb::Response r{};
    r.magic = rgb::Magic;
    r.version = rgb::Version;
    r.ok = 1;
    r.hardwareReady = 1;
    r.deviceCount = 3;
    r.devices[0].kind = 1; r.devices[0].index = 0; r.devices[0].channels = 1; r.devices[0].leds = 10;
    strcpy_s(r.devices[0].name, "RTX GPU"); strcpy_s(r.devices[0].id, "GPU");
    r.devices[1].kind = 2; r.devices[1].index = 0; r.devices[1].channels = 1; r.devices[1].leds = 8;
    strcpy_s(r.devices[1].name, "DRAM"); strcpy_s(r.devices[1].id, "DRAM#0");
    r.devices[2].kind = 2; r.devices[2].index = 1; r.devices[2].channels = 1; r.devices[2].leds = 8;
    strcpy_s(r.devices[2].name, "DRAM"); strcpy_s(r.devices[2].id, "DRAM#1");
    r.moon.connected = 1;
    r.settings.enabled = 1;
    r.settings.synchronized = 1;
    r.settings.targetMask = 7;
    wcscpy_s(r.message, L"Ready: GPU + 2x Lexar DRAM + Coolmoon hub connected.");
    return r;
}

void ServeTestPipe(std::atomic<bool>& stopFlag, HANDLE readyEvent) {
    HANDLE pipe = CreateNamedPipeW(
        rgb::MockPipeName,
        PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
        1, sizeof(rgb::Response), sizeof(rgb::Request), 500, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        SetEvent(readyEvent);
        return;
    }
    SetEvent(readyEvent);
    while (!stopFlag.load()) {
        if (!ConnectNamedPipe(pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
            Sleep(10);
            continue;
        }
        rgb::Request q{};
        DWORD bytes = 0;
        if (ReadFile(pipe, &q, sizeof(q), &bytes, nullptr) && bytes == sizeof(q)) {
            if (q.command == rgb::Command::Stop) {
                rgb::Response r{};
                r.magic = rgb::Magic; r.version = rgb::Version; r.ok = 1;
                WriteFile(pipe, &r, sizeof(r), &bytes, nullptr);
                uint8_t ack = 0;
                ReadFile(pipe, &ack, 1, &bytes, nullptr);
                DisconnectNamedPipe(pipe);
                break;
            }
            rgb::Response r = MakeReadyResponse();
            WriteFile(pipe, &r, sizeof(r), &bytes, nullptr);
            uint8_t ack = 0;
            ReadFile(pipe, &ack, 1, &bytes, nullptr);
        }
        DisconnectNamedPipe(pipe);
    }
    CloseHandle(pipe);
}

bool PumpUntil(HWND h, const std::function<bool()>& done, DWORD timeoutMs = 4000) {
    SetTimer(h, 9999, timeoutMs, nullptr);
    MSG msg{};
    bool reached = false;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (done()) {
            reached = true;
            KillTimer(h, 9999);
            break;
        }
        if (msg.message == WM_TIMER && msg.wParam == 9999) {
            KillTimer(h, 9999);
            break;
        }
    }
    return reached;
}

void CloseAndDrain(HWND h) {
    DestroyWindow(h);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmdLine, int) {
    using namespace hoshizora::foundation;
    const bool coldMockOnly = cmdLine && wcsstr(cmdLine, L"--cold-mock") != nullptr;

    unsigned checks = 0, fail = 0;
    auto check = [&](bool ok, const char* name) {
        ++checks;
        if (!ok) ++fail;
        std::cout << (ok ? "PASS " : "FAIL ") << name << '\n';
    };

    check(!BetaSafe, "runnable build compiles with BetaSafe == false");
    check(CanDiscoveryAction(rgb::Command::Rescan, false, false, true, false), "Rescan permitted in non-BetaSafe when connected and conflict-free");
    check(CanDiscoveryAction(rgb::Command::MoonConnect, false, false, true, false), "MoonConnect permitted in non-BetaSafe when connected and conflict-free");
    check(!CanDiscoveryAction(rgb::Command::MoonConnect, false, false, true, true), "MoonConnect blocked during Coolmoon software conflict");
    check(!CanDiscoveryAction(rgb::Command::Apply, false, false, true, false), "Apply does not bypass Live authorization via discovery gate");
    check(!CanDiscoveryAction(rgb::Command::Rescan, true, false, true, false), "previewLocked blocks discovery actions");

    GdiplusStartupInput init;
    if (GdiplusStartup(&graphicsToken, &init, nullptr) != Ok) return 2;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"HoshizoraNativeWindow";
    RegisterClassExW(&wc);

    if (coldMockOnly) {
        offlineMode = true; launchSafePreview = false; selfTest = false;
        liveAuthorized = false; statusReady = false; connected = false;
        controlMode = ControlMode::Preview; startupAutoConnect = true;
        submittedRequests = 0; blockedRequests = 0;
        for (int w = 0; w < 20; ++w) {
            if (WaitNamedPipeW(rgb::MockPipeName, 150)) break;
            Sleep(100);
        }
        HWND h = CreateWindowExW(0, wc.lpszClassName, L"Beta13ColdMock", WS_OVERLAPPEDWINDOW, 0, 0, 640, 480, nullptr, nullptr, instance, nullptr);
        check(h != nullptr, "cold-mock window created");
        if (h) {
            const bool done = PumpUntil(h, [&]() { return !busy && submittedRequests >= 1 && connected; });
            check(done && connected, "WM_CREATE Timer 1 auto-connected to HoshizoraService --mock");
            check(!liveAuthorized && controlMode == ControlMode::Preview, "no-device mock stays safely out of Live write mode");
            check(CanDiscoveryAction(rgb::Command::Rescan, launchSafePreview, selfTest, connected, last.moon.conflict != 0), "connected cold-start enables Rescan discovery from Preview");
            check(CanDiscoveryAction(rgb::Command::MoonConnect, launchSafePreview, selfTest, connected, last.moon.conflict != 0), "connected cold-start enables MoonConnect discovery from Preview");
            CloseAndDrain(h);
        }
    } else {
        std::atomic<bool> stopPipe{false};
        HANDLE pipeReady = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        std::thread server(ServeTestPipe, std::ref(stopPipe), pipeReady);
        WaitForSingleObject(pipeReady, 3000);
        CloseHandle(pipeReady);

        offlineMode = true; launchSafePreview = false; selfTest = false;
        liveAuthorized = false; statusReady = false; connected = false;
        controlMode = ControlMode::Preview; startupAutoConnect = true;
        submittedRequests = 0; blockedRequests = 0;

        HWND h = CreateWindowExW(0, wc.lpszClassName, L"Beta13ReadyPipe", WS_OVERLAPPEDWINDOW, 0, 0, 640, 480, nullptr, nullptr, instance, nullptr);
        check(h != nullptr, "ready-pipe window created");
        if (h) {
            const bool autoPromoted = PumpUntil(h, [&]() { return liveAuthorized && statusReady && connected; });
            check(autoPromoted, "WM_CREATE Timer 1 auto-promoted ready GPU+2xRAM+Coolmoon service into Live");
            check(controlMode == ControlMode::Live && !offlineMode, "GUI exited Preview into ControlMode::Live");
            check(last.deviceCount == 3 && !strcmp(last.devices[1].id, "DRAM#0") && !strcmp(last.devices[2].id, "DRAM#1"), "GUI snapshot retained GPU and disambiguated DRAM#0/DRAM#1 devices");

            // Simulate Preview after no-device startup, then Rescan promoting into Live.
            controlMode = ControlMode::Preview;
            offlineMode = true;
            liveAuthorized = false;
            statusReady = false;
            connected = true;
            last.moon.conflict = 0;
            const unsigned before = submittedRequests;
            Request(rgb::Command::Rescan);
            const bool rescanPromoted = PumpUntil(h, [&]() { return submittedRequests >= before + 2 && !busy && liveAuthorized && statusReady; });
            check(rescanPromoted && controlMode == ControlMode::Live && !offlineMode, "Rescan from connected Preview succeeded and promoted GUI to Live via Timer 1");
            CloseAndDrain(h);
        }

        stopPipe.store(true);
        rgb::Request stopReq{}; stopReq.command = rgb::Command::Stop;
        rgb::Response stopRep{};
        rgb::Exchange(stopReq, stopRep, 1000, rgb::MockPipeName);
        if (server.joinable()) server.join();
    }

    fontCache.clear();
    paintBuffer.reset();
    background.Clear();
    GdiplusShutdown(graphicsToken);
    std::cout << checks << " Beta 13 parity checks, " << fail << " failures.\n";
    return fail ? 1 : 0;
}
