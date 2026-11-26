// Diagnostic debugger only. Exact allowlist; abort before guarded instruction.
// No attach, API emulation, skipped instruction, DLL-on-disk edit or SDK load.
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>
struct Point {uint32_t rva=0;std::vector<BYTE> bytes;std::string label;};
struct Module {std::wstring path;std::string hash;bool exe=false,required=false;std::vector<Point> points;};
struct Policy {DWORD timeout=30000;std::vector<Module> modules;};
struct Image {uintptr_t base=0;uint32_t size=0;std::wstring path;std::string hash;};
struct Armed {uintptr_t address=0,base=0;std::string label;};
static FILE* logfile=nullptr;static bool logGood=true;
static std::string Utf8(const std::wstring&s){int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);std::string r(n,' ');if(n)WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),r.data(),n,nullptr,nullptr);return r;}
static std::wstring Wide(const std::string&s){int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0);std::wstring r(n,L' ');if(n)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),r.data(),n);return r;}
static std::wstring Lower(std::wstring s){for(auto&c:s)c=towlower(c);return s;}
static std::string J(const std::string&s){std::string r="\"";for(unsigned char c:s){if(c=='"'||c=='\\'){r+='\\';r+=c;}else if(c<32){char b[7];snprintf(b,7,"\\u%04x",c);r+=b;}else r+=c;}return r+'"';}
static bool Log(const char*event,const std::string&detail=""){if(!logGood)return false;logGood=fprintf(logfile,"{\"event\":%s,\"tickMs\":%llu,\"detail\":%s}\n",J(event).c_str(),GetTickCount64(),J(detail).c_str())>=0&&fflush(logfile)==0&&ferror(logfile)==0;return logGood;}
static std::wstring FinalPath(HANDLE h){std::array<wchar_t,32768>b{};DWORD n=GetFinalPathNameByHandleW(h,b.data(),(DWORD)b.size(),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);if(!n||n>=b.size())return {};std::wstring p(b.data(),n);if(p.rfind(L"\\\\?\\",0)==0)p.erase(0,4);return p;}
static std::string Hash(HANDLE file){
 LARGE_INTEGER len{},zero{},old{};if(!GetFileSizeEx(file,&len)||len.QuadPart<0||len.QuadPart>512LL*1024*1024||!SetFilePointerEx(file,zero,&old,FILE_CURRENT)||!SetFilePointerEx(file,zero,nullptr,FILE_BEGIN))return {};
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;std::string out;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0){DWORD size=0,got=0;
  if(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,(PUCHAR)&size,sizeof size,&got,0)>=0){std::vector<BYTE>object(size);std::array<BYTE,65536>buffer{};
   if(BCryptCreateHash(alg,&hash,object.data(),size,nullptr,0,0)>=0){bool ok=true;LONGLONG read=0;
    while(read<len.QuadPart){DWORD n=0;if(!ReadFile(file,buffer.data(),(DWORD)std::min<LONGLONG>(buffer.size(),len.QuadPart-read),&n,nullptr)||!n||BCryptHashData(hash,buffer.data(),n,0)<0){ok=false;break;}read+=n;}
    std::array<BYTE,32>digest{};if(ok&&BCryptFinishHash(hash,digest.data(),32,0)>=0)for(auto c:digest){char b[3];snprintf(b,3,"%02x",c);out+=b;}BCryptDestroyHash(hash);
   }
  }BCryptCloseAlgorithmProvider(alg,0);
 }if(!SetFilePointerEx(file,old,nullptr,FILE_BEGIN))return {};return out;
}
static std::vector<std::string> Split(const std::string&s){std::stringstream stream(s);std::vector<std::string>v;std::string part;while(std::getline(stream,part,'\t'))v.push_back(part);return v;}
static bool ValidHash(const std::string&s){return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');});}
static bool ReadPolicy(const wchar_t*path,Policy&p){
 std::ifstream f{std::filesystem::path(path)};std::string line;bool header=false;unsigned exes=0;size_t total=0;
 while(std::getline(f,line)){total+=line.size();if(total>1048576)return false;if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty()||line[0]=='#')continue;
  if(!header){if(line!="LEXAR_ABORT_GUARD_V1")return false;header=true;continue;}auto v=Split(line);
  if(v.size()==2&&v[0]=="TIMEOUT"){size_t used=0;try{p.timeout=std::stoul(v[1],&used);}catch(...){return false;}if(used!=v[1].size()||p.timeout<500||p.timeout>60000)return false;}
  else if(v.size()==4&&(v[0]=="EXE"||v[0]=="MOD")){
   if(!ValidHash(v[1])||(v[2]!="required"&&v[2]!="optional"))return false;Module m;m.path=Wide(v[3]);m.hash=v[1];m.exe=v[0]=="EXE";m.required=v[2]=="required";
   if(!std::filesystem::path(m.path).is_absolute()||m.path.find(L'"')!=std::wstring::npos)return false;for(auto&old:p.modules)if(Lower(old.path)==Lower(m.path))return false;
   if(m.exe){if(!m.required)return false;++exes;}p.modules.push_back(m);if(p.modules.size()>512)return false;
  }else if(v.size()==5&&v[0]=="GUARD"){
   Point point;size_t used=0;unsigned long rva=0;try{rva=std::stoul(v[2],&used,16);}catch(...){return false;}if(!rva||used!=v[2].size()||v[3].empty()||v[3].size()>32||v[3].size()%2||v[4].empty())return false;point.rva=(uint32_t)rva;point.label=v[4];
   for(size_t i=0;i<v[3].size();i+=2){auto sub=v[3].substr(i,2);if(sub.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return false;point.bytes.push_back((BYTE)std::stoul(sub,nullptr,16));}
   if(point.bytes[0]==0xcc)return false;bool found=false;for(auto&m:p.modules)if(m.hash==v[1]){if(m.exe||m.points.size()>=64)return false;for(auto&old:m.points)if(old.rva==point.rva)return false;m.points.push_back(point);found=true;}if(!found)return false;
  }else return false;
 }return header&&!f.bad()&&exes==1;
}
static bool ReadMemory(HANDLE p,uintptr_t address,void*data,SIZE_T n){SIZE_T got=0;return ReadProcessMemory(p,(void*)address,data,n,&got)&&got==n;}
static bool LoadImage(HANDLE p,HANDLE file,void*base,bool exe,const Policy&policy,std::vector<Image>&images,std::vector<Armed>&armed,std::set<std::string>&seen){
 if(!file||file==INVALID_HANDLE_VALUE){Log("MODULE_REJECTED","Null debug-event file handle");return false;}auto path=FinalPath(file),lower=Lower(path);auto hash=Hash(file);
 if(!Log("MODULE",Utf8(path)+" sha256="+hash+" base="+std::to_string((uintptr_t)base)))return false;
 const Module*match=nullptr;for(auto&m:policy.modules)if(Lower(m.path)==lower&&m.hash==hash&&m.exe==exe)match=&m;
 if(!match){Log("MODULE_REJECTED","Path/hash/type absent from exact allowlist");return false;}
 IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};uintptr_t address=(uintptr_t)base;
 if(!ReadMemory(p,address,&dos,sizeof dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<64||dos.e_lfanew>1048576||!ReadMemory(p,address+dos.e_lfanew,&nt,sizeof nt)||nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||!nt.OptionalHeader.SizeOfImage)return false;
 for(auto&g:match->points){
  if((uint64_t)g.rva+g.bytes.size()>nt.OptionalHeader.SizeOfImage)return false;std::array<BYTE,16>original{};
  if(!ReadMemory(p,address+g.rva,original.data(),g.bytes.size())||!std::equal(g.bytes.begin(),g.bytes.end(),original.begin())){Log("ORIGINAL_BYTES_REJECTED",g.label);return false;}
  DWORD old=0,ignored=0;BYTE trap=0xcc,check=0;SIZE_T written=0;
  if(!VirtualProtectEx(p,(void*)(address+g.rva),1,PAGE_EXECUTE_READWRITE,&old)){Log("PATCH_FAILED","VirtualProtectEx "+std::to_string(GetLastError()));return false;}
  bool write=WriteProcessMemory(p,(void*)(address+g.rva),&trap,1,&written)&&written==1;
  bool restore=VirtualProtectEx(p,(void*)(address+g.rva),1,old,&ignored)!=FALSE;
  if(!write||!restore||!FlushInstructionCache(p,(void*)(address+g.rva),1)||!ReadMemory(p,address+g.rva,&check,1)||check!=trap){Log("PATCH_FAILED",g.label);return false;}
  armed.push_back({address+g.rva,address,g.label});if(!Log("GUARD_ARMED",g.label+" address="+std::to_string(address+g.rva)))return false;
 }
 images.push_back({address,nt.OptionalHeader.SizeOfImage,path,hash});seen.insert(Utf8(lower)+"|"+hash);return logGood;
}
static std::wstring Quote(const std::wstring&s){std::wstring q=L"\"";size_t slash=0;for(wchar_t c:s){if(c==L'\\'){++slash;continue;}q.append(c==L'"'?slash*2+1:slash,L'\\');q+=c;slash=0;}q.append(slash*2,L'\\');return q+L'"';}
int wmain(int argc,wchar_t**argv){
 if(argc==2&&!wcscmp(argv[1],L"--describe")){puts("Diagnostic abort-only debugger. --run <absolute policy> <new absolute log.jsonl> <exact child.exe> [args]. Exact module allowlist; no SDK execution without separate approval.");return 0;}
 if(argc<5||wcscmp(argv[1],L"--run"))return 64;for(int i=2;i<=4;i++)if(!std::filesystem::path(argv[i]).is_absolute())return 64;
 Policy policy;if(!ReadPolicy(argv[2],policy))return 65;const Module*exe=nullptr;for(auto&m:policy.modules)if(m.exe)exe=&m;
 if(!exe||Lower(exe->path)!=Lower(argv[4]))return 65;HANDLE f=CreateFileW(argv[4],GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(f==INVALID_HANDLE_VALUE)return 66;
 bool valid=Lower(FinalPath(f))==Lower(exe->path)&&Hash(f)==exe->hash;CloseHandle(f);if(!valid)return 66;
 logfile=_wfopen(argv[3],L"wbx");if(!logfile)return 73;
 HANDLE job=CreateJobObjectW(nullptr,nullptr);JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
 if(!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limit,sizeof limit)){Log("SETUP_FAILED",std::to_string(GetLastError()));if(job)CloseHandle(job);fclose(logfile);return 67;}
 SECURITY_ATTRIBUTES outputSecurity{sizeof outputSecurity,nullptr,TRUE};
 auto outputFile=[&](const wchar_t*suffix){std::wstring name=std::wstring(argv[3])+suffix;return CreateFileW(name.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&outputSecurity,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);};
 HANDLE output=outputFile(L".stdout.bin"),errorOutput=outputFile(L".stderr.bin"),input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&outputSecurity,OPEN_EXISTING,0,nullptr);
 if(output==INVALID_HANDLE_VALUE||errorOutput==INVALID_HANDLE_VALUE||input==INVALID_HANDLE_VALUE){Log("OUTPUT_CREATE_FAILED",std::to_string(GetLastError()));if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);if(errorOutput!=INVALID_HANDLE_VALUE)CloseHandle(errorOutput);if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);CloseHandle(job);fclose(logfile);return 73;}
 std::wstring command;for(int i=4;i<argc;i++){if(i>4)command+=L' ';command+=Quote(argv[i]);}STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESHOWWINDOW|STARTF_USESTDHANDLES;si.wShowWindow=SW_HIDE;si.hStdInput=input;si.hStdOutput=output;si.hStdError=errorOutput;PROCESS_INFORMATION p{};
 BOOL created=Log("BEGIN",Utf8(argv[4]))&&CreateProcessW(argv[4],command.data(),nullptr,nullptr,TRUE,DEBUG_PROCESS|DETACHED_PROCESS|CREATE_SUSPENDED,nullptr,nullptr,&si,&p);DWORD createError=created?0:GetLastError();CloseHandle(output);CloseHandle(errorOutput);CloseHandle(input);
 if(!created){Log("CREATE_FAILED",std::to_string(createError));CloseHandle(job);fclose(logfile);return 68;}
 bool forced=false,done=false,initial=false,assigned=false,terminationAccepted=false;std::string reason;DWORD childExit=0;std::vector<Image>images;std::vector<Armed>armed;std::set<std::string>seen;
 Log("CHILD_CREATED","pid="+std::to_string(p.dwProcessId));
 auto abort=[&](const std::string&why){if(!forced){reason=why;forced=true;Log("ABORT",why);
  BOOL jobKill=TerminateJobObject(job,0xe0000001);DWORD jobError=jobKill?0:GetLastError();
  BOOL processKill=TerminateProcess(p.hProcess,0xe0000001);DWORD processError=processKill?0:GetLastError();
  terminationAccepted=(assigned&&jobKill)||processKill||WaitForSingleObject(p.hProcess,0)==WAIT_OBJECT_0;
  Log("TERMINATION_REQUEST","jobAccepted="+std::to_string(jobKill!=FALSE)+" jobError="+std::to_string(jobError)+" rootAssigned="+std::to_string(assigned)+" processAccepted="+std::to_string(processKill!=FALSE)+" processError="+std::to_string(processError)+" accepted="+std::to_string(terminationAccepted));
 }};
 if(!DebugSetProcessKillOnExit(TRUE))abort("DEBUG_KILL_ON_EXIT_FAILED");
 assigned=AssignProcessToJobObject(job,p.hProcess)!=FALSE;if(!assigned)abort("JOB_ASSIGN_FAILED");
 if(!forced&&ResumeThread(p.hThread)==(DWORD)-1)abort("RESUME_FAILED");
 auto begin=GetTickCount64();uint64_t forcedAt=0;
 while(!done){
  if(!logGood)abort("LOG_FAILED");if(!forced&&GetTickCount64()-begin>policy.timeout)abort("TIMEOUT");if(forced&&!terminationAccepted)break;if(forced&&!forcedAt)forcedAt=GetTickCount64();if(forcedAt&&GetTickCount64()-forcedAt>5000)break;
  DEBUG_EVENT e{};if(!WaitForDebugEventEx(&e,100)){DWORD error=GetLastError();if(error!=ERROR_SEM_TIMEOUT)abort("WAIT_FAILED_"+std::to_string(error));continue;}bool root=e.dwProcessId==p.dwProcessId;
  if(e.dwDebugEventCode==CREATE_PROCESS_DEBUG_EVENT){
   if(!root){Log("UNEXPECTED_DESCENDANT_IMAGE",Utf8(FinalPath(e.u.CreateProcessInfo.hFile))+" pid="+std::to_string(e.dwProcessId));
    BOOL killed=TerminateProcess(e.u.CreateProcessInfo.hProcess,0xe0000001);DWORD error=killed?0:GetLastError();abort("UNEXPECTED_DESCENDANT");
    bool stopped=killed||WaitForSingleObject(e.u.CreateProcessInfo.hProcess,0)==WAIT_OBJECT_0;
    Log("DESCENDANT_TERMINATION_REQUEST","accepted="+std::to_string(stopped)+" error="+std::to_string(error));
    if(!stopped)terminationAccepted=false; // keep its debug event suspended too
   }
   else if(!forced&&!LoadImage(p.hProcess,e.u.CreateProcessInfo.hFile,e.u.CreateProcessInfo.lpBaseOfImage,true,policy,images,armed,seen))abort("EXE_REJECTED");
   if(e.u.CreateProcessInfo.hFile)CloseHandle(e.u.CreateProcessInfo.hFile);
   if(e.u.CreateProcessInfo.hThread!=p.hThread)CloseHandle(e.u.CreateProcessInfo.hThread);
   if(e.u.CreateProcessInfo.hProcess!=p.hProcess)CloseHandle(e.u.CreateProcessInfo.hProcess);
  }else if(e.dwDebugEventCode==LOAD_DLL_DEBUG_EVENT){
   if(root&&!forced&&!LoadImage(p.hProcess,e.u.LoadDll.hFile,e.u.LoadDll.lpBaseOfDll,false,policy,images,armed,seen))abort("DLL_OR_GUARD_REJECTED");
   if(e.u.LoadDll.hFile)CloseHandle(e.u.LoadDll.hFile);
  }else if(e.dwDebugEventCode==UNLOAD_DLL_DEBUG_EVENT){
   auto base=(uintptr_t)e.u.UnloadDll.lpBaseOfDll;images.erase(std::remove_if(images.begin(),images.end(),[&](auto&m){return m.base==base;}),images.end());armed.erase(std::remove_if(armed.begin(),armed.end(),[&](auto&g){return g.base==base;}),armed.end());Log("UNLOAD",std::to_string(base));
  }else if(e.dwDebugEventCode==EXCEPTION_DEBUG_EVENT&&!forced){
   auto address=(uintptr_t)e.u.Exception.ExceptionRecord.ExceptionAddress;DWORD code=e.u.Exception.ExceptionRecord.ExceptionCode;const Armed*hit=nullptr;for(auto&g:armed)if(g.address==address)hit=&g;
   if(root&&code==EXCEPTION_BREAKPOINT&&hit){Log("GUARD_HIT",hit->label);abort("BLOCKED_BEFORE_REVIEWED_MUTATION");}
   else{bool ntdll=false;for(auto&m:images)if(address>=m.base&&address<m.base+m.size&&Lower(std::filesystem::path(m.path).filename().wstring())==L"ntdll.dll")ntdll=true;
    if(root&&code==EXCEPTION_BREAKPOINT&&!initial&&e.u.Exception.dwFirstChance&&ntdll){initial=true;Log("INITIAL_WINDOWS_BREAKPOINT");}
    else{Log("EXCEPTION",std::to_string(code)+" address="+std::to_string(address));abort("UNEXPECTED_EXCEPTION");}
   }
  }else if(e.dwDebugEventCode==OUTPUT_DEBUG_STRING_EVENT&&!forced){
   auto&s=e.u.DebugString;size_t n=(size_t)s.nDebugStringLength*(s.fUnicode?2:1);if(!root||n>65536)abort("DEBUG_STRING_REJECTED");
   else{std::vector<char>b(n+2,0);if(n&&!ReadMemory(p.hProcess,(uintptr_t)s.lpDebugStringData,b.data(),n))abort("DEBUG_STRING_READ_FAILED");else{std::string value;if(s.fUnicode){std::wstring w((wchar_t*)b.data(),n/2);auto end=w.find(L'\0');if(end!=w.npos)w.resize(end);value=Utf8(w);}else{value.assign(b.data(),n);auto end=value.find('\0');if(end!=value.npos)value.resize(end);}Log("DEBUG_STRING",value);}}
  }else if(e.dwDebugEventCode==CREATE_THREAD_DEBUG_EVENT){if(e.u.CreateThread.hThread)CloseHandle(e.u.CreateThread.hThread);}
  else if(e.dwDebugEventCode==EXIT_PROCESS_DEBUG_EVENT&&root){done=true;childExit=e.u.ExitProcess.dwExitCode;Log("CHILD_EXIT",std::to_string(childExit));}
  // Never continue a guard hit/partially patched module if termination failed.
  // Leave the outstanding event suspended; job closure/debugger exit are fallback.
  if(forced&&!terminationAccepted){Log("EVENT_LEFT_SUSPENDED","Termination request failed; no ContinueDebugEvent");break;}
  if(!ContinueDebugEvent(e.dwProcessId,e.dwThreadId,DBG_CONTINUE)){abort("CONTINUE_FAILED");break;}
 }
 if(!done)abort("EXIT_EVENT_MISSING");bool exited=WaitForSingleObject(p.hProcess,3000)==WAIT_OBJECT_0;bool required=true;
 for(auto&m:policy.modules)if(m.required&&!seen.count(Utf8(Lower(m.path))+"|"+m.hash)){required=false;Log("REQUIRED_MODULE_MISSING",Utf8(m.path));}
 Log("END","forced="+std::to_string(forced)+" reason="+reason+" exitEvent="+std::to_string(done)+" exited="+std::to_string(exited)+" required="+std::to_string(required)+" childExit="+std::to_string(childExit));
 CloseHandle(job);CloseHandle(p.hThread);CloseHandle(p.hProcess);bool saved=fclose(logfile)==0;return !logGood||!saved?74:forced?80:!done||!exited||!required?81:childExit?82:0;
}
