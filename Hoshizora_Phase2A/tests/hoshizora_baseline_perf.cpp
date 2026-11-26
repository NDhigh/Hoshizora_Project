// Offline, in-process benchmark of the real Win32 UI. Never contacts an IPC pipe.
// The frozen source and current source use identical measurement code.
#define wWinMain HoshizoraOriginalEntry
#define HOSHI_BENCH_CURRENT
#ifdef HOSHI_BENCH_FROZEN
#include "../../../../src/ui.cpp"
#elif defined(HOSHI_BENCH_BETA2)
#include "../../beta_version_2/src/ui.cpp"
#elif defined(HOSHI_BENCH_BETA3)
#include "../../beta_version_3/src/ui.cpp"
#elif defined(HOSHI_BENCH_BETA4)
#include "../../beta_version_4/src/ui.cpp"
#else
#include "../src/ui.cpp"
#endif
#undef wWinMain
#include <psapi.h>
#include <tlhelp32.h>
#include <algorithm>

namespace {
[[noreturn]] void MeasureFailure(const char* api){std::fprintf(stderr,"Measurement failed: %s error=%lu\n",api,(unsigned long)GetLastError());std::exit(20);}
double ClockMs(){LARGE_INTEGER n{},f{};if(!QueryPerformanceCounter(&n)||!QueryPerformanceFrequency(&f)||!f.QuadPart)MeasureFailure("QPC");return n.QuadPart*1000.0/f.QuadPart;}
uint64_t CpuTicks(){FILETIME c{},e{},k{},u{};if(!GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u))MeasureFailure("GetProcessTimes");ULARGE_INTEGER a{},b{};a.LowPart=k.dwLowDateTime;a.HighPart=k.dwHighDateTime;b.LowPart=u.dwLowDateTime;b.HighPart=u.dwHighDateTime;return a.QuadPart+b.QuadPart;}
struct Metrics{SIZE_T privateBytes=0,workingSet=0;DWORD gdi=0,user=0,handles=0,threads=0;};
Metrics Sample(){PROCESS_MEMORY_COUNTERS_EX p{};p.cb=sizeof(p);if(!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&p),sizeof(p)))MeasureFailure("GetProcessMemoryInfo");Metrics m{p.PrivateUsage,p.WorkingSetSize,0,0,0,0};SetLastError(0);m.gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);if(!m.gdi&&GetLastError())MeasureFailure("GDI resources");SetLastError(0);m.user=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);if(!m.user&&GetLastError())MeasureFailure("USER resources");if(!GetProcessHandleCount(GetCurrentProcess(),&m.handles))MeasureFailure("GetProcessHandleCount");HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(s==INVALID_HANDLE_VALUE)MeasureFailure("thread snapshot");THREADENTRY32 e{};e.dwSize=sizeof(e);if(!Thread32First(s,&e))MeasureFailure("Thread32First");do{if(e.th32OwnerProcessID==GetCurrentProcessId())++m.threads;}while(Thread32Next(s,&e));DWORD last=GetLastError();CloseHandle(s);if(last!=ERROR_NO_MORE_FILES||!m.threads)MeasureFailure("Thread32Next");return m;}

void Drain(){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){if(m.message!=WM_QUIT){TranslateMessage(&m);DispatchMessageW(&m);}}}
void PumpIdle(double ms){double end=ClockMs()+ms;while(ClockMs()<end){Drain();MsgWaitForMultipleObjects(0,nullptr,FALSE,50,QS_ALLINPUT);}}
void BenchPaint(int w=1280,int h=900){Viewport((float)w,(float)h);Bitmap b(w,h,PixelFormat32bppPARGB);Graphics g(&b);Paint(g);}
HWND BenchWindow(HINSTANCE instance,const wchar_t* cls){RECT r{0,0,1280,900};AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW,FALSE,0,96);auto h=CreateWindowExW(0,cls,L"HOSHIZORA offline measurement",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,0,0,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr);if(h)Layout();return h;}
void JsonMetric(FILE*f,const char* name,Metrics m,bool comma=true){std::fprintf(f,"  \"%s\": {\"private_bytes\": %llu, \"working_set_bytes\": %llu, \"gdi_objects\": %lu, \"user_objects\": %lu, \"handles\": %lu, \"threads\": %lu}%s\n",name,(unsigned long long)m.privateBytes,(unsigned long long)m.workingSet,(unsigned long)m.gdi,(unsigned long)m.user,(unsigned long)m.handles,(unsigned long)m.threads,comma?",":"");}
void JsonSamples(FILE* f,const char* name,const std::vector<double>& samples){std::fprintf(f,"  \"%s\": [",name);for(size_t i=0;i<samples.size();++i)std::fprintf(f,"%s%.6f",i?", ":"",samples[i]);std::fprintf(f,"],\n");}
}

int wmain(int argc,wchar_t**argv){
 if(argc<2){std::fprintf(stderr,"Usage: benchmark report.json [--quick]\n");return 2;}
 const bool quick=argc>2&&std::wcscmp(argv[2],L"--quick")==0;
 const double entry=ClockMs();
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);SetDllDirectoryW(L"");
 selfTest=true;connected=false;busy=false;state={};last={};moonPage=false;
#ifdef HOSHI_BENCH_CURRENT
 offlineMode=true;page=2;
#endif
 GdiplusStartupInput gdip;if(GdiplusStartup(&graphicsToken,&gdip,nullptr)!=Ok)return 3;
 HINSTANCE instance=GetModuleHandleW(nullptr);const wchar_t* cls=L"HoshizoraOfflineBenchmark";
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=WndProc;wc.hInstance=instance;wc.lpszClassName=cls;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);if(!RegisterClassExW(&wc))return 4;
 HWND h=BenchWindow(instance,cls);if(!h)return 5;
 BenchPaint();double firstPaint=ClockMs()-entry;
 for(int i=0;i<10;i++)BenchPaint();
 InvalidateRect(h,nullptr,FALSE);WndProc(h,WM_PAINT,0,0); // Include resident WM_PAINT resources, including the current GUI backbuffer.

#ifdef HOSHI_BENCH_CURRENT
 if(!paintBuffer){std::fprintf(stderr,"No retained WM_PAINT buffer measured\n");return 8;}
#endif
 Metrics warm=Sample();std::vector<double> paints;for(int i=0;i<(quick?10:120);i++){double a=ClockMs();BenchPaint();paints.push_back(ClockMs()-a);}std::sort(paints.begin(),paints.end());
 double sum=0;for(auto v:paints)sum+=v;
 std::vector<double> cpuSamples;double idleMs=0,idleCpuMs=0;
 for(int i=0;i<(quick?1:10);i++){auto c=CpuTicks();double a=ClockMs();PumpIdle(quick?100:500);double elapsed=ClockMs()-a,used=(CpuTicks()-c)/10000.0;idleMs+=elapsed;idleCpuMs+=used;cpuSamples.push_back(used/elapsed*100.0);}
 std::sort(cpuSamples.begin(),cpuSamples.end());Metrics idle=Sample();
 SendMessageW(h,WM_SIZE,SIZE_MINIMIZED,0);auto minCpuStart=CpuTicks();double minStart=ClockMs();PumpIdle(quick?100:3000);double minMs=ClockMs()-minStart,minCpuMs=(CpuTicks()-minCpuStart)/10000.0;Metrics minimized=Sample();

 if(!quick)for(int i=0;i<100;i++){const int w[]={1110,1280,1600,1920};const int ht[]={790,900,1000,1080};RECT r{0,0,w[i%4],ht[i%4]};AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW,FALSE,0,96);SetWindowPos(h,nullptr,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);BenchPaint(w[i%4],ht[i%4]);InvalidateRect(h,nullptr,FALSE);WndProc(h,WM_PAINT,0,0);Drain();}
 BenchPaint();Metrics resized=Sample();DestroyWindow(h);Drain();Metrics closed=Sample();
 DWORD maxGdi=closed.gdi,maxUser=closed.user;Metrics finalClosed=closed;
 if(!quick)for(int i=0;i<50;i++){h=BenchWindow(instance,cls);if(!h)return 6;BenchPaint();DestroyWindow(h);Drain();finalClosed=Sample();maxGdi=std::max(maxGdi,finalClosed.gdi);maxUser=std::max(maxUser,finalClosed.user);}
 FILE*f=_wfopen(argv[1],L"wb");if(!f)return 7;
 std::fprintf(f,"{\n  \"schema\": 2,\n  \"variant\": \"%s\",\n", 
#if defined(HOSHI_BENCH_FROZEN)
 "0.1.0"
#elif defined(HOSHI_BENCH_BETA2)
 "Beta 2"
#elif defined(HOSHI_BENCH_BETA3)
 "Beta 3"
#elif defined(HOSHI_BENCH_BETA4)
 "Beta 4"
#elif defined(HOSHI_BENCH_CURRENT)
 "Beta 5"
#else
 "frozen_baseline"
#endif
 );
 JsonSamples(f,"paint_samples_ms",paints);JsonSamples(f,"idle_cpu_samples_percent_one_core",cpuSamples);
 std::fprintf(f,"  \"method\": \"Hidden real Win32 window; selfTest gate disables automatic IPC. Lighting page, default settings, no controller data. Each Paint sample includes a fresh 1280x900 PARGB bitmap, matching baseline WM_PAINT. Resident metrics also include an explicit native WndProc WM_PAINT so the new persistent backbuffer is counted. Not desktop-visible startup or hardware latency.\",\n");
 std::fprintf(f,"  \"first_window_and_paint_ms\": %.3f,\n  \"paint_count\": %llu,\n  \"paint_mean_ms\": %.3f,\n  \"paint_p50_ms\": %.3f,\n  \"paint_p95_ms\": %.3f,\n  \"idle_wall_ms\": %.3f,\n  \"idle_cpu_ms\": %.3f,\n  \"idle_cpu_percent_one_core\": %.5f,\n",firstPaint,(unsigned long long)paints.size(),sum/paints.size(),paints[paints.size()/2],paints[(paints.size()-1)*95/100],idleMs,idleCpuMs,idleCpuMs/idleMs*100);
 std::fprintf(f,"  \"idle_cpu_p95_percent_one_core\": %.6f,\n  \"idle_cpu_sample_count\": %llu,\n  \"minimize_notification_idle_ms\": %.3f,\n  \"minimize_notification_cpu_percent_one_core\": %.6f,\n",cpuSamples[(cpuSamples.size()*95+99)/100-1],(unsigned long long)cpuSamples.size(),minMs,minCpuMs/minMs*100.0);
 JsonMetric(f,"minimize_notification",minimized);
 JsonMetric(f,"warm",warm);JsonMetric(f,"after_idle",idle);JsonMetric(f,"after_resize",resized);JsonMetric(f,"first_closed",closed);JsonMetric(f,"final_closed",finalClosed);
 std::fprintf(f,"  \"resize_iterations\": %d,\n  \"create_destroy_iterations\": %d,\n  \"closed_gdi_max\": %lu,\n  \"closed_user_max\": %lu,\n  \"limitations\": [\"Window cycles are in-process, not 50 process launches\", \"Working set and private bytes include OS/font allocator caches\", \"No monitor DPI switch, actual sleep/resume, live service, USB or firmware tested\", \"Minimize measured through WM_SIZE notification in a hidden window, not taskbar automation\"]\n}\n",quick?0:100,quick?0:50,(unsigned long)maxGdi,(unsigned long)maxUser);
 fclose(f);UnregisterClassW(cls,instance);
#ifdef HOSHI_BENCH_CURRENT
 background.Clear();fontCache.clear();paintBuffer.reset();
#endif
 GdiplusShutdown(graphicsToken);return 0;
}

