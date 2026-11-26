// Real process/window resource observations; no live hardware, SCM or production pipe.
#include "../src/application_foundation.h"
static unsigned fakeServiceQueries=0;
namespace hoshizora::foundation {
inline ServiceInspection RuntimeFixtureInspection(){++fakeServiceQueries;ServiceInspection s;s.error=ERROR_SERVICE_DOES_NOT_EXIST;s.description=L"Isolated benchmark: no service is installed in this fixture.";return s;}
}
#define InspectService RuntimeFixtureInspection
#include "../src/ui_first_run.h"
#undef InspectService
#include <psapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <vector>
#include <stdexcept>
namespace fs=std::filesystem;
using namespace hoshizora::foundation;

struct Resource {SIZE_T privateBytes=0,workingSet=0;DWORD gdi=0,user=0,handles=0,threads=0;};
double ClockMs(){LARGE_INTEGER n{},f{};QueryPerformanceCounter(&n);QueryPerformanceFrequency(&f);return n.QuadPart*1000.0/f.QuadPart;}
uint64_t CpuTicks(HANDLE p){FILETIME a{},b{},k{},u{};if(!GetProcessTimes(p,&a,&b,&k,&u))throw std::runtime_error("GetProcessTimes failed; CPU measurement unavailable");ULARGE_INTEGER x{},y{};x.LowPart=k.dwLowDateTime;x.HighPart=k.dwHighDateTime;y.LowPart=u.dwLowDateTime;y.HighPart=u.dwHighDateTime;return x.QuadPart+y.QuadPart;}
Resource Sample(HANDLE process,DWORD pid){
 PROCESS_MEMORY_COUNTERS_EX m{};m.cb=sizeof(m);Resource r;
 if(!GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof(m)))throw std::runtime_error("GetProcessMemoryInfo failed; memory measurement unavailable");
 r.privateBytes=m.PrivateUsage;r.workingSet=m.WorkingSetSize;
 SetLastError(ERROR_SUCCESS);r.gdi=GetGuiResources(process,GR_GDIOBJECTS);if(!r.gdi&&GetLastError()!=ERROR_SUCCESS)throw std::runtime_error("GDI measurement unavailable");
 SetLastError(ERROR_SUCCESS);r.user=GetGuiResources(process,GR_USEROBJECTS);if(!r.user&&GetLastError()!=ERROR_SUCCESS)throw std::runtime_error("USER measurement unavailable");
 if(!GetProcessHandleCount(process,&r.handles))throw std::runtime_error("Handle measurement unavailable");
 HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snap==INVALID_HANDLE_VALUE)throw std::runtime_error("Thread snapshot unavailable");
 THREADENTRY32 e{};e.dwSize=sizeof(e);if(!Thread32First(snap,&e)){CloseHandle(snap);throw std::runtime_error("Thread enumeration unavailable");}
 do{if(e.th32OwnerProcessID==pid)++r.threads;}while(Thread32Next(snap,&e));DWORD error=GetLastError();CloseHandle(snap);
 if(error!=ERROR_NO_MORE_FILES||!r.threads)throw std::runtime_error("Thread enumeration incomplete");return r;
}
void Drain(){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){if(m.message!=WM_QUIT){TranslateMessage(&m);DispatchMessageW(&m);}}}
void Idle(double ms){double end=ClockMs()+ms;while(ClockMs()<end){Drain();double left=end-ClockMs();if(left>0)MsgWaitForMultipleObjects(0,nullptr,FALSE,static_cast<DWORD>(std::min(50.0,left)),QS_ALLINPUT);}}
struct IdleReport{Resource before{},after{};double wall=0,cpu=0,p95=0;std::vector<double> samples;};
IdleReport Measure(HANDLE p,DWORD pid){IdleReport r;r.before=Sample(p,pid);for(int i=0;i<10;++i){double a=ClockMs();auto ticks=CpuTicks(p);Idle(500);double elapsed=ClockMs()-a;auto after=CpuTicks(p);if(after<ticks||elapsed<=0)throw std::runtime_error("CPU counters or clock did not advance consistently");double used=(after-ticks)/10000.0;r.wall+=elapsed;r.cpu+=used;r.samples.push_back(used/elapsed*100);}r.after=Sample(p,pid);auto ordered=r.samples;std::sort(ordered.begin(),ordered.end());r.p95=ordered[(ordered.size()*95+99)/100-1];return r;}
void JsonResource(FILE*f,const Resource&r){fprintf(f,"{\"private_bytes\":%llu,\"working_set_bytes\":%llu,\"gdi_objects\":%lu,\"user_objects\":%lu,\"handles\":%lu,\"threads\":%lu}",(unsigned long long)r.privateBytes,(unsigned long long)r.workingSet,(unsigned long)r.gdi,(unsigned long)r.user,(unsigned long)r.handles,(unsigned long)r.threads);}
void JsonIdle(FILE*f,const IdleReport&r){fprintf(f,"{\"wall_ms\":%.3f,\"cpu_ms\":%.3f,\"cpu_avg_percent_one_core\":%.6f,\"cpu_p95_percent_one_core\":%.6f,\"sample_interval_target_ms\":500,\"cpu_samples_percent_one_core\":[",r.wall,r.cpu,r.wall>0?r.cpu/r.wall*100:0,r.p95);for(size_t i=0;i<r.samples.size();++i)fprintf(f,"%s%.6f",i?",":"",r.samples[i]);fputs("],\"before\":",f);JsonResource(f,r.before);fputs(",\"after\":",f);JsonResource(f,r.after);fputc('}',f);}
HWND CreateWizard(HINSTANCE instance,const wchar_t*cls,FirstRunWindow&w,SessionStore&store){w.store=&store;w.previewLocked=true;return CreateWindowExW(WS_EX_CONTROLPARENT,cls,L"Isolated FirstRun resource fixture",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,0,0,690,470,nullptr,nullptr,instance,&w);}
void CloseWizard(FirstRunWindow&w){if(IsWindow(w.window))DestroyWindow(w.window);if(w.font)DeleteObject(w.font);if(w.heading)DeleteObject(w.heading);if(w.background)DeleteObject(w.background);Drain();}
void Render(HWND h){RECT r{};GetClientRect(h,&r);HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);HBITMAP bmp=CreateCompatibleBitmap(screen,r.right,r.bottom);auto old=SelectObject(dc,bmp);SendMessageW(h,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);ReleaseDC(nullptr,screen);}
bool PipeBelongsTo(DWORD pid){HANDLE pipe=CreateFileW(rgb::MockPipeName,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);if(pipe==INVALID_HANDLE_VALUE)return false;ULONG server=0;bool ok=GetNamedPipeServerProcessId(pipe,&server)&&server==pid;CloseHandle(pipe);return ok;}

int Run(int argc,wchar_t**argv){
 if(argc!=4)return 2;fs::path root=argv[1],service=argv[2],report=argv[3];if(!root.is_absolute()||!service.is_absolute()||!report.is_absolute()||!fs::is_directory(root)||!fs::is_regular_file(service))return 2;
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_STANDARD_CLASSES};InitCommonControlsEx(&cc);
 SessionStore store((root/L"first-run").wstring());std::wstring note;SessionSettings saved{};if(!store.Save(saved,note)||!DeleteFileW(store.Path().c_str()))return 3;
 HINSTANCE instance=GetModuleHandleW(nullptr);const wchar_t*cls=L"HoshizoraRuntimePerfFirstRun";WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.lpfnWndProc=FirstRunWindow::Proc;wc.lpszClassName=cls;if(!RegisterClassExW(&wc))return 4;
 FirstRunWindow wizard;double firstStart=ClockMs();HWND h=CreateWizard(instance,cls,wizard,store);if(!h)return 5;Render(h);double startup=ClockMs()-firstStart;auto firstIdle=Measure(GetCurrentProcess(),GetCurrentProcessId());
 // Real handlers, Preview locked. The step-2 inspection is the isolated fake above.
 for(int i=0;i<5;++i)SendMessageW(h,WM_COMMAND,MAKEWPARAM(101,BN_CLICKED),reinterpret_cast<LPARAM>(wizard.next));
 bool persisted=wizard.finished&&store.Load(saved,note)&&saved.completed&&saved.preferred==ControlMode::Preview;CloseWizard(wizard);auto closed=Sample(GetCurrentProcess(),GetCurrentProcessId());
 std::vector<double> reopen;Resource afterCycles{};DWORD maxGdi=closed.gdi,maxUser=closed.user;
 for(int i=0;i<50;++i){FirstRunWindow again;double a=ClockMs();HWND window=CreateWizard(instance,cls,again,store);if(!window)return 6;Render(window);reopen.push_back(ClockMs()-a);CloseWizard(again);afterCycles=Sample(GetCurrentProcess(),GetCurrentProcessId());maxGdi=std::max(maxGdi,afterCycles.gdi);maxUser=std::max(maxUser,afterCycles.user);}
 UnregisterClassW(cls,instance);double reopenSum=0;for(double n:reopen)reopenSum+=n;std::sort(reopen.begin(),reopen.end());
 HANDLE existing=OpenMutexW(SYNCHRONIZE,FALSE,L"Local\\LedRamGpu.Mock.Owner");if(existing||GetLastError()!=ERROR_FILE_NOT_FOUND){if(existing)CloseHandle(existing);fprintf(stderr,"Another mock owner is active or cannot be inspected; benchmark refuses to send IPC.\n");return 7;}
 std::wstring command=L"\""+service.wstring()+L"\" --mock";STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};double processStart=ClockMs();if(!CreateProcessW(service.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,service.parent_path().c_str(),&si,&pi))return 8;CloseHandle(pi.hThread);
 bool pipeOwned=false;for(int i=0;i<200&&WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT;++i){if(PipeBelongsTo(pi.dwProcessId)){pipeOwned=true;break;}Sleep(10);}
 rgb::Request q{};rgb::Response response{};bool ready=pipeOwned&&rgb::Exchange(q,response,1500,rgb::MockPipeName)&&response.ok==1&&response.hardwareReady==0&&response.deviceCount==0;double readyMs=ClockMs()-processStart;
 IdleReport serviceIdle;if(ready){try{serviceIdle=Measure(pi.hProcess,pi.dwProcessId);}catch(...){TerminateProcess(pi.hProcess,97);WaitForSingleObject(pi.hProcess,3000);CloseHandle(pi.hProcess);throw;}}
 bool stopped=false;if(WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT&&PipeBelongsTo(pi.dwProcessId)){q.command=rgb::Command::Stop;rgb::Response stop{};stopped=rgb::Exchange(q,stop,1500,rgb::MockPipeName)&&stop.ok==1;}
 bool exited=WaitForSingleObject(pi.hProcess,3000)==WAIT_OBJECT_0;DWORD exitCode=99;if(exited)GetExitCodeProcess(pi.hProcess,&exitCode);else {TerminateProcess(pi.hProcess,98);WaitForSingleObject(pi.hProcess,3000);}CloseHandle(pi.hProcess);
 FILE*f=_wfopen(report.c_str(),L"wb");if(!f)return 9;
 fprintf(f,"{\"system_dpi\":%u,\"schema\":1,\"status\":\"%s\",\"method\":\"Native hidden FirstRun widget fixture; compile-time fake SCM query and Preview lock, private session file. Separate real service --mock process; verified named-pipe PID; no live pipe or hardware.\",\"first_run\":{\"window_and_render_ms\":%.3f,\"idle\":",GetDpiForSystem(),persisted&&ready&&stopped&&exited&&exitCode==0?"PASS":"FAIL",startup);JsonIdle(f,firstIdle);
 fprintf(f,",\"preview_finish_persisted\":%s,\"fake_scm_queries\":%u,\"reopen_iterations\":50,\"reopen_render_mean_ms\":%.3f,\"reopen_render_p95_ms\":%.3f,\"first_closed\":",persisted?"true":"false",fakeServiceQueries,reopenSum/reopen.size(),reopen[(reopen.size()*95+99)/100-1]);JsonResource(f,closed);fputs(",\"after_50_reopens\":",f);JsonResource(f,afterCycles);fprintf(f,",\"closed_gdi_max\":%u,\"closed_user_max\":%u},\"mock_service\":{\"ready\":%s,\"process_launch_to_no_device_status_ms\":%.3f,\"idle\":",static_cast<unsigned>(maxGdi),static_cast<unsigned>(maxUser),ready?"true":"false",readyMs);if(ready)JsonIdle(f,serviceIdle);else fputs("null",f);
 fprintf(f,",\"stopped_via_verified_mock_pipe\":%s,\"exited\":%s,\"exit_code\":%lu},\"limitations\":[\"Hidden fixture timing is not desktop-visible launch or installer timing\",\"First-run reopens are in-process window cycles, not fresh process launches\",\"Ten 500ms CPU samples per mode, measured GetProcessTimes at Windows accounting resolution; zero is not proof of no work\",\"Mock service has no physical devices and does not initialize vendor DLLs\",\"SCM, Windows logon/reboot, physical hardware and PWM behavior not measured\"]}\n",stopped?"true":"false",exited?"true":"false",static_cast<unsigned long>(exitCode));fclose(f);
 printf("Runtime resources: %s; FirstRun Preview persisted=%d, mock status=%d, bounded shutdown=%d. No live hardware or SCM.\n",persisted&&ready&&stopped&&exited&&exitCode==0?"PASS":"FAIL",persisted,ready,stopped&&exited);return persisted&&ready&&stopped&&exited&&exitCode==0?0:1;
}

int wmain(int argc,wchar_t**argv){try{return Run(argc,argv);}catch(const std::exception& e){fprintf(stderr,"Runtime benchmark ERROR: %s. No successful result should be inferred.\n",e.what());return 10;}}
