#pragma once
// Native Win32 GDI+ Strimer Plus V2 control panel (L-Connect 3 parity, zero web runtime).
// Included inside ui.cpp anonymous namespace; uses theme colors, layout helpers and state.

inline uint8_t strimerChannel=0;      // 0 = Ch1 (24-Pin ATX), 1 = Ch2 (8-Pin / GPU)
inline uint8_t strimerPort=0;         // 0..11 active port in Individual scope
inline uint8_t strimerColorSlot=0;    // 0..5 selected palette stop for quick swatches
inline uint16_t strimerCheckedPorts=0x0FFFu; // Checked port mask for Individual multi-port edits
inline bool strimerCacheInit=false;
inline rgb::StrimerNativePreset strimerCompleteCache[2][11]{};
inline rgb::StrimerNativePreset strimerIndividualCache[12][13]{};

inline int StrimerCompleteIndex(uint8_t mode){
 constexpr uint8_t order[]{39,38,42,40,36,41,43,33,34,35,37};
 for(int i=0;i<11;i++)if(order[i]==mode)return i;
 return -1;
}
inline int StrimerIndividualIndex(uint8_t mode){
 constexpr uint8_t order[]{5,24,1,2,4,25,26,27,29,28,30,31,32};
 for(int i=0;i<13;i++)if(order[i]==mode)return i;
 return -1;
}
inline rgb::StrimerNativePreset DefaultNativePresetForMode(uint8_t mode){
 using namespace hoshizora::pilot::strimer;
 rgb::StrimerNativePreset p{};
 p.mode=mode;
 if(const auto* info=FindNativeEffect(mode)){
  p.speed=info->defaultSpeedPct;
  p.brightness=info->defaultBrightnessPct;
  p.direction=info->defaultDirection;
 }
 if(mode==26||mode==28){
  // Mixing / Runway default two-stop red/blue palette.
  p.colors[0]=255;p.colors[1]=0;p.colors[2]=0;
  p.colors[3]=0;p.colors[4]=0;p.colors[5]=255;
 }else if(mode==1||mode==2){
  p.colors[0]=255;p.colors[1]=0;p.colors[2]=0;
 }
 return p;
}
inline void EnsureStrimerCache(){
 if(strimerCacheInit)return;
 for(int ch=0;ch<2;ch++)for(int i=0;i<11;i++)
  strimerCompleteCache[ch][i]=DefaultNativePresetForMode(hoshizora::pilot::strimer::NativeEffects[i].mode);
 for(int port=0;port<12;port++)for(int i=0;i<13;i++)
  strimerIndividualCache[port][i]=DefaultNativePresetForMode(hoshizora::pilot::strimer::NativeEffects[11+i].mode);
 strimerCacheInit=true;
}
inline rgb::StrimerNativePreset& ActiveStrimerPreset(){
 const uint8_t ch=strimerChannel>1?0:strimerChannel;
 if(state.strimer.scope[ch]==0)return state.strimer.complete[ch];
 const uint8_t port=static_cast<uint8_t>(std::clamp<int>(strimerPort,ch*6,ch*6+5));
 return state.strimer.individual[port];
}
inline void StashStrimerPreset(){
 EnsureStrimerCache();
 const uint8_t ch=strimerChannel>1?0:strimerChannel;
 if(state.strimer.scope[ch]==0){
  const int idx=StrimerCompleteIndex(state.strimer.complete[ch].mode);
  if(idx>=0)strimerCompleteCache[ch][idx]=state.strimer.complete[ch];
 }else{
  const uint8_t port=static_cast<uint8_t>(std::clamp<int>(strimerPort,ch*6,ch*6+5));
  const int idx=StrimerIndividualIndex(state.strimer.individual[port].mode);
  if(idx>=0)strimerIndividualCache[port][idx]=state.strimer.individual[port];
 }
}
inline void SyncStrimerCacheFromState(){
 EnsureStrimerCache();
 for(int ch=0;ch<2;ch++){
  const int idx=StrimerCompleteIndex(state.strimer.complete[ch].mode);
  if(idx>=0)strimerCompleteCache[ch][idx]=state.strimer.complete[ch];
 }
 for(int port=0;port<12;port++){
  const int idx=StrimerIndividualIndex(state.strimer.individual[port].mode);
  if(idx>=0)strimerIndividualCache[port][idx]=state.strimer.individual[port];
 }
}
inline void PropagateCheckedPorts(){
 const uint8_t ch=strimerChannel>1?0:strimerChannel;
 if(state.strimer.scope[ch]!=1)return;
 const uint8_t srcPort=static_cast<uint8_t>(std::clamp<int>(strimerPort,ch*6,ch*6+5));
 const auto& src=state.strimer.individual[srcPort];
 const int idx=StrimerIndividualIndex(src.mode);
 for(int sub=0;sub<6;sub++){
  const int p=ch*6+sub;
  if(p==srcPort||!(strimerCheckedPorts&(1u<<p)))continue;
  state.strimer.individual[p]=src;
  if(idx>=0)strimerIndividualCache[p][idx]=src;
 }
}
inline void SelectStrimerMode(uint8_t mode){
 EnsureStrimerCache();
 StashStrimerPreset();
 const uint8_t ch=strimerChannel>1?0:strimerChannel;
 if(state.strimer.scope[ch]==0){
  const int idx=StrimerCompleteIndex(mode);
  if(idx<0)return;
  state.strimer.complete[ch]=strimerCompleteCache[ch][idx];
 }else{
  const int idx=StrimerIndividualIndex(mode);
  if(idx<0)return;
  const uint8_t port=static_cast<uint8_t>(std::clamp<int>(strimerPort,ch*6,ch*6+5));
  state.strimer.individual[port]=strimerIndividualCache[port][idx];
  PropagateCheckedPorts();
 }
 strimerColorSlot=0;
 Dirty();
}
inline std::wstring StrimerHwSummary(){
 const auto& st=last.strimer;
 if(st.detected==0)return L"Strimer Plus V2 not detected (connect USB header / Rescan devices)";
 std::wstring s=std::to_wstring(std::max(1u,st.controllerCount))+L" controller(s)";
 if(st.fwMajor||st.fwMinor)s+=L" · FW v"+std::to_wstring(st.fwMajor)+L"."+std::to_wstring(st.fwMinor);
 if(st.ch2PortCount==4)s+=L" · Ch2: 2x8PIN (4 ports)";
 else if(st.ch2PortCount==6)s+=L" · Ch2: 3x8PIN / 12VHPWR (6 ports)";
 if(st.detail[0])s+=L" · "+std::wstring(st.detail);
 return s;
}
inline std::wstring StrimerShortEffectName(uint8_t mode){
 const auto* info=hoshizora::pilot::strimer::FindNativeEffect(mode);
 return info?info->name:L"Rainbow";
}
inline RectF StrimerMatrixButtonRect(){
 const RectF sc=SettingsCardRect();
 const float w=230.f+extraX*0.08f;
 return RectF(sc.GetRight()-w-14.f,sc.Y+9.f,w,26.f);
}
inline void StrimerNativePanel(Canvas&g){
 using namespace hoshizora::pilot::strimer;
 EnsureStrimerCache();
 const uint8_t ch=strimerChannel>1?0:strimerChannel;
 const uint8_t scope=state.strimer.scope[ch]==1?1:0;
 const uint8_t port=static_cast<uint8_t>(std::clamp<int>(strimerPort,ch*6,ch*6+5));
 strimerPort=port;
 auto& preset=ActiveStrimerPreset();
 const auto* info=FindNativeEffect(preset.mode);
 const int colorsNeeded=info?info->colorCount:0;
 const bool hasSpeed=info?info->speed:true;
 const bool hasBright=info?info->brightness:true;
 const bool hasDir=info?info->direction:false;
 const RectF in=StageInner(),cc=ColorCardRect(),sc=SettingsCardRect();

 // Top Control Header Card (y = 124..206)
 GlassPanel(g,RectF(in.X,124.f,in.Width,82.f),12.f,true);
 const std::wstring ch2Title=last.strimer.ch2PortCount==4?L"Channel 2 · 2x8PIN (4P)":(last.strimer.ch2PortCount==6?L"Channel 2 · 3x8PIN (6P)":L"Channel 2 · GPU (6P)");
 const float cw=172.f,sw=(in.Width-378.f)/2.f;
 Button(g,1210,RectF(in.X+14,132,cw,28),L"Channel 1 · 24-Pin",ch==0,false,true,true);
 Button(g,1211,RectF(in.X+22+cw,132,cw,28),ch2Title,ch==1,false,true,true);
 Button(g,1212,RectF(in.X+32+2*cw,132,sw,28),L"Scope: Complete",scope==0,false,true,true);
 Button(g,1213,RectF(in.X+38+2*cw+sw,132,sw,28),L"Scope: Individual",scope==1,false,true,true);
 Text(g,StrimerHwSummary(),in.X+16,170,in.Width-406,24,11.f,last.strimer.detected?cyan:muted,false,StringAlignmentNear,true);
 Button(g,1214,RectF(in.GetRight()-378,168,202,28),L"Apply to All Channels",false,false,true,true);
 Button(g,1215,RectF(in.GetRight()-168,168,152,28),L"Reset Default",false,false,true,true);

 // Effects & Port Matrix Card(s) (y = 214 .. midBottom)
 const float midY=214.f,midH=178.f+extraY*.34f;
 if(scope==0){
  GlassPanel(g,RectF(in.X,midY,in.Width,midH),12.f,true);
  Text(g,ch==0?L"COMPLETE EFFECTS (11) · CHANNEL 1 (24-PIN FULL STRIP)":L"COMPLETE EFFECTS (11) · CHANNEL 2 (GPU FULL STRIP)",in.X+16,midY+10,in.Width-32,20,10.f,muted,true,StringAlignmentNear,true);
  const float cellH=(midH-44.f)/2.f;
  for(int i=0;i<11;i++){
   const auto& e=NativeEffects[i];
   const int row=i/6,col=i%6;
   const float rowCols=row==0?6.f:5.f;
   const float bw=(in.Width-32.f-(rowCols-1)*8.f)/rowCols;
   const float bx=in.X+16.f+col*(bw+8.f),by=midY+34.f+row*(cellH+6.f);
   Button(g,1220+i,RectF(bx,by,bw,cellH-4.f),e.name,preset.mode==e.mode);
  }
 }else{
  GlassPanel(g,RectF(in.X,midY,cc.Width,midH),12.f,true);
  Text(g,ch==0?L"CH1 PORTS (1–6)":L"CH2 PORTS (7–12)",in.X+14,midY+10,118,22,10.f,muted,true,StringAlignmentNear,true);
  Button(g,1248,RectF(in.X+cc.Width-148,midY+9,78,22),L"Select all",false,false,true,true);
  Button(g,1249,RectF(in.X+cc.Width-64,midY+9,54,22),L"Clear",false,false,true,true);
  const float ph=(midH-42.f)/3.f-4.f,colW=(cc.Width-28.f-8.f)/2.f;
  for(int sub=0;sub<6;sub++){
   const int row=sub/2,col=sub%2,absPort=ch*6+sub;
   const bool checked=(strimerCheckedPorts&(1u<<absPort))!=0,selected=(port==absPort);
   const bool unused4=(ch==1&&last.strimer.ch2PortCount==4&&sub>=4);
   const float px=in.X+14+col*(colW+8.f),py=midY+37+row*(ph+4.f);
   Button(g,1260+sub,RectF(px,py,24,ph),checked?L"✓":L"",checked);
   std::wstring label=L"P"+std::to_wstring(absPort+1)+(unused4?L"·":L" ")+StrimerShortEffectName(state.strimer.individual[absPort].mode);
   Button(g,1250+sub,RectF(px+28,py,colW-28.f,ph),label,selected);
  }
  GlassPanel(g,RectF(sc.X,midY,sc.Width,midH),12.f,true);
  Text(g,L"INDIVIDUAL EFFECTS (13) · EDITING PORT "+std::to_wstring(port+1),sc.X+16,midY+10,sc.Width-32,20,10.f,muted,true,StringAlignmentNear,true);
  const float cellH=(midH-42.f)/3.f-4.f;
  for(int i=0;i<13;i++){
   const auto& e=NativeEffects[11+i];
   const int row=i/5,col=i%5;
   const float rowCols=row<2?5.f:3.f;
   const float bw=(sc.Width-32.f-(rowCols-1)*6.f)/rowCols;
   const float bx=sc.X+16.f+col*(bw+6.f),by=midY+36.f+row*(cellH+4.f);
   Button(g,1231+i,RectF(bx,by,bw,cellH),e.name,preset.mode==e.mode);
  }
 }

 // Bottom Parameters Area (py = midY + midH + 8 .. in.GetBottom())
 const float py=midY+midH+8.f,ph=in.GetBottom()-py;
 GlassPanel(g,RectF(in.X,py,cc.Width,ph),12.f,true);
 Text(g,colorsNeeded?L"PALETTE COLORS · CLICK STOP TO EDIT":L"PALETTE COLORS · AUTOMATIC SPECTRUM",in.X+14,py+10,cc.Width-28,20,10.f,muted,true,StringAlignmentNear,true);
 if(colorsNeeded==0){
  const float swc=(cc.Width-28.f-30.f)/6.f;
  for(int i=0;i<6;i++){
   Color c(255,DefaultPalette6[i*3],DefaultPalette6[i*3+1],DefaultPalette6[i*3+2]);
   Round(g,RectF(in.X+14+i*(swc+6.f),py+48,swc,34),8,c,line);
  }
  Text(g,L"Uses controller built-in 6-color rainbow spectrum.",in.X+14,py+102,cc.Width-28,36,11.f,muted);
 }else{
  const int activeSlot=std::clamp<int>(strimerColorSlot,0,colorsNeeded-1);
  strimerColorSlot=static_cast<uint8_t>(activeSlot);
  const int colsPerRow=colorsNeeded<=2?colorsNeeded:3;
  const float csw=(cc.Width-28.f-(colsPerRow-1)*8.f)/colsPerRow;
  const float csh=colorsNeeded<=2?52.f:40.f;
  const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
  for(int i=0;i<colorsNeeded;i++){
   const int r=i/colsPerRow,c=i%colsPerRow;
   const uint8_t* rgb=preset.colors+i*3;
   Color col(255,rgb[0],rgb[1],rgb[2]);
   RectF box(in.X+14+c*(csw+8.f),py+42+r*(csh+6.f),csw,csh);
   const int sid=1270+i;
   const bool act=(activeSlot==i);
   if(caching&&activeOverlaySink)activeOverlaySink->push_back({sid,box,8.f,act,false,false,true,false});
   if(act)DrawGlowHalo(g,box,8.f,Color(75,rgb[0],rgb[1],rgb[2]),5.f,2);
   Round(g,box,8,col,act?ink:line,act?2.f:1.f);
   Color txt=(rgb[0]*299+rgb[1]*587+rgb[2]*114>140000)?Color(255,20,22,30):ink;
   Text(g,L"#"+std::to_wstring(i+1),box.X+4,box.Y,box.Width-8,box.Height,11.5f,txt,true,StringAlignmentCenter);
   Register(sid,box,L"Edit color stop "+std::to_wstring(i+1));
   if(keyboardFocus&&focus==sid)DrawFocusRing(g,box,8.f);
  }
  Text(g,L"QUICK SWATCHES (FOR STOP #"+std::to_wstring(activeSlot+1)+L")",in.X+14,py+ph-56.f,cc.Width-28,16,9.5f,muted,true,StringAlignmentNear,true);
  static const uint8_t quickRgb[6][3]{{255,0,0},{255,105,0},{255,215,0},{0,255,0},{0,0,255},{170,0,255}};
  const float qsw=(cc.Width-28.f-30.f)/6.f;
  for(int i=0;i<6;i++){
   RectF sq(in.X+14+i*(qsw+6.f),py+ph-34.f,qsw,22.f);
   const int qid=1280+i;
   if(caching&&activeOverlaySink)activeOverlaySink->push_back({qid,sq,6.f,false,false,false,true,false});
   Round(g,sq,6,Color(255,quickRgb[i][0],quickRgb[i][1],quickRgb[i][2]),line);
   Register(qid,sq,L"Quick swatch "+std::to_wstring(i+1));
   if(keyboardFocus&&focus==qid)DrawFocusRing(g,sq,6.f);
  }
 }

 GlassPanel(g,RectF(sc.X,py,sc.Width,ph),12.f,true);
 Text(g,L"HARDWARE EFFECT PARAMETERS · "+(info?std::wstring(info->name):L"PRESET"),sc.X+18,py+10,sc.Width-36,20,10.f,muted,true,StringAlignmentNear,true);
 Slider(g,1290,SettingsSliderX(),py+42,SettingsSliderW(),L"Speed (0 / 25 / 50 / 75 / 100%)",preset.speed,100,L"%",0,hasSpeed);
 Slider(g,1291,SettingsSliderX(),py+100,SettingsSliderW(),L"Brightness (0% = Off · 25–100%)",preset.brightness,100,L"%",0,hasBright);
 Text(g,hasDir?L"DIRECTION":L"DIRECTION · NOT USED",SettingsSliderX(),py+158,200,18,10.f,hasDir?muted:Color(255,87,97,116),true,StringAlignmentNear,true);
 Button(g,1292,RectF(SettingsSliderX(),py+184,116,30),L"Right ↷",preset.direction==0,false,hasDir,true);
 Button(g,1293,RectF(SettingsSliderX()+126,py+184,116,30),L"↶ Left",preset.direction==1,false,hasDir,true);
 Text(g,L"Runs directly on the Strimer Plus V2 MCU (0% host CPU / zero streaming thread).",SettingsSliderX()+254,py+182,SettingsSliderW()-254,36,10.f,cyan);
}

inline void ChooseStrimerNativeColor(int slot){
 if(slot<0||slot>=6)return;
 auto& preset=ActiveStrimerPreset();
 uint8_t* rgb=preset.colors+slot*3;
 strimerColorSlot=static_cast<uint8_t>(slot);
 static COLORREF customs[16]{};
 CHOOSECOLORW cc{};cc.lStructSize=sizeof(cc);cc.hwndOwner=window;
 cc.rgbResult=RGB(rgb[0],rgb[1],rgb[2]);cc.lpCustColors=customs;cc.Flags=CC_FULLOPEN|CC_RGBINIT;
 if(ChooseColorW(&cc)){
  rgb[0]=GetRValue(cc.rgbResult);rgb[1]=GetGValue(cc.rgbResult);rgb[2]=GetBValue(cc.rgbResult);
  PropagateCheckedPorts();
  Dirty();
 }
}

inline bool StrimerAction(int id){
 if(page!=6)return false;
 EnsureStrimerCache();
 const uint8_t ch=strimerChannel>1?0:strimerChannel;
 // Top mode switches
 auto strimOrd=[](uint32_t m){return m==0?0:(m==1?1:(m==2?2:3));};
 if(id==1201||id==1202||id==1204||id==1205){
  const uint32_t nextMode=id==1201?static_cast<uint32_t>(rgb::StrimerMode::FollowCenter):(id==1202?static_cast<uint32_t>(rgb::StrimerMode::Studio):(id==1204?static_cast<uint32_t>(rgb::StrimerMode::Native):static_cast<uint32_t>(rgb::StrimerMode::MotherboardSync)));
  if(state.strimer.mode!=nextMode)MotionStartStageTransition(strimOrd(nextMode)>=strimOrd(state.strimer.mode)?1.f:-1.f,true);
  state.strimer.mode=nextMode;Layout();UpdateEdits();Dirty();return true;
 }
 // Ch1 / Ch2 toggles for FollowCenter & Studio
 if(id==1206||id==1207){
  uint32_t next=state.strimer.channelMask^(id==1206?1u:2u);
  if(next){state.strimer.channelMask=next;Dirty();}
  return true;
 }
 if(id==1203&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio)&&Profile().effect==static_cast<int>(rgb::Effect::NewStart)){
  state.strimer.audioReactiveMeteor=!state.strimer.audioReactiveMeteor;Dirty();return true;
 }
 if(id==1208&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio)){
  OpenDropdownFor(1208);
  return true;
 }
 if(state.strimer.mode!=static_cast<uint32_t>(rgb::StrimerMode::Native))return false;

 // Channel tabs
 if(id==1210||id==1211){
  StashStrimerPreset();
  strimerChannel=static_cast<uint8_t>(id==1211?1:0);
  strimerPort=static_cast<uint8_t>(strimerChannel*6);
  strimerColorSlot=0;
  ScheduleUiRepaint(true,false);
  return true;
 }
 // Scope toggle
 if(id==1212||id==1213){
  StashStrimerPreset();
  state.strimer.scope[ch]=id==1213?1u:0u;
  strimerColorSlot=0;
  Dirty();return true;
 }
 // Apply to All Channels / All 12 Ports
 if(id==1214){
  StashStrimerPreset();
  if(state.strimer.scope[ch]==0){
   const auto copy=state.strimer.complete[ch];
   state.strimer.scope[0]=state.strimer.scope[1]=0;
   state.strimer.complete[0]=state.strimer.complete[1]=copy;
  }else{
   const auto copy=state.strimer.individual[std::clamp<int>(strimerPort,0,11)];
   state.strimer.scope[0]=state.strimer.scope[1]=1;
   for(int p=0;p<12;p++)state.strimer.individual[p]=copy;
   strimerCheckedPorts=0x0FFFu;
  }
  SyncStrimerCacheFromState();
  Dirty();return true;
 }
 // Reset Default
 if(id==1215){
  if(state.strimer.scope[ch]==0){
   state.strimer.complete[ch]=DefaultNativePresetForMode(state.strimer.complete[ch].mode);
  }else{
   for(int sub=0;sub<6;sub++){
    const int p=ch*6+sub;
    if(p==strimerPort||(strimerCheckedPorts&(1u<<p)))
     state.strimer.individual[p]=DefaultNativePresetForMode(state.strimer.individual[p].mode);
   }
  }
  SyncStrimerCacheFromState();
  Dirty();return true;
 }
 // Complete effects (1220..1230)
 if(id>=1220&&id<1231&&state.strimer.scope[ch]==0){
  SelectStrimerMode(hoshizora::pilot::strimer::NativeEffects[id-1220].mode);
  return true;
 }
 // Individual effects (1231..1243)
 if(id>=1231&&id<1244&&state.strimer.scope[ch]==1){
  SelectStrimerMode(hoshizora::pilot::strimer::NativeEffects[11+(id-1231)].mode);
  return true;
 }
 // Port select all / clear
 if(id==1248||id==1249){
  const uint16_t chMask=ch==0?0x003Fu:0x0FC0u;
  if(id==1248)strimerCheckedPorts|=chMask;
  else strimerCheckedPorts&=~chMask;
  ScheduleUiRepaint(true,false);
  return true;
 }
 // Individual port selection & checkbox
 if(id>=1250&&id<1256){
  StashStrimerPreset();
  strimerPort=static_cast<uint8_t>(ch*6+(id-1250));
  strimerColorSlot=0;
  ScheduleUiRepaint(true,false);
  return true;
 }
 if(id>=1260&&id<1266){
  const uint16_t bit=static_cast<uint16_t>(1u<<(ch*6+(id-1260)));
  strimerCheckedPorts^=bit;
  if(strimerCheckedPorts&bit){
   StashStrimerPreset();
   strimerPort=static_cast<uint8_t>(ch*6+(id-1260));
  }
  ScheduleUiRepaint(true,false);
  return true;
 }
 // Color pickers & swatches
 if(id>=1270&&id<1276){ChooseStrimerNativeColor(id-1270);return true;}
 if(id>=1280&&id<1286){
  static const uint8_t quickRgb[6][3]{{255,0,0},{255,105,0},{255,215,0},{0,255,0},{0,0,255},{170,0,255}};
  auto& preset=ActiveStrimerPreset();
  const auto* info=hoshizora::pilot::strimer::FindNativeEffect(preset.mode);
  const int count=info?info->colorCount:0;
  if(count>0){
   const int slot=std::clamp<int>(strimerColorSlot,0,count-1);
   const int q=id-1280;
   preset.colors[slot*3]=quickRgb[q][0];
   preset.colors[slot*3+1]=quickRgb[q][1];
   preset.colors[slot*3+2]=quickRgb[q][2];
   PropagateCheckedPorts();
   Dirty();
  }
  return true;
 }
 // Direction buttons
 if(id==1292||id==1293){
  auto& preset=ActiveStrimerPreset();
  const auto* info=hoshizora::pilot::strimer::FindNativeEffect(preset.mode);
  if(info&&info->direction){
   preset.direction=static_cast<uint8_t>(id==1293?1:0);
   PropagateCheckedPorts();
   Dirty();
  }
  return true;
 }
 return false;
}

inline bool StrimerDrag(int dragId,float x){
 if(page!=6)return false;
 if(dragId==1180&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::FollowCenter)){
  const RectF in=StageInner();
  const int n=SliderValueAt(x,in.X+20,in.Width-40,0,100);
  if(state.strimer.studio.brightness!=n){state.strimer.studio.brightness=n;Dirty();}
  return true;
 }
 if(state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Native)&&(dragId==1290||dragId==1291)){
  auto& preset=ActiveStrimerPreset();
  const auto* info=hoshizora::pilot::strimer::FindNativeEffect(preset.mode);
  if(dragId==1290&&info&&!info->speed)return true;
  if(dragId==1291&&info&&!info->brightness)return true;
  const int raw=SliderValueAt(x,SettingsSliderX(),SettingsSliderW(),0,100);
  const int snapped=hoshizora::pilot::strimer::SnapSteppedPercent(raw);
  uint8_t& dest=dragId==1290?preset.speed:preset.brightness;
  if(dest!=static_cast<uint8_t>(snapped)){dest=static_cast<uint8_t>(snapped);PropagateCheckedPorts();Dirty();}
  return true;
 }
 return false;
}
