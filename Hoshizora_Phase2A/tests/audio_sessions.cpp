// Read-only attribution of active output sessions; no window titles or URLs.
#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <cstdio>
int wmain(int argc,wchar_t**argv){
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);FILE*f=argc>1?_wfopen(argv[1],L"w, ccs=UTF-8"):stdout;if(!f)return 1;
    IMMDeviceEnumerator* en=nullptr;IMMDeviceCollection* devices=nullptr;
    HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),reinterpret_cast<void**>(&en));
    if(SUCCEEDED(hr))hr=en->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&devices);
    if(SUCCEEDED(hr)){UINT count=0;devices->GetCount(&count);for(UINT i=0;i<count;i++){
        IMMDevice* device=nullptr;IAudioSessionManager2* manager=nullptr;IAudioSessionEnumerator* sessions=nullptr;
        if(SUCCEEDED(devices->Item(i,&device))&&SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&manager)))&&SUCCEEDED(manager->GetSessionEnumerator(&sessions))){
            int n=0;sessions->GetCount(&n);for(int j=0;j<n;j++){
                IAudioSessionControl* control=nullptr;IAudioSessionControl2* detail=nullptr;
                if(SUCCEEDED(sessions->GetSession(j,&control))){AudioSessionState state{};control->GetState(&state);
                    if(state==AudioSessionStateActive&&SUCCEEDED(control->QueryInterface(__uuidof(IAudioSessionControl2),reinterpret_cast<void**>(&detail)))){
                        DWORD pid=0;detail->GetProcessId(&pid);
                        wchar_t path[1024]=L"Process path unavailable";if(pid==0)wcscpy_s(path,L"System sounds");DWORD size=1024;HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(p){QueryFullProcessImageNameW(p,0,path,&size);CloseHandle(p);}const wchar_t* name=wcsrchr(path,L'\\');
                        fwprintf(f,L"endpoint=%u pid=%lu executable=%s\n",i,pid,name?name+1:path);
                    }
                }if(detail)detail->Release();if(control)control->Release();
            }
        }if(sessions)sessions->Release();if(manager)manager->Release();if(device)device->Release();
    }}if(devices)devices->Release();if(en)en->Release();if(argc>1)fclose(f);CoUninitialize();return FAILED(hr)?1:0;
}
