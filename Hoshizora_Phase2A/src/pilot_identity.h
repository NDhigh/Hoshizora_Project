#pragma once
#include "protocol.h"
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <cfgmgr32.h>
#include <tlhelp32.h>
#include <vector>
#include <cstring>

namespace hoshizora::pilot {
struct Identity {
 std::wstring path,instance,parent,serial;unsigned vid=0,pid=0,usagePage=0,usage=0,inputBytes=0,outputBytes=0,featureBytes=0;
 bool descriptorVerified=false;
 std::wstring Id()const{return L"hid:"+instance;}
};
// Access=0 metadata handles only; no ReadFile/WriteFile/feature reports/SDK init.
inline std::vector<Identity> Discover(std::wstring&error,unsigned vendor=0x26ce,unsigned product=0x01a2,unsigned requiredUsagePage=0,unsigned requiredUsage=0){
 std::vector<Identity> out;GUID guid{};HidD_GetHidGuid(&guid);
 HDEVINFO list=SetupDiGetClassDevsW(&guid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
 if(list==INVALID_HANDLE_VALUE){error=L"HID metadata enumeration failed.";return out;}
 for(DWORD i=0;i<4096;i++){
  SP_DEVICE_INTERFACE_DATA iface{};iface.cbSize=sizeof iface;if(!SetupDiEnumDeviceInterfaces(list,nullptr,&guid,i,&iface))break;
  DWORD size=0;SetupDiGetDeviceInterfaceDetailW(list,&iface,nullptr,0,&size,nullptr);if(size<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||size>65536)continue;
  std::vector<BYTE> bytes(size);auto*d=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(bytes.data());d->cbSize=sizeof(*d);SP_DEVINFO_DATA info{};info.cbSize=sizeof info;
  if(!SetupDiGetDeviceInterfaceDetailW(list,&iface,d,size,nullptr,&info))continue;
  // Filter the OS interface path before opening even a metadata-only handle.
  std::wstring path=d->DevicePath;auto lower=path;for(auto&c:lower)c=towlower(c);
  wchar_t matchText[40]{};swprintf(matchText,40,L"vid_%04x&pid_%04x",vendor,product);if(lower.find(matchText)==std::wstring::npos)continue;
  HANDLE h=CreateFileW(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);if(h==INVALID_HANDLE_VALUE){error=L"Matching HID metadata could not be opened.";continue;}
  Identity x;x.path=path;HIDD_ATTRIBUTES attr{};attr.Size=sizeof attr;
  if(HidD_GetAttributes(h,&attr)){x.vid=attr.VendorID;x.pid=attr.ProductID;}
  PHIDP_PREPARSED_DATA data{};HIDP_CAPS caps{};
  if(HidD_GetPreparsedData(h,&data)){if(HidP_GetCaps(data,&caps)==HIDP_STATUS_SUCCESS){x.usagePage=caps.UsagePage;x.usage=caps.Usage;x.inputBytes=caps.InputReportByteLength;x.outputBytes=caps.OutputReportByteLength;x.featureBytes=caps.FeatureReportByteLength;}HidD_FreePreparsedData(data);}
  CloseHandle(h); // Exact interface + parent devnode identify this target; no serial query needed.
  wchar_t id[MAX_DEVICE_ID_LEN]{};if(SetupDiGetDeviceInstanceIdW(list,&info,id,MAX_DEVICE_ID_LEN,nullptr))x.instance=id;
  DEVINST parent{};if(CM_Get_Parent(&parent,info.DevInst,0)==CR_SUCCESS&&CM_Get_Device_IDW(parent,id,MAX_DEVICE_ID_LEN,0)==CR_SUCCESS)x.parent=id;
  x.descriptorVerified=x.vid==vendor&&x.pid==product&&x.inputBytes>0&&x.inputBytes<=255&&x.outputBytes>0&&x.outputBytes<=255&&x.featureBytes<=255&&
   (!requiredUsagePage||x.usagePage==requiredUsagePage)&&(!requiredUsage||x.usage==requiredUsage)&&!x.instance.empty()&&!x.parent.empty();out.push_back(std::move(x));
 }
 SetupDiDestroyDeviceInfoList(list);return out;
}
inline bool SameIdentity(const Identity&a,const Identity&b){return a.descriptorVerified&&b.descriptorVerified&&a.vid==b.vid&&a.pid==b.pid&&a.inputBytes==b.inputBytes&&a.outputBytes==b.outputBytes&&a.featureBytes==b.featureBytes&&!_wcsicmp(a.path.c_str(),b.path.c_str())&&!_wcsicmp(a.instance.c_str(),b.instance.c_str())&&!_wcsicmp(a.parent.c_str(),b.parent.c_str())&&a.serial==b.serial&&a.usage==b.usage&&a.usagePage==b.usagePage;}
// Scope exclusions are deliberately narrow. MoonCenter's retained V10 path
// owns the independent USB hub. Polychrome owns motherboard/possibly RAM,
// so it remains a conflict for vendor SDK sessions. iGame/sync/legacy service
// scope is not proven independent: retain their conservative global conflict.
inline bool ProcessConflictsWithScope(const wchar_t*process,const char*adapter=nullptr,unsigned vendorMask=0){
 const bool asrock=adapter&&!strcmp(adapter,"hoshizora.asrock.static")&&!vendorMask;
 const bool coolmoon=adapter&&!strcmp(adapter,"hoshizora.coolmoon.static")&&!vendorMask;
 const bool strimer=adapter&&!strcmp(adapter,"hoshizora.lianli.strimer.static")&&!vendorMask;
 const bool vendor=adapter&&vendorMask&&!(vendorMask&~3u)&&
  (!strcmp(adapter,"hoshizora.colorful.static")||!strcmp(adapter,"hoshizora.lexar.static"));
 if(!_wcsicmp(process,L"MoonCenter.exe"))return !(asrock||vendor);
 if(!_wcsicmp(process,L"AsrPolychromeRGB.exe")||!_wcsicmp(process,L"PolychromeLauncher.exe"))return !coolmoon;
 if(strimer&&(!_wcsicmp(process,L"L-Connect 3.exe")||!_wcsicmp(process,L"L-Connect-Service.exe")||
              !_wcsicmp(process,L"L-Connect-Service-Watcher.exe")||!_wcsicmp(process,L"L-Connect EdgeHub Alert Service.exe")))return true;
 for(auto name:{L"iGameCenter.exe",L"iGameCenterService.exe",L"iGameCenter.Service.exe",L"Sync_light.exe",L"LedRgbService.exe"})
  if(!_wcsicmp(name,process))return true;
 return false;
}
inline bool OwnershipPreflight(std::wstring&why,const char*adapter=nullptr,unsigned vendorMask=0){
 SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);if(!scm){why=L"Cannot inspect the existing lighting service.";return false;}
 SC_HANDLE service=OpenServiceW(scm,rgb::ServiceName,SERVICE_QUERY_STATUS);DWORD error=GetLastError();bool safe=true;
 if(service){SERVICE_STATUS_PROCESS s{};DWORD n{};safe=QueryServiceStatusEx(service,SC_STATUS_PROCESS_INFO,(BYTE*)&s,sizeof s,&n)&&s.dwCurrentState==SERVICE_STOPPED;CloseServiceHandle(service);}
 else safe=error==ERROR_SERVICE_DOES_NOT_EXIST;CloseServiceHandle(scm);
 if(!safe){why=L"Existing lighting service is running or its status is unknown. No automatic stop is allowed.";return false;}
 HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snap==INVALID_HANDLE_VALUE){why=L"Cannot inspect controller process conflicts.";return false;}
 PROCESSENTRY32W p{};p.dwSize=sizeof p;bool ok=Process32FirstW(snap,&p)!=FALSE;
 if(ok)do{if(ProcessConflictsWithScope(p.szExeFile,adapter,vendorMask)){why=L"Controller application detected for selected/shared ownership scope: "+std::wstring(p.szExeFile);ok=false;break;}}while(Process32NextW(snap,&p));
 CloseHandle(snap);if(!ok&&why.empty())why=L"Process ownership evidence unavailable.";return ok;
}
}
