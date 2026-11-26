#pragma once
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <string>
#include <vector>
namespace rgb {
inline bool IsReparse(const std::wstring&path){DWORD a=GetFileAttributesW(path.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT);}
inline bool ProtectedDirectory(const std::wstring&path,std::wstring&error){
    if(IsReparse(path)){error=L"Refusing reparse point: "+path;return false;}
    PSECURITY_DESCRIPTOR fresh=nullptr;
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"O:BAG:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FRFX;;;BU)",SDDL_REVISION_1,&fresh,nullptr)){error=L"Cannot create directory ACL.";return false;}
    SECURITY_ATTRIBUTES sa{sizeof(sa),fresh,FALSE};BOOL created=CreateDirectoryW(path.c_str(),&sa);DWORD e=created?ERROR_SUCCESS:GetLastError();
    if(!created&&e!=ERROR_ALREADY_EXISTS){LocalFree(fresh);error=L"Cannot create protected directory: "+path+L" ("+std::to_wstring(e)+L")";return false;}
    if(!created){
        // Do not take ownership of a pre-planted user-controlled directory.
        PSECURITY_DESCRIPTOR old=nullptr;PSID owner=nullptr;
        e=GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()),SE_FILE_OBJECT,OWNER_SECURITY_INFORMATION,&owner,nullptr,nullptr,nullptr,&old);
        BYTE adminBuffer[SECURITY_MAX_SID_SIZE],systemBuffer[SECURITY_MAX_SID_SIZE];DWORD na=sizeof(adminBuffer),ns=sizeof(systemBuffer);
        CreateWellKnownSid(WinBuiltinAdministratorsSid,nullptr,adminBuffer,&na);CreateWellKnownSid(WinLocalSystemSid,nullptr,systemBuffer,&ns);
        bool trusted=e==ERROR_SUCCESS&&owner&&(EqualSid(owner,adminBuffer)||EqualSid(owner,systemBuffer));if(old)LocalFree(old);
        if(!trusted){LocalFree(fresh);error=L"Directory has an untrusted owner; choose a clean protected installation: "+path;return false;}
        PACL dacl=nullptr;BOOL present=FALSE,defaulted=FALSE;GetSecurityDescriptorDacl(fresh,&present,&dacl,&defaulted);
        e=SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION|PROTECTED_DACL_SECURITY_INFORMATION,nullptr,nullptr,dacl,nullptr);
        if(e!=ERROR_SUCCESS){LocalFree(fresh);error=L"Cannot protect directory: "+path;return false;}
    }
    LocalFree(fresh);return true;
}
inline bool SafeExistingFile(const std::wstring&path){
    DWORD a=GetFileAttributesW(path.c_str());if(a==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_FILE_NOT_FOUND;
    if(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return false;
    HANDLE h=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;BY_HANDLE_FILE_INFORMATION info{};bool ok=GetFileInformationByHandle(h,&info)&&info.nNumberOfLinks==1;CloseHandle(h);return ok;
}
inline bool SecureExistingFile(const std::wstring&path){
    DWORD a=GetFileAttributesW(path.c_str());if(a==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_FILE_NOT_FOUND;
    if(!SafeExistingFile(path))return false;
    PSID owner=nullptr;PSECURITY_DESCRIPTOR old=nullptr;
    DWORD e=GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()),SE_FILE_OBJECT,OWNER_SECURITY_INFORMATION,&owner,nullptr,nullptr,nullptr,&old);
    BYTE ba[SECURITY_MAX_SID_SIZE],sy[SECURITY_MAX_SID_SIZE];DWORD na=sizeof(ba),ns=sizeof(sy);
    CreateWellKnownSid(WinBuiltinAdministratorsSid,nullptr,ba,&na);CreateWellKnownSid(WinLocalSystemSid,nullptr,sy,&ns);
    bool trusted=e==ERROR_SUCCESS&&owner&&(EqualSid(owner,ba)||EqualSid(owner,sy));if(old)LocalFree(old);if(!trusted)return false;
    PSECURITY_DESCRIPTOR fresh=nullptr;if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FRFX;;;BU)",SDDL_REVISION_1,&fresh,nullptr))return false;
    PACL dacl=nullptr;BOOL present=FALSE,def=FALSE;if(!GetSecurityDescriptorDacl(fresh,&present,&dacl,&def)||!present||!dacl){LocalFree(fresh);return false;}
    e=SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION|PROTECTED_DACL_SECURITY_INFORMATION,nullptr,nullptr,dacl,nullptr);LocalFree(fresh);return e==ERROR_SUCCESS;
}
inline bool CopyProtectedFile(const std::wstring&from,const std::wstring&to){
    if(!SafeExistingFile(from)||!SafeExistingFile(to))return false;
    HANDLE input=CreateFileW(from.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);if(input==INVALID_HANDLE_VALUE)return false;
    PSECURITY_DESCRIPTOR sd=nullptr;if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"O:BAG:BAD:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FRFX;;;BU)",SDDL_REVISION_1,&sd,nullptr)){CloseHandle(input);return false;}SECURITY_ATTRIBUTES sa{sizeof(sa),sd,FALSE};
    std::wstring temporary=to+L".stage."+std::to_wstring(GetCurrentProcessId());
    HANDLE output=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,&sa,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);LocalFree(sd);
    if(output==INVALID_HANDLE_VALUE){CloseHandle(input);return false;}
    std::vector<BYTE> buffer(65536);bool ok=true;DWORD n=0,w=0;
    while(true){if(!ReadFile(input,buffer.data(),static_cast<DWORD>(buffer.size()),&n,nullptr)){ok=false;break;}if(!n)break;if(!WriteFile(output,buffer.data(),n,&w,nullptr)||w!=n){ok=false;break;}}
    if(ok)ok=FlushFileBuffers(output)!=FALSE;CloseHandle(output);CloseHandle(input);
    if(ok)ok=MoveFileExW(temporary.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(!ok)DeleteFileW(temporary.c_str());return ok;
}
}
