#include <windows.h>
#include <cwchar>
int wmain(int argc,wchar_t**argv){
 if(argc==2&&!wcscmp(argv[1],L"--sleep")){Sleep(INFINITE);return 0;}
 if(argc==2&&!wcscmp(argv[1],L"--spawn")){
  wchar_t path[32768]{};if(!GetModuleFileNameW(nullptr,path,32768))return 6;
  wchar_t command[32768]{};swprintf(command,32768,L"\"%s\" --sleep",path);
  STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;PROCESS_INFORMATION p{};
  if(!CreateProcessW(path,command,nullptr,nullptr,FALSE,DETACHED_PROCESS,nullptr,nullptr,&si,&p))return 7;
  WaitForSingleObject(p.hProcess,INFINITE);CloseHandle(p.hThread);CloseHandle(p.hProcess);return 0;
 }
 if(argc!=4)return 64;
 if(!SetEnvironmentVariableW(L"HOSHI_GUARD_FIXTURE_PHASE",argv[2])||!SetEnvironmentVariableW(L"HOSHI_GUARD_FIXTURE_SENTINEL",argv[3]))return 2;
 HMODULE dll=LoadLibraryW(argv[1]);if(!dll)return 3;
 auto run=(int(*)())GetProcAddress(dll,"RunFixture");if(!run)return 4;
 OutputDebugStringW(L"Fixture loaded; about to call RunFixture");
 int result=run();if(!FreeLibrary(dll))return 5;return result;
}
