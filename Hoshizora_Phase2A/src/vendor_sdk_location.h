#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <set>
#include <vector>
#include <cstring>

namespace hoshizora::sdk {
inline std::wstring VendorModulePath(const std::wstring& root,const wchar_t* file){return root+L"\\iGameAPI\\"+file;}
inline std::wstring ProjectFrameBridgePath(const std::wstring& executableDirectory){return executableDirectory+L"\\vendor\\iGameAPI\\iGameSpaceCalc.dll";}
// Read bytes only. No DLL entry point, COM activation, service or device access.
inline bool ReadPe(const std::filesystem::path& path,std::vector<std::string>& imports,std::wstring& why){
 std::ifstream stream(path,std::ios::binary|std::ios::ate);if(!stream){why=L"SDK Missing: "+path.wstring();return false;}
 auto size=stream.tellg();if(size<64||size>128*1024*1024){why=L"SDK Incompatible: invalid PE size: "+path.wstring();return false;}
 std::vector<unsigned char> bytes(static_cast<size_t>(size));stream.seekg(0);stream.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
 auto range=[&](size_t offset,size_t n){return offset<=bytes.size()&&n<=bytes.size()-offset;};
 auto u16=[&](size_t o){uint16_t n=0;if(range(o,2))memcpy(&n,bytes.data()+o,2);return n;};
 auto u32=[&](size_t o){uint32_t n=0;if(range(o,4))memcpy(&n,bytes.data()+o,4);return n;};
 const size_t pe=u32(60),opt=pe+24;
 auto bad=[&]{why=L"SDK Incompatible: expected valid x64 PE: "+path.wstring();return false;};
 if(!stream||u16(0)!=0x5a4d||!range(pe,24)||u32(pe)!=0x4550||u16(pe+4)!=0x8664||u16(opt)!=0x20b||u16(pe+20)<240||!range(opt,u16(pe+20)))return bad();
 const size_t sections=opt+u16(pe+20),count=u16(pe+6);if(!count||count>96||!range(sections,count*40))return bad();
 auto offset=[&](uint32_t rva)->size_t{for(size_t i=0;i<count;++i){size_t s=sections+i*40;uint32_t start=u32(s+12),length=u32(s+16);if(rva>=start&&uint64_t(rva)-start<length){size_t at=size_t(u32(s+20))+rva-start;if(range(at,1))return at;}}return bytes.size();};
 if(u32(opt+108)<2)return bad();auto rva=u32(opt+120);if(!rva)return true;size_t cursor=offset(rva);
 for(unsigned i=0;i<256;++i,cursor+=20){if(!range(cursor,20))return bad();auto name=u32(cursor+12);if(!name)return true;
  size_t start=offset(name),end=start;while(range(end,1)&&bytes[end]&&end-start<255)++end;
  if(!range(end,1)||bytes[end]||end==start)return bad();std::string value(reinterpret_cast<char*>(bytes.data()+start),end-start);
  if(value.find_first_of("/\\:")!=std::string::npos)return bad();imports.push_back(value);
 }return bad();
}
inline bool CheckTree(const std::filesystem::path& root,const std::filesystem::path& path,std::set<std::wstring>& seen,std::wstring& why){
 auto key=path.wstring();for(auto&c:key)c=towlower(c);if(!seen.insert(key).second)return true;if(seen.size()>128){why=L"SDK Incompatible: excessive dependency tree";return false;}
 std::vector<std::string> imports;if(!ReadPe(path,imports,why))return false;
 wchar_t sys[32768]{};if(!GetSystemDirectoryW(sys,32768)){why=L"Cannot resolve Windows system dependencies";return false;}
 for(auto name:imports){for(auto&c:name)c=static_cast<char>(tolower(static_cast<unsigned char>(c)));
  if(name.rfind("api-ms-",0)==0||name.rfind("ext-ms-",0)==0)continue; // resolved by Windows API-set loader
  std::filesystem::path found;std::error_code ec;
  for(const auto&dir:{path.parent_path(),root/L"iGameAPI",root,std::filesystem::path(sys)}){auto candidate=dir/name;if(std::filesystem::is_regular_file(candidate,ec)){found=candidate;break;}}
  if(found.empty()){why=L"SDK Missing dependency: "+std::wstring(name.begin(),name.end())+L" required by "+path.filename().wstring();return false;}
  // Windows owns system transitive resolution; locally supplied modules must all be x64.
  if(found.parent_path()!=std::filesystem::path(sys)&&!CheckTree(root,found,seen,why))return false;
 }return true;
}
inline bool Preflight(const std::wstring& configured,unsigned mask,std::wstring& why){
 std::filesystem::path root(configured);std::error_code ec;
 if(!root.is_absolute()||!std::filesystem::is_directory(root/L"iGameAPI",ec)){why=L"SDK Missing: choose an absolute vendor root containing iGameAPI";return false;}
 std::set<std::wstring> seen;std::vector<std::wstring> names{L"iGameEasyCalc.dll",L"iGameSpaceCalc.dll",L"iGameRGBDevice.dll"};
 if(mask&1)names.push_back(L"iGameGCard.dll");if(mask&2)names.push_back(L"iGameDRAM.dll");
 for(const auto&name:names)if(!CheckTree(root,root/L"iGameAPI"/name,seen,why))return false;
 why=L"x64/import preflight passed; runtime ABI, COM and dynamically loaded dependencies still require initialization evidence";return true;
}
inline bool Preflight(const std::wstring& configured,unsigned mask,const std::wstring& executableDirectory,std::wstring& why){
 std::filesystem::path root(configured);std::error_code ec;
 if(!root.is_absolute()||!std::filesystem::is_directory(root/L"iGameAPI",ec)){why=L"SDK Missing: choose an absolute vendor root containing iGameAPI";return false;}
 const auto bridge=std::filesystem::path(ProjectFrameBridgePath(executableDirectory));
 if(!std::filesystem::is_regular_file(bridge,ec)){why=L"Beta 12 project-owned frame bridge is missing: "+bridge.wstring();return false;}
 std::set<std::wstring> seen;std::vector<std::wstring> names{L"iGameEasyCalc.dll",L"iGameRGBDevice.dll"};
 if(mask&1)names.push_back(L"iGameGCard.dll");if(mask&2)names.push_back(L"iGameDRAM.dll");
 for(const auto&name:names)if(!CheckTree(root,root/L"iGameAPI"/name,seen,why))return false;
 if(!CheckTree(root,bridge,seen,why))return false;
 why=L"x64/import preflight passed; Beta 12 frame bridge is selected from the application directory; runtime ABI, COM and dynamically loaded dependencies still require initialization evidence";return true;
}
inline std::wstring Locate(const std::wstring& executableDirectory){
 wchar_t path[32768]{};auto n=GetEnvironmentVariableW(L"HOSHIZORA_VENDOR_ROOT",path,32768);
 if(n)return n<32768?std::wstring(path):L""; // explicit configuration never silently falls back
 return executableDirectory+L"\\vendor";
}
}
