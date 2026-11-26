#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <array>
#include <cstring>
#include <string>
#include "protocol.h"
#include "immersive_protocol.h"

namespace {
bool WantsImmerse(const rgb::Settings& s) {
    if(!s.enabled || s.space) return false;
    if(s.synchronized) return s.global.effect==static_cast<int>(rgb::Effect::Immerse);
    return ((s.targetMask&1)&&s.gpu.effect==static_cast<int>(rgb::Effect::Immerse)) ||
           ((s.targetMask&2)&&s.ram.effect==static_cast<int>(rgb::Effect::Immerse));
}
bool SessionStillCurrent(bool serviceManaged,DWORD ownSession,DWORD consoleSession) {
    return !serviceManaged||(consoleSession!=0xFFFFFFFF&&ownSession==consoleSession);
}
std::string Ansi(const std::wstring& text) {
    const int n=WideCharToMultiByte(CP_ACP,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
    std::string result(static_cast<size_t>(n),'\0');
    if(n) WideCharToMultiByte(CP_ACP,0,text.data(),static_cast<int>(text.size()),result.data(),n,nullptr,nullptr);
    return result;
}
bool Datagram(SOCKET socket, const std::array<uint8_t,4>& out, std::array<uint8_t,4>& in) {
    if(send(socket,reinterpret_cast<const char*>(out.data()),4,0)!=4) return false;
    return recv(socket,reinterpret_cast<char*>(in.data()),4,0)==4;
}
bool Handshake(SOCKET socket, const rgb::immersive::Key& base, uint8_t& sequence) {
    SYSTEMTIME now{}; GetLocalTime(&now);
    const auto token=rgb::immersive::TimeKey(base,now.wDay,now.wMinute,now.wSecond);
    std::array<uint8_t,4> out{},in{};
    memcpy(out.data(),token.data(),4);
    if(!Datagram(socket,out,in) || memcmp(in.data(),token.data()+4,4)) return false;
    out={0,0,0,0};
    if(!Datagram(socket,out,in) || in[3]!=1) return false;
    sequence=in[3];
    return true;
}
std::array<uint8_t,3> ScreenColor() {
    // Nine sampled points, no screenshots retained and no full desktop allocation.
    const int width=GetSystemMetrics(SM_CXSCREEN),height=GetSystemMetrics(SM_CYSCREEN);
    HDC screen=GetDC(nullptr);
    if(!screen || width<=0 || height<=0) { if(screen)ReleaseDC(nullptr,screen); return {}; }
    unsigned r=0,g=0,b=0,count=0;
    for(int y=1;y<=3;++y) for(int x=1;x<=3;++x) {
        const COLORREF c=GetPixel(screen,width*x/4,height*y/4);
        if(c!=CLR_INVALID) {r+=GetRValue(c);g+=GetGValue(c);b+=GetBValue(c);++count;}
    }
    ReleaseDC(nullptr,screen);
    if(!count) return {};
    return {static_cast<uint8_t>(r/count),static_cast<uint8_t>(g/count),static_cast<uint8_t>(b/count)};
}
bool SelfTest() {
    if(!SessionStillCurrent(true,1,1)||SessionStillCurrent(true,1,2)||
       SessionStillCurrent(true,1,0xFFFFFFFF)||!SessionStillCurrent(false,1,2))return false;
    const auto key=rgb::immersive::PathKey("C:\\rgb\\vendor\\iGameAPI\\iGameAPI.LED.Immersive.exe");
    const rgb::immersive::Key expected{0x72,0xaa,0x7a,0xcc,0xe6,0x78,0x96,0xe4};
    if(key!=expected) return false;
    const auto token=rgb::immersive::TimeKey(key,26,30,59);
    for(size_t i=0;i<8;++i) if(token[i]!=static_cast<uint8_t>(expected[i]+32)) return false;
    rgb::Settings s{}; s.global.effect=9;
    if(!WantsImmerse(s)) return false;
    s.enabled=0; if(WantsImmerse(s)) return false;
    s.enabled=1;s.synchronized=0;s.targetMask=1;s.gpu.effect=9;s.ram.effect=4;
    if(!WantsImmerse(s)) return false;
    s.targetMask=2; if(WantsImmerse(s)) return false;
    s.targetMask=1;s.space=1; return !WantsImmerse(s);
}
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    int argc=0; LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    std::wstring vendor=rgb::ExeDir()+L"\\vendor";
    bool selfTest=false,serviceManaged=false;
    for(int i=1;argv&&i<argc;++i) {
        if(!wcscmp(argv[i],L"--self-test")) selfTest=true;
        if(!wcscmp(argv[i],L"--service-managed")) serviceManaged=true;
        if(!wcscmp(argv[i],L"--vendor-dir")&&i+1<argc) vendor=argv[++i];
    }
    if(argv) LocalFree(argv);
    if(selfTest) return SelfTest()?0:1;
    DWORD ownSession=0;ProcessIdToSessionId(GetCurrentProcessId(),&ownSession);
    HANDLE singleton=CreateMutexW(nullptr,FALSE,L"Local\\LedRamGpu.Immersive.Session.v1");
    if(!singleton||GetLastError()==ERROR_ALREADY_EXISTS) { if(singleton)CloseHandle(singleton);return 0; }
    SetPriorityClass(GetCurrentProcess(),BELOW_NORMAL_PRIORITY_CLASS);
    while(!vendor.empty()&&(vendor.back()==L'\\'||vendor.back()==L'/')) vendor.pop_back();
    const auto key=rgb::immersive::PathKey(Ansi(vendor+L"\\iGameAPI\\iGameAPI.LED.Immersive.exe"));
    WSADATA ws{};
    if(WSAStartup(MAKEWORD(2,2),&ws)) {CloseHandle(singleton);return 2;}
    SOCKET socketHandle=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(socketHandle==INVALID_SOCKET) {WSACleanup();CloseHandle(singleton);return 3;}
    DWORD receiveTimeout=250;
    setsockopt(socketHandle,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&receiveTimeout),sizeof(receiveTimeout));
    sockaddr_in destination{}; destination.sin_family=AF_INET;destination.sin_port=htons(12108);
    destination.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(connect(socketHandle,reinterpret_cast<sockaddr*>(&destination),sizeof(destination))) {
        closesocket(socketHandle);WSACleanup();CloseHandle(singleton);return 4;
    }
    bool connected=false,performance=false;
    uint8_t sequence=0;
    std::array<uint8_t,4> lastFrame{};
    ULONGLONG nextStatus=0,nextHandshake=0;
    const ULONGLONG graceEnd=GetTickCount64()+10000;
    bool active=false,sessionHandoff=false;
    unsigned missingStatus=0,missedFrames=0;
    while(true) {
        // A service-owned producer follows the active physical desktop. Do
        // not keep streaming an old user's screen after a console switch.
        if(!SessionStillCurrent(serviceManaged,ownSession,WTSGetActiveConsoleSessionId())) {
            sessionHandoff=true;break;
        }
        const ULONGLONG tick=GetTickCount64();
        if(tick>=nextStatus) {
            rgb::Request request{};rgb::Response response{};
            if(rgb::Exchange(request,response,300)) {
                missingStatus=0;
                active=response.hardwareReady&&WantsImmerse(response.settings);
                if(!active&&tick>=graceEnd) break;
                performance=response.settings.performance!=0;
            } else if(++missingStatus>=3&&tick>=graceEnd) break;
            nextStatus=tick+2000;
        }
        if(!active) {Sleep(50);continue;}
        if(!connected) {
            if(tick>=nextHandshake) {
                connected=Handshake(socketHandle,key,sequence);
                nextHandshake=GetTickCount64()+500;
            }
            Sleep(50);continue;
        }
        const auto rgb=ScreenColor();
        std::array<uint8_t,4> frame{rgb[0],rgb[1],rgb[2],sequence},reply{};
        lastFrame=frame;
        if(Datagram(socketHandle,frame,reply)) {
            sequence=reply[3];missedFrames=0;
        } else if(++missedFrames>=4) {connected=false;missedFrames=0;}
        Sleep(performance?50:100);
    }
    // The native receiver has a blocking recvfrom. A final frame lets an
    // already-signalled Stop observe its flag without changing the last color.
    // On handoff the service may already have started the new producer; a
    // stale final color would race that producer. The backend owns Stop/wake.
    if(connected&&!sessionHandoff)send(socketHandle,reinterpret_cast<const char*>(lastFrame.data()),4,0);
    closesocket(socketHandle);WSACleanup();CloseHandle(singleton);
    return 0;
}
