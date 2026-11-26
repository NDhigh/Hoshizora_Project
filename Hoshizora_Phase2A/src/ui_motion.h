#pragma once
// Native C++17 QPC + High-Resolution Waitable Timer motion engine (>=120 FPS adaptive, 0% CPU when idle).
// Included inside ui.cpp anonymous namespace after state, window, appearance, selfTest, and screenshot globals.

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

struct ControlMotion {
 float hover=0.f,press=0.f,sweep=-1.f;
 bool seenThisFrame=false,wasHover=false;
};

struct StageViewKey {
 int page=0,moonTab=5,editing=0;
 uint32_t strimerMode=0;
 bool moonPage=false,space=false,mockView=false,hwView=false;
};

struct StageTransitionState {
 bool active=false;
 float t=1.f;
 float duration=0.30f;
 float dir=1.f;
 bool innerOnly=false;
 bool requestSnapshot=false;
 bool editsWereHidden=false;
 bool explicitStarted=false;
 StageViewKey prevView{};
};

struct TrackedShimmerRect {
 int id=0;
 RectF box{};
 float radius=11.f;
 bool selected=false,primary=false,glow=false,enabled=true,isTile=false;
};

struct MotionState {
 bool qpcInit=false;
 LARGE_INTEGER freq{},lastTick{},lastPresentQpc{};
 int monitorHz=60,targetFps=120;
 HANDLE frameTimer=nullptr;
 bool timerArmed=false,windowActive=true;
 float ambientTime=0.f,lastDt=1.f/120.f;
 float navPillY=86.f;
 bool navPillInit=false;
 int lastPage=-1,lastMoonTab=-1,lastEditing=0;
 uint32_t lastStrimerMode=0;
 bool lastMoonPage=false,lastSpace=false,lastMock=false,lastHw=false;
 ULONGLONG lastPresentTickMs=0;
 float pageArriveT=1.f;
 bool pageArriveActive=false;
 float popupProgress=0.f,popupHoverY=0.f;
 bool popupHoverInit=false;
 int pressedId=-1;
 StageTransitionState stageTrans{};
 bool chromeDirty=true,stageDirty=true,dropdownDirty=true,bgNeedsUpload=true,gpuCompositing=false;
 bool buildingChromeCache=false,buildingStageCache=false,framePending=false,popupActive=false;
 int dirtyHover=-2;
 std::unordered_map<int,ControlMotion> controls;
 std::unordered_map<int,float> sliders;
 std::vector<TrackedShimmerRect> shimmerTargets;
 std::vector<TrackedShimmerRect> chromeOverlays,stageOverlays;
 bool anyTransientActive=false;
} motion;
inline std::vector<TrackedShimmerRect>* activeOverlaySink=nullptr;

inline void DropdownSyncEditVisibility();

inline bool OsPrefersReducedMotion(){
 BOOL anim=TRUE;
 if(SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&anim,0))return !anim;
 return false;
}
inline bool MotionSnapMode(){
 return selfTest||!screenshot.empty();
}
inline bool MotionReduced(){
 return MotionSnapMode()||appearance.reduceMotion||hoshi::Focus(appearance)||OsPrefersReducedMotion();
}
inline bool MotionAmbientActive(){
 return !MotionReduced()&&motion.windowActive&&window&&!IsIconic(window);
}
inline int DetectMonitorHz(HWND hwnd){
 HMONITOR mon=hwnd?MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST):MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);
 MONITORINFOEXW mi{};mi.cbSize=sizeof(mi);
 if(GetMonitorInfoW(mon,&mi)){
  DEVMODEW dm{};dm.dmSize=sizeof(dm);
  if(EnumDisplaySettingsW(mi.szDevice,ENUM_CURRENT_SETTINGS,&dm)&&dm.dmDisplayFrequency>=24){
   return static_cast<int>(dm.dmDisplayFrequency);
  }
 }
 return 60;
}
inline void MotionRefreshDisplayRate(HWND hwnd){
 motion.monitorHz=DetectMonitorHz(hwnd);
 motion.targetFps=std::max(120,motion.monitorHz);
}
inline int MotionActivePacingHz(){
 return 120;
}
inline std::wstring MotionRefreshBadge(){
 return motion.monitorHz>120?(L"Beta 13 · "+std::to_wstring(motion.monitorHz)+L"Hz"):L"Beta 13 · 120Hz+";
}
inline float Damp(float current,float target,float lambda,float dt){
 if(dt>=0.9f)return target;
 return target+(current-target)*std::exp(-lambda*dt);
}
inline bool Settled(float current,float target){
 return std::fabs(target-current)<=0.0012f;
}
inline int ActiveNavSlot(){
 return moonPage?3:(page==6?6:std::clamp(page,0,5));
}
inline void MotionMarkChromeDirty(){motion.chromeDirty=true;}
inline void MotionMarkStageDirty(){motion.stageDirty=true;}
inline void MotionMarkAllDirty(){motion.chromeDirty=true;motion.stageDirty=true;motion.dropdownDirty=true;}

inline void MotionStartStageTransition(float dir,bool innerOnly){
 if(MotionReduced()){
  motion.stageTrans.active=false;motion.stageTrans.t=1.f;motion.stageTrans.explicitStarted=false;
  motion.pageArriveT=1.f;motion.pageArriveActive=false;
 }else{
  motion.stageTrans.prevView={
   motion.lastPage>=0?motion.lastPage:page,
   motion.lastMoonTab>=0?motion.lastMoonTab:moonTab,
   motion.lastEditing,
   motion.lastStrimerMode,
   motion.lastMoonPage,
   motion.lastSpace,
   motion.lastMock,
   motion.lastHw
  };
  motion.stageTrans.requestSnapshot=true;
  motion.stageTrans.active=true;
  motion.stageTrans.explicitStarted=true;
  motion.stageTrans.t=0.f;
  motion.stageTrans.duration=innerOnly?0.16f:0.20f;
  motion.stageTrans.dir=dir>=0.f?1.f:-1.f;
  motion.stageTrans.innerOnly=innerOnly;
  motion.pageArriveT=1.f;
  motion.pageArriveActive=false;
  DropdownSyncEditVisibility();
 }
 motion.chromeDirty=true;
 motion.stageDirty=true;
}
inline void MotionTriggerPageArrive(){
 if(MotionReduced()){
  motion.pageArriveT=1.f;motion.pageArriveActive=false;
 }else{
  motion.pageArriveT=0.f;motion.pageArriveActive=true;
  motion.stageDirty=true;
 }
}
inline void MotionSnapAll(){
 motion.anyTransientActive=false;
 motion.pageArriveT=1.f;motion.pageArriveActive=false;
 motion.stageTrans={};
 motion.navPillY=86.f+ActiveNavSlot()*36.f;motion.navPillInit=true;
 motion.controls.clear();
 motion.sliders.clear();
 motion.timerArmed=false;
 motion.chromeDirty=motion.stageDirty=motion.dropdownDirty=true;
 motion.lastPage=page;motion.lastMoonPage=moonPage;motion.lastMoonTab=moonTab;
 motion.lastStrimerMode=state.strimer.mode;motion.lastEditing=editing;
 motion.lastSpace=(state.space!=0);motion.lastMock=mockRuntimeView;motion.lastHw=hardwareView;
 if(motion.frameTimer)CancelWaitableTimer(motion.frameTimer);
 DropdownSyncEditVisibility();
}
inline void MotionInit(HWND hwnd){
 if(!motion.qpcInit){
  QueryPerformanceFrequency(&motion.freq);
  QueryPerformanceCounter(&motion.lastTick);
  motion.qpcInit=true;
 }
 MotionRefreshDisplayRate(hwnd);
 if(!motion.frameTimer&&!MotionSnapMode()){
  motion.frameTimer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
  if(!motion.frameTimer)motion.frameTimer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
 }
 motion.lastPage=page;motion.lastMoonTab=moonTab;motion.lastStrimerMode=state.strimer.mode;
 motion.lastEditing=editing;motion.lastMoonPage=moonPage;motion.lastSpace=state.space!=0;
 motion.lastMock=mockRuntimeView;motion.lastHw=hardwareView;
 motion.navPillY=86.f+ActiveNavSlot()*36.f;motion.navPillInit=true;
 motion.pageArriveT=1.f;motion.pageArriveActive=false;
 motion.stageTrans={};
 motion.chromeDirty=motion.stageDirty=motion.dropdownDirty=motion.bgNeedsUpload=true;
 motion.windowActive=(hwnd&&GetForegroundWindow()==hwnd)||!MotionSnapMode();
}
inline void MotionShutdown(){
 if(motion.frameTimer){CancelWaitableTimer(motion.frameTimer);CloseHandle(motion.frameTimer);motion.frameTimer=nullptr;}
 motion.timerArmed=false;
}
inline void MotionTick(bool popupOpen,bool popupClosing,float popupTargetY,bool popupHasTarget){
 if(!motion.qpcInit){QueryPerformanceFrequency(&motion.freq);QueryPerformanceCounter(&motion.lastTick);motion.qpcInit=true;}
 LARGE_INTEGER now{};QueryPerformanceCounter(&now);
 float rawDt=motion.freq.QuadPart>0?float(double(now.QuadPart-motion.lastTick.QuadPart)/double(motion.freq.QuadPart)):(1.f/float(std::max(120,motion.targetFps)));
 motion.lastTick=now;
 const float dt=std::clamp(rawDt,0.0f,0.04f);
 motion.lastDt=MotionReduced()?1.f:std::max(1.f/240.f,dt);

 // Detect page/sub-mode changes if not already started explicitly with a snapshot
 if(motion.lastPage!=page||motion.lastMoonPage!=moonPage||motion.lastMoonTab!=moonTab||motion.lastStrimerMode!=state.strimer.mode||motion.lastMock!=mockRuntimeView||motion.lastHw!=hardwareView||motion.lastEditing!=editing||motion.lastSpace!=(state.space!=0)){
  const bool majorPage=(motion.lastPage!=page||motion.lastMoonPage!=moonPage);
  float dir=1.f;
  if(majorPage)dir=page>=motion.lastPage?1.f:-1.f;
  else if(motion.lastMoonTab!=moonTab)dir=moonTab>=motion.lastMoonTab?1.f:-1.f;
  else if(motion.lastStrimerMode!=state.strimer.mode)dir=state.strimer.mode>=motion.lastStrimerMode?1.f:-1.f;
  if(!motion.stageTrans.explicitStarted)MotionStartStageTransition(dir,!majorPage);
  motion.stageTrans.explicitStarted=false;
  motion.lastPage=page;motion.lastMoonPage=moonPage;motion.lastMoonTab=moonTab;motion.lastStrimerMode=state.strimer.mode;
  motion.lastMock=mockRuntimeView;motion.lastHw=hardwareView;
  motion.lastEditing=editing;motion.lastSpace=(state.space!=0);
 }
 motion.stageTrans.explicitStarted=false;

 if(MotionSnapMode()){
  motion.ambientTime=0.f;
  motion.navPillY=86.f+ActiveNavSlot()*36.f;motion.navPillInit=true;
  motion.pageArriveT=1.f;motion.pageArriveActive=false;
  motion.stageTrans.active=false;motion.stageTrans.t=1.f;
  motion.popupProgress=popupOpen?1.f:0.f;
  motion.popupHoverY=popupTargetY;motion.popupHoverInit=popupHasTarget;
  for(auto& kv:motion.controls){
   const bool hot=(hover==kv.first);
   kv.second.hover=hot?1.f:0.f;kv.second.press=0.f;kv.second.sweep=-1.f;kv.second.wasHover=hot;
  }
  motion.anyTransientActive=false;
  return;
 }

 const bool reduced=MotionReduced();
 bool active=false;

 if(MotionAmbientActive()){
  motion.ambientTime+=dt;
  if(motion.ambientTime>10000.f)motion.ambientTime=std::fmod(motion.ambientTime,1000.f);
 }

 // 1. Stage crossfade & slide transition (runs cleanly on GPU at 200 FPS without re-rasterizing text every frame)
 if(motion.stageTrans.active){
  if(reduced){
   motion.stageTrans.active=false;motion.stageTrans.t=1.f;
   DropdownSyncEditVisibility();
  }else{
   motion.stageTrans.t+=dt/std::max(0.12f,motion.stageTrans.duration);
   if(motion.stageTrans.t>=1.0f){
    motion.stageTrans.t=1.0f;motion.stageTrans.active=false;
    motion.stageDirty=true;
    DropdownSyncEditVisibility();
   }else{
    active=true;
   }
  }
 }

 // 2. Sidebar capsule glide (smooth exponential glide)
 const float targetPillY=86.f+ActiveNavSlot()*36.f;
 if(!motion.navPillInit||reduced){
  motion.navPillY=targetPillY;motion.navPillInit=true;
 }else if(!Settled(motion.navPillY,targetPillY)){
  motion.navPillY=Damp(motion.navPillY,targetPillY,22.f,dt);
  if(!motion.gpuCompositing)motion.chromeDirty=true;
  if(Settled(motion.navPillY,targetPillY))motion.navPillY=targetPillY;
  else active=true;
 }

 // 3. Page arrive stagger
 if(motion.pageArriveActive&&!reduced){
  motion.pageArriveT+=dt;
  motion.stageDirty=true;
  if(motion.pageArriveT>=0.48f){motion.pageArriveT=1.f;motion.pageArriveActive=false;}
  else active=true;
 }else{
  motion.pageArriveT=1.f;motion.pageArriveActive=false;
 }

 // 4. Dropdown progress & sliding row highlight
 const float targetPop=popupOpen?1.f:0.f;
 if(reduced){
  motion.popupProgress=targetPop;
  motion.popupHoverY=popupTargetY;motion.popupHoverInit=popupHasTarget;
 }else{
  const float popLambda=popupOpen?30.f:(popupClosing?34.f:32.f);
  if(!Settled(motion.popupProgress,targetPop)){
   motion.popupProgress=Damp(motion.popupProgress,targetPop,popLambda,dt);
   if(Settled(motion.popupProgress,targetPop))motion.popupProgress=targetPop;
   else active=true;
  }
  if(popupOpen&&popupHasTarget){
   if(!motion.popupHoverInit){motion.popupHoverY=popupTargetY;motion.popupHoverInit=true;motion.dropdownDirty=true;}
   else if(!Settled(motion.popupHoverY,popupTargetY)){
    motion.popupHoverY=Damp(motion.popupHoverY,popupTargetY,34.f,dt);
    motion.dropdownDirty=true;
    if(Settled(motion.popupHoverY,popupTargetY))motion.popupHoverY=popupTargetY;
    else active=true;
   }
  }else if(!popupOpen&&motion.popupProgress<=0.01f){
   motion.popupHoverInit=false;
  }
 }

 // 5. Control hover, press, and PRJ301-adapted hover glint sweep
 std::vector<int> eraseIds;
 bool controlDirty=false,chromeControlDirty=false;
 auto isChromeCtrl=[](int cid){
  return (cid>=1000&&cid<=1009)||cid==30||cid==31||cid==33||cid==34||(cid>=1401&&cid<=1403)||cid==1006||cid==1008||(cid>=1250&&cid<=1255)||(cid>=1302&&cid<=1317&&cid!=1307&&cid!=1308&&cid!=1313&&cid!=1314&&cid!=1315&&cid!=1316);
 };
 // Ensure newly hovered control triggers entry sweep cleanly even with retained GPU layer caches.
 if(!MotionSnapMode()&&!MotionReduced()&&hover>=0){
  auto& hm=motion.controls[hover];
  if(!hm.wasHover){hm.sweep=0.f;hm.wasHover=true;active=true;}
 }
 for(auto& kv:motion.controls){
  auto& m=kv.second;
  const bool hot=(hover==kv.first);
  const bool pressed=(motion.pressedId==kv.first)||(drag==kv.first);
  const float th=hot?1.f:0.f,tp=pressed?1.f:0.f;
  if(!hot&&m.hover<0.01f&&!pressed&&m.press<0.01f&&m.sweep<0.f){
   eraseIds.push_back(kv.first);continue;
  }
  if(reduced){
   if(m.hover!=th||m.press!=tp||m.sweep>=0.f){controlDirty=true;if(isChromeCtrl(kv.first))chromeControlDirty=true;}
   m.hover=th;m.press=tp;m.sweep=-1.f;
  }else{
   if(!m.wasHover&&hot){m.sweep=0.f;controlDirty=true;if(isChromeCtrl(kv.first))chromeControlDirty=true;}
   if(!Settled(m.hover,th)){
    m.hover=Damp(m.hover,th,28.f,dt);controlDirty=true;if(isChromeCtrl(kv.first))chromeControlDirty=true;
    if(Settled(m.hover,th))m.hover=th;else active=true;
   }
   if(!Settled(m.press,tp)){
    m.press=Damp(m.press,tp,32.f,dt);controlDirty=true;if(isChromeCtrl(kv.first))chromeControlDirty=true;
    if(Settled(m.press,tp))m.press=tp;else active=true;
   }
   if(m.sweep>=0.f){
    m.sweep+=dt*2.4f;controlDirty=true;if(isChromeCtrl(kv.first))chromeControlDirty=true;
    if(m.sweep>=1.f)m.sweep=-1.f;else active=true;
   }
  }
  m.wasHover=hot;
 }
 for(int id:eraseIds)motion.controls.erase(id);
 // With retained VRAM caches on GPU, hover/sweep overlays render without rebuilding static layers!
 if(!motion.gpuCompositing){
  if(controlDirty)motion.stageDirty=true;
  if(chromeControlDirty)motion.chromeDirty=true;
 }

 if(motion.dirtyHover!=hover){
  if(!motion.gpuCompositing){
   if(isChromeCtrl(motion.dirtyHover)||isChromeCtrl(hover))motion.chromeDirty=true;
   if(!isChromeCtrl(motion.dirtyHover)||!isChromeCtrl(hover))motion.stageDirty=true;
  }
  motion.dirtyHover=hover;
 }

 motion.popupActive=(popupOpen||popupClosing);
 motion.anyTransientActive=active;
}

inline ControlMotion& MotionGetControl(int id){
 auto& m=motion.controls[id];
 const bool hot=(hover==id);
 if(hot&&m.hover==0.f&&!m.wasHover&&!MotionSnapMode()){
  if(MotionReduced())m.hover=1.f;
  else m.sweep=0.f;
  m.wasHover=true;
  motion.anyTransientActive=true;
 }
 return m;
}
inline float MotionSliderFraction(int id,float target){
 if(MotionReduced()||drag==id){
  motion.sliders[id]=target;return target;
 }
 auto it=motion.sliders.find(id);
 if(it==motion.sliders.end()){
  motion.sliders.emplace(id,target);return target;
 }
 float cur=it->second;
 if(!Settled(cur,target)){
  const float next=Damp(cur,target,34.f,motion.lastDt);
  if(Settled(next,target)){it->second=target;motion.stageDirty=true;return target;}
  it->second=next;
  motion.stageDirty=true;
  motion.anyTransientActive=true;
  return next;
 }
 return target;
}

inline bool MotionIsActive(){
 if(MotionSnapMode())return false;
 if(!window||IsIconic(window))return false;
 return motion.anyTransientActive||motion.framePending||MotionAmbientActive();
}
inline bool MotionHighRateNeeded(){
 if(motion.anyTransientActive||motion.framePending||motion.stageTrans.active||motion.popupActive||drag>=0)return true;
 return false;
}
inline int MotionDesiredRateHz(){
 if(MotionHighRateNeeded())return MotionActivePacingHz();
 if(!MotionAmbientActive())return 0;
 const float t=motion.ambientTime;
 const float comet=std::fmod(t,5.5f),shine=std::fmod(t+1.2f,5.8f);
 const float m0=std::fmod(t+0.4f,5.2f),m1=std::fmod(t+3.1f,7.6f);
 // 30Hz only during brief ambient sweep/meteor; 12Hz calm idle cosmos = minimal GPU wake/bandwidth on RTX 5080 & iGPUs.
 if(comet<1.65f||shine<1.8f||m0<1.15f||m1<1.15f)return 30;
 return 12;
}
inline bool MotionShouldPresentNow(){
 if(!motion.gpuCompositing||motion.chromeDirty||motion.stageDirty||motion.stageTrans.requestSnapshot)return true;
 if(!motion.qpcInit||motion.freq.QuadPart<=0)return true;
 const int hz=MotionDesiredRateHz();
 if(hz<=0)return motion.framePending;
 LARGE_INTEGER now{};QueryPerformanceCounter(&now);
 const double elapsed=double(now.QuadPart-motion.lastPresentQpc.QuadPart)/double(motion.freq.QuadPart);
 return elapsed>=(0.82/double(hz));
}
inline void MotionRecordPresent(){
 if(motion.qpcInit)QueryPerformanceCounter(&motion.lastPresentQpc);
 motion.lastPresentTickMs=GetTickCount64();
 motion.framePending=false;
}
inline void MotionSyncWaitableTimer(){
 if(!motion.frameTimer)return;
 const int hz=MotionDesiredRateHz();
 if(MotionIsActive()&&hz>0){
  LARGE_INTEGER due{};
  const LONGLONG period100ns=10'000'000LL/hz;
  LONGLONG wait100ns=period100ns;
  if(motion.framePending&&motion.qpcInit&&motion.freq.QuadPart>0&&motion.lastPresentQpc.QuadPart>0){
   LARGE_INTEGER now{};QueryPerformanceCounter(&now);
   const LONGLONG elapsed100ns=LONGLONG(double(now.QuadPart-motion.lastPresentQpc.QuadPart)*10'000'000.0/double(motion.freq.QuadPart));
   wait100ns=std::clamp(period100ns-elapsed100ns,20000LL,period100ns);
  }else{
   wait100ns=std::max<LONGLONG>(50000LL,period100ns);
  }
  due.QuadPart=-wait100ns;
  if(SetWaitableTimer(motion.frameTimer,&due,0,nullptr,nullptr,FALSE))motion.timerArmed=true;
 }else if(motion.timerArmed){
  CancelWaitableTimer(motion.frameTimer);
  motion.timerArmed=false;
 }
}

// Hoshizora & PRJ301_G2-main Motion Language Samplers
inline float MotionStarCorePulse(){
 if(!MotionAmbientActive())return 0.45f;
 return 0.5f+0.5f*std::sin(motion.ambientTime*1.8479957f);
}
inline float MotionOrbitSpinDeg(){
 if(!MotionAmbientActive())return 0.f;
 return std::fmod(motion.ambientTime*10.f,360.f);
}
inline float MotionOrbitFloatPx(){
 if(!MotionAmbientActive())return 0.f;
 return std::sin(motion.ambientTime*1.4959965f)*3.5f;
}
inline float MotionCometSweepFrac(){
 if(!MotionAmbientActive())return -1.f;
 const float phase=std::fmod(motion.ambientTime,5.5f);
 return phase<1.65f?(phase/1.65f):-1.f;
}
inline float MotionConstellationShineFrac(){
 if(!MotionAmbientActive())return -1.f;
 const float phase=std::fmod(motion.ambientTime+1.2f,5.8f);
 return phase<1.8f?(phase/1.8f):-1.f;
}
inline float MotionSpectrumPhase(){
 if(!MotionAmbientActive())return 0.f;
 return std::fmod(motion.ambientTime/8.0f,1.0f);
}
inline float MotionTwinkleAlpha(int idx){
 if(!MotionAmbientActive())return 0.4f;
 return 0.30f+0.55f*(0.5f+0.5f*std::sin(motion.ambientTime*1.1423973f+idx*1.23f));
}
inline float MotionNebulaBreath(){
 if(!MotionAmbientActive())return 0.5f;
 return 0.5f+0.5f*std::sin(motion.ambientTime*0.1495996f);
}
inline void MotionPanelArrive(int slotOrder,float& alphaFactor,float& offsetY){
 if(!motion.pageArriveActive||MotionReduced()){alphaFactor=1.f;offsetY=0.f;return;}
 const float delay=std::min(0.20f,slotOrder*0.036f);
 const float localT=std::clamp((motion.pageArriveT-delay)/0.26f,0.0f,1.0f);
 const float inv=1.0f-localT;
 const float easeOut=1.0f-inv*inv*inv;
 alphaFactor=0.22f+0.78f*easeOut;
 offsetY=12.f*(1.0f-easeOut);
}
