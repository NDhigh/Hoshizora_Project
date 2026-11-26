#include "../src/vendor_backend.h"
#include <iostream>
int main(){
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(hr)){std::cerr<<"COM initialization failed\n";return 1;}
    std::wstring message;bool ok=rgb::Backend::ProbeAudio(message);
    std::wcout<<message<<L"\n";CoUninitialize();return ok?0:1;
}
