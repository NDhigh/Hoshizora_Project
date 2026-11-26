#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <set>
#include <cstring>
namespace hoshizora::sdk {
enum class Status {Missing,Incompatible,DependenciesReady};
struct FileCheck {std::wstring path;bool exists=false,x64=false;DWORD error=0;};
struct Preflight {Status status=Status::Missing;std::wstring root,detail;std::vector<FileCheck> files;};
// Data inspection only: no LoadLibrary, registry writes, SDK init or device I/O.
inline bool Pe64(const std::filesystem::path&path,std::vector<std::string>&imports){
 std::ifstream in(path,std::ios::binary);if(!in)return false;
 in.seekg(0,std::ios::end);auto size=in.tellg();if(size<256||size>128*1024*1024)return false;in.seekg(0);
 std::vector<unsigned char>b(static_cast<size_t>(size));if(!in.read(reinterpret_cast<char*>(b.data()),b.size()))return false;
 auto read=[&](size_t pos,void*out,size_t count){if(pos>b.size()||count>b.size()-pos)return false;memcpy(out,b.data()+pos,count);return true;};
 IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
 if(!read(0,&dos,sizeof dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||!read(dos.e_lfanew,&nt,sizeof nt)||nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||nt.FileHeader.NumberOfSections>96)return false;
 auto offset=[&](DWORD rva)->size_t{for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i){IMAGE_SECTION_HEADER s{};size_t p=dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader+i*sizeof s;if(!read(p,&s,sizeof s))return b.size();if(rva>=s.VirtualAddress&&uint64_t(rva)-s.VirtualAddress<std::max(s.Misc.VirtualSize,s.SizeOfRawData))return size_t(s.PointerToRawData)+rva-s.VirtualAddress;}return b.size();};
 auto directory=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
 if(!directory.VirtualAddress)return true;size_t cursor=offset(directory.VirtualAddress);
 for(unsigned i=0;i<256;++i){IMAGE_IMPORT_DESCRIPTOR d{};if(!read(cursor+i*sizeof d,&d,sizeof d))return false;if(!d.Name)return true;
  auto p=offset(d.Name);std::string name;while(p<b.size()&&b[p]&&name.size()<260)name+=char(b[p++]);if(p>=b.size()||name.size()==260)return false;imports.push_back(name);}
 return false;
}
inline Preflight Check(const std::wstring&root,unsigned mask){
 Preflight result;result.root=root;std::error_code ec;auto base=std::filesystem::path(root);
 if(root.empty()||!base.is_absolute()||root.rfind(L"\\\\",0)==0||!std::filesystem::is_directory(base/L"iGameAPI",ec)){
  result.detail=L"SDK Missing: choose a local folder containing the licensed iGameAPI SDK.";return result;}
 std::vector<std::wstring> queue{L"iGameEasyCalc.dll",L"iGameSpaceCalc.dll",L"iGameRGBDevice.dll"};
 if(mask&1)queue.push_back(L"iGameGCard.dll");if(mask&2)queue.push_back(L"iGameDRAM.dll");
 std::set<std::wstring> seen;wchar_t system[32768]{};GetSystemDirectoryW(system,32768);
 for(size_t i=0;i<queue.size()&&i<64;++i){auto name=queue[i];for(auto&c:name)c=towlower(c);if(!seen.insert(name).second)continue;
  auto path=base/L"iGameAPI"/queue[i];if(!std::filesystem::is_regular_file(path,ec))path=base/queue[i];
  if(!std::filesystem::is_regular_file(path,ec))path=std::filesystem::path(system)/queue[i];
  FileCheck item;item.path=path.wstring();item.exists=std::filesystem::is_regular_file(path,ec);std::vector<std::string> imports;item.x64=item.exists&&Pe64(path,imports);item.error=item.exists?(item.x64?0:ERROR_BAD_EXE_FORMAT):ERROR_MOD_NOT_FOUND;result.files.push_back(item);
  if(!item.exists||!item.x64){result.status=item.exists?Status::Incompatible:Status::Missing;result.detail=(item.exists?L"SDK Incompatible (x64 PE required): ":L"SDK dependency missing: ")+queue[i];return result;}
  // Windows system imports are resolved by the OS. Recursively inspect only
  // vendor and VC runtime imports; API-set DLLs are virtual contracts.
  for(auto dep:imports){for(auto&c:dep)c=char(tolower(c));if(dep.rfind("igame",0)==0||dep.rfind("msvcp",0)==0||dep.rfind("vcruntime",0)==0)queue.emplace_back(dep.begin(),dep.end());}
 }
 if(queue.size()>=64){result.status=Status::Incompatible;result.detail=L"SDK dependency graph exceeded the inspection bound.";return result;}
 result.status=Status::DependenciesReady;result.detail=L"SDK files and selected dependency architectures are valid; initialization/controller binding remains unverified.";return result;
}
inline std::wstring Discover(const std::wstring&exeDir){
 wchar_t configured[32768]{};DWORD n=GetEnvironmentVariableW(L"HOSHIZORA_VENDOR_ROOT",configured,32768);
 if(n&&n<32768)return configured;
 // The adjacent file is an explicit user configuration, not a compiled host path.
 std::wifstream file(std::filesystem::path(exeDir)/L"vendor-sdk-root.txt");std::wstring path;
 if(file&&std::getline(file,path)&&!path.empty())return path;
 return (std::filesystem::path(exeDir)/L"vendor").wstring();
}
}
