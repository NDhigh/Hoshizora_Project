#include "../src/audio_capture.h"
#include <cstdio>
int wmain(int argc,wchar_t**argv){
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);int result=0;
    {rgb::AudioCapture capture;FILE* f=argc>1?_wfopen(argv[1],L"w"):stdout;if(!f)return 2;
    if(!capture.Start()){fprintf(f,"No active render endpoint accepted loopback.\n");result=1;}
    else for(int i=0;i<200;i++){capture.Poll();fprintf(f,"%d outputs=%u rms=%.6f peak=%.6f packets=%llu\n",i,capture.activeEndpoints,capture.rms,capture.peak,static_cast<unsigned long long>(capture.packets));fflush(f);Sleep(50);}
    if(argc>1)fclose(f);}
    CoUninitialize();return result;
}
