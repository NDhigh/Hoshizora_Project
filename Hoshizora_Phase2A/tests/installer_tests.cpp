#include "../installer/setup_core.h"
#include <cstdio>
using namespace hoshizora::setup;
struct ProgressProbe {fs::path root;unsigned calls=0,last=0,total=0;bool monotonic=true,filesExist=true,complete=false;};
void ProbeInstallProgress(void*user,const wchar_t*phase,const wchar_t*file,unsigned done,unsigned total){
 auto&p=*static_cast<ProgressProbe*>(user);++p.calls;p.monotonic&=done>=p.last&&done<=total;p.last=done;p.total=total;
 if(!wcscmp(phase,L"Installed"))p.filesExist&=!FileHash(p.root/file).empty();
 if(!wcscmp(phase,L"Installation complete")){std::vector<Payload> manifest;p.complete=ParseManifest(p.root,manifest)&&done==total;}
}
void ThrowInstallProgress(void*,const wchar_t*,const wchar_t*,unsigned,unsigned){throw 1;}
int wmain(int argc,wchar_t**argv){
 if(argc!=2)return 2;fs::path sandbox=argv[1];if(!SafeExistingPath(sandbox)||Exists(sandbox))return 2;
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);int checks=0,failed=0;
 auto check=[&](bool ok,const char*name){++checks;if(!ok)++failed;std::printf("%s %s\n",ok?"PASS":"FAIL",name);};
 Context c;c.root=sandbox/L"Ứng dụng Hoshizora"/L"Custom path";c.programs=sandbox/L"programs";c.desktop=sandbox/L"desktop";c.registryKey=L"Software\\HoshizoraInstallerTest-"+std::to_wstring(GetCurrentProcessId());c.desktopShortcut=true;
 auto payload=[](unsigned char value){std::vector<Payload> p;for(auto name:{L"Hoshizora.exe",L"Uninstall.exe",L"DEPLOYMENT.txt"}){std::vector<unsigned char>b(64,value);p.push_back({name,b,Hash(b)});}return p;};
 auto a=payload(0x41),b=payload(0x42);std::wstring why;
 Context observed=c;observed.root=sandbox/L"observed";observed.registerWindows=false;ProgressProbe progress{observed.root};observed.progressUser=&progress;observed.progress=ProbeInstallProgress;
 check(Install(observed,a).ok&&progress.calls>0&&progress.monotonic&&progress.filesExist&&progress.complete&&progress.last==progress.total,"progress is monotonic and names committed files before reporting completion");check(Uninstall(observed).ok,"observed install fixture cleanup");
 observed.root=sandbox/L"observer-throws";observed.progress=ThrowInstallProgress;check(Install(observed,a).ok&&Uninstall(observed).ok,"progress callback exceptions cannot change transaction success or recovery");
 fs::path normalized;check(NormalizeInstallRoot(c.root.wstring()+L"\\",normalized,why)&&SamePath(normalized,c.root),"custom local path with Unicode and spaces normalized");
 for(const auto*badPath:{L"C:\\",L"C:relative",L"..\\relative",L"\\\\server\\share\\app",L"\\\\?\\C:\\app",L"C:\\Apps\\..\\other",L"C:\\Apps\\CON.txt",L"C:\\Apps\\LPT1",L"C:\\Apps\\folder.",L"C:\\Apps\\folder ",L"C:\\Apps\\app:stream",L"C:\\Apps\\bad?name",L"C:\\Apps\\\\app"})check(!NormalizeInstallRoot(badPath,normalized,why),"unsafe or ambiguous destination rejected");
 Context selected=c;bool existing=false;check(ResolveSetupLocation(selected,existing,why)&&!existing&&SamePath(selected.root,c.root),"fresh setup keeps chosen custom destination");
 Context repair=c;repair.root=sandbox/L"orphan"/L"Hoshizora";repair.programs=sandbox/L"repair programs";repair.desktop=sandbox/L"repair desktop";repair.registryKey+=L"-repair";
 check(Register(repair),"create isolated registered missing-folder fixture");Context probe=repair;probe.root=sandbox/L"wrong default";
 check(ResolveSetupLocation(probe,existing,why)&&existing&&probe.missingRegisteredInstall&&SamePath(probe.root,repair.root)&&!Exists(repair.root),"read-only resolution offers repair at actual registered missing path");
 MakeDirectory(repair.root);probe=repair;check(ResolveSetupLocation(probe,existing,why)&&probe.missingRegisteredInstall,"empty registered folder can be repaired");
 probe.injectRegistrationFailure=1;check(!Install(probe,a).ok&&!Exists(repair.root/MarkerName),"repair registration failure rolls files back");bool repairRegistered=false;check(RegisteredOwner(repair,repairRegistered)&&repairRegistered,"failed repair preserves orphan registration for retry");
 WriteText(repair.root/L"unknown.txt","keep original");probe=repair;probe.root=sandbox/L"wrong default";check(!ResolveSetupLocation(probe,existing,why)&&SamePath(probe.root,repair.root)&&!probe.missingRegisteredInstall,"populated invalid-manifest folder blocks repair but displays the correct path");
 check(!Install(probe,a).ok&&FileHash(repair.root/L"unknown.txt")==Hash(std::vector<unsigned char>{'k','e','e','p',' ','o','r','i','g','i','n','a','l'}),"unexpected data remains protected from repair");RemoveOwnedFile(repair.root/L"unknown.txt");
 probe=repair;check(ResolveSetupLocation(probe,existing,why)&&probe.missingRegisteredInstall&&Install(probe,a).ok,"explicit repair succeeds after safe retry");
 probe.root=sandbox/L"wrong default";check(ResolveSetupLocation(probe,existing,why)&&!probe.missingRegisteredInstall&&SamePath(probe.root,repair.root),"repaired installation rediscovers as normal registered installation");check(Uninstall(repair).ok,"repair fixture cleanup leaves production registration alone");
 // Choosing a previous beta's root offers side-by-side installation without
 // adopting its files or registration. Proposal never writes a directory.
 Context prior=c;prior.root=sandbox/L"Version conflict"/L"Hoshizora";prior.programs=sandbox/L"prior programs";prior.desktop=sandbox/L"prior desktop";prior.registryKey+=L"-prior";
 check(Install(prior,a).ok,"prepare isolated prior-beta installation");
 auto priorManifest=Manifest(a);priorManifest.replace(priorManifest.find("version="),std::string("version=").size()+Utf8(Version).size(),"version=0.2.0-beta.5");WriteText(prior.root/MarkerName,priorManifest);
 Context next=prior;next.programs=sandbox/L"next programs";next.desktop=sandbox/L"next desktop";next.registryKey=c.registryKey+L"-next";
 SeparateDestination alternative;auto priorHash=FileHash(prior.root/MarkerName);
 check(ProposeSeparateInstallation(next,alternative,why)==SeparateChoice::Offer&&alternative.version==L"0.2.0-beta.5"&&SamePath(alternative.proposed,prior.root.parent_path()/L"Hoshizora Beta 10"/L"Hoshizora"),"foreign manifest proposes Beta 10 child under chosen parent");
 check(!Exists(alternative.proposed.parent_path())&&FileHash(prior.root/MarkerName)==priorHash,"proposal preserves foreign files and creates no destination");
 check(!Preflight(next,b,why),"direct overwrite of another beta is still refused");
 auto firstProposal=alternative.proposed;MakeDirectory(firstProposal);WriteText(firstProposal/L"owner.txt","keep");
 check(ProposeSeparateInstallation(next,alternative,why)==SeparateChoice::Offer&&SamePath(alternative.proposed,prior.root.parent_path()/L"Hoshizora Beta 10 (2)"/L"Hoshizora"),"occupied alternative is skipped without overwriting data");
 next.root=alternative.proposed;check(Install(next,b).ok&&FileHash(prior.root/MarkerName)==priorHash&&FileHash(prior.root/L"Hoshizora.exe")==a[0].sha256,"separate install succeeds and leaves prior files intact");
 bool priorRegistered=false;check(RegisteredOwner(prior,priorRegistered)&&priorRegistered,"separate install preserves prior registry ownership");
 check(ProposeSeparateInstallation(next,alternative,why)==SeparateChoice::NotNeeded,"current registered upgrade does not change destination");
 check(Uninstall(next).ok&&FileHash(prior.root/MarkerName)==priorHash,"separate uninstall preserves prior version");
 check(Uninstall(prior).ok,"private prior-beta fixture cleanup");
 // Every fresh selection is a parent; its data stays outside the managed child.
 const auto parent=sandbox/L"Existing project";MakeDirectory(parent);WriteText(parent/L"preserve.txt","owner data");const auto sentinelHash=FileHash(parent/L"preserve.txt");
 fs::path choice;check(SelectInstallDestination(parent.wstring(),choice,why)==DestinationChoice::Ready&&SamePath(choice,parent/L"Hoshizora")&&!Exists(choice),"populated parent maps to Hoshizora child without creating it");
 check(FileHash(parent/L"preserve.txt")==sentinelHash,"destination preview preserves parent files");
 check(SelectInstallDestination(parent.wstring(),normalized,why)==DestinationChoice::Ready&&SamePath(normalized,choice),"repeated parent selection never appends another child");
 const auto emptyParent=sandbox/L"Empty parent";MakeDirectory(emptyParent);check(SelectInstallDestination(emptyParent.wstring(),normalized,why)==DestinationChoice::Ready&&SamePath(normalized,emptyParent/L"Hoshizora"),"empty parent also receives Hoshizora child");
 const auto missingParent=sandbox/L"New parent";check(SelectInstallDestination(missingParent.wstring(),normalized,why)==DestinationChoice::Ready&&SamePath(normalized,missingParent/L"Hoshizora")&&!Exists(missingParent),"missing parent preview does not create directories");
 MakeDirectory(choice);check(SelectInstallDestination(parent.wstring(),normalized,why)==DestinationChoice::Ready&&SamePath(normalized,choice),"existing empty Hoshizora child is reused");
 WriteText(choice/L"other.txt","occupied");check(SelectInstallDestination(parent.wstring(),normalized,why)==DestinationChoice::Ready&&FileHash(parent/L"preserve.txt")==sentinelHash,"occupied child preview is read-only; install validation remains separate");
 check(SelectInstallDestination(L"..\\outside",normalized,why)==DestinationChoice::Blocked,"relative parent remains blocked");
 Context nested=c;nested.root=emptyParent/L"Hoshizora";nested.programs=sandbox/L"nested programs";nested.desktop=sandbox/L"nested desktop";nested.registryKey+=L"-nested";
 check(Install(nested,a).ok&&Exists(nested.root/L"Hoshizora.exe")&&!Exists(emptyParent/L"Hoshizora.exe"),"actual install writes payload only inside Hoshizora child");
 check(Uninstall(nested).ok&&FileHash(parent/L"preserve.txt")==sentinelHash,"isolated removal leaves parent data unchanged");
 Context duplicate=c;duplicate.root=sandbox/L"Duplicate parent"/L"Hoshizora";duplicate.programs=sandbox/L"duplicate programs";duplicate.desktop=sandbox/L"duplicate desktop";duplicate.registryKey+=L"-duplicate";MakeDirectory(duplicate.root);
 for(const auto&p:a)Write(duplicate.root/p.name,p.bytes);WriteText(duplicate.root/L"user-data.txt","do not overwrite");auto userHash=FileHash(duplicate.root/L"user-data.txt");
 check(IdenticalUnregisteredCopy(duplicate.root,a),"duplicate copy is recognized only by complete expected file hashes");
 bool duplicateRegistered=false;check(!Install(duplicate,a).ok&&!Exists(duplicate.root/MarkerName)&&RegisteredOwner(duplicate,duplicateRegistered)&&!duplicateRegistered,"cancel or absent overwrite confirmation performs no adoption or file writes");
 duplicate.confirmedIdenticalOverwrite=true;WriteText(duplicate.root/L"Hoshizora.exe","changed after confirmation");check(!Install(duplicate,a).ok&&!Exists(duplicate.root/MarkerName),"files changed after confirmation reject overwrite");Write(duplicate.root/L"Hoshizora.exe",a[0].bytes);
 duplicate.injectRegistrationFailure=1;check(!Install(duplicate,a).ok&&FileHash(duplicate.root/L"Hoshizora.exe")==a[0].sha256&&!Exists(duplicate.root/MarkerName)&&FileHash(duplicate.root/L"user-data.txt")==userHash,"failed duplicate registration restores original unregistered files");duplicate.injectRegistrationFailure=-1;
 check(Install(duplicate,a).ok&&Exists(duplicate.root/MarkerName)&&FileHash(duplicate.root/L"user-data.txt")==userHash,"confirmed identical copy installs without changing unrelated user data");
 check(Uninstall(duplicate).ok&&FileHash(duplicate.root/L"user-data.txt")==userHash,"confirmed copy uninstall preserves unrelated user data");
 Context arbitrary=c;arbitrary.root=sandbox/L"Other data";arbitrary.registryKey+=L"-arbitrary";arbitrary.confirmedIdenticalOverwrite=true;MakeDirectory(arbitrary.root);WriteText(arbitrary.root/L"Hoshizora.exe","unrelated");check(!Install(arbitrary,a).ok&&FileHash(arbitrary.root/L"Hoshizora.exe")==Hash(std::vector<unsigned char>{'u','n','r','e','l','a','t','e','d'}),"confirmation cannot bypass arbitrary unowned file protection");
 Context unknownRecovery=c;unknownRecovery.root=sandbox/L"unknown recovery";unknownRecovery.registerWindows=false;MakeDirectory(JournalDir(unknownRecovery));WriteText(JournalDir(unknownRecovery)/L"snapshot.bin","unrelated owner file");const auto unknownJournal=FileHash(JournalDir(unknownRecovery)/L"snapshot.bin");
 check(!RecoverTransaction(unknownRecovery).ok&&FileHash(JournalDir(unknownRecovery)/L"snapshot.bin")==unknownJournal,"incomplete unrecognized recovery data is preserved rather than deleted");
 Context foreignRecovery=unknownRecovery;foreignRecovery.root=sandbox/L"foreign context recovery";MakeDirectory(foreignRecovery.root);RecoverySnapshot pending;check(SaveSnapshot(foreignRecovery,a,pending),"prepare incomplete context-bound recovery fixture");RemoveOwnedFile(JournalDir(foreignRecovery)/L"ready");auto wrongRecovery=foreignRecovery;wrongRecovery.registryKey+=L"-other";
 check(!RecoverTransaction(wrongRecovery).ok&&Exists(JournalDir(foreignRecovery)/L"snapshot.bin"),"incomplete recovery cannot be claimed by another registration namespace");check(RecoverTransaction(foreignRecovery).ok&&!Exists(JournalDir(foreignRecovery)),"matching incomplete preparation can be cleaned without changing app files");
 check(Hash({})=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","SHA256 known empty vector");
 auto bad=a;bad[0].name=L"..\\outside.exe";check(!Preflight(c,bad,why),"payload traversal denied");bad=a;bad[0].sha256[0]='f';check(!Preflight(c,bad,why),"payload digest mismatch denied");
 check(Install(c,a).ok,"fresh install real Win32 file transaction");
 check(FileHash(c.root/L"Hoshizora.exe")==a[0].sha256,"installed bytes match");bool present=false;check(RegisteredOwner(c,present)&&present,"isolated HKCU registration");
 selected=c;selected.root=sandbox/L"wrong default";check(ResolveSetupLocation(selected,existing,why)&&existing&&SamePath(selected.root,c.root),"setup reopens installed custom location from registry");
 HKEY key{};check(RegOpenKeyExW(HKEY_CURRENT_USER,c.registryKey.c_str(),0,KEY_SET_VALUE,&key)==ERROR_SUCCESS,"open isolated registration for validation fixtures");
 if(key){RegistryString(key,L"InstallLocation",c.root.wstring()+L"\\");check(RegisteredOwner(c,present)&&present,"registered trailing separator resolves to same folder");RegistryString(key,L"InstallLocation",L"\\\\server\\share\\app");selected=c;check(!ResolveSetupLocation(selected,existing,why),"invalid registered destination blocks instead of falling back");RegistryString(key,L"InstallLocation",c.root.wstring());RegCloseKey(key);}
 Context second=c;second.root=sandbox/L"second install";check(!Install(second,a).ok&&!Exists(second.root),"second destination rejected while application already registered");
 Context removal=c;removal.root=sandbox/L"wrong default";check(ValidateRemovalTarget(removal,c.root/L"Uninstall.exe",false,why)&&SamePath(removal.root,c.root),"installed uninstaller resolves and verifies custom folder");
 const auto helper=sandbox/L"temporary helper.exe";check(CopyFileW((c.root/L"Uninstall.exe").c_str(),helper.c_str(),TRUE)!=FALSE&&ValidateRemovalTarget(removal,helper,true,why),"temporary helper matches registered target and installed uninstaller bytes");
 check(!ValidateRemovalTarget(removal,helper,false,why),"ordinary uninstaller cannot target another module folder");WriteText(helper,"wrong bytes");check(!ValidateRemovalTarget(removal,helper,true,why),"mismatched temporary helper is rejected");RemoveOwnedFile(helper);
 Context missing=removal;missing.registryKey+=L"-missing";check(!ValidateRemovalTarget(missing,c.root/L"Uninstall.exe",true,why),"uninstaller does not trust a path without registered ownership");
 check(ValidateRemovalTarget(missing,c.root/L"Uninstall.exe",false,why)&&missing.unregisteredRemoval&&SamePath(missing.root,c.root),"installed orphan validates complete manifest and exact local executable without registration");
 check(!ValidateRemovalTarget(missing,c.root/L"Uninstall.exe",true,why,sandbox/L"wrong helper root"),"orphan helper cannot select an unrelated installation root");
 auto intactManifest=Manifest(a);WriteText(c.root/L"Hoshizora.exe","modified orphan");
 check(!ValidateRemovalTarget(missing,c.root/L"Uninstall.exe",false,why),"orphan removal rejects modified application bytes");Write(c.root/L"Hoshizora.exe",a[0].bytes);
 auto foreignManifest=intactManifest;foreignManifest.replace(foreignManifest.find(Utf8(Version)),Utf8(Version).size(),"0.2.0-beta.5");WriteText(c.root/MarkerName,foreignManifest);
 check(!ValidateRemovalTarget(missing,c.root/L"Uninstall.exe",false,why),"orphan removal cannot claim another beta manifest");WriteText(c.root/MarkerName,intactManifest);
 check(!ValidateRemovalTarget(missing,c.root/L"other.exe",false,why),"unregistered recovery requires installed Uninstall.exe name");

 check(!Install(missing,b).ok&&FileHash(c.root/L"Hoshizora.exe")==a[0].sha256&&RegisteredOwner(c,present)&&present,"another beta namespace cannot adopt an existing installation by manifest alone");
 auto oldManifest=Manifest(a);const auto currentVersion=Utf8(Version);oldManifest.replace(oldManifest.find(currentVersion),currentVersion.size(),"0.2.0-beta.1");WriteText(c.root/MarkerName,oldManifest);check(Register(c,nullptr,L"0.2.0-beta.1"),"previous-version registration fixture");
 fs::path target;check(LinkTarget(c.programs/L"Hoshizora.lnk",target)&&target==c.root/L"Hoshizora.exe","Start Menu shortcut target");check(LinkTarget(c.desktop/L"Hoshizora Beta 10.lnk",target)&&target==c.root/L"Hoshizora.exe","optional Desktop shortcut target");
 WriteText(c.root/L"private-profile.bin","preserve me");
 WindowsSnapshot registrationBefore;check(CaptureWindows(c,registrationBefore),"capture prior Windows registration");
 c.injectRegistrationFailure=1;check(!Install(c,b).ok,"partial upgrade registration failure reported");check(FileHash(c.root/L"Hoshizora.exe")==a[0].sha256,"registration failure restores old runtime");WindowsSnapshot registrationAfter;check(CaptureWindows(c,registrationAfter)&&registrationBefore.values.size()==registrationAfter.values.size()&&std::equal(registrationBefore.values.begin(),registrationBefore.values.end(),registrationAfter.values.begin(),[](const WindowsSnapshot::RegistryValue&x,const WindowsSnapshot::RegistryValue&y){return x.name==y.name&&x.type==y.type&&x.bytes==y.bytes;}),"partial upgrade registration restores exact prior values");c.injectRegistrationFailure=-1;
 c.injectCommitFailure=1;check(!Install(c,b).ok,"injected upgrade failure reported");check(FileHash(c.root/L"Hoshizora.exe")==a[0].sha256,"failed upgrade restored prior bytes");c.injectCommitFailure=-1;
 check(Install(c,b).ok,"upgrade succeeds");check(FileHash(c.root/L"Hoshizora.exe")==b[0].sha256,"upgrade bytes verified");check(Rollback(c).ok&&FileHash(c.root/L"Hoshizora.exe")==a[0].sha256,"explicit rollback restores baseline");
 auto registeredVersion=[&](){WindowsSnapshot s;if(!CaptureWindows(c,s))return std::wstring{};for(const auto&v:s.values)if(v.name==L"DisplayVersion"&&v.type==REG_SZ&&v.bytes.size()>=2)return std::wstring(reinterpret_cast<const wchar_t*>(v.bytes.data()));return std::wstring{};};
 check(registeredVersion()==L"0.2.0-beta.1","rollback restores Windows Installed Apps version");
 check(Install(c,b).ok,"upgrade for rollback-registration fault");c.injectRegistrationFailure=1;check(!Rollback(c).ok&&FileHash(c.root/L"Hoshizora.exe")==b[0].sha256&&registeredVersion()==Version,"failed rollback registration restores current files and version");c.injectRegistrationFailure=-1;check(Rollback(c).ok&&registeredVersion()==L"0.2.0-beta.1","rollback can retry after registration failure");
 check(Install(c,b).ok,"upgrade for damaged backup test");WriteText(c.root/L".rollback"/L"DEPLOYMENT.txt","modified backup");check(!Uninstall(c).ok&&Exists(c.root/L"Hoshizora.exe")&&RegisteredOwner(c,present)&&present,"damaged rollback blocks uninstall before any active deletion");Write(c.root/L".rollback"/L"DEPLOYMENT.txt",a[2].bytes);check(Rollback(c).ok,"rollback remains possible after backup repair");
 WriteText(c.root/L"Hoshizora.exe","modified");check(!Install(c,b).ok,"modified runtime blocks upgrade");check(!Uninstall(c).ok,"modified runtime blocks uninstall");Write(c.root/L"Hoshizora.exe",a[0].bytes);
 HANDLE held=CreateFileW((c.root/L"Hoshizora.exe").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);check(!Uninstall(c).ok,"locked runtime blocks uninstall");check(Exists(c.root/L"Uninstall.exe"),"locked uninstall preserves other files");if(held!=INVALID_HANDLE_VALUE)CloseHandle(held);
 check(Uninstall(c).ok,"uninstall managed payload");check(Exists(c.root/L"private-profile.bin"),"uninstall preserves unowned profile file");check(RegisteredOwner(c,present)&&!present,"isolated registration removed");check(!Exists(c.programs/L"Hoshizora.lnk")&&!Exists(c.desktop/L"Hoshizora Beta 10.lnk"),"owned shortcuts removed");
 Context occupied=c;occupied.root=sandbox/L"foreign";occupied.registerWindows=false;MakeDirectory(occupied.root);WriteText(occupied.root/L"other.txt","keep");check(!Install(occupied,a).ok&&Exists(occupied.root/L"other.txt"),"unowned directory preserved");
 Context fresh=c;fresh.root=sandbox/L"fresh-fault";fresh.programs=sandbox/L"fresh-programs";fresh.desktop=sandbox/L"fresh-desktop";fresh.registryKey+=L"-fault";fresh.injectRegistrationFailure=1;
 check(!Install(fresh,a).ok,"fresh partial registration failure reported");check(RegisteredOwner(fresh,present)&&!present&&!Exists(fresh.programs/L"Hoshizora.lnk")&&!Exists(fresh.root/L"Hoshizora.exe"),"fresh partial registration removes new key shortcuts and runtime");
 Context linked=c;linked.root=sandbox/L"hardlink";linked.registerWindows=false;check(Install(linked,a).ok,"hardlink guard fixture install");auto external=sandbox/L"unrelated.txt";WriteText(external,"unrelated content");auto externalHash=FileHash(external);RemoveOwnedFile(linked.root/LogName);check(CreateHardLinkW((linked.root/LogName).c_str(),external.c_str(),nullptr)!=FALSE,"create hardlink attack fixture");Log(linked,"must not change unrelated data");RemoveOwnedFile(linked.root/LogName);check(FileHash(external)==externalHash,"hardlinked install log cannot truncate external file");
 check(CreateHardLinkW((sandbox/L"runtime-link").c_str(),(linked.root/L"Hoshizora.exe").c_str(),nullptr)!=FALSE,"create runtime hardlink fixture");check(!Install(linked,b).ok&&!Uninstall(linked).ok,"hardlinked runtime blocks upgrade and uninstall");RemoveOwnedFile(sandbox/L"runtime-link");check(Uninstall(linked).ok,"runtime removable after hardlink removed");
 Context foreign=c;foreign.root=sandbox/L"another";foreign.programs=c.programs;MakeDirectory(c.programs);Shortcut(c.programs/L"Hoshizora.lnk",sandbox/L"other.exe");check(!Install(foreign,a).ok,"foreign shortcut blocks install");
 std::printf("Installer: %d checks, %d failures. Windows file/HKCU/shortcut integration in isolated test paths; NO production install/SCM/IPC/hardware.\n",checks,failed);CoUninitialize();return failed?1:0;
}
