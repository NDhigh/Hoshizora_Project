// Loopback protocol verification only: no vendor DLL, driver or display capture.
#define wWinMain EmbeddedSessionMain
#include "../src/session_helper.cpp"
#undef wWinMain
#include <cstdio>

struct MockServer { SOCKET socket; rgb::immersive::Key key; bool valid=true,passed=false; };
DWORD WINAPI MockPeer(void* parameter) {
    auto& state=*static_cast<MockServer*>(parameter);
    sockaddr_in from{};int length=sizeof(from);std::array<uint8_t,4> packet{};
    if(recvfrom(state.socket,reinterpret_cast<char*>(packet.data()),4,0,reinterpret_cast<sockaddr*>(&from),&length)!=4) return 1;
    const uint8_t clockOffset=static_cast<uint8_t>(packet[0]-state.key[0]);
    for(size_t i=0;i<4;++i) if(packet[i]!=static_cast<uint8_t>(state.key[i]+clockOffset))return 2;
    if(!state.valid) {
        sendto(state.socket,reinterpret_cast<const char*>(packet.data()),4,0,reinterpret_cast<sockaddr*>(&from),length);
        state.passed=true;return 0;
    }
    for(size_t i=0;i<4;++i)packet[i]=static_cast<uint8_t>(state.key[i+4]+clockOffset);
    sendto(state.socket,reinterpret_cast<const char*>(packet.data()),4,0,reinterpret_cast<sockaddr*>(&from),length);
    for(int phase=0;phase<2;++phase) {
        if(recvfrom(state.socket,reinterpret_cast<char*>(packet.data()),4,0,reinterpret_cast<sockaddr*>(&from),&length)!=4)return 3;
        if(phase==0&&packet!=std::array<uint8_t,4>{0,0,0,0})return 4;
        if(phase==1&&packet!=std::array<uint8_t,4>{40,60,80,1})return 5;
        ++packet[3];
        sendto(state.socket,reinterpret_cast<const char*>(packet.data()),4,0,reinterpret_cast<sockaddr*>(&from),length);
    }
    state.passed=true;return 0;
}
bool RunCase(bool valid) {
    MockServer server{socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP),rgb::immersive::PathKey("C:\\test\\iGameAPI\\iGameAPI.LED.Immersive.exe"),valid};
    SOCKET client=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    DWORD timeout=1000;
    setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<char*>(&timeout),sizeof(timeout));
    setsockopt(server.socket,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<char*>(&timeout),sizeof(timeout));
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    bind(server.socket,reinterpret_cast<sockaddr*>(&address),sizeof(address));
    int length=sizeof(address);getsockname(server.socket,reinterpret_cast<sockaddr*>(&address),&length);
    connect(client,reinterpret_cast<sockaddr*>(&address),length);
    HANDLE thread=CreateThread(nullptr,0,MockPeer,&server,0,nullptr);
    uint8_t sequence=0;bool accepted=Handshake(client,server.key,sequence);
    bool passed=accepted==valid;
    if(valid&&accepted) {
        std::array<uint8_t,4> out{40,60,80,sequence},reply{};
        passed=Datagram(client,out,reply)&&reply==std::array<uint8_t,4>{40,60,80,2};
    }
    WaitForSingleObject(thread,3000);CloseHandle(thread);
    closesocket(server.socket);closesocket(client);
    return passed&&server.passed;
}
int wmain() {
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return 1;
    bool passed=SelfTest()&&RunCase(true)&&RunCase(false);
    WSACleanup();std::puts(passed?"Immersive protocol/loopback tests passed":"Immersive tests FAILED");
    return passed?0:1;
}
