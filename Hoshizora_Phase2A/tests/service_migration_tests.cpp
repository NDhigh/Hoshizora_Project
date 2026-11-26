#include "../src/service_migration.h"
#include "../src/settings_storage.h"
#include <bcrypt.h>
#include <cstdio>
#include <fstream>
#include <algorithm>
using namespace hoshizora::migration;
namespace fs=std::filesystem;
std::vector<unsigned char> Read(const fs::path&p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
bool Write(const fs::path&p,const std::vector<unsigned char>&v){HANDLE h=CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;DWORD n=0;bool ok=WriteFile(h,v.data(),static_cast<DWORD>(v.size()),&n,nullptr)&&n==v.size()&&FlushFileBuffers(h);CloseHandle(h);return ok;}
Digest Hash(const std::vector<unsigned char>&bytes){BCRYPT_ALG_HANDLE a{};BCRYPT_HASH_HANDLE h{};DWORD size=0,n=0;Digest out{};unsigned char result[32]{};if(BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return out;if(BCryptGetProperty(a,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&size),sizeof(size),&n,0)>=0){std::vector<unsigned char> object(size);if(BCryptCreateHash(a,&h,object.data(),size,nullptr,0,0)>=0){if(BCryptHashData(h,const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),0)>=0&&BCryptFinishHash(h,result,32,0)>=0){const char*hex="0123456789abcdef";for(size_t i=0;i<32;++i){out[2*i]=hex[result[i]>>4];out[2*i+1]=hex[result[i]&15];}}BCryptDestroyHash(h);}}BCryptCloseAlgorithmProvider(a,0);return out;}
Digest HashFile(const fs::path&p){return Hash(Read(p));}
Identity Id(const char*s){Identity i{};strncpy_s(i.data(),i.size(),s,_TRUNCATE);return i;}
struct SimulatedService {uint32_t running=1,startType=2,owners=1,protocol=7;};

class Fake final:public Backend {
    HANDLE lock_=INVALID_HANDLE_VALUE;
public:
    fs::path root;std::string fail,crash;bool failedOnce=false,isolation=true,restoreBlocked=true,foreignOwner=false;
    unsigned mutationCalls=0;bool duplicate=false,hardwareWrite=false;
    explicit Fake(fs::path r):root(std::move(r)){}
    ~Fake(){Release();}
    SimulatedService State(){auto v=Read(root/L"scm.fake");SimulatedService s{};if(v.size()==sizeof(s))memcpy(&s,v.data(),sizeof(s));return s;}
    bool SetState(const SimulatedService&s){return Write(root/L"scm.fake",{reinterpret_cast<const unsigned char*>(&s),reinterpret_cast<const unsigned char*>(&s)+sizeof(s)});}
    bool Operation(const char*name){++mutationCalls;if(fail==name&&!failedOnce){failedOnce=true;return false;}return true;}
    void After(const char*name){if(crash==name)ExitProcess(91);}
    void Create(){fs::create_directories(root);Write(root/L"runtime.bin",std::vector<unsigned char>(256,0x41));Write(root/L"candidate.bin",std::vector<unsigned char>(256,0x42));Write(root/L"dependency.bin",{1,2,3,4});rgb::DiskSettings disk{};disk.value.gpu.effect=10;disk.value.ram.effect=15;disk.value.ram.red=17;disk.value.pcb.enabled=0;disk.value.moonExtra.fan.duty=73;disk.value.moonExtra.fan.managed=1;disk.header.checksum=rgb::SettingsChecksum(&disk.value,sizeof(disk.value));Write(root/L"profile.bin",{reinterpret_cast<const unsigned char*>(&disk),reinterpret_cast<const unsigned char*>(&disk)+sizeof(disk)});SetState({});}
    Plan MakePlan(){Plan p{};p.transaction=Id("beta3-isolated-migration");p.installation=Id("LedRamGpuService");SnapshotNow(p.before);p.candidate=HashFile(root/L"candidate.bin");p.dependencies=HashFile(root/L"dependency.bin");return p;}
    bool Acquire()override{lock_=CreateFileW((root/L"migration.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);return lock_!=INVALID_HANDLE_VALUE;}
    void Release()override{if(lock_!=INVALID_HANDLE_VALUE){CloseHandle(lock_);lock_=INVALID_HANDLE_VALUE;}}
    Safety InspectSafety()override{auto s=State();return {isolation,restoreBlocked,lock_!=INVALID_HANDLE_VALUE&&!foreignOwner,s.owners};}
    bool SnapshotNow(Snapshot&out)override{auto s=State();out.runtime=HashFile(root/L"runtime.bin");out.profile=HashFile(root/L"profile.bin");out.mapping=out.profile;out.running=s.running;out.startType=s.startType;out.protocol=s.protocol;return Valid(out);}
    bool ValidateCandidate(const Plan&p)override{rgb::Settings settings{};bool migrated=false;auto bytes=Read(root/L"profile.bin");return p.installation==Id("LedRamGpuService")&&p.protocol==7&&HashFile(root/L"candidate.bin")==p.candidate&&HashFile(root/L"dependency.bin")==p.dependencies&&rgb::DecodeSettings(bytes.data(),bytes.size(),settings,migrated)&&!migrated&&Operation("validate");}
    bool Backup(const Plan&)override{if(!Operation("backup"))return false;bool ok=CopyFileW((root/L"runtime.bin").c_str(),(root/L"backup-runtime.bin").c_str(),FALSE)&&CopyFileW((root/L"profile.bin").c_str(),(root/L"backup-profile.bin").c_str(),FALSE)&&CopyFileW((root/L"scm.fake").c_str(),(root/L"backup-scm.fake").c_str(),FALSE);After("backup");return ok;}
    bool ValidateBackup(const Snapshot&s)override{auto state=Read(root/L"backup-scm.fake");SimulatedService before{};if(state.size()!=sizeof(before))return false;memcpy(&before,state.data(),sizeof(before));return before.protocol==s.protocol&&before.startType==s.startType&&before.running==s.running&&before.owners==s.running&&HashFile(root/L"backup-runtime.bin")==s.runtime&&HashFile(root/L"backup-profile.bin")==s.profile&&HashFile(root/L"backup-profile.bin")==s.mapping;}
    bool Stage(const Plan&)override{if(!Operation("stage"))return false;bool ok=CopyFileW((root/L"candidate.bin").c_str(),(root/L"staged.bin").c_str(),FALSE);After("stage");return ok;}
    bool ValidateStaged(const Plan&p)override{return HashFile(root/L"staged.bin")==p.candidate&&HashFile(root/L"dependency.bin")==p.dependencies;}
    bool StopAllOwners()override{if(!Operation("stop"))return false;auto s=State();s.running=s.owners=0;bool ok=SetState(s);After("stop");return ok;}
    bool ActivateStaged(const Plan&)override{if(!Operation("activate"))return false;if(State().owners){duplicate=true;return false;}bool ok=CopyFileW((root/L"staged.bin").c_str(),(root/L"runtime.bin").c_str(),FALSE);After("activate");return ok;}
    bool Configure(const Snapshot&s)override{if(!Operation("configure"))return false;auto current=State();current.startType=s.startType;current.protocol=s.protocol;bool ok=SetState(current);After("configure");return ok;}
    bool StartWithoutHardwareRestore()override{if(!Operation("start"))return false;auto s=State();if(!isolation||!restoreBlocked){hardwareWrite=true;return false;}if(s.owners){duplicate=true;return false;}s.running=s.owners=1;bool ok=SetState(s);After("start");return ok;}
    bool Verify(const Snapshot&expected)override{Snapshot actual{};return Operation("verify")&&SnapshotNow(actual)&&actual==expected&&State().owners==expected.running;}
    bool RestoreBackup(const Snapshot&)override{if(!Operation("restore"))return false;if(State().owners){duplicate=true;return false;}bool ok=CopyFileW((root/L"backup-runtime.bin").c_str(),(root/L"runtime.bin").c_str(),FALSE)&&CopyFileW((root/L"backup-profile.bin").c_str(),(root/L"profile.bin").c_str(),FALSE);After("restore");return ok;}
    bool Audit(const char*message)override{std::ofstream log(root/L"audit.log",std::ios::app);log<<message<<"\n";return bool(log);}
};

int checks=0,failures=0;
void Check(bool ok,const char*name){++checks;if(!ok)++failures;printf("%s %s\n",ok?"PASS":"FAIL",name);}
struct FailingJournal {FileJournal file;int failOn,calls=0;FailingJournal(const fs::path&p,int f):file(p),failOn(f){}JournalRead Load(Record&r){return file.Load(r);}bool Save(Record r){return ++calls==failOn?false:file.Save(r);}};
bool SavePlan(const fs::path&p,const Plan&plan){return Write(p,{reinterpret_cast<const unsigned char*>(&plan),reinterpret_cast<const unsigned char*>(&plan)+sizeof(plan)});}
bool LoadPlan(const fs::path&p,Plan&plan){auto b=Read(p);if(b.size()!=sizeof(plan))return false;memcpy(&plan,b.data(),sizeof(plan));return Valid(plan);}

int wmain(int argc,wchar_t**argv){
    if(argc==4&&!wcscmp(argv[1],L"--crash-child")){fs::path root=argv[2];Plan p;if(!LoadPlan(root/L"plan.bin",p))return 2;Fake api(root);api.crash=std::string(argv[3],argv[3]+wcslen(argv[3]));FileJournal journal(root);Execute(p,api,journal);return 3;}
    if(argc!=2)return 2;fs::path base=argv[1];if(!base.is_absolute()||fs::exists(base))return 2;fs::create_directories(base);
    {Fake api(base/L"success");api.Create();auto p=api.MakePlan();auto bytes=Read(api.root/L"profile.bin");FileJournal journal(api.root);auto r=Execute(p,api,journal);Check(r.outcome==Outcome::Committed,"validated stage, safe activation and postverification commit");Check(Read(api.root/L"profile.bin")==bytes,"complete v7 profile bytes including mappings and fan policy preserved");Check(!api.duplicate&&!api.hardwareWrite,"no duplicate simulated owner or hardware restoration");auto calls=api.mutationCalls;r=Execute(p,api,journal);Check(r.outcome==Outcome::Committed&&api.mutationCalls==calls+1,"repeat committed plan verifies target without mutation");auto changed=p;changed.transaction=Id("another-transaction");Check(Execute(changed,api,journal).outcome==Outcome::Blocked,"different plan cannot replace existing journal");}
    for(const char*failure:{"validate","backup","stage","stop","activate","configure","start","verify"}){Fake api(base/fs::path(failure));api.Create();auto p=api.MakePlan();FileJournal journal(api.root);api.fail=failure;auto r=Execute(p,api,journal);Snapshot now{};api.SnapshotNow(now);Check(r.outcome!=Outcome::Committed&&now==p.before,"failure leaves or restores complete original snapshot");Check(!api.duplicate&&!api.hardwareWrite,"failure path never restores hardware or overlaps owners");}
    {Fake api(base/L"stopped");api.Create();auto s=api.State();s.running=s.owners=0;api.SetState(s);auto p=api.MakePlan();FileJournal journal(api.root);Check(Execute(p,api,journal).outcome==Outcome::Committed&&api.State().running==0,"original stopped service stays stopped after migration");}
    for(int safety=0;safety<4;++safety){Fake api(base/(L"safety-"+std::to_wstring(safety)));api.Create();auto p=api.MakePlan();FileJournal journal(api.root);if(safety==0)api.isolation=false;if(safety==1)api.restoreBlocked=false;if(safety==2)api.foreignOwner=true;if(safety==3){auto s=api.State();s.owners=2;api.SetState(s);}Check(Execute(p,api,journal).outcome==Outcome::Blocked&&api.mutationCalls==0,"isolation, restore suppression and exclusive ownership gate all activity");}
    {Fake api(base/L"lock");api.Create();auto p=api.MakePlan();Fake other(api.root);FileJournal journal(api.root);Check(other.Acquire()&&Execute(p,api,journal).outcome==Outcome::Blocked,"concurrent migration lock prevents second activator");other.Release();}
    {Fake api(base/L"changed-profile");api.Create();auto p=api.MakePlan();Write(api.root/L"profile.bin",{5,6,7});FileJournal journal(api.root);Check(Execute(p,api,journal).outcome==Outcome::Blocked,"changed or invalid profile blocks preflight");}
    {Fake api(base/L"changed-dependency");api.Create();auto p=api.MakePlan();Write(api.root/L"dependency.bin",{9});FileJournal journal(api.root);Check(Execute(p,api,journal).outcome==Outcome::Blocked,"dependency checksum mismatch blocks preflight");}
    {Fake api(base/L"protocol");api.Create();auto p=api.MakePlan();p.protocol=8;FileJournal journal(api.root);Check(Execute(p,api,journal).outcome==Outcome::Blocked&&api.mutationCalls==0,"protocol upgrade without v7 compatibility rejected");}
    for(int bad=0;bad<3;++bad){Fake api(base/(L"journal-"+std::to_wstring(bad)));api.Create();auto p=api.MakePlan();FileJournal journal(api.root);Record record{};record.plan=p;record.checksum=Checksum(record);if(bad==0)record.magic=0;if(bad==1)record.version=99;if(bad==2)record.plan.before.profile[0]='f';Write(journal.Path(),{reinterpret_cast<const unsigned char*>(&record),reinterpret_cast<const unsigned char*>(&record)+sizeof(record)});Check(Execute(p,api,journal).outcome==Outcome::Blocked&&api.mutationCalls==0,"corrupt or future journal fails closed");}
    {Fake api(base/L"backup-damaged");api.Create();auto p=api.MakePlan();api.Backup(p);api.Stage(p);Record r{};r.plan=p;r.phase=Phase::ActivationIntent;FileJournal journal(api.root);journal.Save(r);Write(api.root/L"backup-profile.bin",{1});Check(Execute(p,api,journal).outcome==Outcome::Blocked,"interrupted migration refuses damaged backup");}
    {Fake api(base/L"rollback-retry");api.Create();auto p=api.MakePlan();api.Backup(p);api.Stage(p);api.StopAllOwners();api.ActivateStaged(p);Record r{};r.plan=p;r.phase=Phase::ActivationIntent;FileJournal journal(api.root);journal.Save(r);api.fail="restore";Check(Execute(p,api,journal).outcome==Outcome::Failed,"rollback failure retains journal for retry");Check(Execute(p,api,journal).outcome==Outcome::RolledBack,"rollback retry recovers original state idempotently");Check(Execute(p,api,journal).outcome==Outcome::RolledBack,"completed rollback revalidates original state");}
    for(int save=1;save<=5;++save){Fake api(base/(L"journal-write-"+std::to_wstring(save)));api.Create();auto p=api.MakePlan();FailingJournal journal(api.root,save);Check(Execute(p,api,journal).outcome==Outcome::Failed,"journal flush/publish failure never reports committed");Snapshot now{};api.SnapshotNow(now);Check(save==5||now==p.before,"failed journal before activation leaves source intact");auto next=Execute(p,api,journal);api.SnapshotNow(now);Check((save==1&&next.outcome==Outcome::Committed)||(save>1&&next.outcome==Outcome::RolledBack&&now==p.before),"retry uses last durable journal and safely commits or rolls back");}
    {Fake api(base/L"journal-hardlink");api.Create();auto p=api.MakePlan();FileJournal journal(api.root);Record r{};r.plan=p;Check(journal.Save(r)&&CreateHardLinkW((api.root/L"journal-link").c_str(),journal.Path().c_str(),nullptr),"hardlink fixture is created in isolated sandbox");Check(Execute(p,api,journal).outcome==Outcome::Blocked&&!journal.Save(r),"journal read and replacement reject multiply linked files");}
    {Fake api(base/L"aborted-drift");api.Create();auto p=api.MakePlan();FileJournal journal(api.root);Record r{};r.plan=p;r.phase=Phase::Aborted;journal.Save(r);Write(api.root/L"runtime.bin",{5});Check(Execute(p,api,journal).outcome==Outcome::Blocked&&Read(api.root/L"runtime.bin")==std::vector<unsigned char>{5},"aborted transaction detects external drift without overwriting it");}
    for(Phase phase:{Phase::Prepared,Phase::BackedUp,Phase::Staged}){
        Fake api(base/(L"preactivation-drift-"+std::to_wstring(static_cast<uint32_t>(phase))));api.Create();auto p=api.MakePlan();FileJournal journal(api.root);Record r{};r.plan=p;r.phase=phase;journal.Save(r);
        Write(api.root/L"runtime.bin",{7,8,9});auto result=Execute(p,api,journal);Record retained{};
        Check(result.outcome==Outcome::Blocked&&Read(api.root/L"runtime.bin")==std::vector<unsigned char>({7,8,9}),"preactivation recovery blocks source drift without reporting original restored");
        Check(journal.Load(retained)==JournalRead::Valid&&retained.phase==phase,"preactivation source drift retains original recovery phase for investigation");
    }
    wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
    for(const wchar_t*point:{L"backup",L"stage",L"stop",L"activate",L"configure",L"start"}){
        Fake api(base/(std::wstring(L"crash-")+point));api.Create();auto p=api.MakePlan();SavePlan(api.root/L"plan.bin",p);std::wstring command=L"\""+std::wstring(exe)+L"\" --crash-child \""+api.root.wstring()+L"\" "+point;
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};bool spawned=CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,api.root.c_str(),&si,&pi)!=FALSE;bool exited=false;DWORD code=0;
        if(spawned){CloseHandle(pi.hThread);exited=WaitForSingleObject(pi.hProcess,5000)==WAIT_OBJECT_0;if(!exited)TerminateProcess(pi.hProcess,98);GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);}
        Check(spawned&&exited&&code==91,"real child process terminates at configured transaction boundary");FileJournal journal(api.root);auto result=Execute(p,api,journal);Snapshot now{};api.SnapshotNow(now);Check(result.outcome==Outcome::RolledBack&&now==p.before,"new orchestrator invocation recovers after actual child process exit");
    }
    printf("Service migration: %d checks, %d failures. Isolated filesystem/process integration + fake service/ownership; NO real SCM, service, vendor or hardware calls.\n",checks,failures);return failures?1:0;
}
