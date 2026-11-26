#define WIN32_LEAN_AND_MEAN
#include "portable_startup.h"
#include <shellapi.h>
#include <string>
#include <iterator>

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR cmdLine,int){
    std::wstring exePath,directory;
    if(!rgb::PortableStartupHelperPath(exePath,directory))return 2;

    if(cmdLine&&cmdLine[0]){
        int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        bool enableArg=false,disableArg=false,launchArg=false,scheduledArg=false;
        for(int i=1;argv&&i<argc;++i){
            if(wcscmp(argv[i],L"--enable-startup")==0)enableArg=true;
            else if(wcscmp(argv[i],L"--disable-startup")==0)disableArg=true;
            else if(wcscmp(argv[i],L"--launch")==0)launchArg=true;
            else if(wcscmp(argv[i],L"--scheduled")==0)scheduledArg=true;
        }
        if(argv)LocalFree(argv);
        if(enableArg||disableArg){
            std::wstring msg;
            if(!rgb::SetPortableStartupElevated(enableArg,exePath,directory,msg))return 5;
            if(!enableArg||!launchArg)return 0;
        }
        (void)scheduledArg;
    }

    HANDLE existing=OpenMutexW(SYNCHRONIZE,FALSE,L"Global\\LumaRgbBeta11.Owner");
    if(existing){CloseHandle(existing);return 0;}
    std::wstring service=directory+L"\\HoshizoraService.exe";
    if(GetFileAttributesW(service.c_str())==INVALID_FILE_ATTRIBUTES)return 3;

    if(rgb::IsCurrentProcessElevated()){
        std::wstring command=L"\""+service+L"\" --console";
        STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
        PROCESS_INFORMATION process{};
        if(!CreateProcessW(service.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT,nullptr,directory.c_str(),&startup,&process))return 4;
        CloseHandle(process.hThread);CloseHandle(process.hProcess);return 0;
    }

    // Migrate any leftover non-elevated HKCU\Run startup entry into the silent HighestAvailable Task Scheduler task.
    rgb::detail::OleFns fn{};if(!fn.Load()||!fn.shellExecEx)return 6;
    const bool migrateLegacyRun=(!cmdLine||!wcsstr(cmdLine,L"--scheduled"))&&rgb::HasPortableRunValue(rgb::PortableStartupValue);
    SHELLEXECUTEINFOW sei{};sei.cbSize=sizeof(sei);
    sei.lpVerb=L"runas";
    sei.lpFile=migrateLegacyRun?exePath.c_str():service.c_str();
    sei.lpParameters=migrateLegacyRun?L"--enable-startup --launch":L"--console";
    sei.lpDirectory=directory.c_str();
    sei.nShow=SW_HIDE;
    return fn.shellExecEx(&sei)?0:7;
}
