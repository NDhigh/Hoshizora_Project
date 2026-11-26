#pragma once
// Bounded, per-user beta deployment. There are deliberately no SCM, IPC, HID,
// driver, firmware or vendor-SDK calls in this module.
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace hoshizora::setup {
namespace fs=std::filesystem;
constexpr wchar_t ProductName[]=L"HOSHIZORA RGB Control Center (Beta 10)";
constexpr wchar_t Version[]=L"0.2.0-beta.10";
constexpr char MarkerMagic[]="HOSHIZORA_BETA_INSTALL_V1\n";
constexpr wchar_t MarkerName[]=L"installation.manifest";
constexpr wchar_t LogName[]=L"installation.log";
constexpr wchar_t RegistrationKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\HoshizoraBeta10";
constexpr const wchar_t* ManagedNames[]={L"Hoshizora.exe",L"HoshizoraService.exe",L"HoshizoraSession.exe",L"HoshizoraStartup.exe",L"SmbusI801.bin",L"COPYING.LGPL-2.1",L"Uninstall.exe",L"THIRD_PARTY_NOTICES.md",L"DEPLOYMENT.txt"};

struct Payload {std::wstring name;std::vector<unsigned char> bytes;std::string sha256;};
struct Context {
 fs::path root,programs,desktop;
 std::wstring registryKey=RegistrationKey;
 std::wstring desktopLinkName=L"Hoshizora Beta 10.lnk",replacesVersion;
 bool registerWindows=true,desktopShortcut=false;
 // One explicit GUI confirmation; not persisted or exposed as a CLI bypass.
 bool confirmedIdenticalOverwrite=false;
 bool missingRegisteredInstall=false;
 bool unregisteredRemoval=false;
 void* progressUser=nullptr;
 void (*progress)(void*,const wchar_t*,const wchar_t*,unsigned,unsigned)=nullptr;
 int injectCommitFailure=-1; // Set only by the separately compiled offline test harness.
 #ifdef HOSHI_INSTALLER_TESTING
 void (*checkpoint)(const char*)=nullptr;
#endif
 int injectRegistrationFailure=-1; // Offline fault injection; no command-line switch exposes this.
};
struct Result {bool ok=false;std::wstring detail;};
inline void InstallProgress(const Context&c,const wchar_t*phase,const wchar_t*file,unsigned done,unsigned total)noexcept{
 // Observation only: a failing progress observer cannot interrupt a transaction.
 if(c.progress){try{c.progress(c.progressUser,phase,file,done,total);}catch(...){}}
}
inline void Checkpoint(const Context&c,const char*name){
#ifdef HOSHI_INSTALLER_TESTING
 if(c.checkpoint)c.checkpoint(name);
#else
 (void)c;(void)name;
#endif
}

inline std::wstring Error(const wchar_t* context){return std::wstring(context)+L" (Windows error "+std::to_wstring(GetLastError())+L")";}
inline std::string Utf8(const std::wstring&s){if(s.empty())return {};int n=WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);std::string r(n,'\0');WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n,nullptr,nullptr);return r;}
inline fs::path KnownFolder(REFKNOWNFOLDERID id){PWSTR value=nullptr;fs::path result;if(SUCCEEDED(SHGetKnownFolderPath(id,0,nullptr,&value))&&value)result=value;CoTaskMemFree(value);return result;}
inline Context UserContext(){Context c;c.root=KnownFolder(FOLDERID_LocalAppData)/L"Programs"/L"Hoshizora Beta 10"/L"Hoshizora";c.programs=KnownFolder(FOLDERID_Programs)/L"Hoshizora Beta 10";c.desktop=KnownFolder(FOLDERID_Desktop);return c;}
inline bool Managed(const std::wstring&name){for(const auto*n:ManagedNames)if(name==n)return true;return false;}
inline bool SafeExistingPath(const fs::path&p){
 if(p.empty()||!p.is_absolute())return false;
 fs::path current;
 for(const auto&part:p.lexically_normal()){
  current/=part;DWORD attr=GetFileAttributesW(current.c_str());
  if(attr==INVALID_FILE_ATTRIBUTES){DWORD e=GetLastError();if(e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND)continue;return false;}
  if(attr&FILE_ATTRIBUTE_REPARSE_POINT)return false;
 }
 return true;
}
inline bool NormalizeInstallRoot(const std::wstring&input,fs::path&root,std::wstring&why){
 root.clear();std::wstring value=input;std::replace(value.begin(),value.end(),L'/',L'\\');
 if(value.size()<4||value.size()>240||!((value[0]>=L'A'&&value[0]<=L'Z')||(value[0]>=L'a'&&value[0]<=L'z'))||value[1]!=L':'||value[2]!=L'\\'){
  why=L"Choose an absolute folder on a local drive, such as D:\\Apps\\Hoshizora (maximum 240 characters).";return false;}
 while(value.size()>3&&value.back()==L'\\')value.pop_back();
 if(value.size()==3){why=L"Choose a dedicated application folder, not the root of a drive.";return false;}
 size_t start=3;while(start<value.size()){
  size_t end=value.find(L'\\',start);if(end==std::wstring::npos)end=value.size();auto part=value.substr(start,end-start);
  if(part.empty()||part==L"."||part==L".."||part.back()==L'.'||part.back()==L' '){why=L"Folder names cannot be empty, relative, or end in a dot or space.";return false;}
  for(wchar_t ch:part)if(ch<32||wcschr(L"<>:\"|?*",ch)){why=L"The folder contains characters Windows cannot use for installation.";return false;}
  auto stem=part.substr(0,part.find(L'.'));for(auto&ch:stem)ch=static_cast<wchar_t>(towupper(ch));
  if(stem==L"CON"||stem==L"PRN"||stem==L"AUX"||stem==L"NUL"||stem==L"CLOCK$"||
    (stem.size()==4&&(stem.substr(0,3)==L"COM"||stem.substr(0,3)==L"LPT")&&wcschr(L"123456789\u00b9\u00b2\u00b3",stem[3]))){why=L"Choose a folder name that is not a Windows reserved device name.";return false;}
  start=end+1;
 }
 const auto drive=value.substr(0,3);UINT type=GetDriveTypeW(drive.c_str());
 if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE){why=L"Choose an available local drive. Network and device paths are not supported.";return false;}
 root=fs::path(value).lexically_normal();if(!SafeExistingPath(root)){root.clear();why=L"This folder is unavailable or contains a redirected link.";return false;}
 fs::path current;for(const auto&part:root){current/=part;DWORD a=GetFileAttributesW(current.c_str());if(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY)){root.clear();why=L"A file already occupies part of this folder path.";return false;}}
 return true;
}
inline bool SamePath(const fs::path&a,const fs::path&b){return _wcsicmp(a.c_str(),b.c_str())==0;}
inline bool MakeDirectory(const fs::path&p){if(!SafeExistingPath(p))return false;std::error_code e;fs::create_directories(p,e);return !e&&SafeExistingPath(p);}
inline bool PrivateFileHandle(HANDLE h){BY_HANDLE_FILE_INFORMATION info{};return GetFileInformationByHandle(h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&info.nNumberOfLinks==1;}
inline bool Read(const fs::path&p,std::vector<unsigned char>&bytes){
 if(!SafeExistingPath(p))return false;HANDLE h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(h==INVALID_HANDLE_VALUE)return false;LARGE_INTEGER size{};bool ok=PrivateFileHandle(h)&&GetFileSizeEx(h,&size)&&size.QuadPart>=0&&size.QuadPart<=64*1024*1024;
 if(ok){bytes.resize((size_t)size.QuadPart);DWORD got=0;ok=ReadFile(h,bytes.data(),(DWORD)bytes.size(),&got,nullptr)&&got==bytes.size();}CloseHandle(h);return ok;
}
inline bool Write(const fs::path&p,const std::vector<unsigned char>&bytes){
 if(!SafeExistingPath(p))return false;HANDLE h=CreateFileW(p.c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,0,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(h==INVALID_HANDLE_VALUE)return false;DWORD wrote=0;bool ok=PrivateFileHandle(h)&&SetEndOfFile(h)&&WriteFile(h,bytes.data(),(DWORD)bytes.size(),&wrote,nullptr)&&wrote==bytes.size()&&FlushFileBuffers(h);CloseHandle(h);return ok;
}
inline bool WriteText(const fs::path&p,const std::string&s){return Write(p,std::vector<unsigned char>(s.begin(),s.end()));}
inline std::string Hash(const std::vector<unsigned char>&bytes){
 BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;DWORD objectSize=0,got=0;unsigned char result[32]{};std::string out;
 if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
 if(BCryptGetProperty(algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectSize),sizeof(objectSize),&got,0)>=0){std::vector<unsigned char> object(objectSize);
  if(BCryptCreateHash(algorithm,&hash,object.data(),objectSize,nullptr,0,0)>=0){if(BCryptHashData(hash,const_cast<PUCHAR>(bytes.data()),(ULONG)bytes.size(),0)>=0&&BCryptFinishHash(hash,result,sizeof result,0)>=0){const char*hex="0123456789abcdef";for(unsigned char b:result){out+=hex[b>>4];out+=hex[b&15];}}BCryptDestroyHash(hash);}}
 BCryptCloseAlgorithmProvider(algorithm,0);return out;
}
inline std::string FileHash(const fs::path&p){std::vector<unsigned char> bytes;return Read(p,bytes)?Hash(bytes):std::string{};}
inline bool Exists(const fs::path&p){return GetFileAttributesW(p.c_str())!=INVALID_FILE_ATTRIBUTES;}
inline bool Regular(const fs::path&p){DWORD a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&!(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));}
inline bool RemoveOwnedFile(const fs::path&p){return SafeExistingPath(p)&&(!Exists(p)||(Regular(p)&&DeleteFileW(p.c_str())));}
inline std::string Manifest(const std::vector<Payload>&payload){std::string m=MarkerMagic;m+="version="+Utf8(Version)+"\n";for(const auto&p:payload)m+=Utf8(p.name)+"="+p.sha256+"\n";return m;}
inline bool ManifestVersion(const fs::path&root,std::wstring&version){
 std::vector<unsigned char>bytes;if(!Read(root/MarkerName,bytes)||bytes.size()>8192)return false;std::istringstream lines(std::string(bytes.begin(),bytes.end()));std::string line;
 if(!std::getline(lines,line)||line+"\n"!=MarkerMagic||!std::getline(lines,line)||line.rfind("version=",0)!=0)return false;
 auto value=line.substr(8);if(value.empty()||value.size()>63)return false;for(char c:value)if(!((c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='.'||c=='-'))return false;version.assign(value.begin(),value.end());return true;
}
inline bool ParseManifest(const fs::path&root,std::vector<Payload>&payload){
 std::vector<unsigned char>bytes;if(!Read(root/MarkerName,bytes)||bytes.size()>8192)return false;std::string text(bytes.begin(),bytes.end());if(text.rfind(MarkerMagic,0)!=0)return false;
 std::istringstream lines(text);std::string line;std::getline(lines,line);if(!std::getline(lines,line)||line.rfind("version=",0)!=0)return false;
 while(std::getline(lines,line)){if(line.empty())continue;auto equal=line.find('=');if(equal==std::string::npos)return false;std::string n=line.substr(0,equal),sha=line.substr(equal+1);std::wstring name(n.begin(),n.end());if(!Managed(name)||sha.size()!=64)return false;for(char c:sha)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;for(auto&p:payload)if(p.name==name)return false;payload.push_back({name,{},sha});}
 return !payload.empty();
}
inline void Log(const Context&c,const std::string&line){
 if(!SafeExistingPath(c.root/LogName))return;std::vector<unsigned char>old;Read(c.root/LogName,old);if(old.size()>1024*1024)old.clear();SYSTEMTIME t{};GetSystemTime(&t);char stamp[64]{};std::snprintf(stamp,sizeof stamp,"%04u-%02u-%02uT%02u:%02u:%02uZ ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);std::string msg=stamp+line+"\r\n";old.insert(old.end(),msg.begin(),msg.end());Write(c.root/LogName,old);
}
inline bool LinkTarget(const fs::path&link,fs::path&target){
 IShellLinkW*s=nullptr;IPersistFile*p=nullptr;bool ok=false;
 if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,(void**)&s))){if(SUCCEEDED(s->QueryInterface(IID_IPersistFile,(void**)&p))){if(SUCCEEDED(p->Load(link.c_str(),STGM_READ))){wchar_t path[32768]{};if(SUCCEEDED(s->GetPath(path,32768,nullptr,SLGP_RAWPATH))){target=path;ok=true;}}p->Release();}s->Release();}return ok;
}
inline bool LinkOwned(const fs::path&link,const fs::path&target){if(!Exists(link))return true;fs::path actual;std::vector<unsigned char> bytes;return Read(link,bytes)&&LinkTarget(link,actual)&&_wcsicmp(actual.c_str(),target.c_str())==0;}
inline bool Shortcut(const fs::path&link,const fs::path&target){
 if(!MakeDirectory(link.parent_path())||!LinkOwned(link,target))return false;IShellLinkW*s=nullptr;IPersistFile*p=nullptr;bool ok=false;
 if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,(void**)&s))){s->SetPath(target.c_str());s->SetWorkingDirectory(target.parent_path().c_str());s->SetDescription(ProductName);s->SetIconLocation((target.parent_path()/L"Hoshizora.exe").c_str(),0);if(SUCCEEDED(s->QueryInterface(IID_IPersistFile,(void**)&p))){ok=SUCCEEDED(p->Save(link.c_str(),TRUE));p->Release();}s->Release();}return ok;
}
inline bool RegistryString(HKEY key,const wchar_t*name,const std::wstring&value){return RegSetValueExW(key,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),(DWORD)((value.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;}
inline bool RegisteredRoot(const Context&c,fs::path&root,bool&present,std::wstring&why){
 present=false;root.clear();HKEY key{};LONG rc=RegOpenKeyExW(HKEY_CURRENT_USER,c.registryKey.c_str(),0,KEY_QUERY_VALUE,&key);if(rc==ERROR_FILE_NOT_FOUND)return true;
 if(rc!=ERROR_SUCCESS){why=L"Cannot read the existing application registration.";return false;}present=true;
 wchar_t data[32768]{};DWORD size=sizeof(data),type=0;rc=RegQueryValueExW(key,L"InstallLocation",nullptr,&type,reinterpret_cast<BYTE*>(data),&size);RegCloseKey(key);
 if(rc!=ERROR_SUCCESS||type!=REG_SZ||size<sizeof(wchar_t)||size>sizeof(data)||size%sizeof(wchar_t)||data[size/sizeof(wchar_t)-1]!=0||wcslen(data)!=size/sizeof(wchar_t)-1){why=L"The installation registration is invalid. No files were changed.";return false;}
 return NormalizeInstallRoot(data,root,why);
}
inline bool ResolveSetupLocation(Context&c,bool&existing,std::wstring&why){
 fs::path root;existing=false;c.missingRegisteredInstall=false;if(!RegisteredRoot(c,root,existing,why))return false;
 if(existing){
  // Show the registered path even if its files cannot be validated. Never
  // substitute the default C: destination for a registered custom location.
  c.root=root;
  // An interrupted transaction may have removed the active manifest. Keep the
  // registered path accessible; only the explicit recovery action may mutate it.
  if(Exists(root/L".recovery")){why=L"An interrupted installation is recorded here. Recover installation validates the saved transaction before restoring it.";return true;}
  std::vector<Payload>items;if(ParseManifest(root,items))return true;
  DWORD attrs=GetFileAttributesW(root.c_str());DWORD error=GetLastError();
  bool absent=attrs==INVALID_FILE_ATTRIBUTES&&(error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND);
  bool empty=false;if(attrs!=INVALID_FILE_ATTRIBUTES&&(attrs&FILE_ATTRIBUTE_DIRECTORY)){std::error_code e;empty=fs::is_empty(root,e)&&!e;}
  if(absent||empty){c.missingRegisteredInstall=true;why=L"The registered application folder is missing or empty. Repair installation restores the app at this registered path. No files or registration have been changed yet.";return true;}
  why=L"The registered folder exists, but its installation manifest is missing or invalid. Existing files were kept. Restore the manifest or inspect the folder before repairing.";return false;
 }
 return NormalizeInstallRoot(c.root.wstring(),c.root,why);
}
enum class DestinationChoice { Ready,Blocked };
// Input is always a parent folder. This read-only preview never creates it.
// The GUI keeps the parent text unchanged so repeated clicks cannot nest it.
inline DestinationChoice SelectInstallDestination(const std::wstring&parent,fs::path&chosen,std::wstring&why){
 if(parent.empty()||!NormalizeInstallRoot((fs::path(parent)/L"Hoshizora").wstring(),chosen,why))return DestinationChoice::Blocked;
 if(Exists(chosen)){
  std::error_code e;bool empty=fs::is_empty(chosen,e);
  if(e){why=L"Cannot inspect the Hoshizora subfolder. Choose another parent folder.";return DestinationChoice::Blocked;}
  if(!empty){why=L"Destination: "+chosen.wstring()+L"\r\n\r\nThis Hoshizora folder contains files. Install / Upgrade will validate the app files and ask before overwriting a matching copy. Other files are kept.";return DestinationChoice::Ready;}
 }
 why=L"Files will be installed in:\r\n"+chosen.wstring()+L"\r\n\r\nSetup creates this subfolder on Install; other files are kept.\r\nLighting service setup is not included in this beta.";
 return DestinationChoice::Ready;
}
enum class SeparateChoice { NotNeeded, Offer, Blocked };
struct SeparateDestination {fs::path occupied,proposed;std::wstring version;};
// Read-only proposal. Never adopt another beta's files/registration or create
// directories during path editing. Actual installation revalidates Preflight.
inline SeparateChoice ProposeSeparateInstallation(const Context&c,SeparateDestination&out,std::wstring&why){
 out={};if(!c.registerWindows||!Exists(c.root/MarkerName))return SeparateChoice::NotNeeded;
 fs::path registered;bool present=false;if(!RegisteredRoot(c,registered,present,why))return SeparateChoice::Blocked;
 if(present)return SeparateChoice::NotNeeded;
 std::vector<Payload> old;if(!ParseManifest(c.root,old)||!ManifestVersion(c.root,out.version)){why=L"The existing installation manifest is invalid. Choose another parent folder; its files were kept.";return SeparateChoice::Blocked;}
 out.occupied=c.root;
 for(unsigned n=1;n<=100;++n){
  std::wstring name=L"Hoshizora Beta 10";if(n>1)name+=L" ("+std::to_wstring(n)+L")";
  fs::path candidate;std::wstring validation;
  if(!NormalizeInstallRoot((c.root.parent_path()/name/L"Hoshizora").wstring(),candidate,validation))continue;
  if(Exists(candidate)){std::error_code ec;if(!fs::is_empty(candidate,ec)||ec)continue;}
  out.proposed=candidate;why=L"Existing installation "+out.version+L":\r\n"+out.occupied.wstring()+L"\r\n\r\nInstall will offer a separate Beta 10 folder:\r\n"+out.proposed.wstring();return SeparateChoice::Offer;
 }
 why=L"Cannot find an available separate Beta 10 folder here. Choose another parent folder; existing files were kept.";return SeparateChoice::Blocked;
}
inline unsigned BetaNumber(const std::wstring&version){
 const std::wstring prefix=L"0.2.0-beta.";
 if(version.rfind(prefix,0)!=0||version.size()<=prefix.size()||version.size()>prefix.size()+3||version[prefix.size()]==L'0')return 0;
 unsigned number=0;for(size_t i=prefix.size();i<version.size();++i){if(version[i]<L'0'||version[i]>L'9')return 0;number=number*10+unsigned(version[i]-L'0');}return number;
}
inline bool PreviousContext(const Context&c,const std::wstring&version,Context&previous){
 const unsigned beta=BetaNumber(version);const std::wstring suffix=L"HoshizoraBeta10";
 if(!beta||beta>=BetaNumber(Version)||c.registryKey.size()<suffix.size()||c.registryKey.compare(c.registryKey.size()-suffix.size(),suffix.size(),suffix))return false;
 previous=c;previous.registryKey=c.registryKey.substr(0,c.registryKey.size()-suffix.size())+L"HoshizoraBeta"+std::to_wstring(beta);
 previous.programs=c.programs.parent_path()/(L"Hoshizora Beta "+std::to_wstring(beta));previous.desktopLinkName=L"Hoshizora Beta "+std::to_wstring(beta)+L".lnk";previous.replacesVersion.clear();return true;
}
inline bool ValidateInstalledFiles(const fs::path&root,const std::wstring&version,std::wstring&why){
 std::wstring actual;std::vector<Payload>items;bool main=false,remove=false;
 if(!ManifestVersion(root,actual)||actual!=version||!ParseManifest(root,items)){why=L"The installation manifest is unavailable or belongs to another version.";return false;}
 for(const auto&p:items){if(FileHash(root/p.name)!=p.sha256){why=L"An application file was changed or is unavailable. No files were removed.";return false;}main|=p.name==L"Hoshizora.exe";remove|=p.name==L"Uninstall.exe";}
 if(!main||!remove){why=L"The installation manifest is incomplete.";return false;}return true;
}
inline bool ValidateRemovalTarget(Context&c,const fs::path&module,bool temporary,std::wstring&why,const fs::path&expectedRoot={}){
 c.unregisteredRemoval=false;
 fs::path root;bool present=false;if(!RegisteredRoot(c,root,present,why))return false;
 if(!present){
  // An installed copy can outlive its Windows registration. Bind recovery to
  // the running installed EXE (or the helper's verified parent), never a picker.
  if(temporary&&expectedRoot.empty()){why=L"The temporary uninstaller has no verified installation folder.";return false;}
  const auto candidate=temporary?expectedRoot:module.parent_path();
  if(!NormalizeInstallRoot(candidate.wstring(),root,why)||(!temporary&&_wcsicmp(module.filename().c_str(),L"Uninstall.exe"))||!ValidateInstalledFiles(root,Version,why))return false;
  c.unregisteredRemoval=true;
 }
 if(!expectedRoot.empty()&&!SamePath(expectedRoot,root)){why=L"The registered folder no longer matches the verified uninstall parent.";return false;}
 if(!temporary&&!SamePath(module.parent_path(),root)){why=L"Run Uninstall from the installed application folder or Windows Installed Apps.";return false;}
 std::vector<Payload>items;if(!ParseManifest(root,items)){why=L"The installation manifest is unavailable.";return false;}
 auto uninstaller=std::find_if(items.begin(),items.end(),[](const Payload&p){return p.name==L"Uninstall.exe";});
 if(uninstaller==items.end()||FileHash(root/L"Uninstall.exe")!=uninstaller->sha256||FileHash(module)!=uninstaller->sha256){why=L"The uninstaller does not match this installation. No files were removed.";return false;}
 c.root=root;return true;
}
inline bool RegisteredOwner(const Context&c,bool&exists){
 fs::path root;std::wstring why;return RegisteredRoot(c,root,exists,why)&&(!exists||SamePath(root,c.root));
}
struct WindowsSnapshot {
 struct RegistryValue {std::wstring name;DWORD type=0;std::vector<BYTE> bytes;};
 struct Link {fs::path path;bool existed=false;std::vector<unsigned char> bytes;};
 bool keyExisted=false;
 std::vector<RegistryValue> values;std::vector<Link> links;
};
inline bool CaptureWindows(const Context&c,WindowsSnapshot&s){
 if(!c.registerWindows)return true;if(!RegisteredOwner(c,s.keyExisted))return false;
 if(s.keyExisted){HKEY key{};if(RegOpenKeyExW(HKEY_CURRENT_USER,c.registryKey.c_str(),0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
  for(DWORD i=0;;++i){wchar_t name[16384]{};DWORD count=16384,type=0,size=0;LONG rc=RegEnumValueW(key,i,name,&count,nullptr,&type,nullptr,&size);if(rc==ERROR_NO_MORE_ITEMS)break;if(rc!=ERROR_SUCCESS||size>65536){RegCloseKey(key);return false;}WindowsSnapshot::RegistryValue v;v.name.assign(name,count);v.type=type;v.bytes.resize(size);if(RegQueryValueExW(key,v.name.c_str(),nullptr,&v.type,v.bytes.data(),&size)!=ERROR_SUCCESS){RegCloseKey(key);return false;}s.values.push_back(std::move(v));}RegCloseKey(key);}
 std::vector<fs::path>paths{c.programs/L"Hoshizora.lnk",c.programs/L"Uninstall Hoshizora.lnk"};if(c.desktopShortcut||LinkOwned(c.desktop/c.desktopLinkName,c.root/L"Hoshizora.exe"))paths.push_back(c.desktop/c.desktopLinkName);
 for(const auto&p:paths){WindowsSnapshot::Link link;link.path=p;link.existed=Exists(p);if(link.existed&&!Read(p,link.bytes))return false;s.links.push_back(std::move(link));}return true;
}
inline bool RestoreWindows(const Context&c,const WindowsSnapshot&s){
 if(!c.registerWindows)return true;bool ok=true;HKEY key{};
 if(!s.keyExisted){LONG rc=RegDeleteKeyW(HKEY_CURRENT_USER,c.registryKey.c_str());ok=rc==ERROR_SUCCESS||rc==ERROR_FILE_NOT_FOUND;}
 else if(RegCreateKeyExW(HKEY_CURRENT_USER,c.registryKey.c_str(),0,nullptr,0,KEY_QUERY_VALUE|KEY_SET_VALUE,nullptr,&key,nullptr)==ERROR_SUCCESS){
  // Restore captured values even when interrupted uninstall deleted the key.
  // Remove only newly introduced installer fields; other current values remain.
  for(const auto*name:{L"DisplayName",L"DisplayVersion",L"Publisher",L"InstallLocation",L"DisplayIcon",L"UninstallString",L"NoModify",L"NoRepair"}){auto old=std::find_if(s.values.begin(),s.values.end(),[&](const WindowsSnapshot::RegistryValue&v){return v.name==name;});if(old==s.values.end()){LONG rc=RegDeleteValueW(key,name);ok=(rc==ERROR_SUCCESS||rc==ERROR_FILE_NOT_FOUND)&&ok;}}
  for(const auto&old:s.values)ok=RegSetValueExW(key,old.name.c_str(),0,old.type,old.bytes.data(),(DWORD)old.bytes.size())==ERROR_SUCCESS&&ok;RegCloseKey(key);
 }else ok=false;
 for(const auto&link:s.links){if(link.existed)ok=MakeDirectory(link.path.parent_path())&&Write(link.path,link.bytes)&&ok;else ok=RemoveOwnedFile(link.path)&&ok;}return ok;
}
inline bool Register(const Context&c,bool*rollbackOk=nullptr,const std::wstring&displayVersion=Version){
 if(!c.registerWindows)return true;bool present=false;if(!RegisteredOwner(c,present))return false;
 WindowsSnapshot before;if(!CaptureWindows(c,before))return false;auto failed=[&](){bool restored=RestoreWindows(c,before);if(rollbackOk)*rollbackOk=restored;Log(c,restored?"FAIL registration; Windows state rollback PASS":"FAIL registration; Windows state rollback FAIL");return false;};
 if(!Shortcut(c.programs/L"Hoshizora.lnk",c.root/L"Hoshizora.exe")||c.injectRegistrationFailure==0||!Shortcut(c.programs/L"Uninstall Hoshizora.lnk",c.root/L"Uninstall.exe")||(c.desktopShortcut&&!Shortcut(c.desktop/c.desktopLinkName,c.root/L"Hoshizora.exe")))return failed();
 HKEY key{};if(RegCreateKeyExW(HKEY_CURRENT_USER,c.registryKey.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return failed();
 bool ok=RegistryString(key,L"DisplayName",ProductName)&&c.injectRegistrationFailure!=1&&RegistryString(key,L"DisplayVersion",displayVersion)&&RegistryString(key,L"Publisher",L"HOSHIZORA personal project")&&RegistryString(key,L"InstallLocation",c.root.wstring())&&RegistryString(key,L"DisplayIcon",(c.root/L"Hoshizora.exe").wstring())&&RegistryString(key,L"UninstallString",L"\""+(c.root/L"Uninstall.exe").wstring()+L"\"");
 DWORD one=1;ok=RegSetValueExW(key,L"NoModify",0,REG_DWORD,reinterpret_cast<const BYTE*>(&one),sizeof one)==ERROR_SUCCESS&&ok;ok=RegSetValueExW(key,L"NoRepair",0,REG_DWORD,reinterpret_cast<const BYTE*>(&one),sizeof one)==ERROR_SUCCESS&&ok;RegCloseKey(key);return ok?true:failed();
}
inline bool Unregister(const Context&c){
 if(!c.registerWindows)return true;bool present=false;if(!RegisteredOwner(c,present))return false;
 bool ok=true;for(const auto&entry:std::vector<std::pair<fs::path,fs::path>>{{c.programs/L"Hoshizora.lnk",c.root/L"Hoshizora.exe"},{c.programs/L"Uninstall Hoshizora.lnk",c.root/L"Uninstall.exe"},{c.desktop/c.desktopLinkName,c.root/L"Hoshizora.exe"}}){if(LinkOwned(entry.first,entry.second))ok=RemoveOwnedFile(entry.first)&&ok;}
 if(SafeExistingPath(c.programs))RemoveDirectoryW(c.programs.c_str());if(present)ok=RegDeleteTreeW(HKEY_CURRENT_USER,c.registryKey.c_str())==ERROR_SUCCESS&&ok;return ok;
}
inline bool IdenticalUnregisteredCopy(const fs::path&root,const std::vector<Payload>&payload){
 if(payload.empty()||!SafeExistingPath(root)||!Exists(root)||Exists(root/MarkerName)||Exists(root/LogName)||Exists(root/L".recovery")||Exists(root/L".staging")||Exists(root/L".rollback"))return false;
 bool main=false,uninstaller=false;std::vector<std::wstring> names;
 for(const auto&p:payload){if(!Managed(p.name)||p.bytes.empty()||Hash(p.bytes)!=p.sha256||FileHash(root/p.name)!=p.sha256||std::find(names.begin(),names.end(),p.name)!=names.end())return false;names.push_back(p.name);main|=p.name==L"Hoshizora.exe";uninstaller|=p.name==L"Uninstall.exe";}
 return main&&uninstaller;
}
inline bool Preflight(const Context&c,const std::vector<Payload>&payload,std::wstring&why){
 if(!c.replacesVersion.empty()){
  if(!BetaNumber(c.replacesVersion)||!ValidateInstalledFiles(c.root,c.replacesVersion,why))return false;
  if(c.replacesVersion!=Version){Context previous;bool present=false;if(!PreviousContext(c,c.replacesVersion,previous)||!RegisteredOwner(previous,present)){why=L"The previous beta registration belongs to another location. Existing files were kept.";return false;}}
  if(Exists(c.root/L".rollback")){std::wstring version;if(!ManifestVersion(c.root/L".rollback",version)||!BetaNumber(version)||!ValidateInstalledFiles(c.root/L".rollback",version,why))return false;}
 }

 fs::path normalized;if(!NormalizeInstallRoot(c.root.wstring(),normalized,why)||!SamePath(normalized,c.root)){why=L"Choose a valid normalized application folder on a local drive.";return false;}
 if(payload.empty()){why=L"No runtime payload.";return false;}bool main=false,uninstaller=false;std::vector<std::wstring>names;
 for(const auto&p:payload){if(!Managed(p.name)||std::find(names.begin(),names.end(),p.name)!=names.end()||p.bytes.empty()||Hash(p.bytes)!=p.sha256){why=L"Payload name, bytes or SHA-256 validation failed.";return false;}names.push_back(p.name);main|=p.name==L"Hoshizora.exe";uninstaller|=p.name==L"Uninstall.exe";}
 if(!main||!uninstaller){why=L"GUI or uninstaller payload is missing.";return false;}
 std::vector<Payload>old;bool existing=Exists(c.root/MarkerName);if(existing&&!ParseManifest(c.root,old)){why=L"Installation manifest is not recognized; no files were changed.";return false;}
 const bool identicalCopy=!existing&&c.confirmedIdenticalOverwrite&&IdenticalUnregisteredCopy(c.root,payload);
 if(!existing&&Exists(c.root)){std::error_code e;bool empty=fs::is_empty(c.root,e);if(e||(!empty&&!identicalCopy)){why=L"This Hoshizora folder is not a registered installation and its files do not match a confirmed copy of this package. Choose another parent folder; no existing files were overwritten.";return false;}}
 for(auto&p:payload)if(Exists(c.root/p.name)){bool owned=identicalCopy;for(auto&o:old)if(o.name==p.name){owned=FileHash(c.root/p.name)==o.sha256;break;}if(!owned){why=L"An installed runtime file was modified or is unowned; preserve it before upgrading.";return false;}}
 for(auto&o:old)if(std::find(names.begin(),names.end(),o.name)==names.end()){why=L"This upgrade would omit an existing managed file; automatic removal is blocked.";return false;}
 if(c.registerWindows){bool present=false;if(!RegisteredOwner(c,present)||!SafeExistingPath(c.programs)||!SafeExistingPath(c.desktop)||!LinkOwned(c.programs/L"Hoshizora.lnk",c.root/L"Hoshizora.exe")||!LinkOwned(c.programs/L"Uninstall Hoshizora.lnk",c.root/L"Uninstall.exe")||(c.desktopShortcut&&!LinkOwned(c.desktop/c.desktopLinkName,c.root/L"Hoshizora.exe"))){why=L"A Windows app registration or shortcut belongs to another location.";return false;}
  // A compatible manifest alone does not prove this beta owns that folder.
  // In particular, choosing a previous beta's custom folder must not adopt it.
  if(existing&&!present&&c.replacesVersion.empty()){why=L"This folder contains an installation that is not registered to HOSHIZORA Beta 10. Choose a separate empty folder.";return false;}}
 return true;
}
inline bool ClearWork(const fs::path&dir){
 if(!Exists(dir))return true;if(!SafeExistingPath(dir))return false;
 for(const auto*n:ManagedNames)if(!RemoveOwnedFile(dir/n))return false;
 if(!RemoveOwnedFile(dir/MarkerName))return false;return RemoveDirectoryW(dir.c_str())!=FALSE;
}
inline Result InstallBody(const Context&c,const std::vector<Payload>&payload){
 if(!MakeDirectory(c.root))return {false,Error(L"Cannot create installation directory")};
 fs::path stage=c.root/L".staging",backup=c.root/L".rollback";
 if(!c.replacesVersion.empty()&&Exists(backup)&&!ClearWork(backup))return {false,L"Cannot replace the previous backup. Existing installation will be recovered."};
 if(Exists(stage)||Exists(backup))return {false,L"A previous transaction or rollback exists. Use Roll back or clear it through the installer before upgrading."};
 if(!MakeDirectory(stage)||!MakeDirectory(backup))return {false,L"Cannot create transaction directories."};
 std::vector<Payload>previous;bool wasInstalled=ParseManifest(c.root,previous);std::vector<std::wstring>committed;
 auto restoreFile=[&](const fs::path&from,const fs::path&to){std::vector<unsigned char>bytes;return Read(from,bytes)&&Write(to,bytes);};
 auto rollback=[&](){bool ok=true;for(const auto&name:committed){auto old=std::find_if(previous.begin(),previous.end(),[&](const Payload&p){return p.name==name;});if(old!=previous.end())ok=restoreFile(backup/name,c.root/name)&&ok;else ok=RemoveOwnedFile(c.root/name)&&ok;}if(wasInstalled)ok=restoreFile(backup/MarkerName,c.root/MarkerName)&&ok;else ok=RemoveOwnedFile(c.root/MarkerName)&&ok;return ok;};
 const unsigned total=static_cast<unsigned>(payload.size()*2+2);unsigned stagedCount=0;
 bool staged=true;for(const auto&p:payload){InstallProgress(c,L"Preparing",p.name.c_str(),stagedCount,total);if(!Write(stage/p.name,p.bytes)||FileHash(stage/p.name)!=p.sha256){staged=false;break;}InstallProgress(c,L"Verified",p.name.c_str(),++stagedCount,total);}
 if(staged)staged=WriteText(stage/MarkerName,Manifest(payload));
 if(staged&&wasInstalled){for(const auto&p:previous)if(!CopyFileW((c.root/p.name).c_str(),(backup/p.name).c_str(),TRUE)){staged=false;break;}if(staged)staged=CopyFileW((c.root/MarkerName).c_str(),(backup/MarkerName).c_str(),TRUE)!=FALSE;}
 if(!staged){ClearWork(stage);ClearWork(backup);Log(c,"FAIL staging; installed files unchanged");return {false,L"Cannot stage or back up runtime. Installed files were not replaced."};}
 bool ok=true;int step=0;for(const auto&p:payload){InstallProgress(c,L"Installing",p.name.c_str(),stagedCount+step,total);if(step++==c.injectCommitFailure||!MoveFileExW((stage/p.name).c_str(),(c.root/p.name).c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){ok=false;break;}committed.push_back(p.name);Checkpoint(c,"install-file");InstallProgress(c,L"Installed",p.name.c_str(),stagedCount+step,total);}
 if(ok)ok=MoveFileExW((stage/MarkerName).c_str(),(c.root/MarkerName).c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
 Checkpoint(c,"install-manifest");bool windowsRestored=true;if(ok){InstallProgress(c,L"Registering app and shortcuts",L"",total-1,total);ok=Register(c,&windowsRestored);}Checkpoint(c,"install-registration");
 if(ok&&!c.replacesVersion.empty()&&c.replacesVersion!=Version){Context previous;ok=PreviousContext(c,c.replacesVersion,previous)&&Unregister(previous);Checkpoint(c,"install-legacy-registration");}
 if(ok&&!c.replacesVersion.empty()){ok=ClearWork(backup);Checkpoint(c,"install-replacement-cleanup");}
 if(!ok){bool restored=rollback()&&windowsRestored;ClearWork(stage);if(restored)ClearWork(backup);Log(c,restored?"FAIL install; rollback PASS":"FAIL install; rollback FAIL - preserve .rollback");return {false,restored?L"Installation failed. Previous runtime restored; profiles were not touched.":L"Installation and rollback failed. Keep .rollback and inspect installation.log."};}
 ClearWork(stage);if(!wasInstalled)ClearWork(backup);Log(c,"PASS GUI install. Service setup BLOCKED. No hardware or profile writes.");return {true,L"HOSHIZORA installed for this Windows user. Service and hardware profiles were not changed."};
}
inline Result RollbackBody(const Context&c){
 fs::path backup=c.root/L".rollback";std::vector<Payload>old,current;if(!SafeExistingPath(c.root)||!ParseManifest(backup,old)||!ParseManifest(c.root,current))return {false,L"No valid previous installation backup."};
 std::wstring oldVersion;if(!ManifestVersion(backup,oldVersion))return {false,L"Previous version metadata is invalid."};
 for(const auto&p:old)if(FileHash(backup/p.name)!=p.sha256)return {false,L"Previous installation backup has been modified."};
 for(const auto&p:current)if(FileHash(c.root/p.name)!=p.sha256)return {false,L"Current installation has been modified. Automatic rollback is blocked."};
 // Rollback only restores the same fixed payload set. It never deletes unknown files.
 if(old.size()!=current.size())return {false,L"Rollback file set differs; manual recovery required."};for(const auto&p:old)if(std::none_of(current.begin(),current.end(),[&](const Payload&n){return n.name==p.name;}))return {false,L"Rollback file set differs."};
 std::vector<std::pair<fs::path,std::vector<unsigned char>>>restore;for(const auto&p:current){std::vector<unsigned char>b;if(!Read(c.root/p.name,b))return {false,L"Cannot preserve current runtime for rollback."};restore.push_back({c.root/p.name,std::move(b)});}
 std::vector<unsigned char>manifest;if(!Read(c.root/MarkerName,manifest))return {false,L"Cannot preserve current manifest."};restore.push_back({c.root/MarkerName,std::move(manifest)});
 WindowsSnapshot before;if(!CaptureWindows(c,before))return {false,L"Cannot preserve application registration for rollback."};
 auto failed=[&](){bool recovered=true;for(auto&b:restore)recovered=Write(b.first,b.second)&&recovered;recovered=RestoreWindows(c,before)&&recovered;Log(c,recovered?"FAIL rollback; current runtime and registration restored":"FAIL rollback recovery; preserve .rollback");return Result{false,recovered?L"Could not roll back. Current files and registration were restored. Close HOSHIZORA and retry.":L"Rollback recovery failed. Preserve this folder and inspect installation.log."};};
 for(const auto&p:old){if(!CopyFileW((backup/p.name).c_str(),(c.root/p.name).c_str(),FALSE))return failed();Checkpoint(c,"rollback-file");}
 if(!CopyFileW((backup/MarkerName).c_str(),(c.root/MarkerName).c_str(),FALSE))return failed();Checkpoint(c,"rollback-manifest");
 if(!Register(c,nullptr,oldVersion))return failed();Checkpoint(c,"rollback-registration");
 if(!ClearWork(backup))return {false,L"Previous version was restored, but backup cleanup failed. Recovery will restore the prior transaction state."};Checkpoint(c,"rollback-backup-removed");Log(c,"PASS rollback; files and version registration restored; profiles unchanged");return {true,L"Previous beta runtime restored. Profiles and service unchanged."};
}
inline Result AcceptUpgradeBody(const Context&c){std::vector<Payload>old;if(!ParseManifest(c.root/L".rollback",old))return {false,L"No valid rollback backup."};for(auto&p:old)if(FileHash(c.root/L".rollback"/p.name)!=p.sha256)return {false,L"Backup was modified; automatic removal blocked."};if(!ClearWork(c.root/L".rollback"))return {false,L"Cannot clear previous runtime backup."};Checkpoint(c,"accept-backup-removed");Log(c,"PASS previous runtime backup cleared by explicit request");return {true,L"Previous runtime backup removed. Current installation unchanged."};}
inline Result UninstallBody(const Context&c){
 if(!SafeExistingPath(c.root))return {false,L"Unsafe installation path."};std::vector<Payload>payload;if(!ParseManifest(c.root,payload))return {false,L"No recognized HOSHIZORA installation manifest."};
 std::vector<std::pair<fs::path,std::vector<unsigned char>>>saved;
 auto collect=[&](const fs::path&base,const std::vector<Payload>&items){for(const auto&p:items){std::vector<unsigned char>b;if(!Read(base/p.name,b)||Hash(b)!=p.sha256)return false;saved.push_back({base/p.name,std::move(b)});}std::vector<unsigned char>manifest;if(!Read(base/MarkerName,manifest))return false;saved.push_back({base/MarkerName,std::move(manifest)});return true;};
 if(!collect(c.root,payload))return {false,L"A runtime file was modified or is inaccessible. Automatic uninstall is blocked."};
 if(Exists(c.root/L".rollback")){std::vector<Payload>old;if(!ParseManifest(c.root/L".rollback",old)||!collect(c.root/L".rollback",old))return {false,L"The previous runtime backup was modified. No files were removed."};}
 WindowsSnapshot windowsBefore;if(!CaptureWindows(c,windowsBefore))return {false,L"Cannot preserve Windows registration before uninstall."};
 // Acquire DELETE access for every file before registration or files change.
 // A running/locked image therefore leaves the installation intact.
 struct DeleteLocks { std::vector<HANDLE> handles; ~DeleteLocks(){for(auto h:handles)if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);} } locks;
 for(const auto&p:saved){HANDLE h=CreateFileW(p.first.c_str(),DELETE|GENERIC_READ|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(h==INVALID_HANDLE_VALUE)return {false,L"Close HOSHIZORA before uninstalling. No runtime or registration was removed."};if(!PrivateFileHandle(h)){CloseHandle(h);return {false,L"Unexpected file links found; uninstall blocked."};}
  LARGE_INTEGER length{};DWORD got=0;std::vector<unsigned char> current(p.second.size());bool same=GetFileSizeEx(h,&length)&&length.QuadPart==static_cast<LONGLONG>(current.size())&&ReadFile(h,current.data(),static_cast<DWORD>(current.size()),&got,nullptr)&&got==current.size()&&current==p.second;
  if(!same){CloseHandle(h);return {false,L"A file changed during uninstall validation; nothing was removed."};}locks.handles.push_back(h);}
 if(!Unregister(c)){bool restored=RestoreWindows(c,windowsBefore);return {false,restored?L"Cannot remove Windows registration. Previous registration restored; runtime preserved.":L"Cannot remove or restore Windows registration. Runtime preserved; inspect registration before retrying."};}
 Checkpoint(c,"uninstall-registration");bool ok=true;for(size_t i=0;i<saved.size();++i){FILE_DISPOSITION_INFO disposition{TRUE};ok=(SetFileInformationByHandle(locks.handles[i],FileDispositionInfo,&disposition,sizeof(disposition))!=FALSE)&&ok;CloseHandle(locks.handles[i]);locks.handles[i]=INVALID_HANDLE_VALUE;Checkpoint(c,"uninstall-file");}
 for(auto h:locks.handles)if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);locks.handles.clear();
 if(!ok){bool restored=true;for(const auto&p:saved)restored=Write(p.first,p.second)&&restored;restored=RestoreWindows(c,windowsBefore)&&restored;Log(c,restored?"FAIL uninstall; runtime and registration rollback PASS":"FAIL uninstall; rollback FAIL");return {false,restored?L"Uninstall failed. Runtime and Windows registration restored; profiles preserved.":L"Uninstall rollback failed. Preserve this folder and inspect installation.log before retrying."};}
 // Unknown files prevent directory removal and are deliberately preserved.
 if(SafeExistingPath(c.root/L".rollback"))RemoveDirectoryW((c.root/L".rollback").c_str());RemoveOwnedFile(c.root/LogName);
 // Keep the application root by owner preference, including when empty.
 // Never recursively remove this folder or unrelated files inside it.
 return {true,L"HOSHIZORA Beta was removed. The application folder, preferences and lighting profiles were kept."};
}

#include "setup_transaction.h"
}
