#pragma once
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cstdint>

namespace hoshizora::pilot {
struct ProcessSample {
 uint64_t timeMs=0,cpu100ns=0,privateBytes=0,workingSetBytes=0;
 uint32_t handles=0,threads=0,gdi=0,user=0,phase=0;bool valid=false;
};
// Captured inside the actual acceptance worker: baseline before command,
// during the authorized hold, after fallback and after handle release.
// No missing counter is silently replaced with a valid zero measurement.
inline ProcessSample SampleProcess(uint32_t phase){
 ProcessSample r;r.phase=phase;r.timeMs=GetTickCount64();HANDLE self=GetCurrentProcess();
 FILETIME created{},exited{},kernel{},user{};PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof memory;
 DWORD handleCount=0;
 if(!GetProcessTimes(self,&created,&exited,&kernel,&user)||!GetProcessMemoryInfo(self,(PROCESS_MEMORY_COUNTERS*)&memory,sizeof memory)||!GetProcessHandleCount(self,&handleCount))return r;
 r.handles=handleCount;
 ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;r.cpu100ns=k.QuadPart+u.QuadPart;r.privateBytes=memory.PrivateUsage;r.workingSetBytes=memory.WorkingSetSize;
 HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(list==INVALID_HANDLE_VALUE)return r;
 THREADENTRY32 entry{};entry.dwSize=sizeof entry;bool ok=Thread32First(list,&entry)!=FALSE;if(ok)do{if(entry.th32OwnerProcessID==GetCurrentProcessId())++r.threads;}while(Thread32Next(list,&entry));CloseHandle(list);if(!ok||!r.threads)return r;
 SetLastError(0);r.gdi=GetGuiResources(self,GR_GDIOBJECTS);if(!r.gdi&&GetLastError())return r;
 SetLastError(0);r.user=GetGuiResources(self,GR_USEROBJECTS);if(!r.user&&GetLastError())return r;
 r.valid=true;return r;
}
}
