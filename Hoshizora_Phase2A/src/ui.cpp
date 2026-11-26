#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "protocol.h"
#include "portable_startup.h"
#include "mooncenter_effect_catalog.h"
#include "lianli_strimer_protocol.h"
#include <windowsx.h>
#include <gdiplus.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <commdlg.h>
#include <shellapi.h>
#include <vector>
#include <string>
#include <cmath>
#include <memory>
#include <cwchar>
#include <cstdlib>
#include <cstdio>
#include <map>
#include <unordered_map>
#include <mutex>
#include "ui_appearance.h"
#include "ui_background.h"
#include "ui_viewmodel.h"
#include "application_identity.h"
#include "application_foundation.h"
#include "hoshizora_effects.h"
#include "lighting_runtime.h"
#include "adapter_proxy.h"
#include "runtime_channel.h"
#include "lighting_session.h"
#include "vendor_sdk_location.h"
#include "pilot_catalog.h"
#include "compatibility_report.h"
#include "ui_first_run.h"

using namespace Gdiplus;
namespace {
constexpr UINT ResultMessage=WM_APP+1, InstallMessage=WM_APP+2;
constexpr int CanvasW=1110,CanvasH=720;
HWND window{},edits[4]{}; HFONT editFont{}; HBRUSH editBrush{};
ULONG_PTR graphicsToken{};
int page=0; bool offlineMode=false; float dpiScale=1; int scrollX=0,scrollY=0;
hoshizora::foundation::ControlMode controlMode=hoshizora::foundation::ControlMode::Preview;
bool liveAuthorized=false,statusReady=false,launchSafePreview=false,startupKnown=false,startupAutoConnect=false;
hoshizora::foundation::ConnectionFacts connectionFacts{};
hoshizora::foundation::ServiceInspection serviceInspection{};
uint64_t requestGeneration=0;
HANDLE requestThread{};
hoshizora::foundation::ConnectionStage connectionStage=hoshizora::foundation::ConnectionStage::Unknown;
int clientWidth=1110,clientHeight=720;
hoshi::AppearanceSettings appearance{},savedAppearance{};
hoshi::AppearanceStore appearanceStore;
hoshi::BackgroundCache background;
hoshi::CommandEvidence evidence;
hoshizora::runtime::LightingRuntime mockRuntime;
hoshizora::runtime::Snapshot mockSnapshot=mockRuntime.Inspect();
extern bool hardwareView,pilotBusy;extern rgb::Profile pilotProfile;
bool mockRuntimeView=false;uint32_t mockTargetMask=7;rgb::Profile mockProfile{};
bool appearanceDirty=false; std::wstring appearanceMessage;
std::unique_ptr<Bitmap> paintBuffer;
std::map<int,std::unique_ptr<Font>> fontCache;
Color selectedSurface(255,62,38,122),disabledInk(255,124,137,184);
unsigned blockedRequests=0,submittedRequests=0;
void Layout(); void UpdateEdits(); void Activate(int id);
RectF StageRect(); RectF StageInner(); float StageGridBottom(); float StageCtrlY(); float StageCtrlH();
float ColorColW(); RectF ColorCardRect(); RectF SettingsCardRect();
float SettingsSliderX(); float SettingsSliderW(); float SettingsSensW(); RectF ColorEditRect(int i);
inline RectF StrimerMatrixButtonRect();
struct Canvas;
void StageHeader(Canvas&g,const std::wstring&title,const std::wstring&sub,float rightReserved=0.f);
bool framelessChrome=false;
bool IsFramelessWindow(HWND h){return framelessChrome&&h==window;}

rgb::Settings state{}; rgb::Response last{};
float scale=1,offsetX=0,offsetY=0,extraX=0,extraY=0;
bool connected=false,busy=false,startup=false,syncEdits=false,dirty=false,strimerDirty=false,serviceBusy=false,selfTest=false;
uint64_t editRevision=0;
int editing=0,hover=-1,focus=-1,drag=-1,pendingPopupId=-1,connectAttempts=0;
bool keyboardFocus=false;
bool moonPage=false,moonDirty=false,moonNativeApplied=false;
uint64_t moonRevision=0;
int moonPort=0,moonTab=5,moonRegion=5;bool fanDirty=false,bootDirty=false;
std::wstring status=L"Ready to connect. Your current lighting is unchanged.";
std::wstring screenshot,testReport;
bool ConfirmHardware(const wchar_t* action,const wchar_t* impact,bool allowDiscovery=false){
 if(hoshizora::foundation::BetaSafe||selfTest||launchSafePreview||(offlineMode&&!allowDiscovery))return false;
 return MessageBoxW(window,impact,action,MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)==IDOK;
}
Color bg(255,12,16,25),panel(255,21,27,40),card(255,28,35,50),line(255,46,55,73),muted(255,146,157,177),ink(255,238,241,247),accent(255,239,64,151),cyan(255,76,211,225);
struct Hit { int id; RectF box; std::wstring label; };
std::vector<Hit> hits,chromeHits,stageHits,dropdownHits;
std::vector<Hit>* activeHitSink=&hits;
inline void RebuildHits(){
 hits.clear();
 hits.reserve(chromeHits.size()+stageHits.size()+dropdownHits.size());
 hits.insert(hits.end(),chromeHits.begin(),chromeHits.end());
 hits.insert(hits.end(),stageHits.begin(),stageHits.end());
 hits.insert(hits.end(),dropdownHits.begin(),dropdownHits.end());
}
struct EffectInfo { int id; const wchar_t*name; const wchar_t*detail; };
// Display order and legacy conversion come from the shared HOSHIZORA catalog.
// The retained UI/IPC stores v7 IDs only at this compatibility boundary.
const auto effects=[](){
 std::array<EffectInfo,16> out{};
 const wchar_t* details[]={L"Solid color",L"Intermittent flash",L"Soft fade",L"Color motion",L"Bright bursts",L"Audio reactive",L"Smooth color pulse",L"Audio reactive",L"Audio reactive",L"Full spectrum",L"Color transition",L"Scattered light",L"GPU temperature",L"Screen ambience",L"Color sweep",L"Rhythmic wave"};
 for(size_t i=0;i<out.size();++i)out[i]={hoshizora::Effects[i].legacyV7,hoshizora::Effects[i].name,details[i]};return out;
}();
const wchar_t* moonEffects[]={L"Static Color",L"Rainbow",L"Gradient Rainbow",L"Breathing",L"Breathing Rainbow",L"Raceway",L"Tiling",L"Fade Out",L"Trail",L"Scan",L"Building Blocks",L"Disco",L"Expand and Contract",L"Lightning",L"Addressing"};
std::wstring MoonEffectName(int id){return id>=0&&id<(int)std::size(moonEffects)?moonEffects[id]:L"Unsupported preset";}
bool SpaceSupported(int id){return (id>=0&&id<=4)||id==10||id==11||id>=14;}
rgb::Profile& DeviceProfile(){return editing==2?state.ram:(editing==3?state.pcb:state.gpu);}
bool FollowsLink(){return editing>0&&(state.synchronized||state.space)&&(state.targetMask&(1u<<(editing-1)));}
bool GlobalInactive(){return page==6?false:editing==0&&!state.synchronized&&!state.space;}
bool ReadOnlyProfile(){return page==6?state.strimer.mode!=static_cast<uint32_t>(rgb::StrimerMode::Studio):(page==2&&hardwareView?pilotBusy:page==2&&mockRuntimeView?false:GlobalInactive()||FollowsLink());}
bool ColorEditable(){
 if(ReadOnlyProfile())return false;
 if(page==6)return state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio);
 if(page==2&&mockRuntimeView){bool rgb=false;for(size_t i=0;i<5;i++)if(mockTargetMask&(1u<<i))rgb|=hoshizora::Has(mockSnapshot.devices[i].record.lighting,hoshizora::Rgb);return rgb;}
 return true;
}
bool IsMusic(int effect){return effect==10||effect==11||effect==14||effect==15;}
rgb::Profile& Profile(){return page==6?state.strimer.studio:page==2&&hardwareView?pilotProfile:page==2&&mockRuntimeView?mockProfile:(editing==0||FollowsLink()?state.global:DeviceProfile());}
struct EffectControls { bool speed=false,brightness=false,sensitivity=false,direction=false; };
EffectControls ControlsFor(int effect){
 hoshizora::EffectId id;if(!hoshizora::FromLegacyV7Effect(effect,id))return {};
 const auto flags=hoshizora::FindEffect(id)->parameters;
 return {bool(flags&hoshizora::Speed),bool(flags&hoshizora::Brightness),bool(flags&hoshizora::Sensitivity),bool(flags&hoshizora::Direction)};
}
EffectControls EffectiveControls(){
 auto c=ControlsFor(Profile().effect);
 if(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio)){
  if(Profile().effect==static_cast<int>(rgb::Effect::NewStart))c.sensitivity=true;
  if(state.strimer.studioMatrixMode!=0){
   if(const auto* mi=hoshizora::pilot::strimer::FindNativeEffect(static_cast<uint8_t>(state.strimer.studioMatrixMode))){
    if(mi->speed)c.speed=true;
    if(mi->direction)c.direction=true;
   }
  }
 }
 return c;
}
bool ControlEnabled(int id){if(ReadOnlyProfile())return false;auto c=EffectiveControls();if(id==72&&page==6&&Profile().effect==static_cast<int>(rgb::Effect::NewStart))return state.strimer.audioReactiveMeteor!=0;return id==70?c.speed:(id==71?c.brightness:(id==72?c.sensitivity:((id==74||id==75)?c.direction:true)));}
float SliderFraction(int value,int minimum,int maximum){return std::clamp((value-minimum)/static_cast<float>(maximum-minimum),0.f,1.f);}
int SliderValueAt(float x,float origin,float width,int minimum,int maximum){return minimum+static_cast<int>(std::lround(std::clamp((x-origin)/width,0.f,1.f)*(maximum-minimum)));}
void ScheduleUiRepaint(bool dirtyStage=true,bool dirtyChrome=false);
void Dirty(){if(!(page==2&&(mockRuntimeView||hardwareView))){dirty=true;++editRevision;if(page==6)strimerDirty=true;}ScheduleUiRepaint(true,true);}
void MoonDirty(){moonDirty=true;++moonRevision;ScheduleUiRepaint(true,true);}
rgb::MoonPreset& MoonPreset(){return state.moon.perPort==1?(state.moonExtra.asyncEnabled?state.moonExtra.ports[std::clamp(moonPort,0,9)].regions[moonRegion]:state.moon.ports[std::clamp(moonPort,0,9)]):state.moon.preset;}
int MoonEffectIndex(){return rgb::moon::EffectIndex(MoonPreset().effect,state.moon.perPort==2);}
bool MoonEditable(){return state.moon.mode==1;}
bool MoonStreamReady(){return last.moon.streamSupported&&state.synchronized&&!state.space&&!dirty;}
bool MoonCanApply(){return connected&&!busy&&last.moon.connected&&(moonTab==3||(moonTab!=4&&state.moon.mode>=1&&state.moon.mode<=3&&(state.moon.mode!=2||MoonStreamReady())));}
bool MoonCanSave(){return connected&&!busy&&last.moon.connected&&state.moon.mode==1&&!moonDirty&&(!bootDirty||last.moon.bootMode!=1)&&moonNativeApplied;}
bool IsDropdownOpenFor(int id);void OpenDropdownFor(int id);void DropdownSyncEditVisibility();
#include "ui_motion.h"
#include "ui_gpu_present.h"
#include "ui_components.h"
std::wstring Utf8(const char*s,size_t n){size_t len=0;while(len<n&&s[len])++len;if(!len)return L"Unknown device";int count=MultiByteToWideChar(CP_UTF8,0,s,(int)len,nullptr,0);if(count<=0)return L"RGB device";std::wstring v(count,L' ');MultiByteToWideChar(CP_UTF8,0,s,(int)len,v.data(),count);return v;}
std::vector<const rgb::Device*> PcbZones(){
 std::vector<const rgb::Device*> zones;uint32_t seen=0;
 for(uint32_t i=0;i<last.deviceCount&&i<32;i++){auto&d=last.devices[i];if(d.kind!=4||d.index<0||d.index>=32)continue;uint32_t bit=uint32_t{1}<<d.index;if(seen&bit)continue;seen|=bit;zones.push_back(&d);}return zones;
}
bool SelectPcbZone(int nativeIndex){
 auto zones=PcbZones();if(zones.empty())return false;
 if(nativeIndex==-1){state.pcbZoneMask=0xFFFFFFFFu;Dirty();return true;}
 for(auto*d:zones)if(d->index==nativeIndex){state.pcbZoneMask=uint32_t{1}<<nativeIndex;Dirty();return true;}return false;
}
std::wstring PcbZoneLabel(){
 auto zones=PcbZones();if(zones.empty())return L"PCB zones: scan first  ▾";
 if(state.pcbZoneMask==0xFFFFFFFFu)return L"All PCB zones  ▾";
 int count=0;const rgb::Device*only=nullptr;for(auto*d:zones)if(state.pcbZoneMask&(uint32_t{1}<<d->index)){++count;only=d;}
 if(count==1)return Utf8(only->name,128)+L"  ▾";
 return count?L"PCB zones: "+std::to_wstring(count)+L" selected  ▾":L"PCB zones: select  ▾";
}
bool ScmServiceInstalled(){
#ifdef HOSHIZORA_PORTABLE_RUNTIME
 return false;
#else
 SC_HANDLE mgr=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);if(!mgr)return false;
 SC_HANDLE svc=OpenServiceW(mgr,rgb::ServiceName,SERVICE_QUERY_STATUS);
 const bool found=svc!=nullptr;
 if(svc)CloseServiceHandle(svc);CloseServiceHandle(mgr);
 return found;
#endif
}
bool LocalServiceBinaryPresent(){
 return GetFileAttributesW((rgb::ExeDir()+L"\\"+hoshizora::ServiceBinary).c_str())!=INVALID_FILE_ATTRIBUTES;
}
[[maybe_unused]] bool LocalTaskStartupAvailable(){
 std::wstring helper,dir;
 return LocalServiceBinaryPresent()&&rgb::PortableStartupHelperPath(helper,dir);
}
bool UsesTaskSchedulerStartup(){
#ifdef HOSHIZORA_PORTABLE_RUNTIME
 return true;
#else
 return !ScmServiceInstalled()&&LocalTaskStartupAvailable();
#endif
}
bool ServiceRamNeedsAdminRestart(){
 if(selfTest||offlineMode||!connected||mockRuntimeView)return false;
 if(!state.enabled||!(state.targetMask&2u)||!state.ram.enabled)return false;
 for(uint32_t i=0;i<last.deviceCount&&i<32;i++)if(last.devices[i].kind==2)return false;
 const std::wstring msg(last.message,wcsnlen(last.message,512));
 const bool needsElev=msg.find(L"CTIIO")!=std::wstring::npos||msg.find(L"Administrator")!=std::wstring::npos||msg.find(L"LocalSystem")!=std::wstring::npos;
 if(!needsElev)return false;
 return UsesTaskSchedulerStartup()||ScmServiceInstalled()||LocalServiceBinaryPresent();
}
std::wstring DeviceSubtitle(int kind){
 if(kind==2&&ServiceRamNeedsAdminRestart())return L"Needs Admin service · click Rescan";
 if(kind==4){
  auto zones=PcbZones();if(zones.empty())return L"Not detected yet";
  int count=0;const rgb::Device*only=nullptr;
  for(auto*d:zones)if(state.pcbZoneMask&(uint32_t{1}<<d->index)){++count;only=d;}
  if(count==1)return Utf8(only->name,128);
  return count?std::to_wstring(count)+L" zones selected":L"Selected zone not detected";
 }
 int count=0,firstLeds=-1,totalLeds=0;bool uniform=true,known=true;const rgb::Device*first=nullptr;
 for(uint32_t i=0;i<last.deviceCount&&i<32;i++){
  auto&d=last.devices[i];if(d.kind!=kind)continue;
  if(!first){first=&d;firstLeds=d.leds;}else if(d.leds!=firstLeds)uniform=false;
  ++count;known=known&&d.leds>0;totalLeds+=std::max(0,d.leds);
 }
 if(!first)return L"Not detected yet";
 if(kind==1)return Utf8(first->name,128);
 std::wstring label=std::to_wstring(count)+(count==1?L" module":L" modules");
 if(known)label+=L" · "+std::to_wstring(uniform?firstLeds:totalLeds)+(uniform&&count>1?L" LEDs each":(uniform?L" LEDs":L" LEDs total"));
 return label;
}

bool StartupEnabled(){
#ifdef HOSHIZORA_PORTABLE_RUNTIME
 bool on=false;startupKnown=rgb::ReadPortableStartup(on);return on;
#else
 startupKnown=false; SC_HANDLE mgr=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
 if(mgr){
  SC_HANDLE svc=OpenServiceW(mgr,rgb::ServiceName,SERVICE_QUERY_CONFIG);bool on=false;
  if(svc){
   DWORD n=0;QueryServiceConfigW(svc,nullptr,0,&n);
   if(n){std::vector<BYTE>b(n);auto*c=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(b.data());if(QueryServiceConfigW(svc,c,n,&n)){startupKnown=true;on=c->dwStartType==SERVICE_AUTO_START;}}
   CloseServiceHandle(svc);CloseServiceHandle(mgr);return on;
  }
  CloseServiceHandle(mgr);
 }
 if(LocalTaskStartupAvailable()){bool on=false;startupKnown=rgb::ReadPortableStartup(on);return on;}
 return false;
#endif
}
void EffectGrid(Canvas&g){
 const RectF in=StageInner();const float headY=124.f,gridTop=152.f,colGap=8.f,rowGap=8.f;
 const float tileH=std::max(50.f,(StageGridBottom()-gridTop-rowGap*2.f)/3.f);
 std::wstring title=page==6?L"✦ STRIMER STUDIO · SELECT AN HOSHIZORA EFFECT":(GlobalInactive()?L"ENABLE LINK DEVICES TO EDIT SHARED LIGHTING":(ReadOnlyProfile()?L"SHARED EFFECT · EDIT IN GLOBAL":L"✦ CHOOSE AN EFFECT"));
 Text(g,title,in.X,headY,in.Width-280.f,24,10.5f,muted,true,StringAlignmentNear,true);
 if(editing>0){
  Button(g,77,RectF(in.GetRight()-276,headY,126,24),DeviceProfile().enabled?L"Device LED: On":L"Device LED: Off",DeviceProfile().enabled,false,true,true);
  Button(g,78,RectF(in.GetRight()-142,headY,142,24),state.synchronized?(FollowsLink()?L"Following Link":L"Independent"):L"Link is off",FollowsLink(),false,state.synchronized,true);
 }else if(page==6){
  Button(g,1206,RectF(in.GetRight()-214,headY,108,24),L"Ch1 · 24-Pin",(state.strimer.channelMask&1u)!=0,false,true,true);
  Button(g,1207,RectF(in.GetRight()-98,headY,98,24),L"Ch2 · GPU",(state.strimer.channelMask&2u)!=0,false,true,true);
 }else{
  Text(g,L"16 lighting styles",in.GetRight()-160,headY,160,24,11.f,muted,false,StringAlignmentFar,true);
 }
 int active=Profile().effect;
 for(size_t i=0;i<std::size(effects);i++){
  auto&e=effects[i];bool lastRow=i>=12;
  float cols=lastRow?4.f:6.f;float width=(in.Width-colGap*(cols-1.f))/cols;
  float x=in.X+(lastRow?(i-12)*(width+colGap):(i%6)*(width+colGap)),y=gridTop+(i/6)*(tileH+rowGap);
  bool selected=active==e.id,blocked=e.id==9&&!state.synchronized;
  EffectTile(g,100+e.id,RectF(x,y,width,tileH),e.id,e.name,e.detail,selected,blocked,!ReadOnlyProfile(),int(i%6+i/6));
 }
}
void SpacePanel(Canvas&g){
 const RectF in=StageInner();
 Text(g,L"SPACE • DEVICE PLACEMENT",in.X,124,in.Width-290,20,10.5f,muted,true,StringAlignmentNear,true);
 Text(g,L"Drag devices inside the arena to align spatial wave effects.",in.X,141,in.Width-290,14,9.8f,muted,false,StringAlignmentNear,true);
 std::wstring selectedEffect=L"Choose effect";for(auto&e:effects)if(e.id==state.global.effect&&SpaceSupported(e.id))selectedEffect=L"Effect: "+std::wstring(e.name)+L"  ▾";
 Button(g,62,RectF(in.GetRight()-276,122,276,26),selectedEffect,false,false,true,true);
 RectF arena(in.X,158,510.f+extraX*.62f,StageGridBottom()-158.f);
 Round(g,arena,10,Color(180,8,12,28),Color(65,165,180,252));
 const Color gridCol(45,165,180,252);
 for(int i=1;i<10;i++)DrawLine(g,arena.X+arena.Width*i/10,arena.Y,arena.X+arena.Width*i/10,arena.GetBottom(),gridCol,1.f);
 for(int i=1;i<5;i++)DrawLine(g,arena.X,arena.Y+arena.Height*i/5,arena.GetRight(),arena.Y+arena.Height*i/5,gridCol,1.f);
 for(int k=0;k<3;k++){
  int px=k==0?state.gpuX:(k==1?state.ramX:state.pcbX),py=k==0?state.gpuY:(k==1?state.ramY:state.pcbY);bool selected=(state.targetMask&(1u<<k))!=0;
  float x=arena.X+28+(arena.Width-56)*px/100,y=arena.Y+20+(arena.Height-40)*py/100;
  const int nodeId=k==2?63:60+k;
  const ControlMotion& cm=MotionGetControl(nodeId);
  const float liftY=MotionReduced()?0.f:(-1.5f*cm.hover);
  RectF hitBox(x-28,y-19,56,38),drawBox(x-28,y-19+liftY,56,38);
  if(selected||cm.hover>0.04f)DrawGlowHalo(g,drawBox,8.f,Color(BYTE((selected?95:60)+40*cm.hover),139,92,246),4.f,2);
  Round(g,drawBox,8,selected?selectedSurface:MixColor(card,Color(195,38,48,104),cm.hover),selected?accent:MixColor(line,Color(175,167,139,250),cm.hover));
  HardwareIcon(g,k,x-20,y-10+liftY,selected?cyan:muted);
  Register(nodeId,hitBox,k==0?L"Move GPU":(k==1?L"Move RAM":L"Move PCB"));
  if(keyboardFocus&&focus==nodeId)DrawFocusRing(g,drawBox,8.f);
 }
 const float rx=arena.GetRight()+16.f,rw=in.GetRight()-rx;
 Text(g,L"POSITION / 100 × 100",rx,154,rw,18,10.f,muted,true,StringAlignmentNear,true);
 Slider(g,64,rx,176,rw,L"GPU · horizontal",state.gpuX,100);
 Slider(g,65,rx,224,rw,L"RAM · horizontal",state.ramX,100);
 Slider(g,66,rx,272,rw,L"PCB · horizontal",state.pcbX,100);
 Text(g,L"Drag vertically. Select outputs on Devices.",rx,322,rw,18,10.f,muted,false,StringAlignmentNear,true);
}
inline std::wstring StrimerStudioMatrixLabel(){
 if(state.strimer.studioMatrixMode==0)return L"Matrix: None (Hoshizora)  ▾";
 const auto* info=hoshizora::pilot::strimer::FindNativeEffect(static_cast<uint8_t>(state.strimer.studioMatrixMode));
 return std::wstring(L"Matrix: ")+(info?info->name:L"Custom")+L"  ▾";
}
inline std::wstring StrimerMatrixHint(uint8_t mode,int studioEffect){
 const auto* info=hoshizora::pilot::strimer::FindNativeEffect(mode);
 const wchar_t* mName=info?info->name:L"Matrix";
 const bool audioDriven=(studioEffect==10||studioEffect==11||studioEffect==14||studioEffect==15)||(studioEffect==16&&state.strimer.audioReactiveMeteor!=0);
 return std::wstring(mName)+(audioDriven?L" active · audio & beat bursts drive 6×27 LED choreography.":L" active · Studio color & effect energy drive 6×27 LEDs.");
}
bool IsPopupControl(int id){
 return id==62||id==76||id==508||id==509||id==567||id==613||(page==6&&id==1208)||(page==2&&mockRuntimeView&&id==1201)||(page==2&&hardwareView&&(id==1307||id==1308));
}
void Controls(Canvas&g){
 auto&p=Profile();bool editable=ColorEditable(),music=IsMusic(p.effect);
 const RectF cc=ColorCardRect(),sc=SettingsCardRect();
 GlassPanel(g,cc,14.f,true);
 Text(g,L"COLOR",cc.X+14,cc.Y+12,60,22,10.5f,muted,true,StringAlignmentNear,true);
 if(music){
  Button(g,79,RectF(cc.GetRight()-216,cc.Y+9,96,24),L"Single color",!p.musicRainbow,false,editable,true);
  Button(g,80,RectF(cc.GetRight()-114,cc.Y+9,102,24),L"Rainbow RGB",p.musicRainbow,false,editable,true);
 }
 float colorY=cc.Y+42.f,colorH=music?42.f:56.f;
 Color color(255,p.red,p.green,p.blue);
 if(editable)DrawGlowHalo(g,RectF(cc.X+14,colorY,cc.Width-28,colorH),10.f,Color(65,p.red,p.green,p.blue),5.f,2);
 Round(g,RectF(cc.X+14,colorY,cc.Width-28,colorH),10.f,color,Color(110,255,255,255));
 Text(g,editable?L"Choose color":(mockRuntimeView?L"Brightness-only output":GlobalInactive()?L"Enable Link devices first":L"Edit color in Global"),cc.X+22,colorY,cc.Width-44,colorH,13.f,(p.red*299+p.green*587+p.blue*114>140000)?Color(255,20,22,30):ink,true,StringAlignmentCenter,true);
 if(editable)Register(40,RectF(cc.X+14,colorY,cc.Width-28,colorH),L"Choose RGB color");
 Color colors[]={Color(255,239,64,151),Color(255,111,94,245),Color(255,76,211,225),Color(255,55,217,144),Color(255,255,199,77),Color(255,255,255,255)};
 const float swW=(cc.Width-28.f-30.f)/6.f,swY=cc.Y+(music?94.f:108.f);
 for(int i=0;i<6;i++){
  RectF sr(cc.X+14+i*(swW+6.f),swY,swW,22.f);
  bool match=p.red==colors[i].GetR()&&p.green==colors[i].GetG()&&p.blue==colors[i].GetB();
  if(match)DrawGlowHalo(g,sr,6.f,colors[i],4.f,2);
  Round(g,sr,6.f,colors[i],match?ink:Color(70,255,255,255));
  if(editable)Register(45+i,sr,L"Color preset "+std::to_wstring(i+1));
 }
 const wchar_t*labels[]={L"R",L"G",L"B"};
 const float rgbStep=(cc.Width-28.f)/3.f;
 for(int i=0;i<3;i++){
  RectF er=ColorEditRect(i);
  Text(g,labels[i],cc.X+14+i*rgbStep,er.Y,16,er.Height,11.5f,muted,true,StringAlignmentNear,true);
  Round(g,RectF(er.X-2,er.Y-1,er.Width+4,er.Height+2),6.f,Color(220,10,15,36),Color(65,165,180,252));
 }
 RectF hx=ColorEditRect(3);
 Text(g,L"HEX",cc.X+14,hx.Y,36,hx.Height,10.5f,muted,true,StringAlignmentNear,true);
 Round(g,RectF(hx.X-2,hx.Y-1,hx.Width+4,hx.Height+2),6.f,Color(220,10,15,36),Color(85,167,139,250));
 Text(g,L"sRGB",cc.GetRight()-52,hx.Y,38,hx.Height,10.5f,muted,false,StringAlignmentFar,true);
 if(editable)for(int i=0;i<4;i++)Register(200+i,ColorEditRect(i),i<3?L"RGB channel":L"Hexadecimal color");

 auto available=EffectiveControls();
 const bool strimerStudio=(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio));
 const bool studioMatrixActive=strimerStudio&&state.strimer.studioMatrixMode!=0;
 const bool strimerMeteorOption=strimerStudio&&p.effect==static_cast<int>(rgb::Effect::NewStart);
 const bool strimerMeteorAudio=strimerMeteorOption&&state.strimer.audioReactiveMeteor!=0;
 std::wstring profileLabel=page==6?L"STRIMER STUDIO":(state.space?L"SPACE":(editing==0?L"GLOBAL":(editing==2?L"RAM":(editing==3?L"PCB":L"GPU"))));
 if(page!=6&&GlobalInactive())profileLabel+=L" · LINK IS OFF";else if(page!=6&&ReadOnlyProfile())profileLabel+=L" · FOLLOWING LINK";
 GlassPanel(g,sc,14.f,true);
 Text(g,L"EFFECT SETTINGS · "+(hardwareView?L"SESSION PROFILE":mockRuntimeView?L"MOCK PROFILE":profileLabel),sc.X+18,sc.Y+12,sc.Width-260,22,10.5f,muted,true,StringAlignmentNear,true);
 if(strimerStudio)Button(g,1208,StrimerMatrixButtonRect(),StrimerStudioMatrixLabel(),studioMatrixActive,false,true,true);
 else if(page!=6&&!mockRuntimeView&&!hardwareView&&((state.targetMask&4)||editing==3))Button(g,76,RectF(sc.GetRight()-224,sc.Y+9,210,26),PcbZoneLabel(),false,false,true,true);
 editable=!ReadOnlyProfile();
 Slider(g,70,SettingsSliderX(),sc.Y+48,SettingsSliderW(),studioMatrixActive&&available.speed?L"Speed (Matrix & Effect)":L"Speed",p.speed,5,L"",1,available.speed&&editable,available.speed&&!editable);
 Slider(g,71,SettingsSliderX(),sc.Y+106,SettingsSliderW(),music?L"Peak brightness":(page==6?L"Strimer brightness":L"Brightness"),p.brightness,100,L"%",0,available.brightness&&editable,available.brightness&&!editable);
 Slider(g,72,SettingsSliderX(),sc.Y+164,SettingsSensW(),strimerMeteorOption?L"Audio gate sensitivity":(music?L"Audio gain / sensitivity":L"Sensitivity"),p.sensitivity,100,L"",0,available.sensitivity&&editable&&(!strimerMeteorOption||strimerMeteorAudio),available.sensitivity&&!editable);
 if(strimerMeteorOption){
  Text(g,L"Silence pauses at last position; eases up when sound returns.",SettingsSliderX(),sc.Y+212,SettingsSensW(),22,9.5f,muted,false,StringAlignmentNear,true);
  Button(g,1203,RectF(SettingsSliderX(),sc.GetBottom()-38,SettingsSensW(),26),strimerMeteorAudio?L"Audio reactive meteor: ON":L"Audio reactive meteor: OFF",strimerMeteorAudio,false,editable,true);
 }else if(studioMatrixActive){
  Text(g,StrimerMatrixHint(static_cast<uint8_t>(state.strimer.studioMatrixMode),p.effect),SettingsSliderX(),sc.Y+216,SettingsSensW(),36,10.f,cyan);
 }
 const float dirX=SettingsSliderX()+SettingsSensW()+16.f,dirW=sc.GetRight()-16.f-dirX,dirBtnW=(dirW-8.f)/2.f;
 Text(g,available.direction?L"DIRECTION":L"DIRECTION · NOT USED",dirX,sc.Y+164,dirW,20,10.f,available.direction?muted:Color(255,100,112,145),true,StringAlignmentNear,true);
 Button(g,74,RectF(dirX,sc.Y+192,dirBtnW,30),L"↶ Left",p.direction==0,false,available.direction&&editable,true);
 Button(g,75,RectF(dirX+dirBtnW+8.f,sc.Y+192,dirBtnW,30),L"Right ↷",p.direction==1,false,available.direction&&editable,true);
}
#include "mooncenter_ui_panels.h"
#include "strimer_ui_panel.h"
#include "ui_pilot_runtime.h"
#include "ui_mock_runtime.h"
#include "ui_layout.h"
#include "ui_dropdown.h"
#include "ui_pages.h"
void ScheduleUiRepaint(bool dirtyStage,bool dirtyChrome){
 if(dirtyStage)motion.stageDirty=true;
 if(dirtyChrome)motion.chromeDirty=true;
 motion.framePending=true;
 if(!window)return;
 if(!motion.gpuCompositing)InvalidateRect(window,nullptr,FALSE);
 else MotionSyncWaitableTimer();
}
void UpdateEdits(){syncEdits=true;for(auto edit:edits)EnableWindow(edit,ColorEditable());auto&p=Profile();SetWindowTextW(edits[0],std::to_wstring(p.red).c_str());SetWindowTextW(edits[1],std::to_wstring(p.green).c_str());SetWindowTextW(edits[2],std::to_wstring(p.blue).c_str());wchar_t hex[8];swprintf(hex,8,L"#%02X%02X%02X",p.red,p.green,p.blue);SetWindowTextW(edits[3],hex);syncEdits=false;}
// The mailbox owns any completed reply until the UI consumes it. Closing the
// window clears its target under the same lock used by the worker: no dangling
// LPARAM pointer, HWND reuse delivery, or leak after a successful PostMessage.
struct Job;
struct ReplyMailbox {std::mutex lock;HWND target{};std::unique_ptr<Job> reply;};
std::shared_ptr<ReplyMailbox> mailbox;
struct Job { HWND target{};rgb::Request q{};rgb::Response r{};bool success=false,probe=false;DWORD error=0;uint64_t revision=0,moonRevision=0,generation=requestGeneration;hoshizora::foundation::ServiceInspection inspected{};std::shared_ptr<ReplyMailbox> delivery;explicit Job(HWND h):target(h){} };
bool UiExchange(const rgb::Request&q,rgb::Response&r,DWORD timeout){
 if(hoshizora::foundation::BetaSafe&&!hoshi::ReadOnlyCommand(q.command))return false;
#ifdef HOSHIZORA_UI_INTEGRATION
#ifdef HOSHIZORA_UI_TEST_PIPE
 return rgb::Exchange(q,r,timeout,HOSHIZORA_UI_TEST_PIPE);
#else
 return rgb::Exchange(q,r,timeout,rgb::MockPipeName); // Separately compiled test executable only.
#endif
#else
 return rgb::Exchange(q,r,timeout);
#endif
}
DWORD WINAPI ExchangeWorker(void*ptr){
 std::unique_ptr<Job> j(static_cast<Job*>(ptr));auto destination=j->delivery;
 if(j->probe){
#ifdef HOSHIZORA_UI_INTEGRATION
  j->inspected={}; // Fixture transport is not SCM evidence.
#else
  j->inspected=hoshizora::foundation::InspectService(); // Read-only query, off UI thread.
#endif
 }
 j->success=UiExchange(j->q,j->r,hoshi::ReadOnlyCommand(j->q.command)?1200:25000);j->error=GetLastError();
 std::lock_guard<std::mutex> guard(destination->lock);
 if(destination->target==j->target){destination->reply=std::move(j);if(!PostMessageW(destination->target,ResultMessage,0,0))destination->reply.reset();}
 return 0;
}
void Request(rgb::Command command,rgb::MoonControl control={},bool explicitCheck=false){
 using namespace hoshizora::foundation;
 bool check=explicitCheck&&command==rgb::Command::Status&&CanCheckConnection(launchSafePreview,selfTest,busy,serviceBusy);
 bool discovery=CanDiscoveryAction(command,launchSafePreview,selfTest,connected,last.moon.conflict);
 if(BetaSafe&&!hoshi::ReadOnlyCommand(command)){++blockedRequests;status=L"Beta Safe blocks hardware commands, service startup changes and profile restore.";ScheduleUiRepaint(true,true);return;}
 if(!check&&!discovery&&(selfTest||offlineMode||(!connected&&!hoshi::ReadOnlyCommand(command)))){++blockedRequests;status=L"Preview: no hardware command sent. Use Check connection for a read-only status request.";ScheduleUiRepaint(true,true);return;}
 if(!check&&!discovery&&!CanSubmit(controlMode,hoshi::ReadOnlyCommand(command),connected,liveAuthorized&&statusReady,launchSafePreview)){++blockedRequests;status=L"Live control is not authorized. No hardware command sent.";ScheduleUiRepaint(true,true);return;}
 if(busy||serviceBusy)return;
 if(requestThread){WaitForSingleObject(requestThread,INFINITE);CloseHandle(requestThread);requestThread=nullptr;}
 ++submittedRequests;++requestGeneration;
 if(check){liveAuthorized=false;statusReady=false;controlMode=ControlMode::Preview;connectionFacts.live=EvidenceValue::No;}
 if(!hoshi::ReadOnlyCommand(command))evidence.Begin(static_cast<unsigned>(command));auto*j=new Job{window};j->delivery=mailbox;j->probe=check;j->q.command=command;j->q.settings=state;j->q.control=control;if(command==rgb::Command::MoonFan)j->q.settings.moonExtra.fan.managed=1;if(command==rgb::Command::Startup)j->q.settings.enabled=!startup;j->revision=editRevision;j->moonRevision=moonRevision;
 requestThread=CreateThread(nullptr,0,ExchangeWorker,j,0,nullptr);if(!requestThread){delete j;status=L"Could not start the service request.";return;}busy=true;status=check?L"Checking connection (read-only)…":L"Waiting for service response…";ScheduleUiRepaint(true,true);
}
void CloseRequests(){
 ++requestGeneration;
 if(mailbox){std::lock_guard<std::mutex> guard(mailbox->lock);mailbox->target=nullptr;mailbox->reply.reset();}
 // Beta Safe permits only bounded read-only exchanges (Status <= 1200 ms).
 // Join before graphics/global teardown. No callback can target another HWND.
 if(requestThread){WaitForSingleObject(requestThread,INFINITE);CloseHandle(requestThread);requestThread=nullptr;}
 busy=false;mailbox.reset();
}
struct StartJob{HWND target;bool restartElevated=false;};
DWORD WINAPI StartWorker(void*ptr){
 std::unique_ptr<StartJob>j(static_cast<StartJob*>(ptr));
#ifdef HOSHIZORA_BETA_SAFE
 PostMessageW(j->target,InstallMessage,ERROR_ACCESS_DISABLED_BY_POLICY,0);return 0;
#else
 DWORD code=ERROR_SUCCESS;bool launched=false;
 if(j->restartElevated){
  rgb::Request stopReq{};stopReq.command=rgb::Command::Stop;rgb::Response stopRep{};
  rgb::Exchange(stopReq,stopRep,1500);
  const ULONGLONG waitUntil=GetTickCount64()+2500;
  while(GetTickCount64()<waitUntil){
   HANDLE owner=OpenMutexW(SYNCHRONIZE,FALSE,L"Global\\LumaRgbBeta11.Owner");
   if(!owner)break;
   CloseHandle(owner);
   Sleep(50);
  }
 }else{
  rgb::Request statusRequest{};rgb::Response statusReply{};launched=rgb::Exchange(statusRequest,statusReply,150)!=FALSE;
 }
 if(!launched){
#ifndef HOSHIZORA_PORTABLE_RUNTIME
  SC_HANDLE manager=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
  SC_HANDLE service=manager?OpenServiceW(manager,rgb::ServiceName,SERVICE_START):nullptr;
  if(service){
   launched=StartServiceW(service,0,nullptr)!=FALSE;
   if(!launched&&GetLastError()==ERROR_SERVICE_ALREADY_RUNNING)launched=true;
   if(!launched)code=GetLastError();
   CloseServiceHandle(service);CloseServiceHandle(manager);
  }else{
   code=GetLastError();
   if(manager)CloseServiceHandle(manager);
#else
  {
#endif
   if(LocalServiceBinaryPresent()){
    const std::wstring exeDir=rgb::ExeDir();
    const std::wstring executable=exeDir+L"\\"+hoshizora::ServiceBinary;
    if(rgb::IsCurrentProcessElevated()){
     std::wstring command=L"\""+executable+L"\" --console";STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
     launched=CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,exeDir.c_str(),&si,&pi)!=FALSE;
     if(launched){CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}else code=GetLastError();
    }else{
     SHELLEXECUTEINFOW sei{};sei.cbSize=sizeof(sei);sei.lpVerb=L"runas";sei.lpFile=executable.c_str();sei.lpParameters=L"--console";sei.lpDirectory=exeDir.c_str();sei.nShow=SW_HIDE;
     launched=ShellExecuteExW(&sei)!=FALSE;
     if(!launched)code=GetLastError();
    }
   }
  }
 }
 if(launched)code=ERROR_SUCCESS;PostMessageW(j->target,InstallMessage,code,0);return 0;
#endif
}
void StartService(bool restartElevated=false){
 if(!restartElevated&&!hoshizora::foundation::CanRequestServiceStart(launchSafePreview,selfTest,busy,serviceBusy))return;
 if(restartElevated&&(hoshizora::foundation::BetaSafe||selfTest||launchSafePreview||busy||serviceBusy))return;
 if(!restartElevated&&MessageBoxW(window,L"Start the HOSHIZORA background lighting service? It may restore saved lighting profiles.",L"Start background lighting service",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)!=IDOK)return;
 auto*j=new StartJob{window,restartElevated};HANDLE t=CreateThread(nullptr,0,StartWorker,j,0,nullptr);if(!t){delete j;status=L"Could not request service start.";return;}CloseHandle(t);serviceBusy=true;
 connectAttempts=(!hoshizora::foundation::BetaSafe&&!launchSafePreview)?12:0;status=restartElevated?L"Restarting background service as Administrator for Lexar RAM…":L"Starting the background lighting service…";ScheduleUiRepaint(true,true);
}

void Choose(){if(!ColorEditable())return;auto&p=Profile();static COLORREF customs[16]{};CHOOSECOLORW cc{};cc.lStructSize=sizeof(cc);cc.hwndOwner=window;cc.rgbResult=RGB(p.red,p.green,p.blue);cc.lpCustColors=customs;cc.Flags=CC_FULLOPEN|CC_RGBINIT;if(ChooseColorW(&cc)){p.red=GetRValue(cc.rgbResult);p.green=GetGValue(cc.rgbResult);p.blue=GetBValue(cc.rgbResult);p.musicRainbow=0;UpdateEdits();Dirty();}}
void ChooseMoonColor(int index){if(!MoonEditable()||index<0||index>=4)return;auto* c=MoonPreset().colors+index*3;static COLORREF customs[16]{};CHOOSECOLORW cc{};cc.lStructSize=sizeof(cc);cc.hwndOwner=window;cc.rgbResult=RGB(c[0],c[1],c[2]);cc.lpCustColors=customs;cc.Flags=CC_FULLOPEN|CC_RGBINIT;if(ChooseColorW(&cc)){c[0]=GetRValue(cc.rgbResult);c[1]=GetGValue(cc.rgbResult);c[2]=GetBValue(cc.rgbResult);MoonDirty();}}
#include "ui_number_prompt.h"
#include "mooncenter_ui_actions.h"
#include "ui_appearance_actions.h"
#include "ui_dropdown_actions.h"
void Activate(int id){
 // Owned modal dialogs disable this window. Ignore even directly delivered
 // activation messages until they close, so keyboard routing cannot nest setup.
 if(window&&!IsWindowEnabled(window))return;
 if(activeDropdown.open&&id!=activeDropdown.triggerId&&!(id>=9000&&id<9999))CloseDropdown(true);
 if(PilotAction(id))return;
 if(MockAction(id))return;
 if(id==1032){Request(rgb::Command::Status,{},true);return;}
 if(id==1031){
  if(selfTest||busy||serviceBusy)return;
  using namespace hoshizora::foundation;
  SessionStore store(appearanceStore.Root());LiveReadiness readiness;ControlMode chosen=ControlMode::Preview;
  if(RunFirstRun(GetModuleHandleW(nullptr),store,chosen,readiness,window,launchSafePreview)){
   controlMode=chosen;liveAuthorized=chosen==ControlMode::Live&&readiness.allowed;
   connectionStage=readiness.stage;
   offlineMode=!liveAuthorized;connected=liveAuthorized;statusReady=liveAuthorized;
   if(liveAuthorized){last=readiness.response;const bool unsaved=dirty||moonDirty||fanDirty||bootDirty;AdoptStatusDraft(last.settings,unsaved,state);if(unsaved)dirty=true;last.message[511]=0;last.moon.detail[383]=0;last.moon.source[259]=0;UpdateEdits();}
   status=liveAuthorized?readiness.message:L"Preview selected. No service requests or hardware writes.";
   ScheduleUiRepaint(true,true);
  }return;
 }

 if(HoshiAction(id)){ManageMockRefresh();return;}
 if(MoonAction(id))return;
 if(StrimerAction(id))return;
 if(id>=520&&id<530){StashMoonPreset();moonPort=id-520;moonRegion=5;ScheduleUiRepaint(true,false);return;}
 if(id>=550&&id<554){ChooseMoonColor(id-550);return;}
 if(id>=101&&id<=117&&id!=112){if(ReadOnlyProfile()||(mockRuntimeView&&!MockEffectSupported(id-100)))return;if(id==109&&!mockRuntimeView&&!state.synchronized&&!state.space){status=L"Immerse requires Link devices in Global mode. Link the selected devices before selecting it.";ScheduleUiRepaint(true,true);return;}Profile().effect=id-100;Dirty();return;}
 switch(id){
 case 10:state.enabled=!state.enabled;Dirty();break;case 11:state.performance=!state.performance;Dirty();break;
 case 12:{const int prevSub=state.space?1:(editing==0?0:editing+1);if(state.space)Dirty();state.space=0;editing=0;if(prevSub!=0)MotionStartStageTransition(-1.f,true);UpdateEdits();if(GlobalInactive())status=L"Enable Link devices to edit shared lighting, or choose a device profile for independent control.";ScheduleUiRepaint(true,true);break;}
 case 13:{const int prevSub=state.space?1:(editing==0?0:editing+1);state.space=1;editing=0;if(prevSub!=1)MotionStartStageTransition(1>=prevSub?1.f:-1.f,true);if(!SpaceSupported(state.global.effect))status=L"Choose a supported effect from the Space effect menu before applying.";UpdateEdits();Dirty();break;}
 case 14:state.synchronized=!state.synchronized;editing=0;UpdateEdits();if(GlobalInactive())status=L"Link is off. Select GPU, RAM or PCB profile to edit its independent lighting.";Dirty();break;
 case 15:{const int prevSub=state.space?1:(editing==0?0:editing+1);if(state.space)Dirty();state.space=0;editing=1;if(prevSub!=2)MotionStartStageTransition(2>=prevSub?1.f:-1.f,true);UpdateEdits();ScheduleUiRepaint(true,true);break;}
 case 16:{const int prevSub=state.space?1:(editing==0?0:editing+1);if(state.space)Dirty();state.space=0;editing=2;if(prevSub!=3)MotionStartStageTransition(3>=prevSub?1.f:-1.f,true);UpdateEdits();ScheduleUiRepaint(true,true);break;}
 case 17:{const int prevSub=state.space?1:(editing==0?0:editing+1);if(state.space)Dirty();state.space=0;editing=3;if(prevSub!=4)MotionStartStageTransition(4>=prevSub?1.f:-1.f,true);UpdateEdits();ScheduleUiRepaint(true,true);break;}
   case 1201:if(state.strimer.mode!=static_cast<uint32_t>(rgb::StrimerMode::FollowCenter)){const uint32_t pm=state.strimer.mode;state.strimer.mode=static_cast<uint32_t>(rgb::StrimerMode::FollowCenter);MotionStartStageTransition(0u>=pm?1.f:-1.f,true);Dirty();}break;
   case 1202:if(state.strimer.mode!=static_cast<uint32_t>(rgb::StrimerMode::Studio)){const uint32_t pm=state.strimer.mode;state.strimer.mode=static_cast<uint32_t>(rgb::StrimerMode::Studio);MotionStartStageTransition(1u>=pm?1.f:-1.f,true);Dirty();}break;
   case 1203:if(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio)&&Profile().effect==static_cast<int>(rgb::Effect::NewStart)){state.strimer.audioReactiveMeteor=!state.strimer.audioReactiveMeteor;Dirty();}break;
 case 20:case 21:case 22:{uint32_t next=state.targetMask^(1u<<(id-20));if(next)state.targetMask=next;UpdateEdits();Dirty();break;}
 case 23:MessageBoxW(window,L"Click a device card to include or exclude that output.\n\nIn linked mode or Space, selected outputs follow the shared effect. Outputs outside the group use their individual profiles. Each profile has a Device LED switch that also works while linked.\n\nProfile tabs choose the settings you edit; device cards choose the outputs.",L"HOSHIZORA — output selection",MB_OK|MB_ICONINFORMATION);break;
 case 30:StartService();break;case 31:Request(rgb::Command::Status,{},true);break;
  case 32:
   if(UsesTaskSchedulerStartup()){
    if(!startupKnown){appearanceMessage=L"Windows startup setting could not be read. No change was made.";break;}
    const bool enable=!startup;
    if(enable&&rgb::HasPortableRunValue(rgb::LegacyBeta11StartupValue)){
     if(MessageBoxW(window,L"Found an older non-elevated 'Hoshizora Beta 11 Lighting Service' entry in Windows Run.\n\nRemove that old entry so it cannot conflict at startup and block Lexar RAM CTIIO access?",L"Conflicting startup entry detected",MB_YESNO|MB_ICONQUESTION)==IDYES){
      std::wstring delMsg;rgb::DeletePortableRunValue(rgb::LegacyBeta11StartupValue,&delMsg);
     }
    }
    std::wstring message;if(rgb::SetPortableStartup(enable,message)){startup=enable;startupKnown=true;appearanceMessage=message;}else appearanceMessage=message;
   }else{
    if(!startupKnown){status=L"Service startup state is unavailable. Refresh status before changing it.";ScheduleUiRepaint(true,true);break;}
    if(ConfirmHardware(L"Service startup with Windows",startup?L"Disable automatic startup for the installed RGB service? The running service and saved profiles stay unchanged. GUI startup is never enabled.":L"Enable delayed automatic startup for the installed RGB service? It restores the last successfully applied and saved profiles. Unsaved drafts are not included. The GUI stays closed; no service restart is performed."))Request(rgb::Command::Startup);
   }
   break;
  case 33:
   if(!moonPage&&ServiceRamNeedsAdminRestart()){
    if(ConfirmHardware(L"Restart service as Administrator",L"Lexar RAM is offline because the background lighting service started without Administrator privileges.\n\nRestart the background service with Administrator/SYSTEM privileges now to reconnect RAM and restore lighting?",true)){StartService(true);}
   }else if(moonPage||ConfirmHardware(L"Rescan hardware",L"Rescan RGB hardware? Vendor device initialization may restore lighting. This is an explicit hardware action.",hoshizora::foundation::CanDiscoveryAction(rgb::Command::Rescan,launchSafePreview,selfTest,connected,last.moon.conflict)))Request(moonPage?rgb::Command::Status:rgb::Command::Rescan,{},moonPage);
   break;case 34:if(!moonPage||MoonCanApply()) {if(moonPage&&moonTab==3&&!ConfirmHardware(L"Apply fan speed",(L"Change all hub fans to "+std::wstring(state.moonExtra.fan.mode==0?L"motherboard PWM":state.moonExtra.fan.mode==1?L"manual duty "+std::to_wstring(state.moonExtra.fan.duty)+L"%":L"GPU temperature curve")+L"? Cooling changes immediately. Crash/disconnect PWM recovery has not been verified.").c_str()))break;StashMoonPreset();StashStrimerPreset();Request(moonPage?(moonTab==3?rgb::Command::MoonFan:rgb::Command::MoonApply):(page==6?rgb::Command::StrimerApply:rgb::Command::Apply));}break;
 case 500:HoshiAction(1003);break;
 case 501:HoshiAction(1002);break;
 case 502:Request(rgb::Command::MoonConnect);break;
 case 503:Request(rgb::Command::MoonImport);break;
 case 504:if(!last.moon.fanApplied||ConfirmHardware(L"Release hub",L"Release the USB hub while fan control is active? Motherboard PWM handoff is not guaranteed if the connection has already failed."))Request(rgb::Command::MoonDisconnect);break;
 case 505:if(moonTab!=0){MotionStartStageTransition(-1.f,true);moonTab=0;}state.moon.mode=1;MoonDirty();break;
 case 506:if(MoonStreamReady()){if(moonTab!=5){MotionStartStageTransition(1.f,true);moonTab=5;}state.moon.mode=2;state.moon.portMask=1023;MoonDirty();}break;
 case 507:if(state.moon.mode==0&&moonTab<=2)state.moon.mode=1;state.moon.enabled=!state.moon.enabled;MoonDirty();break;
 case 508:if(MoonEditable())OpenDropdownFor(508);break;
 case 509:if(MoonEditable())OpenDropdownFor(509);break;
 case 510:if(MoonEditable()&&state.moon.perPort!=2){uint32_t next=state.moon.portMask^(1u<<moonPort);if(next){state.moon.portMask=next;MoonDirty();}}break;
 case 511:if(MoonEditable()){state.moon.portMask=1023;MoonDirty();}break;
 case 542:case 543:if(MoonEditable()&&rgb::moon::Effects[MoonEffectIndex()].direction){MoonPreset().direction=id==542?1:0;MoonDirty();}break;
 case 544:if(MoonCanSave()&&ConfirmHardware(L"Save hub boot memory",L"Write the applied native preset and current fan-chain configuration to the hub boot memory? This replaces its persistent boot preset. HOSHIZORA live music/screen code and RAM/GPU profiles cannot be stored in this hub."))Request(rgb::Command::MoonSaveMemory);break;
 case 62:OpenDropdownFor(62);break;
 case 1401:ShowWindow(window,SW_MINIMIZE);break;
 case 1402:ShowWindow(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE);break;
 case 1403:PostMessageW(window,WM_CLOSE,0,0);break;
 case 35:{std::wstring details=status;if(moonPage){details+=L"\n\n"+std::wstring(last.moon.detail)+L"\n\n"+std::wstring(last.moon.source);if(last.moon.connected)details+=L"\n\n"+Utf8(last.moon.product,sizeof(last.moon.product))+L" · "+Utf8(last.moon.firmware,sizeof(last.moon.firmware));}else for(uint32_t i=0;i<last.deviceCount&&i<32;i++){auto&d=last.devices[i];details+=L"\n\n"+Utf8(d.name,128)+L"\n"+Utf8(d.id,128)+L" • "+std::to_wstring(d.channels)+L" channels • "+std::to_wstring(d.leds)+L" LEDs";}MessageBoxW(window,details.c_str(),L"HOSHIZORA — service status",MB_OK|MB_ICONINFORMATION);break;}
 case 40:Choose();break;
 case 45:case 46:case 47:case 48:case 49:case 50:{if(!ColorEditable())break;static int colors[][3]={{239,64,151},{111,94,245},{76,211,225},{55,217,144},{255,199,77},{255,255,255}};auto&p=Profile();p.red=colors[id-45][0];p.green=colors[id-45][1];p.blue=colors[id-45][2];p.musicRainbow=0;UpdateEdits();Dirty();break;}
 case 77:if(editing>0){DeviceProfile().enabled=!DeviceProfile().enabled;Dirty();}break;
 case 78:if(editing>0&&state.synchronized){uint32_t bit=1u<<(editing-1),next=state.targetMask^bit;if(next){state.targetMask=next;UpdateEdits();Dirty();}else{status=L"Keep one output in the group, or turn off Link devices to use all independent profiles.";ScheduleUiRepaint(true,true);}}break;
 case 79:case 80:if(ColorEditable()&&IsMusic(Profile().effect)){Profile().musicRainbow=id==80;Dirty();}break;
 case 74:case 75:if(ControlEnabled(id)&&Profile().direction!=id-74){Profile().direction=id-74;Dirty();}break;
 case 76:OpenDropdownFor(76);break;
 }
}
int HitTest(float x,float y){for(auto i=hits.rbegin();i!=hits.rend();++i)if(i->box.Contains(x,y))return i->id;return -1;}
void DragAt(float x,float y){
 if(HoshiDrag(drag,x))return;
 if(StrimerDrag(drag,x))return;
 if(moonPage&&drag==590){const int next=SliderValueAt(x,StageInner().X+16.f,StageInner().Width-32.f,0,100);if(next!=(int)state.moonExtra.fan.duty){const bool wasFan=fanDirty;state.moonExtra.fan.duty=next;fanDirty=true;++moonRevision;ScheduleUiRepaint(true,!wasFan);}return;}
 if(moonPage&&(drag==540||drag==541)&&MoonEditable()){if(drag==540&&!rgb::moon::Effects[MoonEffectIndex()].speed)return;auto& p=MoonPreset();int& value=drag==540?p.speed:p.brightness;int next=SliderValueAt(x,StageInner().X+16.f,(StageInner().Width-32.f)*.47f,drag==540?1:0,drag==540?6:255);if(next!=value){value=next;MoonDirty();}return;}
 if(drag==60||drag==61||drag==63){RectF arena(StageInner().X,158.f,510.f+extraX*.62f,StageGridBottom()-158.f);int px=std::clamp((int)std::lround((x-(arena.X+28.f))*100.f/(arena.Width-56.f)),0,100),py=std::clamp((int)std::lround((y-(arena.Y+20.f))*100.f/(arena.Height-40.f)),0,100);if(drag==60){state.gpuX=px;state.gpuY=py;}else if(drag==61){state.ramX=px;state.ramY=py;}else{state.pcbX=px;state.pcbY=py;}Dirty();}
 if(drag==64||drag==65||drag==66){const float rx=StageInner().X+510.f+extraX*.62f+16.f,rw=StageInner().GetRight()-rx;int n=SliderValueAt(x,rx,rw,0,100);int&value=drag==64?state.gpuX:(drag==65?state.ramX:state.pcbX);if(value!=n){value=n;Dirty();}}
 if(drag>=70&&drag<=72&&ControlEnabled(drag)){int n=SliderValueAt(x,SettingsSliderX(),drag==72?SettingsSensW():SettingsSliderW(),drag==70?1:0,drag==70?5:100);auto&p=Profile();int&value=drag==70?p.speed:(drag==71?p.brightness:p.sensitivity);if(value!=n){value=n;Dirty();}}
}
bool SaveScreenshot(){
 RECT r{};GetClientRect(window,&r);
 // Export the exact 100vh zero-scrollbar viewport canvas cleanly.
 MotionSnapAll();
 const int width=std::max(1L,r.right),height=std::max(1L,r.bottom);
 Viewport((float)width,(float)height);Bitmap bitmap(width,height,PixelFormat32bppRGB);
 {Graphics g(&bitmap);Canvas cv;cv.cpu=&g;Paint(cv);cv.SetRoot(offsetX,offsetY,scale);g.TranslateTransform(offsetX,offsetY);g.ScaleTransform(scale,scale);if((page==2&&!moonPage)||(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio)))for(int i=0;i<4;i++){if(!IsWindowVisible(edits[i]))continue;RectF er=ColorEditRect(i);Round(cv,er,5.f,Color(235,10,15,36),Color(75,165,180,252));wchar_t value[20]{};GetWindowTextW(edits[i],value,20);Text(cv,value,er.X,er.Y,er.Width,er.Height,12.f,ink,false,StringAlignmentCenter,true);}}
 Viewport((float)r.right,(float)r.bottom);
 {wchar_t full[32768]{};DWORD fn=GetFullPathNameW(screenshot.c_str(),32768,full,nullptr);std::wstring dir=(fn>0&&fn<32768)?std::wstring(full,fn):screenshot;for(auto&ch:dir)if(ch==L'/')ch=L'\\';size_t slash=dir.find_last_of(L'\\');if(slash!=std::wstring::npos&&slash>2){dir.resize(slash);SHCreateDirectoryExW(nullptr,dir.c_str(),nullptr);}}
 UINT n=0,size=0;GetImageEncodersSize(&n,&size);std::vector<BYTE> data(size);auto*enc=reinterpret_cast<ImageCodecInfo*>(data.data());GetImageEncoders(n,size,enc);for(UINT i=0;i<n;i++)if(std::wcscmp(enc[i].MimeType,L"image/png")==0)return bitmap.Save(screenshot.c_str(),&enc[i].Clsid,nullptr)==Ok;return false;
}
void EditChanged(int index){if(syncEdits||!ColorEditable())return;wchar_t value[20]{};GetWindowTextW(edits[index],value,20);auto&p=Profile();if(index<3){wchar_t*end=nullptr;long n=wcstol(value,&end,10);if(value[0]&&end&&!*end&&n>=0&&n<=255){if(index==0)p.red=n;if(index==1)p.green=n;if(index==2)p.blue=n;p.musicRainbow=0;Dirty();}}
 else {const wchar_t*s=value[0]==L'#'?value+1:value;if(wcslen(s)==6){wchar_t*end=nullptr;unsigned long n=wcstoul(s,&end,16);if(end&&!*end){p.red=(n>>16)&255;p.green=(n>>8)&255;p.blue=n&255;p.musicRainbow=0;Dirty();}}}}
void RenderLiveFrame(HWND h,HDC paintDc=nullptr){
 if(!h||IsIconic(h))return;
 RECT rc{};GetClientRect(h,&rc);
 const int cw=std::max(1L,rc.right),ch=std::max(1L,rc.bottom);
 if(cw<=0||ch<=0)return;
 if(MotionSnapMode()||!gpu.EnsureInitialized(h,cw,ch)){
  motion.gpuCompositing=false;
  HDC dc=paintDc?paintDc:GetDC(h);
  if(dc){
   if(!paintBuffer||paintBuffer->GetWidth()!=(UINT)cw||paintBuffer->GetHeight()!=(UINT)ch)
    paintBuffer=std::make_unique<Bitmap>(cw,ch,PixelFormat32bppPARGB);
   Graphics buffer(paintBuffer.get());Paint(buffer);
   Graphics target(dc);target.SetPageUnit(UnitPixel);
   target.SetInterpolationMode(InterpolationModeNearestNeighbor);
   target.SetPixelOffsetMode(PixelOffsetModeHalf);
   target.SetCompositingMode(CompositingModeSourceCopy);
   target.DrawImage(paintBuffer.get(),Rect(0,0,cw,ch),0,0,cw,ch,UnitPixel);
   if(!paintDc)ReleaseDC(h,dc);
  }
  MotionRecordPresent();
  return;
 }
 motion.gpuCompositing=true;
 const bool gpuBlurSupported=gpu.CanBlurOnGpu();
 const bool gpuThemeTint=background.HasEmbeddedSky()&&appearance.wallpaper.empty()&&gpu.theme1Brush&&gpu.theme2Brush;
 const int targetBlur=hoshi::Focus(appearance)?0:appearance.blur;
 const int targetDim=hoshi::Focus(appearance)?0:appearance.dim;
 const int targetThemeTint=hoshi::Focus(appearance)?0:(gpuThemeTint?appearance.theme:0);
 const bool bgChanged=!gpu.bgBmp||motion.bgNeedsUpload||!background.HasReadyBitmap(cw,ch,appearance,false,!gpuBlurSupported,!gpuThemeTint);
 if(bgChanged){
  background.Prepare(cw,ch,appearance,appearanceStore,false,!gpuBlurSupported,!gpuThemeTint);
  if(auto* bgSrc=background.CanvasBitmap()){
   gpu.UploadBgBitmap(*bgSrc);
  }
  motion.bgNeedsUpload=false;
 }
 bool blurRebuilt=false;
 if(gpuBlurSupported&&targetBlur>0){
  if(!gpu.IsGpuBlurReady(targetBlur)){
   blurRebuilt=true;
   if(!gpu.EnsureGpuBlur(targetBlur)){
    background.Prepare(cw,ch,appearance,appearanceStore,false,true,!gpuThemeTint);
    if(auto* bgSrc=background.CanvasBitmap())gpu.UploadBgBitmap(*bgSrc);
   }
  }
 }
 SyncPaletteColors();

 {
  bool hasT=false;
  const float tY=DropdownHighlightTargetY(hasT);
  MotionTick(activeDropdown.open,activeDropdown.closing,tY,hasT);
 }

 const bool cachesReady=gpu.EnsureCacheTargets(cw,ch);
 bool needRebuildHits=false,chromeRebuilt=false,stageRebuilt=false;

 // 1. Rebuild static chrome VRAM layer ONLY when layout/chrome state changed (0 rebuilds on mouse hover/sweep).
 if(cachesReady&&(motion.chromeDirty||motion.chromeOverlays.empty())){
  motion.buildingChromeCache=true;
  activeOverlaySink=&motion.chromeOverlays;
  motion.chromeOverlays.clear();
  activeHitSink=&chromeHits;
  gpu.chromeCacheRt->BeginDraw();
  gpu.chromeCacheRt->Clear(D2D1::ColorF(0,0,0,0));
  {
   Canvas chromeCv;chromeCv.gpuPtr=&gpu;chromeCv.rt=gpu.chromeCacheRt;chromeCv.SetRoot(offsetX,offsetY,scale);
   PaintChromeLayer(chromeCv);
  }
  gpu.chromeCacheRt->EndDraw();
  motion.buildingChromeCache=false;
  activeOverlaySink=nullptr;
  activeHitSink=&hits;
  motion.chromeDirty=false;
  chromeRebuilt=true;
  needRebuildHits=true;
 }

 // 2. Capture stage transition snapshots OR rebuild resting stage VRAM layer ONLY on state changes.
 if(motion.stageTrans.requestSnapshot){
  if(motion.stageTrans.active&&!MotionReduced()&&gpu.EnsureStageTargets(cw,ch)){
   const int curPage=page,curMoonTab=moonTab,curEditing=editing;
   const uint32_t curStrim=state.strimer.mode;
   const bool curMoonPage=moonPage,curSpace=state.space!=0,curMock=mockRuntimeView,curHw=hardwareView;

   page=motion.stageTrans.prevView.page;
   moonPage=motion.stageTrans.prevView.moonPage;
   moonTab=motion.stageTrans.prevView.moonTab;
   state.strimer.mode=motion.stageTrans.prevView.strimerMode;
   state.space=motion.stageTrans.prevView.space?1:0;
   editing=motion.stageTrans.prevView.editing;
   mockRuntimeView=motion.stageTrans.prevView.mockView;
   hardwareView=motion.stageTrans.prevView.hwView;

   auto* savedSink=activeHitSink;
   activeHitSink=nullptr;
   activeOverlaySink=nullptr;
   motion.buildingStageCache=true;
   gpu.stagePrevRt->BeginDraw();
   gpu.stagePrevRt->Clear(D2D1::ColorF(0,0,0,0));
   {
    Canvas prevCv;prevCv.gpuPtr=&gpu;prevCv.rt=gpu.stagePrevRt;prevCv.SetRoot(offsetX,offsetY,scale);
    PaintStageLayer(prevCv);
   }
   gpu.stagePrevRt->EndDraw();
   activeHitSink=savedSink;

   page=curPage;moonPage=curMoonPage;moonTab=curMoonTab;state.strimer.mode=curStrim;
   state.space=curSpace?1:0;editing=curEditing;mockRuntimeView=curMock;hardwareView=curHw;

   activeOverlaySink=&motion.stageOverlays;
   motion.stageOverlays.clear();
   activeHitSink=&stageHits;
   gpu.stageCurrRt->BeginDraw();
   gpu.stageCurrRt->Clear(D2D1::ColorF(0,0,0,0));
   {
    Canvas currCv;currCv.gpuPtr=&gpu;currCv.rt=gpu.stageCurrRt;currCv.SetRoot(offsetX,offsetY,scale);
    PaintStageLayer(currCv);
   }
   gpu.stageCurrRt->EndDraw();
   motion.buildingStageCache=false;
   activeOverlaySink=nullptr;
   activeHitSink=&hits;
   motion.stageDirty=true;
   stageRebuilt=true;
   needRebuildHits=true;
  }else{
   motion.stageTrans.active=false;
  }
  motion.stageTrans.requestSnapshot=false;
 }

 if(cachesReady&&!motion.stageTrans.active&&(motion.stageDirty||motion.stageOverlays.empty())){
  motion.buildingStageCache=true;
  activeOverlaySink=&motion.stageOverlays;
  motion.stageOverlays.clear();
  activeHitSink=&stageHits;
  gpu.stageCacheRt->BeginDraw();
  gpu.stageCacheRt->Clear(D2D1::ColorF(0,0,0,0));
  {
   Canvas stageCv;stageCv.gpuPtr=&gpu;stageCv.rt=gpu.stageCacheRt;stageCv.SetRoot(offsetX,offsetY,scale);
   PaintStageLayer(stageCv);
  }
  gpu.stageCacheRt->EndDraw();
  motion.buildingStageCache=false;
  activeOverlaySink=nullptr;
  activeHitSink=&hits;
  motion.stageDirty=false;
  stageRebuilt=true;
  needRebuildHits=true;
 }

 // 3. Composite retained VRAM layers + lightweight GPU overlay (<15 GPU calls on mouse sweep!).
 ID2D1Bitmap* activeBg=gpu.ActiveBgBitmap(targetBlur);
 const bool activeIsBlur=(activeBg&&activeBg!=gpu.bgBmp);
 const int activeBgW=activeIsBlur?gpu.bgBlurW:gpu.bgW;
 const int activeBgH=activeIsBlur?gpu.bgBlurH:gpu.bgH;
 const bool bgExact=(activeBg&&activeBgW==cw&&activeBgH==ch);
 const D2D1_BITMAP_INTERPOLATION_MODE bgInterp=bgExact?D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:D2D1_BITMAP_INTERPOLATION_MODE_LINEAR;
 const D2D1_BITMAP_INTERPOLATION_MODE cacheInterp=D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR;

 gpu.rt->BeginDraw();
 gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
 const D2D1_RECT_F fullDst=D2D1::RectF(0.f,0.f,(float)cw,(float)ch);
 if(activeBg){
  if(gpu.usingDComp&&gpu.d2Ctx){
   gpu.d2Ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
   gpu.rt->DrawBitmap(activeBg,fullDst,1.f,bgInterp);
   gpu.d2Ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
  }else{
   gpu.rt->DrawBitmap(activeBg,fullDst,1.f,bgInterp);
  }
 }else{
  gpu.rt->Clear(D2D1::ColorF(0.015f,0.025f,0.06f,1.f));
 }
 if(targetThemeTint==1&&gpu.theme1Brush){
  gpu.theme1Brush->SetStartPoint(D2D1::Point2F(0.f,0.f));
  gpu.theme1Brush->SetEndPoint(D2D1::Point2F((float)cw,(float)ch));
  gpu.rt->FillRectangle(fullDst,gpu.theme1Brush);
 }else if(targetThemeTint==2&&gpu.theme2Brush){
  gpu.theme2Brush->SetStartPoint(D2D1::Point2F(0.f,0.f));
  gpu.theme2Brush->SetEndPoint(D2D1::Point2F((float)cw,(float)ch));
  gpu.rt->FillRectangle(fullDst,gpu.theme2Brush);
 }
 if(targetDim>0&&gpu.solidBrush){
  gpu.solidBrush->SetColor(D2D1::ColorF(5.f/255.f,7.f/255.f,20.f/255.f,targetDim/100.f));
  gpu.rt->FillRectangle(fullDst,gpu.solidBrush);
 }
 gpu.DrawGpuLiveCosmos((float)cw,(float)ch);

 Canvas cv;cv.gpuPtr=&gpu;cv.rt=gpu.rt;
 if(cachesReady&&gpu.chromeCacheBmp){
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  gpu.rt->DrawBitmap(gpu.chromeCacheBmp,fullDst,1.f,cacheInterp);
  cv.SetRoot(offsetX,offsetY,scale);
  PaintChromeDynamicOverlay(cv);
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
 }else{
  cv.SetRoot(offsetX,offsetY,scale);
  PaintChromeLayer(cv);
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  needRebuildHits=true;
 }

 const RectF st=StageRect();
 const D2D1_RECT_F stageSrc=D2D1::RectF(offsetX+st.X*scale,offsetY+st.Y*scale,offsetX+st.GetRight()*scale,offsetY+st.GetBottom()*scale);
 if(motion.stageTrans.active&&gpu.stagePrevBmp&&gpu.stageCurrBmp&&!MotionReduced()){
  // Two-phase sequential transition: cleanly dissolves outgoing cards [0..0.38] BEFORE bringing incoming page [0.38..1],
  // preventing semi-opaque card overlap and left-edge text slicing.
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  const float clipPadX=2.f*scale,clipPadY=2.f*scale;
  gpu.rt->PushAxisAlignedClip(D2D1::RectF(stageSrc.left+clipPadX,stageSrc.top+clipPadY,stageSrc.right-clipPadX,stageSrc.bottom-clipPadY),D2D1_ANTIALIAS_MODE_ALIASED);
  const float rawT=std::clamp(motion.stageTrans.t,0.f,1.f);
  const D2D1_POINT_2F center{offsetX+(st.X+st.Width*.5f)*scale,offsetY+(st.Y+st.Height*.5f)*scale};
  const float maxDrift=(motion.stageTrans.innerOnly?10.f:14.f)*scale*motion.stageTrans.dir;
  constexpr float kSplit=0.38f;
  if(rawT<kSplit){
   const float p=rawT/kSplit;
   const float outAlpha=(1.f-p)*(1.f-p);
   const float outScale=1.f-0.015f*p;
   gpu.rt->SetTransform(D2D1::Matrix3x2F::Scale(outScale,outScale,center)*D2D1::Matrix3x2F::Translation(-maxDrift*0.65f*p,0.f));
   gpu.rt->DrawBitmap(gpu.stagePrevBmp,stageSrc,outAlpha,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&stageSrc);
  }else{
   const float q=(rawT-kSplit)/(1.f-kSplit);
   const float inv=1.f-q;
   const float ease=1.f-inv*inv*inv;
   const float inScale=0.986f+0.014f*ease;
   gpu.rt->SetTransform(D2D1::Matrix3x2F::Scale(inScale,inScale,center)*D2D1::Matrix3x2F::Translation(maxDrift*(1.f-ease),0.f));
   gpu.rt->DrawBitmap(gpu.stageCurrBmp,stageSrc,ease,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&stageSrc);
  }
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  gpu.rt->PopAxisAlignedClip();
 }else if(cachesReady&&gpu.stageCacheBmp){
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  gpu.rt->DrawBitmap(gpu.stageCacheBmp,fullDst,1.f,cacheInterp);
  gpu.rt->PushAxisAlignedClip(stageSrc,D2D1_ANTIALIAS_MODE_ALIASED);
  cv.SetRoot(offsetX,offsetY,scale);
  PaintStageDynamicOverlay(cv);
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  gpu.rt->PopAxisAlignedClip();
 }else{
  cv.SetRoot(offsetX,offsetY,scale);
  PaintStageLayer(cv);
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  needRebuildHits=true;
 }
 if(activeDropdown.open||activeDropdown.closing||motion.popupProgress>0.01f){
  cv.SetRoot(offsetX,offsetY,scale);
  PaintDropdownLayer(cv);
  gpu.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  needRebuildHits=true;
 }else if(!dropdownHits.empty()){
  dropdownHits.clear();
  needRebuildHits=true;
 }
 if(needRebuildHits)RebuildHits();

 static int prevGpuDim=-1,prevGpuBlur=-1,prevGpuTheme=-1;
 static RECT prevOverlayDirty{0,0,0,0};
 const bool dimOrBlurChanged=(prevGpuDim!=targetDim)||(prevGpuBlur!=targetBlur)||(prevGpuTheme!=targetThemeTint);
 prevGpuDim=targetDim;prevGpuBlur=targetBlur;prevGpuTheme=targetThemeTint;
 RECT curOverlayDirty{0,0,0,0},presentDirty{0,0,0,0};
 auto accumOverlay=[&](const std::vector<TrackedShimmerRect>& list){
  for(const auto& ov:list){
   auto it=motion.controls.find(ov.id);
   const bool hot=(ov.id==hover)||(ov.id==motion.pressedId)||(it!=motion.controls.end()&&(it->second.hover>0.01f||it->second.press>0.01f||it->second.sweep>=0.f));
   if(!hot)continue;
   const float pad=18.f*scale;
   RECT rr{
    std::clamp((LONG)std::floor(offsetX+ov.box.X*scale-pad),0L,(LONG)cw),
    std::clamp((LONG)std::floor(offsetY+ov.box.Y*scale-pad),0L,(LONG)ch),
    std::clamp((LONG)std::ceil(offsetX+ov.box.GetRight()*scale+pad),0L,(LONG)cw),
    std::clamp((LONG)std::ceil(offsetY+ov.box.GetBottom()*scale+pad),0L,(LONG)ch)
   };
   if(rr.left<rr.right&&rr.top<rr.bottom){
    if(curOverlayDirty.right<=curOverlayDirty.left)curOverlayDirty=rr;
    else{
     curOverlayDirty.left=std::min(curOverlayDirty.left,rr.left);
     curOverlayDirty.top=std::min(curOverlayDirty.top,rr.top);
     curOverlayDirty.right=std::max(curOverlayDirty.right,rr.right);
     curOverlayDirty.bottom=std::max(curOverlayDirty.bottom,rr.bottom);
    }
   }
  }
 };
 accumOverlay(motion.chromeOverlays);
 accumOverlay(motion.stageOverlays);
 const RECT* dirtyArg=nullptr;
 const bool canDirtyPresent=gpu.usingDComp&&gpu.presentCount>=2&&!MotionAmbientActive()&&!bgChanged&&!blurRebuilt&&!dimOrBlurChanged&&!chromeRebuilt&&!stageRebuilt&&!needRebuildHits&&!motion.stageTrans.active&&!motion.popupActive&&cachesReady&&gpu.chromeCacheBmp&&gpu.stageCacheBmp&&!activeDropdown.open&&!activeDropdown.closing;
 if(canDirtyPresent){
  presentDirty=curOverlayDirty;
  if(prevOverlayDirty.right>prevOverlayDirty.left){
   if(presentDirty.right<=presentDirty.left)presentDirty=prevOverlayDirty;
   else{
    presentDirty.left=std::min(presentDirty.left,prevOverlayDirty.left);
    presentDirty.top=std::min(presentDirty.top,prevOverlayDirty.top);
    presentDirty.right=std::max(presentDirty.right,prevOverlayDirty.right);
    presentDirty.bottom=std::max(presentDirty.bottom,prevOverlayDirty.bottom);
   }
  }
  if(presentDirty.right<=presentDirty.left||presentDirty.bottom<=presentDirty.top){
   presentDirty=RECT{0,0,1,1};
  }
  dirtyArg=&presentDirty;
 }
 prevOverlayDirty=curOverlayDirty;

 const HRESULT endHr=gpu.EndAndPresent(dirtyArg);
 MotionRecordPresent();
 if(endHr==D2DERR_RECREATE_TARGET){
  gpu.ReleaseRenderTargets();
  motion.bgNeedsUpload=motion.chromeDirty=motion.stageDirty=true;
  ScheduleUiRepaint(true,true);
 }
}
LRESULT CALLBACK WndProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_CREATE:{window=h;mailbox=std::make_shared<ReplyMailbox>();mailbox->target=h;editBrush=CreateSolidBrush(RGB(10,15,36));for(int i=0;i<4;i++){edits[i]=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_CENTER|ES_AUTOHSCROLL|(i<3?ES_NUMBER:0),0,0,0,0,h,(HMENU)(INT_PTR)(200+i),GetModuleHandleW(nullptr),nullptr);SendMessageW(edits[i],EM_SETLIMITTEXT,i<3?3:7,0);}UpdateEdits();startup=(!offlineMode&&!selfTest)?StartupEnabled():false;MotionInit(h);if(!selfTest){if(!screenshot.empty())SetTimer(h,3,500,nullptr);else if(startupAutoConnect&&!launchSafePreview&&!liveAuthorized)SetTimer(h,1,180,nullptr);}return 0;}
 case WM_ACTIVATE:motion.windowActive=(LOWORD(wp)!=WA_INACTIVE);if(LOWORD(wp)==WA_INACTIVE&&activeDropdown.open)CloseDropdown(true);motion.chromeDirty=motion.stageDirty=true;InvalidateRect(h,nullptr,FALSE);return 0;
 case WM_DISPLAYCHANGE:MotionRefreshDisplayRate(h);motion.bgNeedsUpload=motion.chromeDirty=motion.stageDirty=motion.dropdownDirty=true;InvalidateRect(h,nullptr,FALSE);return 0;
 case WM_NCCALCSIZE:if(wp&&IsFramelessWindow(h)){auto*nc=reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);if(IsZoomed(h)){MONITORINFO mon{};mon.cbSize=sizeof(mon);if(GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mon))nc->rgrc[0]=mon.rcWork;}return 0;}break;
 case WM_NCHITTEST:if(IsFramelessWindow(h)){POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};RECT wr{};GetWindowRect(h,&wr);if(!IsZoomed(h)){UINT ud=GetDpiForWindow(h);if(!ud)ud=96;const LONG b=MulDiv(6,ud,96);const bool L=pt.x<wr.left+b,R=pt.x>=wr.right-b,T=pt.y<wr.top+b,B=pt.y>=wr.bottom-b;if(T&&L)return HTTOPLEFT;if(T&&R)return HTTOPRIGHT;if(B&&L)return HTBOTTOMLEFT;if(B&&R)return HTBOTTOMRIGHT;if(L)return HTLEFT;if(R)return HTRIGHT;if(T)return HTTOP;if(B)return HTBOTTOM;}POINT cl=pt;ScreenToClient(h,&cl);float lx=(cl.x-offsetX)/std::max(0.5f,scale),ly=(cl.y-offsetY)/std::max(0.5f,scale);if(ly>=0.f&&ly<44.f&&HitTest(lx,ly)<0)return HTCAPTION;return HTCLIENT;}break;
 case WM_NCLBUTTONDBLCLK:if(IsFramelessWindow(h)&&wp==HTCAPTION){ShowWindow(h,IsZoomed(h)?SW_RESTORE:SW_MAXIMIZE);return 0;}break;
 case WM_SIZE:if(activeDropdown.open)CloseDropdown(true);if(wp!=SIZE_MINIMIZED){Layout();if(mockRuntimeView)mockSnapshot=mockRuntime.Inspect();ManageHardwareRefresh();ManageMockRefresh();motion.bgNeedsUpload=motion.chromeDirty=motion.stageDirty=motion.dropdownDirty=true;InvalidateRect(h,nullptr,FALSE);}else {KillTimer(h,44);ManageHardwareRefresh();}return 0;
 case WM_VSCROLL:case WM_HSCROLL:return 0;
 case WM_MOUSEWHEEL:if(activeDropdown.open&&activeDropdown.maxScroll>0.5f){const float d=float(GET_WHEEL_DELTA_WPARAM(wp))/float(WHEEL_DELTA);activeDropdown.scrollOffset=std::clamp(activeDropdown.scrollOffset-d*48.f,0.f,activeDropdown.maxScroll);motion.dropdownDirty=true;ScheduleUiRepaint(false,false);}return 0;
 case WM_DPICHANGED:{MotionRefreshDisplayRate(h);auto*r=reinterpret_cast<RECT*>(lp);SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);Layout();motion.bgNeedsUpload=motion.chromeDirty=motion.stageDirty=motion.dropdownDirty=true;InvalidateRect(h,nullptr,FALSE);return 0;}
 case WM_GETMINMAXINFO:{auto*m=reinterpret_cast<MINMAXINFO*>(lp);UINT dpi=GetDpiForWindow(h);if(!dpi)dpi=96;MONITORINFO mon{};mon.cbSize=sizeof(mon);GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mon);if(IsFramelessWindow(h)){m->ptMaxPosition.x=mon.rcWork.left-mon.rcMonitor.left;m->ptMaxPosition.y=mon.rcWork.top-mon.rcMonitor.top;m->ptMaxSize.x=mon.rcWork.right-mon.rcWork.left;m->ptMaxSize.y=mon.rcWork.bottom-mon.rcWork.top;}m->ptMinTrackSize.x=std::min(MulDiv(CanvasW,dpi,96),(int)(mon.rcWork.right-mon.rcWork.left));m->ptMinTrackSize.y=std::min(MulDiv(CanvasH,dpi,96),(int)(mon.rcWork.bottom-mon.rcWork.top));return 0;}
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{PAINTSTRUCT ps{};BeginPaint(h,&ps);RenderLiveFrame(h,ps.hdc);EndPaint(h,&ps);return 0;}
 case WM_PRINTCLIENT:{Graphics g((HDC)wp);Paint(g);return 0;}
 case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:{HDC dc=(HDC)wp;SetTextColor(dc,RGB(248,250,252));SetBkColor(dc,RGB(10,15,36));return (LRESULT)editBrush;}
 case WM_COMMAND:if(!lp&&HIWORD(wp)==0&&page==2&&mockRuntimeView&&LOWORD(wp)>=101&&LOWORD(wp)<=117){Activate(LOWORD(wp));UpdateEdits();return 0;}if(LOWORD(wp)>=200&&LOWORD(wp)<204){if(HIWORD(wp)==EN_SETFOCUS)focus=LOWORD(wp);if(HIWORD(wp)==EN_CHANGE)EditChanged(LOWORD(wp)-200);if(HIWORD(wp)==EN_KILLFOCUS)UpdateEdits();}return 0;
 case WM_MOUSEMOVE:{float x=(GET_X_LPARAM(lp)-offsetX)/scale,y=(GET_Y_LPARAM(lp)-offsetY)/scale;if(drag>=0)DragAt(x,y);int next=HitTest(x,y);if(activeDropdown.open&&next>=9000&&next<9999){int row=next-9000;if(row!=activeDropdown.highlightedIndex){activeDropdown.highlightedIndex=row;motion.dropdownDirty=true;ScheduleUiRepaint(false,false);}}if(next!=hover){hover=next;ScheduleUiRepaint(!motion.gpuCompositing,false);}SetCursor(LoadCursorW(nullptr,next>=0?IDC_HAND:IDC_ARROW));return 0;}
 case WM_LBUTTONDOWN:{const bool hadKb=keyboardFocus;keyboardFocus=false;SetFocus(h);float x=(GET_X_LPARAM(lp)-offsetX)/scale,y=(GET_Y_LPARAM(lp)-offsetY)/scale;int id=HitTest(x,y);focus=id;motion.pressedId=id;if(activeDropdown.open){if(id>=9000&&id<9999){activeDropdown.pressedIndex=id-9000;activeDropdown.highlightedIndex=activeDropdown.pressedIndex;SetCapture(h);ScheduleUiRepaint(false,false);return 0;}if(id==9999)return 0;CloseDropdown();return 0;}if((id==60||id==61||id==63||(id>=64&&id<=66))||(id>=70&&id<=72)||id==540||id==541||id==590||(id>=1120&&id<=1124)||id==1180||id==1290||id==1291){drag=id;SetCapture(h);DragAt(x,y);}else if(IsPopupControl(id)){pendingPopupId=id;SetCapture(h);}else Activate(id);ScheduleUiRepaint(hadKb||drag>=0,hadKb);return 0;}
 case WM_LBUTTONUP:{motion.pressedId=-1;if(activeDropdown.open&&activeDropdown.pressedIndex>=0){int pressed=activeDropdown.pressedIndex;activeDropdown.pressedIndex=-1;ReleaseCapture();float x=(GET_X_LPARAM(lp)-offsetX)/scale,y=(GET_Y_LPARAM(lp)-offsetY)/scale;if(HitTest(x,y)==9000+pressed&&pressed>=0&&pressed<(int)activeDropdown.items.size()){const auto kind=activeDropdown.kind;const int cmdId=activeDropdown.items[pressed].cmdId;CloseDropdown(true);CommitDropdownChoice(kind,cmdId);UpdateEdits();}ScheduleUiRepaint(true,true);return 0;}if(activeDropdown.open)return 0;if(drag>=0){DragAt((GET_X_LPARAM(lp)-offsetX)/scale,(GET_Y_LPARAM(lp)-offsetY)/scale);drag=-1;ReleaseCapture();ScheduleUiRepaint(true,false);}else if(pendingPopupId>=0){int pid=pendingPopupId;pendingPopupId=-1;ReleaseCapture();float x=(GET_X_LPARAM(lp)-offsetX)/scale,y=(GET_Y_LPARAM(lp)-offsetY)/scale;if(HitTest(x,y)==pid){hover=pid;focus=pid;Activate(pid);}ScheduleUiRepaint(true,true);}else ScheduleUiRepaint(false,false);return 0;}
 case WM_CAPTURECHANGED:drag=-1;pendingPopupId=-1;activeDropdown.pressedIndex=-1;motion.pressedId=-1;return 0;
 case WM_KEYDOWN:{
  if(activeDropdown.open){
   if(wp==VK_UP){DropdownMoveHighlight(-1);return 0;}
   if(wp==VK_DOWN){DropdownMoveHighlight(1);return 0;}
   if(wp==VK_RETURN||wp==VK_SPACE){int hi=activeDropdown.highlightedIndex;if(hi>=0&&hi<(int)activeDropdown.items.size()&&!activeDropdown.items[hi].separator&&!activeDropdown.items[hi].disabled){const auto kind=activeDropdown.kind;const int cmdId=activeDropdown.items[hi].cmdId;CloseDropdown(true);CommitDropdownChoice(kind,cmdId);UpdateEdits();}else CloseDropdown();ScheduleUiRepaint(true,true);return 0;}
   if(wp==VK_ESCAPE){CloseDropdown();return 0;}
   return 0;
  }
  if(wp==VK_TAB&&!hits.empty()){keyboardFocus=true;
   int pos=-1;for(int i=0;i<(int)hits.size();i++)if(hits[i].id==focus)pos=i;
   pos=(pos+(GetKeyState(VK_SHIFT)<0?-1:1)+(int)hits.size())%hits.size();focus=hits[pos].id;
   SetFocus(focus>=200&&focus<=203?edits[focus-200]:h);ScheduleUiRepaint(true,true);return 0;
  }
  if(wp==VK_LEFT||wp==VK_RIGHT||wp==VK_UP||wp==VK_DOWN){
   int delta=(wp==VK_RIGHT||wp==VK_UP)?1:-1;if(HoshiArrow(focus,delta))return 0;auto&p=Profile();
   if(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::FollowCenter)&&focus==1180){int n=std::clamp(state.strimer.studio.brightness+delta,0,100);if(n!=state.strimer.studio.brightness){state.strimer.studio.brightness=n;Dirty();}return 0;}
   if(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Native)&&(focus==1290||focus==1291)){auto& sp=ActiveStrimerPreset();const auto* info=hoshizora::pilot::strimer::FindNativeEffect(sp.mode);if((focus==1290&&info&&info->speed)||(focus==1291&&info&&info->brightness)){uint8_t& val=focus==1290?sp.speed:sp.brightness;int next=hoshizora::pilot::strimer::SnapSteppedPercent(static_cast<int>(val)+delta*25);if(val!=static_cast<uint8_t>(next)){val=static_cast<uint8_t>(next);PropagateCheckedPorts();Dirty();}}return 0;}
   if(moonPage&&focus==590){const int next=std::clamp(static_cast<int>(state.moonExtra.fan.duty)+delta,0,100);if(next!=(int)state.moonExtra.fan.duty){const bool wasFan=fanDirty;state.moonExtra.fan.duty=next;fanDirty=true;++moonRevision;ScheduleUiRepaint(true,!wasFan);}return 0;}
   if(moonPage&&(focus==540||focus==541)){if(focus==540&&!rgb::moon::Effects[MoonEffectIndex()].speed)return 0;if(MoonEditable()){int&value=focus==540?MoonPreset().speed:MoonPreset().brightness;int next=std::clamp(value+delta,focus==540?1:0,focus==540?6:255);if(next!=value){value=next;MoonDirty();}}return 0;}
   if(focus>=70&&focus<=72){if(!ControlEnabled(focus))return 0;int&value=focus==70?p.speed:(focus==71?p.brightness:p.sensitivity);int next=std::clamp(value+delta,focus==70?1:0,focus==70?5:100);if(next!=value){value=next;Dirty();}return 0;}
   else if(focus==64)state.gpuX=std::clamp(state.gpuX+delta,0,100);
   else if(focus==65)state.ramX=std::clamp(state.ramX+delta,0,100);
   else if(focus==66)state.pcbX=std::clamp(state.pcbX+delta,0,100);
   else if(focus==60||focus==61||focus==63){int&coord=focus==60?((wp==VK_UP||wp==VK_DOWN)?state.gpuY:state.gpuX):(focus==61?((wp==VK_UP||wp==VK_DOWN)?state.ramY:state.ramX):((wp==VK_UP||wp==VK_DOWN)?state.pcbY:state.pcbX));coord=std::clamp(coord+((wp==VK_UP||wp==VK_DOWN)?-delta:delta),0,100);}
   else break;Dirty();return 0;
  }
  if(wp==VK_RETURN||wp==VK_SPACE){Activate(focus);return 0;}if(wp==VK_ESCAPE){SetFocus(h);return 0;}break;
 }
 case WM_TIMER:if(wp==45){if(hardwareBound&&!pilotBusy)HardwareRun(1312);return 0;}if(wp==44){RefreshMockOutput();return 0;}if(wp==1){KillTimer(h,1);Request(rgb::Command::Status,{},true);}else if(wp==2){if(!busy){if(connectAttempts--<=0||liveAuthorized)KillTimer(h,2);else Request(rgb::Command::Status,{},true);}}else if(wp==3){KillTimer(h,3);UpdateWindow(h);bool ok=SaveScreenshot();DestroyWindow(h);PostQuitMessage(ok?0:2);}return 0;
 case ResultMessage:{
  std::unique_ptr<Job>j(selfTest?reinterpret_cast<Job*>(lp):nullptr);
  if(!j&&mailbox){std::lock_guard<std::mutex> guard(mailbox->lock);j=std::move(mailbox->reply);}
  if(!j||j->target!=h||j->generation!=requestGeneration)return 0;
  busy=false;connected=j->success;
  if(j->probe)serviceInspection=j->inspected;
  if(j->q.command==rgb::Command::Status||!j->success){connectionFacts=hoshizora::foundation::ReadConnectionFacts(serviceInspection,true,j->success,j->r);}
  if(!j->success||j->q.command==rgb::Command::Status){
   // An ordinary refresh can retain an explicitly authorized Live session, but
   // cannot create one. Failed/incompatible replies revoke it until a new probe.
   const bool consent=j->probe||(liveAuthorized&&controlMode==hoshizora::foundation::ControlMode::Live);
   liveAuthorized=!hoshizora::foundation::BetaSafe&&consent&&j->success&&hoshizora::foundation::ValidLiveResponse(j->r);
   if(j->probe){controlMode=liveAuthorized?hoshizora::foundation::ControlMode::Live:hoshizora::foundation::ControlMode::Preview;offlineMode=!liveAuthorized;}
   connectionFacts.live=liveAuthorized?hoshizora::foundation::EvidenceValue::Yes:hoshizora::foundation::EvidenceValue::No;
  }
  statusReady=hoshizora::foundation::ReadinessAfterReply(statusReady,j->q.command,j->success,j->r);
  if(j->q.command==rgb::Command::Status||!j->success){hoshizora::foundation::ServiceInspection inspected;inspected.installed=inspected.queryAllowed=inspected.running=true;connectionStage=hoshizora::foundation::ObserveConnection(inspected,j->success,j->r);if(!j->success)connectionStage=hoshizora::foundation::ConnectionStage::Unknown;}
  if(!hoshi::ReadOnlyCommand(j->q.command))evidence.Complete(j->success,j->r.ok,std::wstring(j->r.message,wcsnlen(j->r.message,512)));
  if(!connected){moonNativeApplied=false;status=hoshizora::foundation::BetaSafe?L"Service is offline or did not respond. Connection checks are read-only. Beta Safe does not start services.":L"Background service is offline or did not respond. Click Start service or Refresh status.";}
  else if(j->q.command!=rgb::Command::Diagnostics&&!hoshizora::foundation::AcceptedSnapshot(j->r)){
   // Transport success is insufficient: rejected or malformed snapshots cannot
   // replace either the validated metadata or the user's clean/dirty drafts.
   statusReady=false;moonNativeApplied=false;
   connectionStage=j->r.ok==1?hoshizora::foundation::ConnectionStage::SafetyBlocked:hoshizora::foundation::ConnectionStage::ProtocolCompatible;
   status=std::wstring(j->r.message,wcsnlen(j->r.message,512));if(status.empty())status=L"Service snapshot rejected; previous settings were preserved.";
   if(!hoshi::ReadOnlyCommand(j->q.command))evidence.Complete(true,false,status);
  }
  else {
   startup=(!selfTest&&!offlineMode)?StartupEnabled():false;
   if(j->q.command==rgb::Command::Diagnostics){wcsncpy_s(last.message,j->r.message,511);last.message[511]=0;}
   else last=j->r;
   hoshizora::foundation::SanitizeResponse(last);
   last.deviceCount=std::min(last.deviceCount,32u);last.message[511]=0;last.moon.source[259]=0;last.moon.detail[383]=0;status=last.message;
   if(!last.moon.connected||last.settings.moon.mode!=1)moonNativeApplied=false;
   if(j->q.command==rgb::Command::MoonApply)moonNativeApplied=last.ok&&last.settings.moon.mode==1;
   if(status.empty())status=last.ok?((!hoshizora::foundation::BetaSafe&&!launchSafePreview&&!liveAuthorized&&last.deviceCount==0&&!last.moon.connected&&!last.strimerDetected)?L"Service connected (no active devices yet). Click Rescan devices or Connect hub to detect LED hardware.":L"Service connected."):L"The service rejected this request.";
   if(j->q.command==rgb::Command::Apply&&last.ok){
    if(editRevision==j->revision&&rgb::ValidSettings(last.settings)){auto moon=state.moon;auto extra=state.moonExtra;state=last.settings;if(moonDirty||fanDirty||bootDirty||moonRevision!=j->moonRevision){state.moon=moon;state.moonExtra=extra;}if(!strimerDirty)SyncStrimerCacheFromState();dirty=false;UpdateEdits();}
    else {dirty=true;status+=L" Newer edits are still waiting to apply.";}
   }
   else if(j->q.command==rgb::Command::StrimerApply&&last.ok){
    if(editRevision==j->revision&&rgb::ValidSettings(last.settings)){state.strimer=last.settings.strimer;SyncStrimerCacheFromState();dirty=false;strimerDirty=false;UpdateEdits();}
    else {dirty=true;strimerDirty=true;status+=L" Newer Strimer edits are still waiting to apply.";}
   }
   else if(j->q.command==rgb::Command::Status&&!dirty&&editRevision==j->revision&&rgb::ValidSettings(last.settings)){auto moon=state.moon;auto extra=state.moonExtra;state=last.settings;if(moonDirty||fanDirty||bootDirty||moonRevision!=j->moonRevision){state.moon=moon;state.moonExtra=extra;}if(!strimerDirty)SyncStrimerCacheFromState();UpdateEdits();}
   else if(j->q.command==rgb::Command::MoonControl&&last.ok&&j->q.control.action==static_cast<uint32_t>(rgb::MoonAction::BootMode)&&j->q.control.value==1){if(moonRevision==j->moonRevision){state.moonExtra.boot=last.settings.moonExtra.boot;bootDirty=false;}}
   else if(j->q.command==rgb::Command::MoonFan&&last.ok){if(moonRevision==j->moonRevision){state.moonExtra.fan=last.settings.moonExtra.fan;fanDirty=false;} }
   else if((j->q.command==rgb::Command::MoonApply||j->q.command==rgb::Command::MoonDisconnect||j->q.command==rgb::Command::MoonImport||j->q.command==rgb::Command::MoonConnect)&&last.ok){
    bool preview=j->q.command==rgb::Command::MoonImport;
    if(moonRevision==j->moonRevision&&rgb::ValidMoonSettings(last.settings.moon)&&!(j->q.command==rgb::Command::MoonConnect&&moonDirty)){
     auto fan=state.moonExtra.fan;auto boot=state.moonExtra.boot;state.moon=last.settings.moon;state.moonExtra=last.settings.moonExtra;if(fanDirty&&!preview)state.moonExtra.fan=fan;if(bootDirty&&!preview)state.moonExtra.boot=boot;moonDirty=preview&&last.moon.imported;if(preview){fanDirty=true;bootDirty=true;moonTab=state.moon.perPort;}
    }else if(moonDirty)status+=L" Newer hub edits are still waiting to apply.";
   }
  }
  if(j->probe&&hoshizora::foundation::BetaSafe)status+=L" Read-only check; Live and service start are blocked in Beta Safe. Ownership is unverified.";
  if(!hoshizora::foundation::BetaSafe&&!launchSafePreview&&!liveAuthorized&&(j->q.command==rgb::Command::Rescan||j->q.command==rgb::Command::MoonConnect)&&j->success&&j->r.ok&&hoshizora::foundation::ValidLiveResponse(j->r))SetTimer(h,1,20,nullptr);
  ScheduleUiRepaint(true,true);return 0;
 }
 case InstallMessage:{serviceBusy=false;startup=(!selfTest&&!offlineMode)?StartupEnabled():false;status=wp==0?(hoshizora::foundation::BetaSafe?L"Background service started. Preview remains active. Check connection in Diagnostics; Beta Safe keeps Live disabled.":L"Background service started. Connecting…"):(wp==ERROR_SERVICE_DOES_NOT_EXIST?L"The service is not installed. Run the installer or start the service first.":(wp==ERROR_CANCELLED?L"Administrator approval was canceled before starting the background service.":L"Windows could not start the service. Check its installation and permissions."));if(wp==0&&connectAttempts>0&&!hoshizora::foundation::BetaSafe&&!launchSafePreview)SetTimer(h,2,800,nullptr);ScheduleUiRepaint(true,true);return 0;}
 case PilotResultMessage:PilotConsume(wp);return 0;
 case WM_DESTROY:gpu.Shutdown();ClearComponentCaches();MotionShutdown();PilotClose();mockRuntime.Stop();CloseRequests();background.Clear();window=nullptr;KillTimer(h,1);KillTimer(h,2);KillTimer(h,3);KillTimer(h,44);KillTimer(h,45);if(editFont){DeleteObject(editFont);editFont=nullptr;}if(editBrush){DeleteObject(editBrush);editBrush=nullptr;}paintBuffer.reset();fontCache.clear();PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(h,msg,wp,lp);
}
int RunSelfTests(){
 page=2;moonPage=false;offlineMode=true;dpiScale=1;
 FILE*out=testReport.empty()?nullptr:_wfopen(testReport.c_str(),L"w, ccs=UTF-8");int failures=0,count=0;
 auto check=[&](bool pass,const wchar_t*name){++count;if(!pass)++failures;if(out)fwprintf(out,L"%s %s\n",pass?L"PASS":L"FAIL",name);};
 Viewport(CanvasW,CanvasH);Bitmap bitmap(CanvasW,CanvasH,PixelFormat32bppARGB);Graphics g(&bitmap);Paint(g);
 check(std::size(effects)==16,L"Sixteen effect choices are exposed");
 int effectHits=0;for(auto&h:hits){if(h.id>=101&&h.id<=117){++effectHits;check(HitTest(h.box.X+h.box.Width/2,h.box.Y+h.box.Height/2)==h.id,L"Effect card center resolves to its own action");}check(h.box.X>=0&&h.box.Y>=0&&h.box.GetRight()<=CanvasW&&h.box.GetBottom()<=CanvasH,L"Hit area remains in the logical canvas");}
 check(effectHits==16,L"Each effect has one selectable hit area");
 int before=Profile().effect;Activate(112);check(Profile().effect==before,L"Reserved vendor effect cannot be selected");
 state.synchronized=0;Activate(15);state.gpu.red=17;Activate(16);state.ram.red=44;Activate(15);check(Profile().red==17,L"Switching device profiles retains GPU color");Activate(16);check(Profile().red==44,L"Switching device profiles retains RAM color");
 check(state.targetMask==3,L"PCB remains unchecked by default");state.targetMask=1;Activate(20);check(state.targetMask==1,L"At least one output stays selected");Activate(22);check(state.targetMask==5,L"PCB can be independently included");state.targetMask=4;Activate(22);check(state.targetMask==4,L"The sole PCB output cannot be deselected");Activate(17);state.pcb.red=77;Activate(15);Activate(17);check(Profile().red==77,L"PCB profile retains its independent color");state.targetMask=3;
 state.synchronized=1;state.space=0;editing=0;Profile().speed=5;focus=70;SendMessageW(window,WM_KEYDOWN,VK_RIGHT,0);check(Profile().speed==5,L"Keyboard speed respects upper hardware bound");Profile().speed=1;SendMessageW(window,WM_KEYDOWN,VK_LEFT,0);check(Profile().speed==1,L"Keyboard speed respects lower hardware bound");
 Profile().red=100;UpdateEdits();SetWindowTextW(edits[0],L"999");SendMessageW(window,WM_COMMAND,MAKEWPARAM(200,EN_KILLFOCUS),(LPARAM)edits[0]);check(Profile().red==100,L"Out-of-range RGB input cannot corrupt a profile");
 SetWindowTextW(edits[3],L"#1A2B3C");check(Profile().red==26&&Profile().green==43&&Profile().blue==60,L"Hexadecimal input updates RGB channels");
 auto*j=new Job{window};j->q.command=rgb::Command::Apply;j->q.settings=state;j->r.settings=state;j->r.ok=1;j->success=true;j->revision=editRevision;Profile().red=201;Dirty();SendMessageW(window,ResultMessage,0,(LPARAM)j);check(Profile().red==201&&dirty,L"An old Apply reply preserves newer unsent edits");
 j=new Job{window};j->q.command=rgb::Command::Apply;j->q.settings=state;j->r.settings=state;j->r.ok=1;j->success=true;j->revision=editRevision;SendMessageW(window,ResultMessage,0,(LPARAM)j);check(!dirty,L"An acknowledged unchanged Apply clears pending state");
 state.space=1;Paint(g);drag=60;DragAt(-999,-999);check(state.gpuX==0&&state.gpuY==0,L"Space drag clamps lower coordinates");DragAt(9999,9999);check(state.gpuX==100&&state.gpuY==100,L"Space drag clamps upper coordinates");drag=63;DragAt(-999,-999);check(state.pcbX==0&&state.pcbY==0,L"PCB spatial placement clamps lower bounds");DragAt(9999,9999);check(state.pcbX==100&&state.pcbY==100,L"PCB spatial placement clamps upper bounds");drag=-1;
 last={};check(PcbZones().empty(),L"Undetected PCB zones are not invented");uint32_t oldMask=state.pcbZoneMask;check(!SelectPcbZone(6)&&state.pcbZoneMask==oldMask,L"Undetected PCB zone selection preserves the existing mask");
 last.deviceCount=4;last.devices[0].kind=4;last.devices[0].index=4;last.devices[1].kind=4;last.devices[1].index=6;last.devices[2].kind=2;last.devices[2].index=5;last.devices[3].kind=4;last.devices[3].index=6;
 check(PcbZones().size()==2,L"PCB menu deduplicates reported zones and excludes RAM");check(SelectPcbZone(6)&&state.pcbZoneMask==64,L"PCB selector uses native zone index rather than row ordinal");check(!SelectPcbZone(5)&&state.pcbZoneMask==64,L"Non-PCB zone selection is rejected");check(SelectPcbZone(4)&&state.pcbZoneMask==16,L"Sparse PCB zone indices map correctly");check(SelectPcbZone(-1)&&state.pcbZoneMask==0xFFFFFFFFu,L"All detected PCB zones can be restored");last={};
 last.deviceCount=5;
 last.devices[0].kind=4;last.devices[0].index=0;std::snprintf(last.devices[0].name,128,"ASRock RGB header 1");
 last.devices[1].kind=4;last.devices[1].index=6;std::snprintf(last.devices[1].name,128,"ASRock PCB");
 last.devices[2].kind=2;last.devices[2].leds=8;last.devices[3].kind=2;last.devices[3].leds=8;
 last.devices[4].kind=1;std::snprintf(last.devices[4].name,128,"GeForce RTX 5080");
 state.pcbZoneMask=64;check(DeviceSubtitle(4)==L"ASRock PCB",L"PCB card names the selected native zone rather than the first header");
 state.pcbZoneMask=65;check(DeviceSubtitle(4)==L"2 zones selected",L"PCB card counts the selected detected zones");
 state.pcbZoneMask=32;check(DeviceSubtitle(4)==L"Selected zone not detected",L"Missing PCB selection does not fall back to an unrelated header");
 check(DeviceSubtitle(2)==L"2 modules · 8 LEDs each",L"RAM card summarizes actual module count and equal LED counts");
 last.devices[3].leds=12;check(DeviceSubtitle(2)==L"2 modules · 20 LEDs total",L"RAM card distinguishes modules with unequal LED counts");
 last.devices[3].leds=0;check(DeviceSubtitle(2)==L"2 modules",L"RAM card does not invent missing LED counts");
 check(DeviceSubtitle(1)==L"GeForce RTX 5080",L"GPU card retains the detected GPU name");last={};

 check(SliderFraction(1,1,5)==0&&SliderFraction(5,1,5)==1,L"Speed endpoints match the full track");
 check(SliderValueAt(SettingsSliderX(),SettingsSliderX(),SettingsSliderW(),1,5)==1&&SliderValueAt(SettingsSliderX()+SettingsSliderW(),SettingsSliderX(),SettingsSliderW(),1,5)==5,L"Speed drag uses range 1 to 5");
 state.synchronized=0;state.space=0;editing=0;state.global.red=31;state.gpu.red=41;state.pcb.red=99;check(Profile().red==31&&GlobalInactive()&&ReadOnlyProfile(),L"Global tab shows its inactive shared profile when Link is off");UpdateEdits();int inactiveEffect=state.global.effect;int inactiveColor=state.global.red;Activate(101);Activate(50);Activate(80);SetWindowTextW(edits[0],L"200");drag=71;DragAt(SettingsSliderX(),0);drag=-1;check(state.global.effect==inactiveEffect&&state.global.red==inactiveColor&&!state.synchronized,L"Inactive Global rejects effect, color, input and slider edits without enabling Link");Paint(g);bool globalHits=false;for(auto&hit:hits)if((hit.id>=101&&hit.id<=117)||(hit.id>=70&&hit.id<=75)||hit.id==40||(hit.id>=45&&hit.id<=50)||(hit.id>=79&&hit.id<=80)||(hit.id>=200&&hit.id<=203))globalHits=true;check(!globalHits&&!IsWindowEnabled(edits[0]),L"Inactive Global has no editable shared control targets");editing=1;UpdateEdits();check(Profile().red==41&&!ReadOnlyProfile()&&IsWindowEnabled(edits[0]),L"GPU tab remains editable when independent");
 editing=2;state.ram.effect=11;state.ram.speed=3;state.ram.sensitivity=20;drag=70;DragAt(SettingsSliderX()+SettingsSliderW(),0);check(state.ram.speed==3,L"Music speed is disabled");
 drag=72;DragAt(SettingsSliderX()+SettingsSensW(),0);check(state.ram.sensitivity==100,L"Music sensitivity is enabled");
 state.ram.effect=1;drag=72;DragAt(SettingsSliderX(),0);check(state.ram.sensitivity==100,L"Static sensitivity is disabled");
 drag=71;DragAt(SettingsSliderX(),0);check(state.ram.brightness==0,L"Brightness reaches zero exactly");DragAt(SettingsSliderX()+SettingsSliderW(),0);check(state.ram.brightness==100,L"Brightness reaches 100 exactly");drag=-1;
 for(int effect:{1,2,3,4,5,6,7,8,9,10,11,13,14,15,16,17})check(ControlsFor(effect).sensitivity==(effect==10||effect==11||effect==14||effect==15),L"Only music exposes audio sensitivity");
 state={};state.targetMask=7;state.synchronized=1;state.space=0;editing=0;state.global.effect=14;state.global.red=255;state.global.green=255;state.global.blue=255;
 uint32_t group=state.targetMask;Activate(17);check(editing==3&&state.synchronized&&state.targetMask==group,L"PCB tab preserves linked devices");check(ReadOnlyProfile(),L"Linked device settings display the shared profile without editing it accidentally");
 Activate(77);check(!state.pcb.enabled&&state.gpu.enabled&&state.ram.enabled&&state.synchronized,L"PCB power can be disabled without changing GPU/RAM link");Activate(77);check(state.pcb.enabled,L"PCB power can be re-enabled");
 Activate(78);check(state.targetMask==3&&state.synchronized&&!ReadOnlyProfile(),L"PCB can leave Link while GPU and RAM remain linked");state.pcb.effect=11;state.pcb.red=15;Activate(80);check(state.pcb.musicRainbow&&state.pcb.effect==11,L"Rainbow color mode retains the independent Music effect");Activate(50);check(!state.pcb.musicRainbow&&state.pcb.effect==11&&state.pcb.red==255&&state.pcb.green==255&&state.pcb.blue==255,L"White preset selects only white without replacing Music effect");
 Activate(78);check(state.targetMask==7&&ReadOnlyProfile(),L"PCB rejoins Link without altering its saved local profile");Activate(12);check(editing==0&&!ReadOnlyProfile()&&state.synchronized,L"Global edits shared controls while preserving Link");
 for(int effect:{10,11,14,15}){state.global.effect=effect;Activate(79);check(!state.global.musicRainbow&&state.global.effect==effect,L"Single color is available for every Music pattern");Activate(80);check(state.global.musicRainbow&&state.global.effect==effect,L"Rainbow mode is available for every Music pattern");}
 UpdateEdits();SetWindowTextW(edits[0],L"123");check(!state.global.musicRainbow&&state.global.red==123,L"Typing a channel changes Music to selected color");
 Activate(15);int sharedEffect=state.global.effect;Activate(101);check(state.global.effect==sharedEffect,L"Linked device card cannot silently change the shared effect");
 Activate(12);keyboardFocus=true;focus=101;Paint(g);LPARAM click=0;for(auto&hh:hits)if(hh.id==12){click=MAKELPARAM((LONG)(offsetX+(hh.box.X+hh.box.Width/2)*scale),(LONG)(offsetY+(hh.box.Y+hh.box.Height/2)*scale));break;}SendMessageW(window,WM_LBUTTONDOWN,0,click);check(!keyboardFocus,L"Mouse selection hides keyboard focus decoration");SendMessageW(window,WM_KEYDOWN,VK_TAB,0);check(keyboardFocus,L"Tab restores visible keyboard focus");
 for(auto dimensions: {PointF(1280,720),PointF(1366,768),PointF(1920,1080),PointF(2560,1440),PointF(3840,2160),PointF(1200,1600),PointF(1110,790)}){
  Viewport(dimensions.X,dimensions.Y);check((CanvasW+extraX)*scale>=dimensions.X-.1f&&(CanvasH+extraY)*scale>=dimensions.Y-.1f&&scrollX==0&&scrollY==0,L"DPI viewport locks 100vh with zero scrollbars and without clipping");
  Bitmap wide((int)dimensions.X,(int)dimensions.Y,PixelFormat32bppARGB);Graphics wg(&wide);Paint(wg);bool inBounds=true,clicks=true;for(auto&h:hits){inBounds=inBounds&&h.box.X>=0&&h.box.Y>=0&&h.box.GetRight()<=(CanvasW+extraX+.1f)&&h.box.GetBottom()<=(CanvasH+extraY+.1f);float px=(h.box.X+h.box.Width/2)*scale,py=(h.box.Y+h.box.Height/2)*scale;clicks=clicks&&HitTest(px/scale,py/scale)==h.id;}check(inBounds,L"Responsive hit areas remain inside the enlarged client");check(clicks,L"Scaled pointer coordinates select the intended controls");
  float width=SettingsSliderW();check(SliderValueAt(SettingsSliderX()+width,SettingsSliderX(),width,1,5)==5,L"Expanded slider still reaches its exact endpoint");
 }
 // Hub-page changes have a separate draft/revision from RAM/GPU/PCB settings.
 Viewport(CanvasW,CanvasH);state={};state.global.red=93;auto rgbBefore=state;last={};connected=true;dirty=false;moonDirty=false;moonNativeApplied=false;moonPort=0;
 check(std::size(moonEffects)==15&&MoonEffectName(14)==L"Addressing",L"All fifteen verified native hub presets are named");
 Activate(500);check(moonPage,L"Link Mooncenter opens its dedicated page");check(state.global.red==rgbBefore.global.red&&state.synchronized==rgbBefore.synchronized,L"Opening Mooncenter does not change RGB lighting");
 check(!IsWindowVisible(edits[0]),L"RGB child edits are hidden on the Mooncenter page");
 Activate(506);check(state.moon.mode==0,L"Unvalidated hub streaming cannot be selected");
 last.moon.streamSupported=1;state.synchronized=0;Activate(506);check(state.moon.mode==0,L"Hub sync cannot start while Link devices is off");state.synchronized=1;state.space=1;Activate(506);check(state.moon.mode==0,L"Hub sync cannot start from unsupported Space mode");state.space=0;dirty=true;Activate(506);check(state.moon.mode==0,L"Hub sync waits for pending RGB settings to be applied");dirty=false;state.moon.portMask=3;Activate(506);check(state.moon.mode==2&&moonDirty&&state.moon.portMask==1023,L"Validated streaming selects all hub ports without sending hardware commands");
 Activate(505);check(state.moon.mode==1&&MoonEditable(),L"Native hub mode exposes preset editing");
 state.moon.perPort=1;state.moon.ports[0].brightness=31;state.moon.ports[1].brightness=64;Activate(521);check(MoonPreset().brightness==64,L"Hub port editor selects an independent preset");
 drag=541;DragAt(StageInner().X+16.f+(StageInner().Width-32.f)*.47f,0);check(state.moon.ports[1].brightness==255&&state.moon.ports[0].brightness==31,L"Hub brightness edits only the selected port");drag=540;DragAt(-500,0);check(MoonPreset().speed==1,L"Hub speed clamps to the documented minimum");DragAt(2000,0);check(MoonPreset().speed==6,L"Hub speed clamps to the documented maximum");drag=-1;
 state.moon.portMask=2;Activate(510);check(state.moon.portMask==2,L"Hub port mask cannot become empty");Activate(511);check(state.moon.portMask==1023,L"All ten hub ports can be selected");
 state.moon.perPort=2;Activate(510);check(state.moon.portMask==1023,L"Merged hub presets cannot silently omit a port");state.moon.perPort=1;
 auto draft=state.moon;auto* hubReply=new Job{window};hubReply->q.command=rgb::Command::Apply;hubReply->r.settings=state;hubReply->r.settings.moon={};hubReply->r.ok=1;hubReply->success=true;hubReply->revision=editRevision;hubReply->moonRevision=moonRevision;
 SendMessageW(window,ResultMessage,0,(LPARAM)hubReply);check(!std::memcmp(&state.moon,&draft,sizeof(draft)),L"RGB Apply reply preserves pending hub edits");
 dirty=true;state.global.red=99;hubReply=new Job{window};hubReply->q.command=rgb::Command::MoonImport;hubReply->r.settings=state;hubReply->r.settings.global.red=7;hubReply->r.settings.moon.preset.speed=2;hubReply->r.moon.imported=1;hubReply->r.ok=1;hubReply->success=true;hubReply->revision=editRevision;hubReply->moonRevision=moonRevision;
 SendMessageW(window,ResultMessage,0,(LPARAM)hubReply);check(state.global.red==99&&dirty&&state.moon.preset.speed==2&&moonDirty,L"Import changes only the hub draft and preserves unsent RGB edits");
 hubReply=new Job{window};hubReply->q.command=rgb::Command::MoonApply;hubReply->r.settings=state;hubReply->r.ok=1;hubReply->success=true;hubReply->moonRevision=moonRevision;MoonPreset().speed=4;MoonDirty();SendMessageW(window,ResultMessage,0,(LPARAM)hubReply);check(MoonPreset().speed==4&&moonDirty,L"An old hub Apply reply preserves newer hub edits");
 hubReply=new Job{window};hubReply->q.command=rgb::Command::MoonConnect;hubReply->r.settings=state;hubReply->r.settings.moon.preset.brightness=0;hubReply->r.ok=1;hubReply->success=true;hubReply->moonRevision=moonRevision;auto connectDraft=state.moon;SendMessageW(window,ResultMessage,0,(LPARAM)hubReply);check(!std::memcmp(&state.moon,&connectDraft,sizeof(connectDraft))&&moonDirty,L"Connecting cannot erase an unsubmitted hub draft");
 last.moon.connected=1;moonDirty=false;moonNativeApplied=false;check(!MoonCanSave(),L"Connecting or importing alone never enables a boot-memory write");
 hubReply=new Job{window};hubReply->q.command=rgb::Command::MoonApply;hubReply->r.settings=state;hubReply->r.moon.connected=1;hubReply->r.ok=1;hubReply->success=true;hubReply->moonRevision=moonRevision;SendMessageW(window,ResultMessage,0,(LPARAM)hubReply);check(MoonCanSave(),L"Successful native Apply enables the explicit memory-save action");MoonDirty();check(!MoonCanSave(),L"Unapplied preset changes disable memory save");
 last.moon.connected=0;state.moon.mode=2;Paint(g);bool releaseLost=false;for(const auto& hit:hits)releaseLost|=hit.id==504;check(releaseLost,L"A lost hub can be detached without reconnecting to hardware");
 moonTab=1;last.moon.connected=1;last.moon.portCount=2;last.moon.leds[0]=12;last.moon.leds[9]=18;Paint(g);bool ninth=false,empty=false;for(const auto& hit:hits){ninth|=hit.id==529;empty|=hit.id==521;}check(ninth&&!empty,L"Sparse hub ports use reported LED counts instead of the port total");
 last.moon.connected=1;last.moon.portCount=10;last.moon.streamSupported=1;for(int i=0;i<10;i++){last.moon.leds[i]=24;last.moon.order[i]=i;}
 for(auto dimensions:{PointF(1280,720),PointF(1280,900),PointF(1920,1080),PointF(2560,1440),PointF(1200,1600)}){Viewport(dimensions.X,dimensions.Y);Bitmap mb((int)dimensions.X,(int)dimensions.Y,PixelFormat32bppARGB);Graphics mg(&mb);Paint(mg);bool bounds=true,centers=true;for(auto&hit:hits){bounds&=hit.box.X>=0&&hit.box.Y>=0&&hit.box.GetRight()<=CanvasW+extraX+.1f&&hit.box.GetBottom()<=CanvasH+extraY+.1f;centers&=HitTest(hit.box.X+hit.box.Width/2,hit.box.Y+hit.box.Height/2)==hit.id;}check(bounds,L"Mooncenter controls stay within the responsive viewport");check(centers,L"Mooncenter hit targets do not overlap");}
 Viewport(CanvasW,CanvasH);state.moonExtra={};moonDirty=false;fanDirty=false;bootDirty=false;
 Activate(562);Activate(902);check(MoonPreset().effect==2&&MoonEffectIndex()==6,L"Merge Tiling sends wire ID2 and uses effect6 controls");
 Activate(560);Activate(900);Paint(g);bool staticSpeed=false,staticDirection=false;int staticColors=0;for(const auto&hit:hits){staticSpeed|=hit.id==540;staticDirection|=hit.id==542;staticColors+=hit.id>=550&&hit.id<554;}
 check(!staticSpeed&&!staticDirection&&staticColors==1,L"Native static exposes brightness and exactly one color");
 MoonPreset().colors[0]=91;MoonPreset().brightness=43;Activate(903);MoonPreset().colors[0]=12;Activate(900);check(MoonPreset().colors[0]==91&&MoonPreset().brightness==43,L"Sync effect selection restores its own saved parameters");
 Activate(562);Activate(902);MoonPreset().speed=6;Activate(903);MoonPreset().speed=2;Activate(902);check(MoonPreset().speed==6,L"Merge presets retain distinct per-effect speed");
 Activate(561);moonPort=0;MoonPreset().brightness=66;moonPort=1;MoonPreset().brightness=77;Activate(568);
 check(state.moonExtra.asyncEnabled&&state.moonExtra.ports[0].regions[5].brightness==77,L"Async copy copies the selected fan to matching device types");
 Activate(903);MoonPreset().colors[1]=34;Activate(902);MoonPreset().colors[1]=99;Activate(903);check(MoonPreset().colors[1]==34,L"Async remembers per-port region settings for each effect");
 moonDirty=false;Activate(571);check(fanDirty&&!moonDirty&&state.moonExtra.fan.mode==1,L"Fan draft cannot mark lighting modified");
 auto pendingFan=state.moonExtra.fan;hubReply=new Job{window};hubReply->q.command=rgb::Command::Status;hubReply->r.settings=state;hubReply->r.settings.moonExtra.fan.duty=99;hubReply->r.ok=1;hubReply->success=true;hubReply->revision=editRevision;hubReply->moonRevision=moonRevision;dirty=false;
 SendMessageW(window,ResultMessage,0,(LPARAM)hubReply);check(state.moonExtra.fan.duty==pendingFan.duty&&fanDirty,L"Refresh preserves unsubmitted fan settings");
 connected=true;busy=false;last.moon.connected=1;last.moon.streamSupported=1;for(int i=0;i<10;i++)last.moon.leds[i]=10;
 state.moon.mode=1;moonNativeApplied=true;moonDirty=false;bootDirty=true;last.moon.bootMode=1;check(!MoonCanSave(),L"Fixed draft must be applied before a flash save");last.moon.bootMode=255;check(MoonCanSave(),L"Unused Fixed draft does not block Memory mode saves");bootDirty=false;
 // Merge is a native hub preset. Physical ports never become RAM/GPU slots.
 Activate(562);check(state.moon.mode==1&&state.moon.perPort==2&&MoonEditable(),L"Merge always selects the native hub renderer");
 Paint(g);bool removedToggle=true;for(const auto&hit:hits)removedToggle&=hit.id!=616;check(removedToggle,L"Merge has no PC renderer toggle");
 auto nativeMode=state.moon.mode;Activate(616);check(state.moon.mode==nativeMode,L"Retired PC toggle action cannot change the hub mode");
 moonDirty=false;moonNativeApplied=true;check(MoonCanSave(),L"Applied native Merge supports explicit boot save");
 state.synchronized=0;state.space=0;dirty=false;check(MoonCanApply(),L"Native Merge does not require a linked PC producer");state.synchronized=1;
 Activate(560);check(state.moon.mode==1&&state.moon.perPort==0,L"Sync Effect remains native");
 Activate(561);check(state.moon.mode==1&&state.moon.perPort==1,L"Async Effect remains native");
 Activate(562);Activate(566);Activate(566);check(state.moon.mode==1,L"Leaving motherboard sync returns to native");
 moonPort=1;moonTab=4;last.moon.leds[1]=0;Paint(g);bool assignHit=false,emptyPortHit=false,bootInfoHit=false;for(const auto&hit:hits){assignHit|=hit.id==614;emptyPortHit|=hit.id==701;bootInfoHit|=hit.id==615;}
 check(!assignHit&&emptyPortHit&&bootInfoHit,L"Empty physical ports retain configuration without software assignments");
 Activate(701);check(moonPort==1&&status.find(L"physical port")!=std::wstring::npos,L"Selecting an empty port explains its physical LED count");
 moonTab=5;Paint(g);bool identifyRgb[3]{};for(const auto&hit:hits)if(hit.id>=710&&hit.id<=712)identifyRgb[hit.id-710]=true;
 check(identifyRgb[0]&&identifyRgb[1]&&identifyRgb[2],L"HOSHIZORA Sync retains independent GPU RAM and PCB identification");
 dirty=moonDirty=fanDirty=bootDirty=false;last.moon.streamSupported=1;
 moonTab=2;state.moon.mode=1;state.moon.perPort=2;MoonPreset().effect=2;MoonPreset().direction=0;
 Activate(542);check(MoonPreset().direction==1,L"Mooncenter Forward uses native wire direction 1");
 {const unsigned order[]{5,9,6,0,1,8,3,2,4,7};for(int p=0;p<10;p++){last.moon.leds[p]=10;last.moon.order[p]=order[p];}}
 check(MoonOrderSequence(false)==L"1 → 2 → 3 → 4 → 5 → 6 → 7 → 8 → 9 → 10",L"Forward chain shows logical Order rather than physical connectors");
 check(MoonOrderSequence(true)==L"4 → 5 → 8 → 7 → 9 → 1 → 3 → 10 → 6 → 2",L"Physical connector row follows the custom chain without virtual device labels");
 Activate(543);check(MoonPreset().direction==0,L"Mooncenter Reverse uses native wire direction 0");
 check(MoonOrderSequence(false)==L"10 → 9 → 8 → 7 → 6 → 5 → 4 → 3 → 2 → 1",L"Reverse is reflected in the displayed chase direction");
 for(int tab=0;tab<6;tab++)for(auto size:{PointF(1110,720),PointF(1280,720),PointF(1366,768),PointF(1280,900),PointF(1920,1080),PointF(1200,1600)}){moonTab=tab;Viewport(size.X,size.Y);Bitmap mb((int)size.X,(int)size.Y,PixelFormat32bppARGB);Graphics mg(&mb);Paint(mg);bool bounds=true,centers=true;for(auto&hit:hits){bounds&=hit.box.X>=0&&hit.box.Y>=0&&hit.box.GetRight()<=CanvasW+extraX+.1f&&hit.box.GetBottom()<=CanvasH+extraY+.1f;centers&=HitTest(hit.box.X+hit.box.Width/2,hit.box.Y+hit.box.Height/2)==hit.id;}check(bounds,L"Every Moon tab fits the viewport");check(centers,L"Every Moon tab has disjoint hit targets");}
 Activate(501);check(!moonPage,L"Back returns to the existing RGB page");
 // Verify Strimer Plus V2 full L-Connect 3 & HOSHIZORA modes (Page 6)
 {
  page=6;moonPage=false;Layout();Viewport(CanvasW,CanvasH);
  auto editVisible=[&](){return (GetWindowLongW(edits[0],GWL_STYLE)&WS_VISIBLE)!=0;};
  Activate(1201);check(state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::FollowCenter)&&!editVisible(),L"Follow Center mode keeps edits hidden");
  state.strimer.channelMask=3;Activate(1206);check(state.strimer.channelMask==2,L"Ch1 can be toggled off while Ch2 stays active");
  Activate(1206);check(state.strimer.channelMask==3,L"Ch1 re-enables cleanly");
  Activate(1207);Activate(1206);check(state.strimer.channelMask==1,L"Last remaining Strimer channel cannot be toggled empty");
  Activate(1202);Viewport(CanvasW,CanvasH);check(state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio)&&editVisible(),L"Strimer Studio exposes RGB edit inputs");
  state.strimer.studio.effect=14;state.strimer.studioMatrixMode=0;
  check(!ControlEnabled(70)&&!ControlEnabled(74),L"Music C alone leaves speed and direction inactive");
  state.strimer.studioMatrixMode=37;
  check(ControlEnabled(70)&&ControlEnabled(74),L"Music C + Drizzling enables speed and direction controls");
  {Bitmap tb(CanvasW,CanvasH,PixelFormat32bppARGB);Graphics tg(&tb);Paint(tg);const RectF mb=StrimerMatrixButtonRect();const float cx=mb.X+mb.Width/2.f,cy=mb.Y+mb.Height/2.f;
   check(HitTest(cx,cy)==1208&&HitTest(cx,cy-100)!=76,L"Strimer Studio renders Matrix picker 1208 without PCB button 76");
   SendMessageW(window,WM_LBUTTONDOWN,0,MAKELPARAM((LONG)(offsetX+cx*scale),(LONG)(offsetY+cy*scale)));
   check(pendingPopupId==1208&&IsPopupControl(1208),L"Popup dropdown arms on LBUTTONDOWN instead of opening before LBUTTONUP");
   SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM((WORD)(SHORT)-10,(WORD)(SHORT)-10));
   check(pendingPopupId==-1,L"Popup arm clears cleanly when LBUTTONUP releases outside dropdown");
  }
  state.strimer.studioMatrixMode=0;state.strimer.studio.effect=4;
  Activate(1205);Viewport(CanvasW,CanvasH);check(state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::MotherboardSync)&&!editVisible(),L"Motherboard ARGB Sync hides RGB inputs");
  Activate(1204);Viewport(CanvasW,CanvasH);check(state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Native)&&!editVisible(),L"L-Connect Native mode activates cleanly");
  Activate(1210);Activate(1212);check(strimerChannel==0&&state.strimer.scope[0]==0,L"Channel 1 Complete scope selected");
  Activate(1227);check(state.strimer.complete[0].mode==33,L"Selecting Shock Wave Complete sets mode 33");
  Activate(1293);check(state.strimer.complete[0].direction==1,L"Left direction toggles wire value 1");
  drag=1290;DragAt(SettingsSliderX(),0);check(state.strimer.complete[0].speed==0,L"Native speed slider snaps to 0%");
  DragAt(SettingsSliderX()+(SettingsSliderW()/4.f),0);check(state.strimer.complete[0].speed==25,L"Native speed slider snaps cleanly to 25%");drag=-1;
  Activate(1214);check(state.strimer.scope[1]==0&&state.strimer.complete[1].mode==33&&state.strimer.complete[1].speed==25,L"Apply to All Channels propagates active Complete preset to Ch2");
  Activate(1211);Activate(1213);check(strimerChannel==1&&state.strimer.scope[1]==1,L"Channel 2 Individual scope selected");
  strimerCheckedPorts=0x0FFFu;Activate(1250);Activate(1232);check(state.strimer.individual[6].mode==24&&state.strimer.individual[11].mode==24,L"Checked ports receive Wave Individual across Ch2");
  Activate(1249);Activate(1252);Activate(1233);check(state.strimer.individual[8].mode==1&&state.strimer.individual[6].mode==24,L"Cleared checkboxes edit only selected port");
  for(uint32_t sm : {0u,1u,2u,3u})for(int sc : {0,1}){
   state.strimer.mode=sm;if(sm==2)state.strimer.scope[strimerChannel]=sc;
   if(sm==1){state.strimer.studio.effect=14;state.strimer.studioMatrixMode=(sc==0?0u:37u);}
   for(auto size:{PointF(1110,720),PointF(1280,720),PointF(1366,768),PointF(1280,900),PointF(1920,1080),PointF(2560,1440),PointF(1200,1600)}){
    Viewport(size.X,size.Y);Bitmap sb((int)size.X,(int)size.Y,PixelFormat32bppARGB);Graphics sg(&sb);Paint(sg);
    bool bounds=true,centers=true;
    for(auto&hit:hits){bounds&=hit.box.X>=0&&hit.box.Y>=0&&hit.box.GetRight()<=CanvasW+extraX+.1f&&hit.box.GetBottom()<=CanvasH+extraY+.1f;centers&=HitTest(hit.box.X+hit.box.Width/2,hit.box.Y+hit.box.Height/2)==hit.id;}
    check(bounds,L"Strimer controls fit responsive viewport");check(centers,L"Strimer controls have disjoint hit targets");
   }
  }
  state.strimer={};SyncStrimerCacheFromState();page=2;Layout();
 }
 {
  MotionRefreshDisplayRate(window);
  check(motion.targetFps>=120&&!MotionIsActive(),L"Adaptive >=120 FPS engine targets >=120Hz and rests idle under self-test snap");
  page=6;moonPage=false;state.strimer.mode=static_cast<uint32_t>(rgb::StrimerMode::Studio);Layout();Viewport(CanvasW,CanvasH);
  Activate(1208);
  check(activeDropdown.open&&activeDropdown.triggerId==1208&&activeDropdown.flippedUp,L"Strimer Matrix opens dark CosmicDropdown flipped above anchor");
  Bitmap db(CanvasW,CanvasH,PixelFormat32bppARGB);Graphics dg(&db);Paint(dg);
  const float ix=activeDropdown.panelRect.X+activeDropdown.panelRect.Width*.5f,iy=activeDropdown.panelRect.Y+20.f;
  check(HitTest(ix,iy)>=9000,L"Open CosmicDropdown intercepts HitTest above underlying panel");
  SendMessageW(window,WM_KEYDOWN,VK_DOWN,0);
  const int hiBefore=activeDropdown.highlightedIndex;
  SendMessageW(window,WM_KEYDOWN,VK_RETURN,0);
  check(!activeDropdown.open&&hiBefore>=0&&state.strimer.studioMatrixMode==37,L"Keyboard Return skips separators, commits CosmicDropdown selection, and closes");
  Activate(1208);SendMessageW(window,WM_LBUTTONDOWN,0,MAKELPARAM(8,8));
  check(!activeDropdown.open,L"Clicking outside CosmicDropdown closes it and consumes the click");
  page=2;state.space=1;Activate(62);check(activeDropdown.open&&activeDropdown.kind==DropdownKind::SpaceEffect,L"Space effect selector opens dark CosmicDropdown");CloseDropdown(true);state.space=0;
  mockRuntimeView=true;Activate(1201);check(activeDropdown.open&&activeDropdown.kind==DropdownKind::MockEffect,L"Mock effect selector opens dark CosmicDropdown");CloseDropdown(true);mockRuntimeView=false;
  moonPage=true;page=3;moonTab=4;Activate(613);check(activeDropdown.open&&activeDropdown.kind==DropdownKind::MoonBootEdit,L"Coolmoon boot editor opens dark CosmicDropdown");CloseDropdown(true);moonPage=false;
  state.strimer={};SyncStrimerCacheFromState();page=2;Layout();
  const auto savedApp=appearance;appearance={};selfTest=false;MotionStartStageTransition(1.f,false);
  const bool stageActiveOnLive=motion.stageTrans.active&&motion.stageTrans.requestSnapshot&&!motion.pageArriveActive;
  selfTest=true;MotionSnapAll();appearance=savedApp;
  check(stageActiveOnLive,L"Stage navigation triggers GPU slide/fade transition without per-frame CPU stagger");
 }
 #include "../tests/ui_hoshizora_checks.h"
 Viewport(CanvasW,CanvasH);
 ClearComponentCaches();
 if(out){fwprintf(out,L"\n%d checks, %d failures. Offline; no IPC, DLL, driver, or service actions.\n",count,failures);fclose(out);}return failures?1:0;
}

}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int show){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);SetDllDirectoryW(L"");
 bool firstRun=false;std::wstring configRoot;
 int setupArgc=0;LPWSTR*setupArgv=CommandLineToArgvW(GetCommandLineW(),&setupArgc);
 for(int i=1;setupArgv&&i<setupArgc;++i){if(!wcscmp(setupArgv[i],L"--first-run"))firstRun=true;else if(!wcscmp(setupArgv[i],L"--config-root")){if(++i>=setupArgc){LocalFree(setupArgv);return 2;}configRoot=setupArgv[i];}}
 if(setupArgv)LocalFree(setupArgv);
 if(!configRoot.empty()&&!hoshizora::foundation::AbsoluteLocalRoot(configRoot)){MessageBoxW(nullptr,L"--config-root requires an absolute local folder.",L"HOSHIZORA",MB_OK|MB_ICONERROR);return 2;}
#ifdef HOSHIZORA_LUNA_TESTING
 if(configRoot.empty())configRoot=rgb::ExeDir()+L"\\LunaTestingData";
#elif defined(HOSHIZORA_PORTABLE_RUNTIME)
 if(configRoot.empty())configRoot=rgb::ExeDir()+L"\\user-data\\ui";
#else
  if(configRoot.empty()&&hoshizora::foundation::BetaSafe){configRoot=hoshizora::foundation::UserRoot()+L" Beta 12";}
#endif
 if(!configRoot.empty())appearanceStore=hoshi::AppearanceStore(configRoot);
 bool readService=false,maximized=false,captureHidden=false;int themeOverride=-1;bool focusOverride=false;int argc=0;LPWSTR*argv=CommandLineToArgvW(GetCommandLineW(),&argc);for(int i=1;i<argc;i++){if(std::wcscmp(argv[i],L"--runtime-self-test")==0&&i+1<argc){hardwareRuntimeSelfTest=true;selfTest=true;offlineMode=true;hardwareRuntimeTestReport=argv[++i];}else if(std::wcscmp(argv[i],L"--adapter-workspace")==0){hardwareView=true;page=2;}else if(std::wcscmp(argv[i],L"--mock-runtime")==0){mockRuntimeView=true;page=2;}else if(std::wcscmp(argv[i],L"--capture-hidden")==0)captureHidden=true;else if(std::wcscmp(argv[i],L"--offline")==0)offlineMode=true;else if(std::wcscmp(argv[i],L"--page")==0&&i+1<argc)page=std::clamp(_wtoi(argv[++i]),0,6);else if(std::wcscmp(argv[i],L"--theme")==0&&i+1<argc)themeOverride=std::clamp(_wtoi(argv[++i]),0,3);else if(std::wcscmp(argv[i],L"--focus")==0)focusOverride=true;else if(std::wcscmp(argv[i],L"--connected")==0)readService=true;else if(std::wcscmp(argv[i],L"--mooncenter")==0)moonPage=true;else if(std::wcscmp(argv[i],L"--maximized")==0)maximized=true;else if(std::wcscmp(argv[i],L"--screenshot")==0&&i+1<argc)screenshot=argv[++i];else if(std::wcscmp(argv[i],L"--space")==0)state.space=1;else if(std::wcscmp(argv[i],L"--pcb")==0){editing=3;state.synchronized=0;}else if(std::wcscmp(argv[i],L"--self-test")==0){selfTest=true;if(i+1<argc&&argv[i+1][0]!=L'-')testReport=argv[++i];}}LocalFree(argv);
 if(captureHidden&&screenshot.empty())return 2;if(captureHidden)offlineMode=true;moonPage=moonPage||page==3;if(moonPage)page=3;if(!screenshot.empty()&&!readService)offlineMode=true;
 launchSafePreview=offlineMode;
 if(!selfTest&&screenshot.empty()){
  startupAutoConnect=!hoshizora::foundation::BetaSafe&&!offlineMode;
  using namespace hoshizora::foundation;SessionStore sessionStore(configRoot);SessionSettings session;std::wstring setupMessage;bool loaded=sessionStore.Load(session,setupMessage);LiveReadiness readiness;
  const bool forcedPreview=offlineMode;
  if(firstRun||(!forcedPreview&&(!loaded||!session.completed))){if(!RunFirstRun(instance,sessionStore,controlMode,readiness,nullptr,launchSafePreview))return 0;}
  else controlMode=InitialControlMode(session);
  if(forcedPreview)controlMode=ControlMode::Preview;
  connectionStage=readiness.stage;
  offlineMode=controlMode==ControlMode::Preview;liveAuthorized=!offlineMode&&readiness.allowed;statusReady=liveAuthorized;
  if(liveAuthorized){last=readiness.response;connected=readiness.transport;state=last.settings;last.message[511]=0;last.moon.source[259]=0;last.moon.detail[383]=0;moonTab=(state.moon.mode==0||state.moon.mode==2)?5:static_cast<int>(state.moon.perPort);status=readiness.message;}
  else status=startupAutoConnect?L"Connecting to background lighting service…":(readiness.message.empty()?L"Preview workspace · no hardware writes. Check connection in Diagnostics; Beta Safe keeps Live disabled.":readiness.message);
 }
 // Capture and legacy --connected requests never grant write permission.
 if(!hoshizora::foundation::BetaSafe&&readService&&!selfTest&&!offlineMode&&!connected){rgb::Request q{};connected=rgb::Exchange(q,last,1200);if(connected&&rgb::ValidSettings(last.settings)){state=last.settings;moonTab=(state.moon.mode==0||state.moon.mode==2)?5:static_cast<int>(state.moon.perPort);last.deviceCount=std::min(last.deviceCount,32u);last.message[511]=0;status=last.message;}}
 GdiplusStartupInput init;if(GdiplusStartup(&graphicsToken,&init,nullptr)!=Ok)return 1;
 if(!selfTest){appearanceMessage=appearanceStore.Load(appearance).message;savedAppearance=appearance;}if(themeOverride>=0)appearance.theme=themeOverride;if(focusOverride)appearance.focus=true;
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=WndProc;wc.hInstance=instance;wc.lpszClassName=L"HoshizoraNativeWindow";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));if(!wc.hIcon)wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);wc.hIconSm=wc.hIcon;RegisterClassExW(&wc);
 UINT initialDpi=GetDpiForSystem();if(!initialDpi)initialDpi=96;
 HMONITOR monHandle=MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);MONITORINFO mon{};mon.cbSize=sizeof(mon);GetMonitorInfoW(monHandle,&mon);
 const int workX=mon.rcWork.left,workY=mon.rcWork.top,workW=mon.rcWork.right-mon.rcWork.left,workH=mon.rcWork.bottom-mon.rcWork.top;
 int w=std::min(workW,MulDiv(1360,initialDpi,96)),ht=std::min(workH,MulDiv(768,initialDpi,96));
 const DWORD frameStyle=WS_POPUP|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_SYSMENU|WS_CLIPCHILDREN;
 framelessChrome=true;
 HWND h=CreateWindowExW(0,wc.lpszClassName,hoshizora::foundation::BetaSafe?L"HOSHIZORA · 星空 — RGB Control Center · 0.3.0 Beta 12":L"HOSHIZORA · 星空 — RGB Control Center · 0.3.0 Beta 13",frameStyle,workX+(workW-w)/2,workY+(workH-ht)/2,w,ht,nullptr,nullptr,instance,nullptr);if(!h){framelessChrome=false;GdiplusShutdown(graphicsToken);return 1;}
 {const int cornerPref=2;DwmSetWindowAttribute(h,33,&cornerPref,sizeof(cornerPref));const MARGINS shadow{0,0,1,0};DwmExtendFrameIntoClientArea(h,&shadow);SetWindowPos(h,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);}
 if(selfTest){Layout();int result=hardwareRuntimeSelfTest?RunProductionRuntimeSelfTest():RunSelfTests();DestroyWindow(h);gpu.Shutdown();ClearComponentCaches();fontCache.clear();paintBuffer.reset();background.Clear();GdiplusShutdown(graphicsToken);return result;}
 Layout();if(!captureHidden)ShowWindow(h,maximized?SW_MAXIMIZE:(show==SW_HIDE?SW_SHOWNORMAL:show));Layout();UpdateWindow(h);
 bool running=true;WPARAM exitCode=0;
 while(running){
  MSG msg{};
  while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
   if(msg.message==WM_QUIT){running=false;exitCode=msg.wParam;break;}
   if(msg.message==WM_KEYDOWN&&msg.wParam==VK_TAB)SendMessageW(h,WM_KEYDOWN,msg.wParam,msg.lParam);
   else{TranslateMessage(&msg);DispatchMessageW(&msg);}
  }
  if(!running)break;
  if(motion.framePending&&MotionShouldPresentNow()){
   RenderLiveFrame(h);
  }
  MotionSyncWaitableTimer();
  HANDLE waitHandles[1]{motion.frameTimer};
  const DWORD waitCount=(motion.frameTimer&&motion.timerArmed)?1u:0u;
  const DWORD waited=MsgWaitForMultipleObjectsEx(waitCount,waitCount?waitHandles:nullptr,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
  if(waitCount&&waited==WAIT_OBJECT_0){
   RenderLiveFrame(h);
   MotionSyncWaitableTimer();
  }
 }
 gpu.Shutdown();ClearComponentCaches();MotionShutdown();fontCache.clear();paintBuffer.reset();background.Clear();GdiplusShutdown(graphicsToken);return (int)exitCode;
}
