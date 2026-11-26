#pragma once
// Journaled migration orchestration for an explicitly isolated backend.
// No SCM, vendor, USB, HID or production path adapter is supplied by this beta.
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <filesystem>
#include <type_traits>

namespace hoshizora::migration {
using Digest=std::array<char,65>;
using Identity=std::array<char,64>;
inline bool DigestValid(const Digest& d){if(d[64])return false;for(size_t i=0;i<64;++i)if(!((d[i]>='0'&&d[i]<='9')||(d[i]>='a'&&d[i]<='f')))return false;return true;}
inline bool IdentityValid(const Identity&id){size_t n=0;for(char c:id){if(!c)return n>0;if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;++n;}return false;}
struct Snapshot {
    Digest runtime{},profile{},mapping{};
    uint32_t protocol=7,startType=3,running=0;
};
inline bool operator==(const Snapshot&a,const Snapshot&b){return a.runtime==b.runtime&&a.profile==b.profile&&a.mapping==b.mapping&&a.protocol==b.protocol&&a.startType==b.startType&&a.running==b.running;}
inline bool Valid(const Snapshot&s){return DigestValid(s.runtime)&&DigestValid(s.profile)&&DigestValid(s.mapping)&&s.protocol==7&&(s.startType==2||s.startType==3||s.startType==4)&&s.running<=1;}
struct Plan {
    Identity transaction{},installation{};
    Snapshot before{};
    Digest candidate{},dependencies{};
    uint32_t protocol=7;
};
inline bool Valid(const Plan&p){return IdentityValid(p.transaction)&&IdentityValid(p.installation)&&Valid(p.before)&&DigestValid(p.candidate)&&DigestValid(p.dependencies)&&p.protocol==7;}
inline bool SamePlan(const Plan&a,const Plan&b){return a.transaction==b.transaction&&a.installation==b.installation&&a.before==b.before&&a.candidate==b.candidate&&a.dependencies==b.dependencies&&a.protocol==b.protocol;}
struct Safety {
    bool isolated=false,hardwareRestoreBlocked=false,exclusive=false;
    uint32_t activeOwners=0;
};
enum class Phase:uint32_t { Prepared=1,BackedUp,Staged,ActivationIntent,Committed,Aborted,Restored };
enum class Outcome { Committed,RolledBack,Blocked,Failed };
struct Result {Outcome outcome=Outcome::Blocked;const char* detail="Migration was not attempted.";};
struct Record {uint32_t magic=0x334d5348,version=1;Plan plan{};Phase phase=Phase::Prepared;uint32_t checksum=0;};
static_assert(std::is_trivially_copyable_v<Record>);
inline uint32_t Checksum(const Record&r){
    uint32_t value=2166136261u;auto bytes=[&](const void*p,size_t size){for(size_t i=0;i<size;++i){value^=static_cast<const uint8_t*>(p)[i];value*=16777619u;}};
    auto number=[&](uint32_t n){for(int i=0;i<4;++i){const uint8_t b=static_cast<uint8_t>(n>>(i*8));bytes(&b,1);}};
    number(r.magic);number(r.version);bytes(r.plan.transaction.data(),64);bytes(r.plan.installation.data(),64);
    for(const auto*d:{&r.plan.before.runtime,&r.plan.before.profile,&r.plan.before.mapping,&r.plan.candidate,&r.plan.dependencies})bytes(d->data(),d->size());
    number(r.plan.before.protocol);number(r.plan.before.startType);number(r.plan.before.running);number(r.plan.protocol);number(static_cast<uint32_t>(r.phase));return value;
}
inline bool Valid(const Record&r){return r.magic==0x334d5348&&r.version==1&&Valid(r.plan)&&static_cast<uint32_t>(r.phase)>=1&&static_cast<uint32_t>(r.phase)<=7&&r.checksum==Checksum(r);}
enum class JournalRead {Missing,Valid,Invalid};

// File store is deliberately limited to an existing local test directory.
// Its checksum detects partial/corrupt writes; it is not an authenticity signature.
class FileJournal {
    std::filesystem::path root_;
    static bool Safe(const std::filesystem::path&p){
        if(!p.is_absolute()||p.wstring().rfind(L"\\\\",0)==0)return false;
        std::filesystem::path current;
        for(const auto&part:p){if(part==L".."||part==L".")return false;current/=part;DWORD a=GetFileAttributesW(current.c_str());if(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT))return false;}
        return true;
    }
    static bool Private(HANDLE h){BY_HANDLE_FILE_INFORMATION i{};return GetFileInformationByHandle(h,&i)&&i.nNumberOfLinks==1&&!(i.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));}
    bool RootReady()const{DWORD a=GetFileAttributesW(root_.c_str());return Safe(root_)&&a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY);}
public:
    explicit FileJournal(std::filesystem::path root):root_(std::move(root)){}
    std::filesystem::path Path()const{return root_/L"migration.journal";}
    JournalRead Load(Record&out)const{
        if(!RootReady()||!Safe(Path()))return JournalRead::Invalid;
        HANDLE h=CreateFileW(Path().c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(h==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND?JournalRead::Missing:JournalRead::Invalid;
        LARGE_INTEGER size{};DWORD n=0;bool ok=Private(h)&&GetFileSizeEx(h,&size)&&size.QuadPart==static_cast<LONGLONG>(sizeof(Record))&&ReadFile(h,&out,sizeof(out),&n,nullptr)&&n==sizeof(out);CloseHandle(h);
        return ok&&Valid(out)?JournalRead::Valid:JournalRead::Invalid;
    }
    bool Save(Record r){
        if(!RootReady()||!Safe(Path()))return false;r.checksum=Checksum(r);if(!Valid(r))return false;
        HANDLE guard=CreateFileW(Path().c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(guard!=INVALID_HANDLE_VALUE){bool ok=Private(guard);CloseHandle(guard);if(!ok)return false;}else if(GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
        const auto temporary=root_/(L"migration.stage-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        HANDLE h=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;
        DWORD n=0;bool ok=WriteFile(h,&r,sizeof(r),&n,nullptr)&&n==sizeof(r)&&FlushFileBuffers(h);CloseHandle(h);
        if(ok)ok=MoveFileExW(temporary.c_str(),Path().c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
        if(!ok)DeleteFileW(temporary.c_str());return ok;
    }
};

// Every method must be bounded and idempotent. The backend owns the migration
// lock for the complete call. It must attest isolation and suppress all hardware
// restoration, including rollback starts; current live service cannot do this.
struct Backend {
    virtual ~Backend()=default;
    virtual bool Acquire()=0;
    virtual void Release()=0;
    virtual Safety InspectSafety()=0;
    virtual bool SnapshotNow(Snapshot&)=0;
    virtual bool ValidateCandidate(const Plan&)=0;
    virtual bool Backup(const Plan&)=0;
    virtual bool ValidateBackup(const Snapshot&)=0;
    virtual bool Stage(const Plan&)=0;
    virtual bool ValidateStaged(const Plan&)=0;
    virtual bool StopAllOwners()=0;
    virtual bool ActivateStaged(const Plan&)=0;
    virtual bool Configure(const Snapshot&)=0;
    virtual bool StartWithoutHardwareRestore()=0;
    virtual bool Verify(const Snapshot&)=0;
    virtual bool RestoreBackup(const Snapshot&)=0;
    virtual bool Audit(const char*)=0;
};
inline bool SafeToAct(Backend&api){auto s=api.InspectSafety();return s.isolated&&s.hardwareRestoreBlocked&&s.exclusive&&s.activeOwners<=1;}
inline Snapshot Target(const Plan&p){auto out=p.before;out.runtime=p.candidate;out.protocol=p.protocol;return out;}

template<class Journal> Result RecoverLocked(Backend&api,Journal&journal,Record&record){
    if(!SafeToAct(api))return {Outcome::Blocked,"Isolation, restore suppression or ownership was not verified."};
    if(record.phase==Phase::Committed)return api.Verify(Target(record.plan))?Result{Outcome::Committed,"Already committed; target verified without writes."}:Result{Outcome::Blocked,"Committed installation no longer matches its journal."};
    if(record.phase==Phase::Restored)return api.Verify(record.plan.before)?Result{Outcome::RolledBack,"Prior rollback verified without writes."}:Result{Outcome::Blocked,"Restored installation no longer matches its journal."};
    if(record.phase==Phase::Aborted)return api.Verify(record.plan.before)?Result{Outcome::RolledBack,"Pre-activation abort verified; no active files were replaced."}:Result{Outcome::Blocked,"Source changed after abort; no automatic overwrite attempted."};
    if(static_cast<uint32_t>(record.phase)<static_cast<uint32_t>(Phase::ActivationIntent)){
        // Backup/stage files are retained as evidence; active runtime was untouched.
        // A separate process may have changed the source after interruption. An
        // untouched transaction is not proof that the original state still exists.
        if(!api.Verify(record.plan.before))return {Outcome::Blocked,"Source drifted before activation; original journal retained without overwrite."};
        record.phase=Phase::Aborted;
        return journal.Save(record)&&api.Audit("ABORT before activation; active runtime untouched")?Result{Outcome::RolledBack,"Pre-activation transaction aborted safely."}:Result{Outcome::Failed,"Cannot record pre-activation abort; journal retained."};
    }
    if(!api.ValidateBackup(record.plan.before)||!api.Audit("ROLLBACK intent"))return {Outcome::Blocked,"Validated backup or audit unavailable; automatic rollback blocked."};
    if(!api.StopAllOwners())return {Outcome::Failed,"Rollback could not quiesce owners; no backup activation attempted."};
    if(!SafeToAct(api)||api.InspectSafety().activeOwners!=0)return {Outcome::Blocked,"Rollback requires zero active owners and restore suppression."};
    if(!api.RestoreBackup(record.plan.before)||!api.Configure(record.plan.before))return {Outcome::Failed,"Rollback restore failed; journal and backup retained for retry."};
    if(record.plan.before.running&&(!SafeToAct(api)||!api.StartWithoutHardwareRestore()))return {Outcome::Failed,"Rollback safe start failed; journal retained."};
    if(!api.Verify(record.plan.before))return {Outcome::Failed,"Rollback verification failed; journal retained."};
    record.phase=Phase::Restored;
    return journal.Save(record)&&api.Audit("ROLLBACK verified")?Result{Outcome::RolledBack,"Original bytes and service state restored in isolation."}:Result{Outcome::Failed,"Rollback restored state but final journal/audit failed; retry verifies it."};
}

template<class Journal> Result Execute(const Plan&plan,Backend&api,Journal&journal){
    if(!Valid(plan))return {Outcome::Blocked,"Invalid plan, digest, identity or incompatible v7 protocol."};
    if(!api.Acquire())return {Outcome::Blocked,"Another migration or controller owner holds the exclusive lock."};
    struct Unlock{Backend&api;~Unlock(){api.Release();}}unlock{api};
    if(!SafeToAct(api))return {Outcome::Blocked,"Migration requires an isolated backend with hardware restoration blocked."};
    Record record{};const auto read=journal.Load(record);
    if(read==JournalRead::Invalid)return {Outcome::Blocked,"Journal is corrupt, newer, inaccessible or unsafe; no activation attempted."};
    if(read==JournalRead::Valid){if(!SamePlan(record.plan,plan))return {Outcome::Blocked,"Existing journal belongs to another plan; do not overwrite it."};return RecoverLocked(api,journal,record);}
    Snapshot before{};
    if(!api.SnapshotNow(before)||!(before==plan.before)||!api.ValidateCandidate(plan)||!api.Audit("PREFLIGHT validated"))return {Outcome::Blocked,"Source snapshot, dependencies, protocol or candidate validation failed."};
    record.plan=plan;record.phase=Phase::Prepared;if(!journal.Save(record))return {Outcome::Failed,"Cannot persist migration intent; source untouched."};
    auto failed=[&](){return RecoverLocked(api,journal,record);};
    if(!api.Backup(plan)||!api.ValidateBackup(plan.before))return failed();
    record.phase=Phase::BackedUp;if(!journal.Save(record))return {Outcome::Failed,"Backup completed; journal not advanced. Source untouched."};
    if(!api.Stage(plan)||!api.ValidateStaged(plan))return failed();
    record.phase=Phase::Staged;if(!journal.Save(record))return {Outcome::Failed,"Stage completed; journal not advanced. Source untouched."};
    Snapshot recheck{};
    if(!SafeToAct(api)||!api.SnapshotNow(recheck)||!(recheck==plan.before)||!api.ValidateStaged(plan)||!api.ValidateBackup(plan.before))return failed();
    // Persist intent before stopping or replacing anything. Recovery must assume
    // activation happened even if process death prevents an after-write marker.
    record.phase=Phase::ActivationIntent;if(!journal.Save(record)||!api.Audit("ACTIVATION intent"))return {Outcome::Failed,"Activation intent not durable; retry reads journal before acting."};
    if(!api.StopAllOwners()||!SafeToAct(api)||api.InspectSafety().activeOwners!=0)return failed();
    if(!api.ActivateStaged(plan)||!api.Configure(Target(plan)))return failed();
    if(plan.before.running&&(!SafeToAct(api)||!api.StartWithoutHardwareRestore()))return failed();
    if(!api.Verify(Target(plan)))return failed();
    record.phase=Phase::Committed;
    if(!journal.Save(record)||!api.Audit("COMMIT verified"))return {Outcome::Failed,"Target verified but completion journal/audit failed; recovery is required."};
    return {Outcome::Committed,"Migration committed and verified in the isolated backend."};
}
} // namespace hoshizora::migration
