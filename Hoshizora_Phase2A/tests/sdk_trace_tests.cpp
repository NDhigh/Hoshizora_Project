#include "../src/sdk_trace.h"
#include <fstream>
#include <iterator>
int wmain(){
 wchar_t local[32768]{};auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);if(!n||n>=32768)return 1;
 auto path=std::filesystem::path(local)/L"Hoshizora Beta 12"/L"sdk-diagnostics"/L"latest.log";
 {
  hoshizora::sdk::Trace trace(991,true);trace.Step("capture-test-no-hardware");
  const char native[]="WIN32_HANDLE_CAPTURE\n";DWORD written=0;
  if(!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),native,sizeof(native)-1,&written,nullptr)||written!=sizeof(native)-1)return 2;
  // Vendor MSVC runtime loads after Trace just as in ServeRuntime. Exercise
  // that separate CRT, not merely another printf in our own MinGW runtime.
  HMODULE crt=LoadLibraryExW(L"ucrtbase.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!crt)return 3;
  using Put=int(__cdecl*)(const char*);using Flush=int(__cdecl*)(void*);
  auto putsFn=reinterpret_cast<Put>(GetProcAddress(crt,"puts"));auto flushFn=reinterpret_cast<Flush>(GetProcAddress(crt,"fflush"));
  if(!putsFn||!flushFn)return 4;putsFn("SEPARATE_MSVC_CRT_CAPTURE");flushFn(nullptr);
  fprintf(stderr,"STDERR_CAPTURE\n");fflush(nullptr);
 }
 // The two CRTs retain their file handles until process exit. The parent
 // verifies the complete file after exit, avoiding the CRT sharing lock.
 return 0;
}
