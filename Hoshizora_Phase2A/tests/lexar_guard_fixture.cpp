// No hardware: sentinel is a newly created local test file.
#include <windows.h>
#include <cwchar>
static bool Phase(const wchar_t* expected){wchar_t b[32]{};return GetEnvironmentVariableW(L"HOSHI_GUARD_FIXTURE_PHASE",b,32)&&!wcscmp(b,expected);}
extern "C" __declspec(dllexport) __declspec(noinline) void MutationSentinel(){
 wchar_t p[32768]{};if(!GetEnvironmentVariableW(L"HOSHI_GUARD_FIXTURE_SENTINEL",p,32768))return;
 HANDLE f=CreateFileW(p,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f!=INVALID_HANDLE_VALUE){const char s[]="SENTINEL_MUTATION_EXECUTED";DWORD n=0;WriteFile(f,s,sizeof(s)-1,&n,nullptr);CloseHandle(f);}
}
static DWORD WINAPI ThreadProc(void*){MutationSentinel();return 0;}
extern "C" __declspec(dllexport) int RunFixture(){
 if(Phase(L"thread")){HANDLE t=CreateThread(nullptr,0,ThreadProc,nullptr,0,nullptr);if(!t)return 9;WaitForSingleObject(t,INFINITE);CloseHandle(t);}
 if(Phase(L"direct"))MutationSentinel();return 0;
}
static void NTAPI TlsCallback(void*,DWORD reason,void*){if(reason==DLL_PROCESS_ATTACH&&Phase(L"tls"))MutationSentinel();}
extern "C" PIMAGE_TLS_CALLBACK GuardTlsCallback __attribute__((section(".CRT$XLB"),used))=TlsCallback;
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH&&Phase(L"dllmain"))MutationSentinel();
 if(reason==DLL_PROCESS_DETACH&&Phase(L"shutdown"))MutationSentinel();
 return TRUE;
}
