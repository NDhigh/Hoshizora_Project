#pragma once
// Included within hoshizora::setup. Recovery is bound to the caller's known
// Context and a fixed slot list; journal content never supplies deletion paths.
class DirectoryPins {
 std::vector<HANDLE> handles;
public:
 ~DirectoryPins(){for(auto h:handles)CloseHandle(h);}
 bool Pin(const fs::path&path,bool create){
  if(!SafeExistingPath(path))return false;fs::path part;
  for(const auto&piece:path.lexically_normal()){
   part/=piece;if(part==path.root_name())continue;
   if(!Exists(part)){if(!create)return true;if(!CreateDirectoryW(part.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;}
   HANDLE h=CreateFileW(part.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
   if(h==INVALID_HANDLE_VALUE)return false;BY_HANDLE_FILE_INFORMATION info{};
   if(!GetFileInformationByHandle(h,&info)||!(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)){CloseHandle(h);return false;}
   handles.push_back(h);
  }return true;
 }
};
class TransactionLock {
 HANDLE mutex=nullptr;bool owned=false;
public:
 explicit TransactionLock(const Context&c){auto normalized=c.root.lexically_normal().make_preferred().wstring();std::wstring upper(normalized.size(),L'\0');if(!LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_UPPERCASE,normalized.data(),static_cast<int>(normalized.size()),upper.data(),static_cast<int>(upper.size()),nullptr,nullptr,0))return;auto s=Utf8(upper);std::vector<unsigned char>b(s.begin(),s.end());auto hash=Hash(b);std::wstring name=L"Local\\HoshizoraInstall-"+std::wstring(hash.begin(),hash.end());mutex=CreateMutexW(nullptr,FALSE,name.c_str());if(mutex){DWORD wait=WaitForSingleObject(mutex,0);owned=wait==WAIT_OBJECT_0||wait==WAIT_ABANDONED;}}
 ~TransactionLock(){if(owned)ReleaseMutex(mutex);if(mutex)CloseHandle(mutex);}
 explicit operator bool()const{return owned;}
};
struct RecoverySnapshot {
 struct File {bool exists=false;std::vector<unsigned char> bytes;std::string nextHash;};
 std::vector<File> files;WindowsSnapshot windows,previousWindows;std::wstring previousVersion;
};
inline std::vector<fs::path> RecoverySlots(const Context&c){
 std::vector<fs::path> paths;for(auto base:{c.root,c.root/L".rollback"}){for(auto name:ManagedNames)paths.push_back(base/name);paths.push_back(base/MarkerName);}return paths;
}
struct JournalWriter {
 std::vector<unsigned char> bytes;
 void Number(uint32_t n){for(int i=0;i<4;++i)bytes.push_back(static_cast<unsigned char>(n>>(i*8)));}
 void Blob(const std::vector<unsigned char>&b){Number(static_cast<uint32_t>(b.size()));bytes.insert(bytes.end(),b.begin(),b.end());}
 void Text(const std::string&s){Blob({s.begin(),s.end()});}
 void Wide(const std::wstring&s){Blob({reinterpret_cast<const unsigned char*>(s.data()),reinterpret_cast<const unsigned char*>(s.data()+s.size())});}
};
struct JournalReader {
 const std::vector<unsigned char>&bytes;size_t at=0;bool ok=true;
 uint32_t Number(){if(at+4>bytes.size()){ok=false;return 0;}uint32_t n=0;for(int i=0;i<4;++i)n|=static_cast<uint32_t>(bytes[at++])<<(i*8);return n;}
 std::vector<unsigned char> Blob(size_t limit){auto n=Number();if(!ok||n>limit||n>bytes.size()-at){ok=false;return {};}std::vector<unsigned char>b(bytes.begin()+at,bytes.begin()+at+n);at+=n;return b;}
 std::string Text(size_t limit){auto b=Blob(limit);return {b.begin(),b.end()};}
 std::wstring Wide(size_t limit){auto b=Blob(limit*2);if(b.size()%2){ok=false;return {};}std::wstring s(b.size()/2,L'\0');if(!b.empty())memcpy(s.data(),b.data(),b.size());return s;}
};
inline void SaveWindowsSnapshot(JournalWriter&w,const WindowsSnapshot&snapshot){
 w.Number(snapshot.keyExisted?1:0);w.Number(static_cast<uint32_t>(snapshot.values.size()));for(const auto&v:snapshot.values){w.Wide(v.name);w.Number(v.type);w.Blob(v.bytes);}
 w.Number(static_cast<uint32_t>(snapshot.links.size()));for(const auto&l:snapshot.links){w.Wide(l.path.wstring());w.Number(l.existed?1:0);w.Blob(l.bytes);}
}
inline bool LoadWindowsSnapshot(JournalReader&r,const Context&c,WindowsSnapshot&snapshot){
 snapshot={};snapshot.keyExisted=r.Number()==1;auto count=r.Number();if(count>128)return false;
 for(uint32_t i=0;i<count;++i){WindowsSnapshot::RegistryValue v;v.name=r.Wide(16384);v.type=r.Number();v.bytes=r.Blob(65536);if(!r.ok)return false;snapshot.values.push_back(std::move(v));}
 count=r.Number();if(count>3)return false;for(uint32_t i=0;i<count;++i){WindowsSnapshot::Link l;l.path=r.Wide(32768);l.existed=r.Number()==1;l.bytes=r.Blob(65536);if(l.path!=c.programs/L"Hoshizora.lnk"&&l.path!=c.programs/L"Uninstall Hoshizora.lnk"&&l.path!=c.desktop/c.desktopLinkName)return false;snapshot.links.push_back(std::move(l));}return r.ok;
}
inline fs::path JournalDir(const Context&c){return c.root/L".recovery";}
inline bool ClearJournal(const Context&c){auto p=JournalDir(c);if(!Exists(p))return true;bool ok=RemoveOwnedFile(p/L"snapshot.bin")&&RemoveOwnedFile(p/L"ready")&&RemoveOwnedFile(p/L"committed");return ok&&RemoveDirectoryW(p.c_str());}
inline bool SaveSnapshot(const Context&c,const std::vector<Payload>&intent,RecoverySnapshot&out,bool rollbackManifest=false){
 if(Exists(JournalDir(c)))return false;out={};auto paths=RecoverySlots(c);const size_t baseSlots=paths.size()/2;
 for(size_t i=0;i<paths.size();++i){RecoverySnapshot::File f;f.exists=Exists(paths[i]);if(f.exists&&!Read(paths[i],f.bytes))return false;
  if(i<baseSlots){for(const auto&p:intent)if(paths[i].filename()==p.name)f.nextHash=p.sha256;if(paths[i].filename()==MarkerName&&!intent.empty()){if(rollbackManifest){std::vector<unsigned char>m;if(!Read(c.root/L".rollback"/MarkerName,m))return false;f.nextHash=Hash(m);}else{auto m=Manifest(intent);f.nextHash=Hash({m.begin(),m.end()});}}}
  if(f.bytes.size()>32*1024*1024)return false;if(i>=baseSlots&&out.files[i-baseSlots].exists)f.nextHash=Hash(out.files[i-baseSlots].bytes);out.files.push_back(std::move(f));}
 if(!CaptureWindows(c,out.windows))return false;
 if(!c.replacesVersion.empty()&&c.replacesVersion!=Version){Context previous;if(!PreviousContext(c,c.replacesVersion,previous)||!CaptureWindows(previous,out.previousWindows))return false;out.previousVersion=c.replacesVersion;}
 JournalWriter w;w.Text("HOSHIZORA_RECOVERY_V2");w.Wide(c.root.wstring());w.Wide(c.registryKey);w.Wide(c.programs.wstring());w.Wide(c.desktop.wstring());w.Number(c.registerWindows?1:0);w.Number(static_cast<uint32_t>(out.files.size()));
 for(auto&f:out.files){w.Number(f.exists?1:0);w.Blob(f.bytes);w.Text(f.nextHash);}
 SaveWindowsSnapshot(w,out.windows);w.Wide(out.previousVersion);if(!out.previousVersion.empty())SaveWindowsSnapshot(w,out.previousWindows);
 if(w.bytes.size()>64*1024*1024||!MakeDirectory(JournalDir(c))||!Write(JournalDir(c)/L"snapshot.bin",w.bytes)){ClearJournal(c);return false;}Checkpoint(c,"journal-snapshot-written");if(!WriteText(JournalDir(c)/L"ready",Hash(w.bytes))){ClearJournal(c);return false;}return true;
}
inline bool ReadSnapshot(const Context&c,RecoverySnapshot&out,bool requireReady=true){
 std::vector<unsigned char>b,ready;if(!Read(JournalDir(c)/L"snapshot.bin",b))return false;
 if(requireReady&&(!Read(JournalDir(c)/L"ready",ready)||std::string(ready.begin(),ready.end())!=Hash(b)))return false;
 JournalReader r{b};auto format=r.Text(64);if((format!="HOSHIZORA_RECOVERY_V1"&&format!="HOSHIZORA_RECOVERY_V2")||r.Wide(32768)!=c.root.wstring()||r.Wide(32768)!=c.registryKey||r.Wide(32768)!=c.programs.wstring()||r.Wide(32768)!=c.desktop.wstring()||r.Number()!=(c.registerWindows?1u:0u))return false;
 uint32_t count=r.Number();if(count!=RecoverySlots(c).size())return false;out={};for(uint32_t i=0;i<count;++i){RecoverySnapshot::File f;f.exists=r.Number()==1;f.bytes=r.Blob(32*1024*1024);f.nextHash=r.Text(64);if(!r.ok)return false;out.files.push_back(std::move(f));}
 if(!LoadWindowsSnapshot(r,c,out.windows))return false;
 if(format=="HOSHIZORA_RECOVERY_V2"){out.previousVersion=r.Wide(63);if(!out.previousVersion.empty()){Context previous;if(!PreviousContext(c,out.previousVersion,previous)||!LoadWindowsSnapshot(r,previous,out.previousWindows))return false;}}
 return r.ok&&r.at==b.size();
}
inline Result RecoverTransactionBody(const Context&c){
 if(!Exists(JournalDir(c)))return {true,L"No interrupted transaction."};
 if(!Exists(JournalDir(c)/L"ready")&&!Exists(JournalDir(c)/L"committed")){
  // Even an incomplete journal must belong to this exact context. Do not
  // delete arbitrary files merely because a folder is named .recovery.
  RecoverySnapshot pending;std::error_code error;
  if(Exists(JournalDir(c)/L"snapshot.bin")){if(!ReadSnapshot(c,pending,false))return {false,L"Incomplete recovery data cannot be associated with this installation. No files were changed."};}
  else if(!fs::is_empty(JournalDir(c),error)||error)return {false,L"Unrecognized recovery contents were preserved. No files were changed."};
  return {ClearJournal(c),L"Interrupted journal preparation removed; runtime was not changed."};
 }
 RecoverySnapshot s;if(!ReadSnapshot(c,s))return {false,L"Recovery journal is incomplete or invalid. Keep this folder for inspection; no runtime was changed."};
 if(Exists(JournalDir(c)/L"committed")){std::vector<unsigned char>commit,ready;if(!Read(JournalDir(c)/L"committed",commit)||!Read(JournalDir(c)/L"ready",ready)||commit!=ready)return {false,L"Invalid committed recovery marker."};return {ClearJournal(c),L"Completed transaction journal cleaned."};}
 Context previous;DirectoryPins previousPins;
 if(!s.previousVersion.empty()){
  bool present=false;if(!PreviousContext(c,s.previousVersion,previous)||!RegisteredOwner(previous,present)||!previousPins.Pin(previous.programs,true)||!previousPins.Pin(previous.desktop,false))return {false,L"Previous beta ownership changed; recovery blocked."};
  for(const auto&link:s.previousWindows.links)if(!LinkOwned(link.path,link.path.filename()==L"Uninstall Hoshizora.lnk"?c.root/L"Uninstall.exe":c.root/L"Hoshizora.exe"))return {false,L"Previous beta shortcut ownership changed; recovery blocked."};
 }
 auto slots=RecoverySlots(c);bool registered=false;if(c.registerWindows&&!RegisteredOwner(c,registered))return {false,L"Registration ownership changed; automatic recovery blocked."};
 // Reject changed unrelated files. Missing slots are expected after interruption.
 for(size_t i=0;i<slots.size();++i)if(Exists(slots[i])){auto h=FileHash(slots[i]);const auto&f=s.files[i];if(h.empty()||(!f.exists&&f.nextHash.empty())||(h!=Hash(f.bytes)&&h!=f.nextHash))return {false,L"A transaction file changed outside the expected versions. Recovery is blocked."};}
 for(auto&l:s.windows.links)if(!LinkOwned(l.path,l.path.filename()==L"Uninstall Hoshizora.lnk"?c.root/L"Uninstall.exe":c.root/L"Hoshizora.exe"))return {false,L"Shortcut ownership changed; recovery blocked."};
 bool ok=true;for(size_t i=0;i<slots.size();++i){const auto&f=s.files[i];
  // A failed operation may leave an original file untouched and read-locked.
  // Recovery must not needlessly reopen identical bytes for exclusive write.
  if(f.exists&&Exists(slots[i])&&FileHash(slots[i])==Hash(f.bytes))continue;
  bool restored=f.exists?(MakeDirectory(slots[i].parent_path())&&Write(slots[i],f.bytes)):RemoveOwnedFile(slots[i]);
  if(!restored){DWORD error=GetLastError();Log(c,"FAIL recovery slot="+std::to_string(i)+" file="+Utf8(slots[i].filename().wstring())+" windowsError="+std::to_string(error));}ok=restored&&ok;
 }
 ok=RestoreWindows(c,s.windows)&&ok;
 if(!s.previousVersion.empty())ok=RestoreWindows(previous,s.previousWindows)&&ok;
 const size_t baseSlots=slots.size()/2;
 if(ok){ClearWork(c.root/L".staging");if(std::none_of(s.files.begin()+static_cast<ptrdiff_t>(baseSlots),s.files.end(),[](const RecoverySnapshot::File&f){return f.exists;}))ClearWork(c.root/L".rollback");ok=ClearJournal(c);}
 if(std::none_of(s.files.begin(),s.files.end(),[](const RecoverySnapshot::File&f){return f.exists;})){if(ok)RemoveOwnedFile(c.root/LogName);}
 else {
  Log(c,ok?"PASS interrupted transaction recovered":"FAIL recovery; journal retained");
  // A confirmed identical copy had app files but no installed manifest/log.
  // Preserve our failure log under a separate name, so restoring that copy
  // does not leave new reserved metadata that prevents an explicit retry.
  if(ok&&!s.files[baseSlots-1].exists&&Exists(c.root/LogName)){
   auto savedLog=c.root/(L"Hoshizora-install-failure-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".log");
   ok=SafeExistingPath(savedLog)&&MoveFileExW((c.root/LogName).c_str(),savedLog.c_str(),MOVEFILE_WRITE_THROUGH);
  }
 }
 return {ok,ok?L"Interrupted transaction recovered. You can retry the operation.":L"Recovery could not finish. Keep the recovery folder and close applications before retrying."};
}
inline Result RecoverTransaction(const Context&c){TransactionLock lock(c);if(!lock)return {false,L"Another installer transaction is active."};DirectoryPins pins;if(!pins.Pin(c.root,false)||(c.registerWindows&&(!pins.Pin(c.programs,false)||!pins.Pin(c.desktop,false))))return {false,L"Cannot pin recovery paths."};return RecoverTransactionBody(c);}
template<class Action> inline Result Transaction(const Context&c,const std::vector<Payload>&intent,Action action,bool rollbackManifest=false){
 TransactionLock lock(c);if(!lock)return {false,L"Another installer transaction is active."};DirectoryPins pins;if(!pins.Pin(c.root,true)||(c.registerWindows&&(!pins.Pin(c.programs,true)||!pins.Pin(c.desktop,true))))return {false,L"Cannot lock installation paths; no runtime changed."};
 if(!c.replacesVersion.empty()&&c.replacesVersion!=Version){Context previous;if(!PreviousContext(c,c.replacesVersion,previous)||!pins.Pin(previous.programs,true)||!pins.Pin(previous.desktop,true))return {false,L"Cannot lock previous beta registration paths."};}
 if(Exists(JournalDir(c)))return {false,L"An interrupted transaction exists. Recover it before continuing."};RecoverySnapshot before;
 if(!SaveSnapshot(c,intent,before,rollbackManifest))return {false,L"Cannot stage durable recovery snapshot; no runtime changed."};Checkpoint(c,"journal-ready");Result result=action();
 if(result.ok){std::vector<unsigned char>ready;if(!Read(JournalDir(c)/L"ready",ready)||!Write(JournalDir(c)/L"committed",ready))return {false,L"Operation finished but commit marker failed. Keep recovery data and retry recovery."};Checkpoint(c,"transaction-committed");if(!ClearJournal(c))return {false,L"Operation committed; recovery cleanup remains. Retry recovery."};}
 else {auto recovered=RecoverTransactionBody(c);if(!recovered.ok)result.detail+=L" Recovery data retained: "+recovered.detail;}
 return result;
}
inline Result Install(const Context&c,const std::vector<Payload>&payload){
 if(Exists(JournalDir(c))){auto recovered=RecoverTransaction(c);if(!recovered.ok)return recovered;}
 const unsigned total=static_cast<unsigned>(payload.size()*2+2);InstallProgress(c,L"Validating package",L"",0,total);
 std::wstring why;if(!Preflight(c,payload,why))return {false,why};auto result=Transaction(c,payload,[&](){return InstallBody(c,payload);});
 if(result.ok)InstallProgress(c,L"Installation complete",L"",total,total);return result;
}
inline Result Rollback(const Context&c){
 if(Exists(JournalDir(c))){auto recovered=RecoverTransaction(c);if(!recovered.ok)return recovered;}
 std::vector<Payload>old;if(!ParseManifest(c.root/L".rollback",old))return {false,L"No valid previous installation."};return Transaction(c,old,[&](){return RollbackBody(c);},true);
}
inline Result Uninstall(const Context&c){
 if(Exists(JournalDir(c))){auto recovered=RecoverTransaction(c);if(!recovered.ok)return recovered;}
 return Transaction(c,{},[&](){return UninstallBody(c);});
}

inline Result AcceptUpgrade(const Context&c){
 if(Exists(JournalDir(c))){auto recovered=RecoverTransaction(c);if(!recovered.ok)return recovered;}
 return Transaction(c,{},[&](){return AcceptUpgradeBody(c);});
}
