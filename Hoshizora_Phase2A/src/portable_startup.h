#pragma once
#include <windows.h>
#include <sddl.h>
#include <shellapi.h>
#include <objbase.h>
#include <oleauto.h>
#include <string>
#include <vector>
#include <iterator>
#include <cwctype>

namespace rgb {
inline constexpr wchar_t PortableStartupKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t PortableStartupValue[]=L"Hoshizora Beta 12 Lighting Service";
inline constexpr wchar_t LegacyBeta11StartupValue[]=L"Hoshizora Beta 11 Lighting Service";
inline constexpr wchar_t PortableTaskName[]=L"Hoshizora Beta 12 Lighting Service";

namespace detail {
struct OleFns {
    HMODULE ole32=nullptr,oleaut=nullptr,shell32=nullptr;
    HRESULT (WINAPI* coInit)(LPVOID,DWORD)=nullptr;
    void (WINAPI* coUninit)()=nullptr;
    HRESULT (WINAPI* clsidFromProgId)(LPCOLESTR,LPCLSID)=nullptr;
    HRESULT (WINAPI* coCreate)(REFCLSID,LPUNKNOWN,DWORD,REFIID,LPVOID*)=nullptr;
    BSTR (WINAPI* sysAlloc)(const OLECHAR*)=nullptr;
    void (WINAPI* sysFree)(BSTR)=nullptr;
    void (WINAPI* varInit)(VARIANTARG*)=nullptr;
    HRESULT (WINAPI* varClear)(VARIANTARG*)=nullptr;
    BOOL (WINAPI* shellExecEx)(SHELLEXECUTEINFOW*)=nullptr;
    bool Load(){
        if(!ole32)ole32=LoadLibraryExW(L"ole32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!oleaut)oleaut=LoadLibraryExW(L"oleaut32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!shell32)shell32=LoadLibraryExW(L"shell32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!ole32||!oleaut)return false;
        coInit=reinterpret_cast<decltype(coInit)>(GetProcAddress(ole32,"CoInitializeEx"));
        coUninit=reinterpret_cast<decltype(coUninit)>(GetProcAddress(ole32,"CoUninitialize"));
        clsidFromProgId=reinterpret_cast<decltype(clsidFromProgId)>(GetProcAddress(ole32,"CLSIDFromProgID"));
        coCreate=reinterpret_cast<decltype(coCreate)>(GetProcAddress(ole32,"CoCreateInstance"));
        sysAlloc=reinterpret_cast<decltype(sysAlloc)>(GetProcAddress(oleaut,"SysAllocString"));
        sysFree=reinterpret_cast<decltype(sysFree)>(GetProcAddress(oleaut,"SysFreeString"));
        varInit=reinterpret_cast<decltype(varInit)>(GetProcAddress(oleaut,"VariantInit"));
        varClear=reinterpret_cast<decltype(varClear)>(GetProcAddress(oleaut,"VariantClear"));
        if(shell32)shellExecEx=reinterpret_cast<decltype(shellExecEx)>(GetProcAddress(shell32,"ShellExecuteExW"));
        return coInit&&coUninit&&clsidFromProgId&&coCreate&&sysAlloc&&sysFree&&varInit&&varClear;
    }
};
struct ComScope {
    const OleFns& fn;
    bool shouldUninit=false;
    explicit ComScope(const OleFns& f):fn(f){
        if(fn.coInit){
            const HRESULT hr=fn.coInit(nullptr,COINIT_APARTMENTTHREADED);
            shouldUninit=(hr==S_OK||hr==S_FALSE);
        }
    }
    ~ComScope(){if(shouldUninit&&fn.coUninit)fn.coUninit();}
};
inline bool InvokeDisp(const OleFns& fn,IDispatch* disp,LPCOLESTR name,WORD flags,VARIANT* args,UINT argCount,VARIANT* outRes,EXCEPINFO* ex=nullptr){
    if(!disp||!name)return false;
    DISPID dispId=DISPID_UNKNOWN;
    LPOLESTR nm=const_cast<LPOLESTR>(name);
    if(FAILED(disp->GetIDsOfNames(IID_NULL,&nm,1,LOCALE_USER_DEFAULT,&dispId)))return false;
    DISPPARAMS dp{args,nullptr,argCount,0};
    if(outRes&&fn.varInit)fn.varInit(outRes);
    const HRESULT hr=disp->Invoke(dispId,IID_NULL,LOCALE_USER_DEFAULT,flags,&dp,outRes,ex,nullptr);
    return SUCCEEDED(hr);
}
inline std::wstring XmlEscape(const std::wstring& s){
    std::wstring out;out.reserve(s.size()+16);
    for(wchar_t c : s){
        switch(c){
        case L'&':out+=L"&amp;";break;
        case L'<':out+=L"&lt;";break;
        case L'>':out+=L"&gt;";break;
        case L'"':out+=L"&quot;";break;
        case L'\'':out+=L"&apos;";break;
        default:out.push_back(c);break;
        }
    }
    return out;
}
inline bool SamePathInsensitive(const std::wstring& a,const std::wstring& b){
    if(a.empty()||b.empty())return false;
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
}
} // namespace detail

inline bool IsCurrentProcessElevated(){
    HANDLE token=nullptr;TOKEN_ELEVATION elevation{};DWORD bytes=0;
    bool elevated=OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)&&GetTokenInformation(token,TokenElevation,&elevation,sizeof(elevation),&bytes)&&elevation.TokenIsElevated!=0;
    if(token)CloseHandle(token);return elevated;
}

inline bool CurrentUserSidString(std::wstring& out){
    out.clear();
    HANDLE token=nullptr;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return false;
    DWORD needed=0;GetTokenInformation(token,TokenUser,nullptr,0,&needed);
    if(!needed){CloseHandle(token);return false;}
    std::vector<BYTE> buf(needed);
    bool ok=GetTokenInformation(token,TokenUser,buf.data(),needed,&needed)!=FALSE;
    CloseHandle(token);
    if(!ok)return false;
    auto* tu=reinterpret_cast<TOKEN_USER*>(buf.data());
    LPWSTR sidStr=nullptr;
    if(!ConvertSidToStringSidW(tu->User.Sid,&sidStr)||!sidStr)return false;
    out.assign(sidStr);LocalFree(sidStr);return true;
}

inline bool PortableStartupHelperPath(std::wstring& helperExe,std::wstring& helperDir){
    wchar_t module[32768]{};DWORD length=GetModuleFileNameW(nullptr,module,static_cast<DWORD>(std::size(module)));
    if(!length||length>=std::size(module))return false;
    std::wstring dir(module,length);const auto slash=dir.find_last_of(L"\\/");
    if(slash==std::wstring::npos)return false;
    dir.resize(slash);
    helperDir=dir;
    helperExe=dir+L"\\HoshizoraStartup.exe";
    return GetFileAttributesW(helperExe.c_str())!=INVALID_FILE_ATTRIBUTES;
}

inline bool HasPortableRunValue(const wchar_t* valueName){
    HKEY key{};if(RegOpenKeyExW(HKEY_CURRENT_USER,PortableStartupKey,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
    DWORD type=0,bytes=0;LSTATUS st=RegQueryValueExW(key,valueName,nullptr,&type,nullptr,&bytes);
    RegCloseKey(key);
    return st==ERROR_SUCCESS&&type==REG_SZ&&bytes>sizeof(wchar_t);
}

inline bool DeletePortableRunValue(const wchar_t* valueName,std::wstring* error=nullptr){
    HKEY key{};LSTATUS st=RegOpenKeyExW(HKEY_CURRENT_USER,PortableStartupKey,0,KEY_SET_VALUE,&key);
    if(st==ERROR_FILE_NOT_FOUND||st==ERROR_PATH_NOT_FOUND)return true;
    if(st!=ERROR_SUCCESS){if(error)*error=L"Cannot open Windows startup registry key (error "+std::to_wstring(st)+L").";return false;}
    st=RegDeleteValueW(key,valueName);
    if(st==ERROR_FILE_NOT_FOUND)st=ERROR_SUCCESS;
    if(st==ERROR_SUCCESS)RegFlushKey(key);
    RegCloseKey(key);
    if(st!=ERROR_SUCCESS&&error)*error=L"Cannot delete Windows startup registry value (error "+std::to_wstring(st)+L").";
    return st==ERROR_SUCCESS;
}

inline bool LegacyRunStartupPresent(){
    return HasPortableRunValue(PortableStartupValue)||HasPortableRunValue(LegacyBeta11StartupValue);
}

inline std::wstring BuildPortableStartupTaskXml(const std::wstring& helperExe,const std::wstring& helperDir,const std::wstring& userSid){
    const std::wstring sidEsc=detail::XmlEscape(userSid);
    const std::wstring cmdEsc=detail::XmlEscape(helperExe);
    const std::wstring dirEsc=detail::XmlEscape(helperDir);
    std::wstring xml=L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
        L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
        L"  <Triggers>\r\n"
        L"    <LogonTrigger>\r\n"
        L"      <Enabled>true</Enabled>\r\n"
        L"      <UserId>"+sidEsc+L"</UserId>\r\n"
        L"      <Delay>PT3S</Delay>\r\n"
        L"    </LogonTrigger>\r\n"
        L"  </Triggers>\r\n"
        L"  <Principals>\r\n"
        L"    <Principal id=\"Author\">\r\n"
        L"      <UserId>"+sidEsc+L"</UserId>\r\n"
        L"      <LogonType>InteractiveToken</LogonType>\r\n"
        L"      <RunLevel>HighestAvailable</RunLevel>\r\n"
        L"    </Principal>\r\n"
        L"  </Principals>\r\n"
        L"  <Settings>\r\n"
        L"    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\r\n"
        L"    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\r\n"
        L"    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\r\n"
        L"    <AllowHardTerminate>false</AllowHardTerminate>\r\n"
        L"    <StartWhenAvailable>true</StartWhenAvailable>\r\n"
        L"    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>\r\n"
        L"    <IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>\r\n"
        L"    <AllowStartOnDemand>true</AllowStartOnDemand>\r\n"
        L"    <Enabled>true</Enabled>\r\n"
        L"    <Hidden>true</Hidden>\r\n"
        L"    <RunOnlyIfIdle>false</RunOnlyIfIdle>\r\n"
        L"    <WakeToRun>false</WakeToRun>\r\n"
        L"    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>\r\n"
        L"    <Priority>7</Priority>\r\n"
        L"  </Settings>\r\n"
        L"  <Actions Context=\"Author\">\r\n"
        L"    <Exec>\r\n"
        L"      <Command>"+cmdEsc+L"</Command>\r\n"
        L"      <Arguments>--scheduled</Arguments>\r\n";
    if(!dirEsc.empty())xml+=L"      <WorkingDirectory>"+dirEsc+L"</WorkingDirectory>\r\n";
    xml+=L"    </Exec>\r\n  </Actions>\r\n</Task>\r\n";
    return xml;
}

inline bool ReadPortableStartup(bool& enabled){
    enabled=false;
    detail::OleFns fn{};if(!fn.Load())return false;
    detail::ComScope com(fn);
    CLSID clsid{};if(FAILED(fn.clsidFromProgId(L"Schedule.Service",&clsid)))return false;
    IDispatch* svc=nullptr;
    if(FAILED(fn.coCreate(clsid,nullptr,CLSCTX_INPROC_SERVER,IID_IDispatch,reinterpret_cast<void**>(&svc)))||!svc)return false;
    bool known=false;
    do{
        if(!detail::InvokeDisp(fn,svc,L"Connect",DISPATCH_METHOD,nullptr,0,nullptr))break;
        VARIANT vRoot;fn.varInit(&vRoot);vRoot.vt=VT_BSTR;vRoot.bstrVal=fn.sysAlloc(L"\\");
        VARIANT vFolder;
        const bool gotFolder=detail::InvokeDisp(fn,svc,L"GetFolder",DISPATCH_METHOD,&vRoot,1,&vFolder);
        fn.varClear(&vRoot);
        if(!gotFolder||vFolder.vt!=VT_DISPATCH||!vFolder.pdispVal){fn.varClear(&vFolder);break;}
        IDispatch* folder=vFolder.pdispVal;
        VARIANT vName;fn.varInit(&vName);vName.vt=VT_BSTR;vName.bstrVal=fn.sysAlloc(PortableTaskName);
        VARIANT vTask;fn.varInit(&vTask);
        DISPID taskDispId=DISPID_UNKNOWN;LPOLESTR getTaskNm=const_cast<LPOLESTR>(L"GetTask");
        if(SUCCEEDED(folder->GetIDsOfNames(IID_NULL,&getTaskNm,1,LOCALE_USER_DEFAULT,&taskDispId))){
            DISPPARAMS dp{&vName,nullptr,1,0};EXCEPINFO ex{};
            const HRESULT thr=folder->Invoke(taskDispId,IID_NULL,LOCALE_USER_DEFAULT,DISPATCH_METHOD,&dp,&vTask,&ex,nullptr);
            if(FAILED(thr)){
                // Missing task (ERROR_FILE_NOT_FOUND / 0x80070002) is a normal disabled state.
                if(thr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)||ex.scode==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)||thr==DISP_E_EXCEPTION){
                    enabled=false;known=true;
                }
            }else if(vTask.vt==VT_DISPATCH&&vTask.pdispVal){
                IDispatch* task=vTask.pdispVal;
                VARIANT vEn;
                bool isEn=false;long runLevel=0;std::wstring taskPath;
                if(detail::InvokeDisp(fn,task,L"Enabled",DISPATCH_PROPERTYGET,nullptr,0,&vEn)){
                    isEn=(vEn.vt==VT_BOOL&&vEn.boolVal==VARIANT_TRUE);
                }
                fn.varClear(&vEn);
                VARIANT vDef;
                if(detail::InvokeDisp(fn,task,L"Definition",DISPATCH_PROPERTYGET,nullptr,0,&vDef)&&vDef.vt==VT_DISPATCH&&vDef.pdispVal){
                    VARIANT vPrin;
                    if(detail::InvokeDisp(fn,vDef.pdispVal,L"Principal",DISPATCH_PROPERTYGET,nullptr,0,&vPrin)&&vPrin.vt==VT_DISPATCH&&vPrin.pdispVal){
                        VARIANT vRl;
                        if(detail::InvokeDisp(fn,vPrin.pdispVal,L"RunLevel",DISPATCH_PROPERTYGET,nullptr,0,&vRl)&&(vRl.vt==VT_I4||vRl.vt==VT_INT)){
                            runLevel=vRl.lVal;
                        }
                        fn.varClear(&vRl);
                    }
                    fn.varClear(&vPrin);
                    VARIANT vActs;
                    if(detail::InvokeDisp(fn,vDef.pdispVal,L"Actions",DISPATCH_PROPERTYGET,nullptr,0,&vActs)&&vActs.vt==VT_DISPATCH&&vActs.pdispVal){
                        VARIANT vIdx;fn.varInit(&vIdx);vIdx.vt=VT_I4;vIdx.lVal=1;
                        VARIANT vAct;
                        if(detail::InvokeDisp(fn,vActs.pdispVal,L"Item",DISPATCH_PROPERTYGET,&vIdx,1,&vAct)&&vAct.vt==VT_DISPATCH&&vAct.pdispVal){
                            VARIANT vPath;
                            if(detail::InvokeDisp(fn,vAct.pdispVal,L"Path",DISPATCH_PROPERTYGET,nullptr,0,&vPath)&&vPath.vt==VT_BSTR&&vPath.bstrVal){
                                taskPath.assign(vPath.bstrVal);
                            }
                            fn.varClear(&vPath);
                        }
                        fn.varClear(&vAct);
                    }
                    fn.varClear(&vActs);
                }
                fn.varClear(&vDef);
                std::wstring localHelper,localDir;
                const bool haveLocal=PortableStartupHelperPath(localHelper,localDir);
                const bool pathOk=!haveLocal||detail::SamePathInsensitive(taskPath,localHelper);
                enabled=isEn&&(runLevel==1)&&pathOk;
                known=true;
            }
        }
        fn.varClear(&vName);fn.varClear(&vTask);
        fn.varClear(&vFolder);
    }while(false);
    svc->Release();
    return known;
}

inline bool SetPortableStartupElevated(bool enabled,const std::wstring& helperExe,const std::wstring& helperDir,std::wstring& message){
    std::wstring delErr;
    DeletePortableRunValue(PortableStartupValue,&delErr); // Always retire legacy non-elevated HKCU\Run entry.
    detail::OleFns fn{};if(!fn.Load()){message=L"Windows COM automation libraries are unavailable.";return false;}
    detail::ComScope com(fn);
    CLSID clsid{};if(FAILED(fn.clsidFromProgId(L"Schedule.Service",&clsid))){message=L"Windows Task Scheduler service is unavailable.";return false;}
    IDispatch* svc=nullptr;
    if(FAILED(fn.coCreate(clsid,nullptr,CLSCTX_INPROC_SERVER,IID_IDispatch,reinterpret_cast<void**>(&svc)))||!svc){message=L"Could not connect to Windows Task Scheduler.";return false;}
    bool ok=false;
    do{
        if(!detail::InvokeDisp(fn,svc,L"Connect",DISPATCH_METHOD,nullptr,0,nullptr)){message=L"Task Scheduler Connect failed.";break;}
        VARIANT vRoot;fn.varInit(&vRoot);vRoot.vt=VT_BSTR;vRoot.bstrVal=fn.sysAlloc(L"\\");
        VARIANT vFolder;
        const bool gotFolder=detail::InvokeDisp(fn,svc,L"GetFolder",DISPATCH_METHOD,&vRoot,1,&vFolder);
        fn.varClear(&vRoot);
        if(!gotFolder||vFolder.vt!=VT_DISPATCH||!vFolder.pdispVal){fn.varClear(&vFolder);message=L"Could not open root Task Scheduler folder.";break;}
        IDispatch* folder=vFolder.pdispVal;
        if(!enabled){
            VARIANT args[2]{};
            fn.varInit(&args[0]);args[0].vt=VT_I4;args[0].lVal=0;
            fn.varInit(&args[1]);args[1].vt=VT_BSTR;args[1].bstrVal=fn.sysAlloc(PortableTaskName);
            DISPID did=DISPID_UNKNOWN;LPOLESTR nm=const_cast<LPOLESTR>(L"DeleteTask");
            if(SUCCEEDED(folder->GetIDsOfNames(IID_NULL,&nm,1,LOCALE_USER_DEFAULT,&did))){
                DISPPARAMS dp{args,nullptr,2,0};EXCEPINFO ex{};
                const HRESULT hr=folder->Invoke(did,IID_NULL,LOCALE_USER_DEFAULT,DISPATCH_METHOD,&dp,nullptr,&ex,nullptr);
                if(SUCCEEDED(hr)||hr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)||ex.scode==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)||hr==DISP_E_EXCEPTION){
                    ok=true;
                    message=L"Hoshizora will no longer start its lighting service at Windows sign-in.";
                }else{
                    message=L"Could not remove the Hoshizora Windows startup task.";
                }
            }
            fn.varClear(&args[1]);
        }else{
            std::wstring sid;
            if(!CurrentUserSidString(sid)){message=L"Could not determine current Windows user SID for startup task.";fn.varClear(&vFolder);break;}
            const std::wstring xml=BuildPortableStartupTaskXml(helperExe,helperDir,sid);
            VARIANT args[7]{};for(auto& v : args)fn.varInit(&v);
            // Reverse parameter order for IDispatch:
            // RegisterTask(path, xmlText, flags=6, userId=empty, password=empty, logonType=3, sddl=empty)
            args[6].vt=VT_BSTR;args[6].bstrVal=fn.sysAlloc(PortableTaskName);
            args[5].vt=VT_BSTR;args[5].bstrVal=fn.sysAlloc(xml.c_str());
            args[4].vt=VT_I4;args[4].lVal=6; // TASK_CREATE_OR_UPDATE
            args[3].vt=VT_EMPTY;
            args[2].vt=VT_EMPTY;
            args[1].vt=VT_I4;args[1].lVal=3; // TASK_LOGON_INTERACTIVE_TOKEN
            args[0].vt=VT_EMPTY;
            VARIANT vTask;
            if(detail::InvokeDisp(fn,folder,L"RegisterTask",DISPATCH_METHOD,args,7,&vTask)){
                ok=true;
                message=L"Hoshizora will start elevated at your next Windows sign-in (Task Scheduler). GPU, RAM CTIIO, PCB, Coolmoon & Strimer all restore with GUI closed.";
            }else{
                message=L"Could not register the elevated Windows logon task. Administrator consent is required for Lexar RAM boot recovery.";
            }
            fn.varClear(&vTask);
            for(auto& v : args)fn.varClear(&v);
        }
        fn.varClear(&vFolder);
    }while(false);
    svc->Release();
    return ok;
}

inline bool SetPortableStartup(bool enabled,std::wstring& message){
    std::wstring helper,helperDir;
    if(!PortableStartupHelperPath(helper,helperDir)){
        message=L"HoshizoraStartup.exe is missing beside the control center. Rebuild the Beta 13 package first.";
        return false;
    }
    if(IsCurrentProcessElevated()){
        return SetPortableStartupElevated(enabled,helper,helperDir,message);
    }
    detail::OleFns fn{};if(!fn.Load()||!fn.shellExecEx){
        message=L"Windows Shell elevation service is unavailable.";return false;
    }
    SHELLEXECUTEINFOW sei{};sei.cbSize=sizeof(sei);
    sei.fMask=SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb=L"runas";
    sei.lpFile=helper.c_str();
    sei.lpParameters=enabled?L"--enable-startup":L"--disable-startup";
    sei.lpDirectory=helperDir.c_str();
    sei.nShow=SW_HIDE;
    if(!fn.shellExecEx(&sei)){
        const DWORD err=GetLastError();
        message=(err==ERROR_CANCELLED)
            ? L"Administrator approval was canceled before updating Windows startup. Lexar RAM boot startup stays disabled."
            : L"Could not elevate Windows startup helper (error "+std::to_wstring(err)+L").";
        return false;
    }
    DWORD exitCode=1;
    if(sei.hProcess){
        WaitForSingleObject(sei.hProcess,20000);
        GetExitCodeProcess(sei.hProcess,&exitCode);
        CloseHandle(sei.hProcess);
    }
    if(exitCode!=0){
        message=L"Elevated Windows startup configuration failed (code "+std::to_wstring(exitCode)+L").";
        return false;
    }
    bool actual=false;
    if(!ReadPortableStartup(actual)||actual!=enabled){
        message=L"Windows startup task did not verify after elevation. Check Task Scheduler permissions.";
        return false;
    }
    message=enabled
        ? L"Hoshizora will start elevated at your next Windows sign-in (Task Scheduler). GPU, RAM CTIIO, PCB, Coolmoon & Strimer restore with GUI closed."
        : L"Hoshizora will no longer start its lighting service at Windows sign-in.";
    return true;
}
}
