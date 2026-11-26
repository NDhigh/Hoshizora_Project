#include "../src/mooncenter_backend.h"
#include <cstdio>
int wmain(){rgb::MooncenterBackend hub;std::wstring message;bool ok=hub.Initialize(message);rgb::MoonStatus status;hub.Describe(status);wprintf(L"connected=%d message=%s\nproduct=%hs firmware=%hs bootMode=%u streamSupported=%u\n",ok,message.c_str(),status.product,status.firmware,status.bootMode,status.streamSupported);for(int i=0;i<10;i++)wprintf(L"port%d leds=%u order=%u\n",i+1,status.leds[i],status.order[i]);return ok?0:1;}
