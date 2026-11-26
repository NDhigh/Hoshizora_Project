#pragma once
#include "setup_core.h"
namespace hoshizora::setup {
struct RemovalHandoff {fs::path helper;DWORD processId=0;};
inline bool LaunchRemovalHelper(Context&context,const fs::path&module,RemovalHandoff&handoff,std::wstring&why
#ifdef HOSHI_INSTALLER_TESTING
 ,const std::wstring&testArguments=L""
#endif
){
 if(!ValidateRemovalTarget(context,module,false,why))return false;
 wchar_t temp[32768]{};if(!GetTempPathW(32768,temp)){why=Error(L"Cannot find a temporary folder");return false;}GUID id{};if(FAILED(CoCreateGuid(&id))){why=L"Cannot create a temporary uninstaller identity.";return false;}wchar_t guid[64]{};StringFromGUID2(id,guid,64);
 handoff.helper=fs::path(temp)/(std::wstring(L"Hoshizora-Uninstall-")+guid+L".exe");
 if(!SafeExistingPath(handoff.helper)||!CopyFileW(module.c_str(),handoff.helper.c_str(),TRUE)){why=Error(L"Cannot prepare the temporary uninstaller");return false;}
 const auto eventName=std::wstring(L"Local\\Hoshizora-UninstallReady-")+guid;HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,eventName.c_str());
 if(!ready){why=Error(L"Cannot prepare uninstaller handoff");RemoveOwnedFile(handoff.helper);return false;}
 std::wstring command=L"\""+handoff.helper.wstring()+L"\" --remove-after "+std::to_wstring(GetCurrentProcessId())+L" --ready \""+eventName+L"\" --install-root \""+context.root.wstring()+L"\"";
#ifdef HOSHI_INSTALLER_TESTING
 command+=testArguments;
#endif
 STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;PROCESS_INFORMATION pi{};
 if(!CreateProcessW(handoff.helper.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,handoff.helper.parent_path().c_str(),&si,&pi)){why=Error(L"Cannot launch the temporary uninstaller");CloseHandle(ready);RemoveOwnedFile(handoff.helper);return false;}
 handoff.processId=pi.dwProcessId;CloseHandle(pi.hThread);HANDLE pending[]{ready,pi.hProcess};bool acknowledged=WaitForMultipleObjects(2,pending,FALSE,5000)==WAIT_OBJECT_0;
 if(!acknowledged){if(WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT)TerminateProcess(pi.hProcess,4);WaitForSingleObject(pi.hProcess,1000);why=L"Uninstaller handoff was not verified. Nothing was removed; please retry.";}
 CloseHandle(pi.hProcess);CloseHandle(ready);if(!acknowledged)RemoveOwnedFile(handoff.helper);return acknowledged;
}
inline bool WaitForRemovalParent(Context&context,const fs::path&module,DWORD parentPid,const std::wstring&readyName,std::wstring&why
#ifdef HOSHI_INSTALLER_TESTING
 ,DWORD timeout=15000
#endif
){
 if(!parentPid||parentPid==GetCurrentProcessId()||readyName.rfind(L"Local\\Hoshizora-UninstallReady-",0)!=0||!ValidateRemovalTarget(context,module,true,why,context.root))return false;
 HANDLE parent=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,parentPid);if(!parent){why=L"The verified uninstall parent is unavailable.";return false;}
 wchar_t path[32768]{};DWORD size=32768;bool expected=QueryFullProcessImageNameW(parent,0,path,&size)&&SamePath(path,context.root/L"Uninstall.exe")&&WaitForSingleObject(parent,0)==WAIT_TIMEOUT;
 HANDLE ready=expected?OpenEventW(EVENT_MODIFY_STATE,FALSE,readyName.c_str()):nullptr;
 if(!ready||!SetEvent(ready)){if(ready)CloseHandle(ready);CloseHandle(parent);why=L"The uninstall handoff identity did not match.";return false;}
 CloseHandle(ready);
#ifndef HOSHI_INSTALLER_TESTING
 constexpr DWORD timeout=15000;
#endif
 DWORD wait=WaitForSingleObject(parent,timeout);CloseHandle(parent);if(wait!=WAIT_OBJECT_0){why=L"The uninstall window has not exited. No files were removed; please retry.";return false;}return true;
}
}
