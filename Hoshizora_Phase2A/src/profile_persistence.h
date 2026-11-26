#pragma once
#include "settings_storage.h"
#include "storage_security.h"
#include <vector>
namespace hoshizora {
enum class ProfileRead { Missing,Valid,Invalid,Future,Unsafe };
inline ProfileRead ReadProfileFile(const std::wstring&path,rgb::Settings&out,bool&migrated,std::vector<uint8_t>*raw=nullptr){
 migrated=false;DWORD a=GetFileAttributesW(path.c_str());if(a==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_FILE_NOT_FOUND?ProfileRead::Missing:ProfileRead::Unsafe;
 if(!rgb::SafeExistingFile(path))return ProfileRead::Unsafe;
 HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(h==INVALID_HANDLE_VALUE)return ProfileRead::Unsafe;
 LARGE_INTEGER size{};bool sized=GetFileSizeEx(h,&size)!=FALSE;
 // Read header even when a future schema is larger than today's bounded profile.
 rgb::DiskHeader header{};DWORD n=0;bool hdr=ReadFile(h,&header,sizeof(header),&n,nullptr)&&n==sizeof(header);
 if(hdr&&header.magic==rgb::Magic&&header.version>rgb::Version){CloseHandle(h);return ProfileRead::Future;}
 if(!sized||size.QuadPart<static_cast<LONGLONG>(sizeof(rgb::DiskHeader))||size.QuadPart>static_cast<LONGLONG>(sizeof(rgb::DiskSettings))){CloseHandle(h);return ProfileRead::Invalid;}
 SetFilePointer(h,0,nullptr,FILE_BEGIN);std::vector<uint8_t> bytes(static_cast<size_t>(size.QuadPart));bool ok=ReadFile(h,bytes.data(),(DWORD)bytes.size(),&n,nullptr)&&n==bytes.size();CloseHandle(h);
 if(!ok||!rgb::DecodeSettings(bytes.data(),bytes.size(),out,migrated))return ProfileRead::Invalid;
 if(raw)*raw=std::move(bytes);return ProfileRead::Valid;
}
struct PersistResult { bool ok=false,changed=false;const wchar_t* detail=L"Profile was not saved."; };
inline bool StageProfile(const std::wstring&path,const void*data,DWORD size){
 // CREATE_NEW avoids following/reusing an existing staged file.
 HANDLE h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;
 DWORD n=0;bool ok=WriteFile(h,data,size,&n,nullptr)&&n==size&&FlushFileBuffers(h);CloseHandle(h);if(!ok)DeleteFileW(path.c_str());return ok;
}
inline PersistResult PersistProfile(const std::wstring&target,const rgb::Settings&settings,bool protectedStorage){
 if(!rgb::ValidSettings(settings))return {false,false,L"Invalid profile was not saved."};
 auto safe=[&](const std::wstring&p){return protectedStorage?rgb::SecureExistingFile(p):rgb::SafeExistingFile(p);};
 const std::wstring backup=target+L".previous";
 if(!safe(target)||!safe(backup))return {false,false,L"Unsafe or inaccessible profile path; previous data preserved."};
 rgb::DiskSettings d{};d.value=settings;d.value.moonRoute={};d.value.moonRoute.layoutValid=0;
 for(int i=0;i<10;++i)d.value.moonRoute.leds[i]=d.value.moonRoute.order[i]=d.value.moonRoute.direction[i]=0;
 d.header.checksum=rgb::SettingsChecksum(&d.value,sizeof(d.value));
 rgb::Settings prior{};bool migrated=false;std::vector<uint8_t> bytes;auto read=ReadProfileFile(target,prior,migrated,&bytes);
 if(read==ProfileRead::Future||read==ProfileRead::Unsafe)return {false,false,L"Newer or inaccessible profile preserved; save blocked."};
 if(read==ProfileRead::Valid&&bytes.size()==sizeof(d)&&!memcmp(bytes.data(),&d,sizeof(d)))return {true,false,L"Profile already saved; no disk write required."};
 std::wstring stage=target+L".stage-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
 if(!StageProfile(stage,&d,sizeof(d)))return {false,false,L"Cannot stage profile; previous profile preserved."};
 // Validate complete staged bytes before activation.
 rgb::Settings verify{};bool v=false;if(ReadProfileFile(stage,verify,v)!=ProfileRead::Valid){DeleteFileW(stage.c_str());return {false,false,L"Staged profile validation failed."};}
 if(read==ProfileRead::Valid){
  const std::wstring bs=stage+L".backup";
  bool ok=StageProfile(bs,bytes.data(),(DWORD)bytes.size());
  if(ok)ok=MoveFileExW(bs.c_str(),backup.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
  if(!ok){DeleteFileW(bs.c_str());DeleteFileW(stage.c_str());return {false,false,L"Cannot preserve previous profile; activation cancelled."};}
 }
 bool ok=MoveFileExW(stage.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
 if(!ok)DeleteFileW(stage.c_str());return {ok,ok,ok?L"Applied lighting profile saved for service startup.":L"Cannot activate profile; previous file preserved."};
}
}
