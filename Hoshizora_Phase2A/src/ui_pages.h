// Page composition inside the 100vh zero-scrollbar floating cosmic glass workspace.
const wchar_t* PageName(int p){static const wchar_t* n[]{L"Overview",L"Devices",L"Lighting",L"Coolmoon",L"Diagnostics",L"Settings",L"Strimer Studio"};return n[std::clamp(p,0,6)];}
void OrbitMark(Canvas&g,float x,float y){
 const float cx=x+12.f,cy=y+12.f,pulse=MotionStarCorePulse();
 if(MotionAmbientActive()&&!g.IsGpu()){
  FillRadialGlowEllipse(g,RectF(cx-18.f,cy-18.f,36.f,36.f),Color(BYTE(70+55*pulse),168,85,247),Color(0,56,189,248));
 }else if(MotionAmbientActive()&&g.IsGpu()&&g.gpuPtr->sheenBrush){
  g.gpuPtr->sheenBrush->SetCenter(D2D1::Point2F(cx,cy));
  g.gpuPtr->sheenBrush->SetRadiusX(18.f);
  g.gpuPtr->sheenBrush->SetRadiusY(18.f);
  g.gpuPtr->sheenBrush->SetOpacity(0.35f+0.25f*pulse);
  g.rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx,cy),18.f,18.f),g.gpuPtr->sheenBrush);
  g.gpuPtr->sheenBrush->SetOpacity(1.f);
 }
 DrawEllipse(g,RectF(x,y,24,24),Color(BYTE(175+45*pulse),167,139,250),1.6f);
 if(g.IsGpu()&&g.gpuPtr->orbitArcGeo){
  g.gpuPtr->DrawOrbitArcOn(g.rt,g.CurrentD2Transform(),cx,cy,-12.f+MotionOrbitSpinDeg(),GpuPresenter::ToD2Color(Color(160,56,189,248)));
 }else{
  g.SaveTx();
  g.Translate(cx,cy);g.Rotate(-12.f+MotionOrbitSpinDeg());
  DrawArc(g,RectF(-16.f,-6.f,32.f,12.f),10.f,300.f,Color(160,56,189,248),1.2f);
  g.RestoreTx();
 }
 DrawSparkle(g,cx,cy,5.2f+0.8f*pulse,cyan);
}
void PaintSidebarNavOverlay(Canvas&g){
 const int activeSlot=ActiveNavSlot();
 const float pillY=MotionReduced()?(86.f+activeSlot*36.f):motion.navPillY;
 {
  RectF activePill(23.f,pillY,174.f,32.f);
  DrawGlowHalo(g,activePill,10.f,Color(115,139,92,246),5.f,3);
  FillPillGradient(g,activePill,10.f,245,Color(215,216,180,254),true);
  const float sweep=MotionCometSweepFrac();
  if(sweep>=0.f)DrawDiagonalSweep(g,activePill,10.f,sweep,20.f,Color(55,238,242,255),Color(28,120,231,248),0.34f);
 }
 for(int i=0;i<7;i++){
  const int id=i==6?1009:1000+i;const bool active=(i==activeSlot);
  const ControlMotion& cm=MotionGetControl(id);
  const float hv=active?0.f:cm.hover;
  RectF pill(23.f,86.f+i*36.f,174.f,32.f);
  const float overlap=active?1.f:std::clamp(1.f-std::fabs(pillY-pill.Y)/26.f,0.f,1.f);
  if(!active&&hv>0.03f){
   Round(g,pill,10.f,Color(BYTE(75*hv),167,139,250),Color(BYTE(105*hv),167,139,250));
   if(cm.sweep>=0.f)DrawDiagonalSweep(g,pill,10.f,cm.sweep,18.f,Color(48,255,255,255),Color(20,120,231,248),0.36f);
  }
  const Color textCol=MixColor(MixColor(muted,ink,hv),Color(255,255,255,255),overlap);
  Text(g,active?(L"✦  "+std::wstring(PageName(i))):(L"◈  "+std::wstring(PageName(i))),pill.X+12,pill.Y,pill.Width-20,pill.Height,12.f,textCol,active,StringAlignmentNear,true);
  if(keyboardFocus&&focus==id)DrawFocusRing(g,pill,10.f);
 }
}
void Sidebar(Canvas&g){
 const float h=CanvasH+extraY;
 const bool caching=g.IsGpu()&&motion.buildingChromeCache;
 // Top Floating Nav Rail Card
 RectF navCard(14.f,54.f,192.f,294.f);GlassPanel(g,navCard,16.f,false);
 Text(g,L"CONTROL CENTER",28,63,164,18,9.5f,muted,true,StringAlignmentNear,true);
 if(caching){
  for(int i=0;i<7;i++){
   const int id=i==6?1009:1000+i;
   RectF pill(23.f,86.f+i*36.f,174.f,32.f);
   Register(id,pill,PageName(i));
  }
 }else{
  PaintSidebarNavOverlay(g);
  for(int i=0;i<7;i++){
   const int id=i==6?1009:1000+i;
   RectF pill(23.f,86.f+i*36.f,174.f,32.f);
   Register(id,pill,PageName(i));
  }
 }
 // Floating astronomical motto in open left cosmic gap (non-interactive artwork)
 if(!hoshi::Focus(appearance)&&h>=700.f){
  const float floatY=caching?0.f:(MotionOrbitFloatPx()*.45f);
  FillRadialGlowEllipse(g,RectF(14.f,358.f+floatY,192.f,60.f),Color(155,6,9,24),Color(0,6,9,24));
  Text(g,L"Your sky. Your lightning.",16,368+floatY,188,22,12.f,Color(245,236,240,255),true,StringAlignmentCenter,true);
  Text(g,L"Personal RGB Universe",16,390+floatY,188,18,9.8f,Color(195,180,198,252),false,StringAlignmentCenter,true);
 }
 // Bottom Compact Native Version & Service Pill
 RectF svcCard(14.f,h-118.f,192.f,60.f);GlassPanel(g,svcCard,16.f,false);
 const Color dotC=offlineMode?(connected?cyan:disabledInk):(connected?Color(255,16,185,129):Color(255,251,191,36));
 if(!caching&&connected&&!offlineMode){
  const float glowA=58.f+44.f*MotionStarCorePulse();
  FillEllipse(g,RectF(22.f,h-106.f,15.f,15.f),Color(BYTE(glowA),16,185,129));
 }
 FillEllipse(g,RectF(26.f,h-102.f,7.f,7.f),dotC);
 Text(g,L"✦ HOSHIZORA",38,h-109,86,18,10.5f,ink,true,StringAlignmentNear,true);
 const std::wstring rateStr=MotionRefreshBadge();
 const wchar_t* svcLabel=offlineMode?(connected?L"Scan needed":L"v0.3 · Preview"):(connected?rateStr.c_str():L"Service off");
 Text(g,svcLabel,26,h-87,104,18,9.5f,muted,false,StringAlignmentNear,true);
 if(!connected&&hoshizora::foundation::CanRequestServiceStart(launchSafePreview,selfTest,busy,serviceBusy)){
  Button(g,31,RectF(122.f,h-103.f,26.f,30.f),L"↻",false,false,!busy&&!launchSafePreview,true);
  Button(g,30,RectF(152.f,h-103.f,44.f,30.f),L"Start",false,true,true,true);
 }else{
  Button(g,31,RectF(130.f,h-103.f,66.f,30.f),L"Sync",false,false,!busy&&!launchSafePreview,true);
 }
}
void StageHeader(Canvas&g,const std::wstring&title,const std::wstring&sub,float rightReserved){
 RectF in=StageInner();
 Icon(g,8,in.X,in.Y+3.f,20,cyan);
 const float tw=std::max(180.f,in.Width-rightReserved-32.f);
 Text(g,title,in.X+26,in.Y-1,tw,24,16.5f,ink,true,StringAlignmentNear,true);
 Text(g,sub,in.X,in.Y+24,in.Width-rightReserved,18,10.5f,muted,false,StringAlignmentNear,true);
 Rule(g,in.X,118.f,in.Width);
}
void DeviceCards(Canvas&g,float y,float h,bool tall){
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 const wchar_t* names[]{L"Graphics card",L"Memory / RAM",L"Motherboard / PCB",L"Lian Li Strimer Plus V2"};
 RectF in=StageInner();const float gap=10.f,width=(in.Width-gap*3.f)/4.f;
 for(int k=0;k<4;k++){
  float x=in.X+k*(width+gap);bool included=k==3?last.strimerSynchronized!=0:(state.targetMask&(1u<<k))!=0;
  float aMul=1.f,dy=0.f;if(!caching)MotionPanelArrive(k+1,aMul,dy);
  const RectF cardRect(x,y+dy,width,h);
  GlassPanel(g,RectF(x,y,width,h),12.f,true,k+1);
  std::wstring subtitle=k==3?(last.strimerSynchronized?L"Active · Ch1 + Ch2":last.strimerDetected?L"Detected · apply":L"Not connected"):DeviceSubtitle(1<<k);
  const bool needsAdmin=(k==1&&ServiceRamNeedsAdminRestart());
  const bool connOk=k==3?(last.strimerSynchronized||last.strimerDetected):(DeviceSubtitle(1<<k)!=L"Not detected yet"&&!needsAdmin);
  if(included&&(connOk||tall)){
   DrawGlowHalo(g,cardRect,12.f,Color(BYTE(75*aMul),139,92,246),4.f,2);
   Round(g,cardRect,12.f,Color(0,0,0,0),Color(BYTE(145*aMul),167,139,250));
  }
  const int cardHoverId=tall?(k==3?1009:(1020+k)):-1;
  if(g.IsGpu()&&motion.buildingStageCache&&activeOverlaySink&&cardHoverId>=0)
   activeOverlaySink->push_back({cardHoverId,cardRect,12.f,false,false,false,true,false});
  const float hv=(!caching&&cardHoverId>=0&&hover==cardHoverId)?MotionGetControl(cardHoverId).hover:0.f;
  if(!caching&&hv>0.03f)DrawRadialSheen(g,cardRect,12.f,hv*aMul);
  HardwareIcon(g,k==3?0:k,x+14,y+dy+14,ScaleAlpha((included&&connOk)?cyan:muted,aMul));
  Text(g,names[k],x+14,y+dy+44,width-28,22,k==3?12.5f:14.f,ScaleAlpha(ink,aMul),true,StringAlignmentNear,true);
  Color dotCol=needsAdmin?Color(BYTE(255*aMul),251,191,36):((included&&connOk)?Color(BYTE(255*aMul),16,185,129):(connOk?ScaleAlpha(cyan,aMul):ScaleAlpha(disabledInk,aMul)));
  FillEllipse(g,RectF(x+14,y+dy+75,6,6),dotCol);
  Text(g,subtitle,x+24,y+dy+68,width-38,20,11.f,ScaleAlpha((included&&connOk)?cyan:muted,aMul),false,StringAlignmentNear,true);
  if(tall){
   Text(g,k==3?(last.strimer.detail[0]?std::wstring(last.strimer.detail):L"Center / Studio / Native"):L"Source: service status",x+14,y+dy+96,width-28,20,10.f,ScaleAlpha(muted,aMul),false,StringAlignmentNear,true);
   if(k==3){
    Text(g,L"24-Pin + GPU · 24 Native & 16 Host",x+14,y+dy+122,width-28,30,10.f,ScaleAlpha(muted,aMul));
    Button(g,1009,RectF(x+14,y+h-44,width-28,30),L"Open Strimer Studio",false,false,true,true);
   }else{
    Button(g,1020+k,RectF(x+14,y+h-80,width-28,30),L"Edit profile",false,false,true,true);
    Button(g,20+k,RectF(x+14,y+h-42,width-28,28),included?L"In link group":L"Independent",included,false,true,true);
   }
  }
 }
}
inline Color SpectrumSampleColor(float hue01,BYTE alpha=255){
 float h=std::fmod(std::max(0.f,hue01),1.f)*6.f;int i=int(std::floor(h))%6;float f=h-std::floor(h);
 auto mix=[&](int c0,int c1){return BYTE(std::lround((c0+(c1-c0)*f)));};
 BYTE r=0,g=0,b=0;
 switch(i){
 case 0:r=255;g=mix(90,220);b=130;break;case 1:r=mix(255,80);g=225;b=mix(130,245);break;
 case 2:r=80;g=mix(225,140);b=248;break;case 3:r=mix(80,170);g=mix(140,95);b=250;break;
 case 4:r=mix(170,240);g=95;b=mix(250,200);break;default:r=248;g=95;b=mix(200,130);break;
 }
 return Color(alpha,r,g,b);
}
void Preview(Canvas&g,RectF r){
 GlassPanel(g,r,12.f,true,5);Text(g,L"SIMULATED  /  DRAFT COLOR",r.X+16,r.Y+12,r.Width-32,18,10.f,cyan,true,StringAlignmentNear,true);
 auto&p=Profile();
 const bool spectrumFlow=MotionAmbientActive()&&(p.effect==9||p.effect==10||p.musicRainbow);
 if(!(g.IsGpu()&&motion.buildingStageCache&&spectrumFlow)){
  const float phase=MotionSpectrumPhase();
  float gap=(r.Width-48)/15;
  for(int i=0;i<15;i++){
   Color c=spectrumFlow?SpectrumSampleColor(phase+i/15.f):Color(255,p.red,p.green,p.blue);
   float x=r.X+20+i*gap;
   FillEllipse(g,RectF(x,r.Y+46,8,8),c);
   DrawEllipse(g,RectF(x-4,r.Y+42,16,16),Color(75,c.GetR(),c.GetG(),c.GetB()),1.f);
  }
 }
 Text(g,L"Color sample only · does not measure real LEDs",r.X+16,r.GetBottom()-28,r.Width-32,18,10.5f,muted,false,StringAlignmentNear,true);
}
void OverviewPage(Canvas&g){
 RectF in=StageInner();
 StageHeader(g,L"Welcome to your universe",L"星空  /  A quiet observatory for cosmic lighting & real-time telemetry");
 const float heroH=188.f+extraY*.32f;
 const RectF heroRect(in.X,126.f,in.Width,heroH);
 GlassPanel(g,heroRect,14.f,true,0);
 if(g.IsGpu()&&motion.buildingStageCache&&activeOverlaySink){
  activeOverlaySink->push_back({1099,heroRect,14.f,false,false,true,true,false});
 }else{
  const float comet=MotionCometSweepFrac();
  if(comet>=0.f)DrawDiagonalSweep(g,heroRect,14.f,comet,20.f,Color(40,225,218,255),Color(20,120,231,248),0.28f);
 }
 Text(g,L"HOSHIZORA",in.X+22,140,460+extraX*.5f,40,30,ink,true,StringAlignmentNear,true);
 Text(g,L"A personal sky, connected to your world.",in.X+24,184,480+extraX*.5f,34,18,ink,false,StringAlignmentNear,true);
 Text(g,!connected&&!launchSafePreview&&!selfTest?status:L"Native RGB engine. Zero background web overhead.",in.X+24,220,520+extraX*.5f,26,11.5f,!connected&&!launchSafePreview&&!selfTest?cyan:muted,false,StringAlignmentNear,true);
 const float btnY=126.f+heroH-48.f;
 Button(g,1002,RectF(in.X+24,btnY,168,32),L"✦  Open lighting",false,connected,true,true);
 Button(g,1005,RectF(in.X+202,btnY,176,32),L"Personal Universe",false,false,true,true);
 if(!connected&&hoshizora::foundation::CanRequestServiceStart(launchSafePreview,selfTest,busy,serviceBusy))
  Button(g,30,RectF(in.X+388,btnY,156,32),L"Start service",false,true,true,true);
 else if(connected&&!busy&&last.deviceCount==0&&!last.strimerDetected&&hoshizora::foundation::CanDiscoveryAction(rgb::Command::Rescan,launchSafePreview,selfTest,connected,last.moon.conflict))
  Button(g,33,RectF(in.X+388,btnY,156,32),L"Rescan devices",false,true,true,true);
 float cx=in.GetRight()-118.f,cy=126.f+heroH*.45f+((g.IsGpu()&&motion.buildingStageCache)?0.f:MotionOrbitFloatPx());
 if(!(g.IsGpu()&&motion.buildingStageCache)){
  g.SaveTx();
  g.Translate(cx,cy);
  const float spin=MotionOrbitSpinDeg();
  for(int i=0;i<3;i++){
   g.SaveTx();
   g.Rotate(spin*(i%2==0?1.f:-0.65f)+i*18.f);
   DrawEllipse(g,RectF(-64.f-i*8.f,-44.f-i*11.f,128.f+i*16.f,88.f+i*22.f),Color(110,167,139,250),1.2f);
   g.RestoreTx();
  }
  g.RestoreTx();
  Icon(g,8,cx-22,cy-22,44,accent);
 }
 Text(g,L"PERSONAL SKY",in.GetRight()-118.f-80,126.f+heroH*.45f+66,160,18,9.5f,muted,false,StringAlignmentCenter,true);
 const float cardY=126.f+heroH+12.f,cardH=132.f;
 DeviceCards(g,cardY,cardH,false);
 const float botY=cardY+cardH+12.f,botH=in.GetBottom()-botY;
 Preview(g,RectF(in.X,botY,in.Width*.48f,botH));
 RectF evRect(in.X+in.Width*.50f,botY,in.Width*.50f,botH);
 GlassPanel(g,evRect,12.f,true,5);Text(g,L"COMMAND EVIDENCE",evRect.X+16,botY+12,evRect.Width-32,18,10.f,muted,true,StringAlignmentNear,true);Text(g,evidence.Label(),evRect.X+16,botY+38,evRect.Width-32,botH-48,12.f,ink);
}
void DevicesPage(Canvas&g){
 RectF in=StageInner();
 StageHeader(g,L"Devices & connection",L"Native C++ controllers · RTX GPU, Lexar RAM, Motherboard ARGB, Coolmoon V10 & Strimer Plus V2",168.f);
 const bool devCanScan=connected&&!busy&&hoshizora::foundation::CanDiscoveryAction(rgb::Command::Rescan,launchSafePreview,selfTest,connected,last.moon.conflict);
 if(devCanScan)Button(g,33,RectF(in.GetRight()-158,in.Y+8,158,30),L"Rescan devices",false,last.deviceCount==0,true,true);
 else if(!connected&&hoshizora::foundation::CanRequestServiceStart(launchSafePreview,selfTest,busy,serviceBusy))Button(g,30,RectF(in.GetRight()-158,in.Y+8,158,30),L"Start service",false,true,true,true);
 DeviceCards(g,126.f,220.f,true);
 RectF moonCard(in.X,356.f,in.Width,136.f);GlassPanel(g,moonCard,12.f,true,4);
 Text(g,L"COOLMOON  /  PHYSICAL USB CONTROLLER",in.X+18,368,in.Width-220,20,10.f,muted,true,StringAlignmentNear,true);
 Text(g,hoshizora::foundation::CurrentHubConnection(connected,statusReady,last.moon)?Utf8(last.moon.product,sizeof(last.moon.product)):(last.moon.connected?L"Previously reported hub · connection not confirmed":L"Hub not connected in this session"),in.X+18,392,in.Width-240,26,15.5f,ink,true,StringAlignmentNear,true);
 Text(g,L"Physical ports, native effect order, fan speed and boot settings have their own workspace.",in.X+18,422,in.Width-36,20,11.f,muted,false,StringAlignmentNear,true);
 Button(g,1003,RectF(in.X+18,452,188,28),L"Open Coolmoon",false,false,true,true);
 const float guideY=502.f,guideH=in.GetBottom()-guideY;
 GlassPanel(g,RectF(in.X,guideY,in.Width,guideH),12.f,true,5);
 Text(g,ServiceRamNeedsAdminRestart()?L"Lexar RAM is offline (background service is not elevated)":(connectionStage==hoshizora::foundation::ConnectionStage::NoDevice?L"No supported lighting device detected":(connected&&last.deviceCount>0?L"Devices reported by the service":L"Device detection has not been confirmed")),in.X+18,guideY+14,in.Width-36,24,14.5f,ink,true,StringAlignmentNear,true);
 Text(g,ServiceRamNeedsAdminRestart()?L"Lexar RAM (CTIIO) requires Administrator privileges. Click 'Rescan devices' to restart the service as Administrator and reconnect RAM.\nEnable 'Start with Windows' in Settings so startup always runs elevated at sign-in.":L"Detection reflects the last service status. A missing device does not mean this PC has no LEDs.\nAppearance previews remain independent and never send implicit hardware writes.",in.X+18,guideY+44,in.Width-36,guideH-52,11.5f,muted);
}
void LightingPage(Canvas&g){
 if(hardwareView){HardwarePanel(g);Controls(g);return;}
 if(mockRuntimeView){StageHeader(g,L"Lighting studio · mock runtime",L"Independent test profile · zero hardware writes",144.f);Button(g,1200,RectF(StageInner().GetRight()-136,StageInner().Y+6,136,28),L"Back to Center",true,false,true,true);MockRuntimePanel(g);Controls(g);return;}
 RectF in=StageInner();
 Text(g,state.space?L"Light in your space":L"Lighting studio",in.X,in.Y-2,248,26,16.5f,ink,true,StringAlignmentNear,true);
 Button(g,1200,RectF(in.GetRight()-572,in.Y,90,24),L"Mock mode",false,false,true,true);
 Button(g,1300,RectF(in.GetRight()-476,in.Y,88,24),L"Production",false,false,true,true);
 Toggle(g,10,in.GetRight()-382,in.Y,state.enabled!=0,L"Lighting system");
 Toggle(g,11,in.GetRight()-188,in.Y,state.performance!=0,L"Performance");
 const wchar_t* sub=state.space?L"Drag device icons in spatial arena to map multi-zone flow":(editing==0?(state.synchronized?L"Global shared canvas · synchronized across linked hardware":L"Global profile · turn on Link devices to drive hardware"):L"Per-device profile · toggle Following Link or customize independently");
 Text(g,sub,in.X,92,300+extraX*.35f,20,10.f,muted,false,StringAlignmentNear,true);
 const float tx=in.GetRight()-526.f;
 Button(g,12,RectF(tx,91,68,24),L"Global",!state.space&&editing==0,false,true,true);
 Button(g,13,RectF(tx+74,91,68,24),L"Space",state.space,false,true,true);
 Button(g,14,RectF(tx+148,91,106,24),L"Link devices",state.synchronized,false,true,true);
 Button(g,15,RectF(tx+260,91,84,24),L"GPU",!state.space&&editing==1,false,true,true);
 Button(g,16,RectF(tx+350,91,84,24),L"RAM",!state.space&&editing==2,false,true,true);
 Button(g,17,RectF(tx+440,91,86,24),L"PCB",!state.space&&editing==3,false,true,true);
 Rule(g,in.X,120.f,in.Width);
 if(state.space)SpacePanel(g);else EffectGrid(g);Controls(g);
}
void StrimerPage(Canvas&g){
 RectF in=StageInner();
 const uint32_t m=state.strimer.mode;
 const wchar_t* sub=m==2?L"Full L-Connect 3 hardware presets · Ch1 & Ch2 · 0% host CPU loop":
                   m==3?L"Motherboard 3-pin 5V ARGB passthrough · hardware-switched on controller":
                   m==1?L"HOSHIZORA + L-Connect 3 Matrix hybrid · audio & effect reactive across Ch1 & Ch2":
                        L"QuickSync with HOSHIZORA Center across Ch1 (24-Pin) & Ch2 (GPU)";
 const float pad=std::min(16.f,extraX*0.04f),mw0=116.f+pad,mw1=120.f+pad,mw2=142.f+pad,mw3=118.f+pad,mgap=6.f;
 const float tabsW=mw0+mw1+mw2+mw3+mgap*3.f;
 StageHeader(g,L"Lian Li Strimer Plus V2",sub,tabsW+12.f);
 const float tx=in.GetRight()-tabsW;
 Button(g,1201,RectF(tx,in.Y+4,mw0,28),m==0?L"✦ Follow Center":L"Follow Center",m==0,false,true,true);
 Button(g,1202,RectF(tx+mw0+mgap,in.Y+4,mw1,28),m==1?L"✦ Strimer Studio":L"Strimer Studio",m==1,false,true,true);
 Button(g,1204,RectF(tx+mw0+mw1+mgap*2.f,in.Y+4,mw2,28),m==2?L"✦ L-Connect Native":L"L-Connect Native",m==2,false,true,true);
 Button(g,1205,RectF(tx+mw0+mw1+mw2+mgap*3.f,in.Y+4,mw3,28),m==3?L"✦ MB ARGB Sync":L"MB ARGB Sync",m==3,false,true,true);
 if(m==static_cast<uint32_t>(rgb::StrimerMode::FollowCenter)){
  GlassPanel(g,RectF(in.X,126.f,in.Width,in.GetBottom()-126.f),14.f,true,0);
  Text(g,L"FOLLOW CENTER · QUICKSYNC",in.X+20,144,in.Width-40,22,10.5f,cyan,true,StringAlignmentNear,true);
  const bool linked=state.synchronized||state.space;
  std::wstring effect=L"Sleep";for(const auto&e:effects)if(e.id==state.global.effect)effect=e.name;
  Text(g,linked?L"Source: Center "+std::wstring(state.space?L"Space":L"Global"):L"Center Link is inactive · Strimer will stay OFF",in.X+20,174,in.Width-40,28,17.5f,ink,true,StringAlignmentNear,true);
  Text(g,L"Center effect: "+effect+L" · Speed "+std::to_wstring(state.global.speed)+L" · "+StrimerHwSummary(),in.X+20,210,in.Width-40,24,11.5f,muted,false,StringAlignmentNear,true);
  Text(g,L"ACTIVE STRIMER CHANNELS",in.X+20,248,400,20,10.f,muted,true,StringAlignmentNear,true);
  Button(g,1206,RectF(in.X+20,274,230,32),L"Ch1 · 24-Pin ATX (6 ports)",(state.strimer.channelMask&1u)!=0,false,true,true);
  Button(g,1207,RectF(in.X+262,274,250,32),L"Ch2 · GPU 8-Pin / 12VHPWR",(state.strimer.channelMask&2u)!=0,false,true,true);
  Slider(g,1180,in.X+20,332,in.Width-40,L"Strimer brightness multiplier",state.strimer.studio.brightness,100,L"%",0,linked);
  Text(g,L"Drives both 24-Pin and GPU Strimer cables smoothly in sync with GPU, RAM, Motherboard and Coolmoon Hub (240 ms audio release & screen ambience).",in.X+20,400,in.Width-40,40,11.5f,muted);
  Text(g,L"Click Apply Strimer below to commit and save without resetting GPU/RAM/PCB.",in.X+20,452,in.Width-40,24,11.5f,cyan,false,StringAlignmentNear,true);
 }else if(m==static_cast<uint32_t>(rgb::StrimerMode::MotherboardSync)){
  GlassPanel(g,RectF(in.X,126.f,in.Width,in.GetBottom()-126.f),14.f,true,0);
  Text(g,L"MOTHERBOARD 3-PIN ARGB SYNC",in.X+20,146,in.Width-40,22,10.5f,cyan,true,StringAlignmentNear,true);
  Text(g,L"Pass Motherboard 5V ARGB Header Directly to Strimer Plus V2",in.X+20,180,in.Width-40,30,18.f,ink,true,StringAlignmentNear,true);
  Text(g,L"Hardware command: [0xE0, 0x10, 0x40, 0x01] + [0xE0, 0x20] — zero CPU animation loop and zero extra RAM.",in.X+20,226,in.Width-40,24,12.f,muted);
  Text(g,L"Controller status: "+StrimerHwSummary(),in.X+20,268,in.Width-40,24,12.f,ink);
  Text(g,L"Note: Switching back to L-Connect Native, Strimer Studio, or Follow Center automatically releases Motherboard Sync cleanly.",in.X+20,312,in.Width-40,36,11.5f,muted);
  Text(g,L"Click Apply Strimer below to activate or release Motherboard ARGB Sync.",in.X+20,364,in.Width-40,24,11.5f,cyan,false,StringAlignmentNear,true);
 }else if(m==static_cast<uint32_t>(rgb::StrimerMode::Native)){
  StrimerNativePanel(g);
 }else{
  EffectGrid(g);Controls(g);
 }
}
void DiagnosticsPage(Canvas&g){
 RectF in=StageInner();
 StageHeader(g,L"Diagnostics",L"Enable Live with a read-only status check; LED changes require Apply lighting");
 const float c1H=176.f;GlassPanel(g,RectF(in.X,126.f,in.Width,c1H),12.f,true,0);
 Text(g,L"SERVICE TRANSPORT",in.X+18,138,in.Width-36,18,10.f,muted,true,StringAlignmentNear,true);
 Text(g,hoshizora::foundation::ConnectionLabel(connectionStage),in.X+18,160,in.Width-36,24,16.5f,ink,true,StringAlignmentNear,true);
 Text(g,status,in.X+18,188,in.Width-36,24,11.f,muted,false,StringAlignmentNear,true);
 using namespace hoshizora::foundation;
 std::wstring facts=L"Installed: "+std::wstring(EvidenceLabel(connectionFacts.installed))+L"  |  Running: "+EvidenceLabel(connectionFacts.running)+L"  |  IPC: "+EvidenceLabel(connectionFacts.ipc)+L"  |  Protocol: "+EvidenceLabel(connectionFacts.protocol);
 Text(g,facts,in.X+18,214,in.Width-36,16,10.f,muted,false,StringAlignmentNear,true);
 facts=L"Adapter: "+std::wstring(EvidenceLabel(connectionFacts.adapterAvailable))+L"  |  Ready: "+EvidenceLabel(connectionFacts.adapterReady)+L"  |  Ownership: "+EvidenceLabel(connectionFacts.ownership)+L"  |  Live authorized: "+EvidenceLabel(connectionFacts.live);
 Text(g,facts,in.X+18,232,in.Width-36,16,10.f,muted,false,StringAlignmentNear,true);
 Button(g,31,RectF(in.X+18,260,136,28),L"Refresh status",false,false,!busy&&!launchSafePreview,true);
 Button(g,1030,RectF(in.X+162,260,156,28),L"Copy diagnostics",false,false,true,true);
 Button(g,1031,RectF(in.X+326,260,196,28),L"First-run setup",false,false,!busy&&!serviceBusy,true);
 Button(g,1032,RectF(in.X+530,260,in.Width-548,28),L"Enable Live (status only)",false,false,!busy&&!serviceBusy&&!launchSafePreview&&!liveAuthorized,true);
 const float c2Y=312.f,c2H=134.f;GlassPanel(g,RectF(in.X,c2Y,in.Width,c2H),12.f,true,1);
 Text(g,L"LAST EXPLICIT HARDWARE COMMAND",in.X+18,c2Y+12,in.Width-36,18,10.f,muted,true,StringAlignmentNear,true);
 Text(g,evidence.Label(),in.X+18,c2Y+36,in.Width-36,24,14.5f,ink,true,StringAlignmentNear,true);
 Text(g,evidence.attempted?evidence.message:L"Page navigation and appearance edits do not submit RGB commands.",in.X+18,c2Y+66,in.Width-36,56,11.5f,muted);
 const float c3Y=456.f,c3H=in.GetBottom()-c3Y;GlassPanel(g,RectF(in.X,c3Y,in.Width,c3H),12.f,true,2);
 Text(g,L"VERIFICATION BOUNDARY",in.X+18,c3Y+12,in.Width-36,18,10.f,cyan,true,StringAlignmentNear,true);
 Text(g,L"Service acceptance is not optical confirmation. Hub metadata is readback; live LED phase is not readable.\nNo firmware updater is provided. PC Merge and virtual fan routing remain retired.\nGPU fan-curve crash/disconnect recovery and real sleep/resume still need hardware validation.\nLocal interactive processes share the existing service command access policy.",in.X+18,c3Y+38,in.Width-36,c3H-46,11.5f,muted);
}
void AppearancePage(Canvas&g){
 RectF in=StageInner();
 StageHeader(g,L"Personal Universe",L"Appearance preview changes this GUI only. Apply appearance saves it for your Windows user.");
 float tw=(in.Width-30)/4.f;for(int i=0;i<4;i++)Button(g,1100+i,RectF(in.X+i*(tw+10),126,tw,34),hoshi::ThemeName(i),appearance.theme==i,false,true,true);
 const float panY=170.f,panH=356.f+extraY*.45f,lw=(in.Width-12.f)*.49f,rx=in.X+lw+12.f,rw=in.GetRight()-rx;
 GlassPanel(g,RectF(in.X,panY,lw,panH),12.f,true,0);Text(g,L"WALLPAPER & ATMOSPHERE",in.X+16,panY+12,lw-32,18,10.f,muted,true,StringAlignmentNear,true);
 const float halfLw=(lw-42.f)/2.f;
 Button(g,1106,RectF(in.X+16,panY+40,halfLw,30),L"Import PNG / JPEG",false,false,true,true);
 Button(g,1107,RectF(in.X+26+halfLw,panY+40,halfLw,30),L"Use procedural sky",false,false,true,true);
 Text(g,appearance.wallpaper.empty()?L"Built-in sky · procedural cosmic nebula":L"Private copy: "+appearance.wallpaper,in.X+16,panY+78,lw-32,20,10.5f,muted,false,StringAlignmentNear,true);
 const float fitW=(lw-32.f-24.f)/5.f;
 Button(g,1108,RectF(in.X+16,panY+108,fitW*1.05f,26),L"Cover",appearance.fit==0,false,true,true);
 Button(g,1109,RectF(in.X+22+fitW*1.05f,panY+108,fitW*1.15f,26),L"Contain",appearance.fit==1,false,true,true);
 const wchar_t* blur[]{L"Off",L"Soft",L"Strong"};float bx=in.X+30+fitW*2.2f,bw=(in.X+lw-16.f-bx-12.f)/3.f;
 for(int i=0;i<3;i++)Button(g,1110+i,RectF(bx+i*(bw+6),panY+108,bw,26),blur[i],appearance.blur==i,false,true,true);
 Slider(g,1120,in.X+16,panY+154,lw-32,L"Background dim",appearance.dim,90,L"%",0);
 Slider(g,1122,in.X+16,panY+216,halfLw,L"Focal X",appearance.focalX,100,L"%",0);
 Slider(g,1123,in.X+26+halfLw,panY+216,halfLw,L"Focal Y",appearance.focalY,100,L"%",0);
 Text(g,background.Message().empty()?L"32 MiB · 24 MP limit · cached decoding":background.Message(),in.X+16,panY+panH-36,lw-32,26,10.5f,muted,false,StringAlignmentNear,true);

 GlassPanel(g,RectF(rx,panY,rw,panH),12.f,true,1);Text(g,L"READABILITY & ACCENT",rx+16,panY+12,rw-32,18,10.f,muted,true,StringAlignmentNear,true);
 const float halfRw=(rw-42.f)/2.f;
 Button(g,1104,RectF(rx+16,panY+40,halfRw,30),hoshi::Focus(appearance)?L"Focus Mode: On":L"Immersive Mode",hoshi::Focus(appearance),false,true,true);
 Button(g,1105,RectF(rx+26+halfRw,panY+40,halfRw,30),appearance.reduceMotion?L"Reduce motion: On":L"Reduce motion: Off",appearance.reduceMotion,false,true,true);
 Slider(g,1121,rx+16,panY+90,rw-32,L"Panel opacity",appearance.opacity,100,L"%",70);
 Button(g,1113,RectF(rx+16,panY+156,halfRw,28),L"Auto accent",appearance.accentMode==0,false,true,true);
 Button(g,1115,RectF(rx+26+halfRw,panY+156,halfRw,28),L"Custom HEX / color",appearance.accentMode==2,false,true,true);
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 static uint32_t colors[]{0x8B5CF6,0x38BDF8,0xA855F7,0xEA97E7,0xFBBF24,0x10B981};
 float sw=(rw-32.f-50.f)/6.f;
 for(int i=0;i<6;i++){
  const int sid=1140+i;
  const bool sel=(appearance.accentMode==1&&appearance.palette==i);
  const ControlMotion& cm=(!caching)?MotionGetControl(sid):ControlMotion{};
  const float hv=(!caching)?cm.hover:0.f;
  RectF r(rx+16+i*(sw+10),panY+198,sw,30);
  if(caching&&activeOverlaySink)activeOverlaySink->push_back({sid,r,7.f,sel,false,false,true,false});
  if(sel)DrawGlowHalo(g,r,7.f,hoshi::Rgb(colors[i]),5.5f,2);
  else if(!caching&&hv>0.04f)DrawGlowHalo(g,r,7.f,ScaleAlpha(hoshi::Rgb(colors[i]),hv*0.75f),4.5f,2);
  Round(g,r,7,hoshi::Rgb(colors[i]),sel?ink:MixColor(line,ink,hv*0.55f),sel?2.2f:(1.f+0.5f*hv));
  if(sel)DrawSparkle(g,r.X+r.Width*0.5f,r.Y+r.Height*0.5f,4.5f,hoshi::AccentText(hoshi::Rgb(colors[i])));
  Register(sid,r,L"Accent palette "+std::to_wstring(i+1));
  if(keyboardFocus&&focus==sid)DrawFocusRing(g,r,7.f);
 }
 wchar_t hex[12]{};swprintf(hex,12,L"#%06X",hoshi::ColorRgb(accent));
 Text(g,L"Active accent "+std::wstring(hex)+L" · UI color only",rx+16,panY+242,rw-32,20,11.5f,ink,false,StringAlignmentNear,true);
 Text(g,L"Adaptive >=120 FPS motion with 0% idle CPU when still or reduced.",rx+16,panY+panH-44,rw-32,32,10.5f,muted);

 const float footY=panY+panH+10.f,footH=in.GetBottom()-footY;
 GlassPanel(g,RectF(in.X,footY,in.Width,footH),12.f,true,2);
 Button(g,1116,RectF(in.X+16,footY+12,160,32),L"Apply appearance",false,true,!appearanceStore.Protected(),true);
 Button(g,1117,RectF(in.X+186,footY+12,86,32),L"Undo",false,false,appearanceDirty,true);
 Button(g,1118,RectF(in.X+282,footY+12,144,32),L"Reset default",false,false,true,true);
 const float suX=in.X+436,suW=in.GetRight()-16.f-158.f-suX;
 if(UsesTaskSchedulerStartup()){
  Button(g,32,RectF(suX,footY+12,suW,32),!startupKnown?L"Start with Windows: Unknown":(startup?L"Start with Windows: On":L"Start with Windows: Off"),startup,false,startupKnown&&!busy&&!serviceBusy,true);
 }else{
  Button(g,32,RectF(suX,footY+12,suW,32),!startupKnown?L"Service startup: Unknown":(startup?L"Service startup: On":L"Service startup: Off"),startup,false,connected&&!busy&&!offlineMode,true);
 }
 Button(g,30,RectF(in.GetRight()-164,footY+12,148,32),L"Start service",false,false,!connected&&hoshizora::foundation::CanRequestServiceStart(launchSafePreview,selfTest,busy,serviceBusy),true);
 if(UsesTaskSchedulerStartup()){
  const bool legacyRun=!startup&&rgb::LegacyRunStartupPresent();
  Text(g,!appearanceMessage.empty()?appearanceMessage:(legacyRun?L"Old HKCU\\Run entry found (prompts UAC). Click 'Start with Windows' to upgrade to silent Admin Task Scheduler.":L"Starts the background lighting service elevated as Administrator via Windows Task Scheduler at sign-in."),in.X+16,footY+52,in.Width-32,footH-56,10.5f,legacyRun?cyan:muted);
 }else{
  Text(g,appearanceMessage.empty()?L"Service starts with Windows (LocalSystem); GUI stays closed. Applied profiles restore automatically.":appearanceMessage,in.X+16,footY+52,in.Width-32,footH-56,10.5f,muted);
 }
}
std::vector<TrackedShimmerRect> cachedChromeShimmers,cachedStageShimmers;
inline void SyncCombinedShimmers(){
 motion.shimmerTargets=cachedChromeShimmers;
 motion.shimmerTargets.insert(motion.shimmerTargets.end(),cachedStageShimmers.begin(),cachedStageShimmers.end());
}
void DrawEditPlaceholdersWhenHidden(Canvas&g){
 if(!activeDropdown.open&&!activeDropdown.closing&&!motion.stageTrans.active&&motion.popupProgress<=0.02f)return;
 const bool showEdits=(page==2&&!moonPage)||(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio));
 if(!showEdits)return;
 for(int i=0;i<4;i++){
  if(IsWindowVisible(edits[i]))continue;
  RectF er=ColorEditRect(i);
  Round(g,er,5.f,Color(230,10,15,36));
  wchar_t val[20]{};GetWindowTextW(edits[i],val,20);
  Text(g,val,er.X,er.Y,er.Width,er.Height,12.f,ink,false,StringAlignmentCenter,true);
 }
}
void DrawAmbientStarlightVeil(Canvas&g,float W,float H){
 if(!MotionAmbientActive())return;
 const float nb=MotionNebulaBreath();
 DrawLine(g,0.f,44.f,W,44.f,Color(BYTE(26+24*nb),139,92,246),2.f);
 (void)H;
 static const float sx[]{36.f,68.f,108.f,152.f,184.f,24.f,92.f,146.f,172.f,54.f};
 static const float sy[]{358.f,432.f,454.f,362.f,488.f,524.f,560.f,492.f,544.f,470.f};
 for(int i=0;i<10;i++){
  const float a=MotionTwinkleAlpha(i);
  DrawSparkle(g,sx[i],sy[i]+MotionOrbitFloatPx()*(i%2==0?0.3f:-0.25f),2.4f+(i%3)*0.7f,Color(BYTE(215*a),i%2==0?216:120,i%2==0?180:231,i%2==0?254:248));
 }
}
void SyncPaletteColors(){
 auto t=hoshi::PaletteFor(appearance,background.AutoAccent());
 bg=t.bg;panel=t.panel;card=t.card;line=t.line;muted=t.muted;ink=t.ink;accent=t.accent;cyan=t.cyan;selectedSurface=t.selected;disabledInk=t.disabled;
}
void PaintChromeLayer(Canvas&g){
 SyncPaletteColors();
 if(activeHitSink){activeHitSink=&chromeHits;chromeHits.clear();}
 const float W=CanvasW+extraX,H=CanvasH+extraY;
 Fill(g,RectF(0,0,W,44),Color(hoshi::Focus(appearance)?248:148,4,6,18));Rule(g,0,44,W);
 if(!motion.buildingChromeCache)OrbitMark(g,16,10);
 Text(g,L"HOSHIZORA",46,8,120,28,13.f,ink,true,StringAlignmentNear,true);Text(g,L"星空  /  PERSONAL RGB UNIVERSE",168,10,240,24,9.8f,muted,false,StringAlignmentNear,true);
 float rx=W-12.f;
 if(IsFramelessWindow(window)){
  const wchar_t* winGlyphs[]{L"—",IsZoomed(window)?L"❐":L"□",L"✕"};
  for(int i=0;i<3;i++){
   int bid=1401+i;float bx=rx-90.f+i*30.f;RectF wr(bx,9.f,26.f,26.f);
   const ControlMotion& cm=(!motion.buildingChromeCache)?MotionGetControl(bid):ControlMotion{};
   if(!motion.buildingChromeCache&&cm.hover>0.03f)Round(g,wr,6.f,i==2?Color(BYTE(215*cm.hover),225,29,72):Color(BYTE(55*cm.hover),255,255,255));
   else if(motion.buildingChromeCache&&activeOverlaySink)activeOverlaySink->push_back({bid,wr,6.f,false,false,false,true,false});
   Text(g,winGlyphs[i],wr.X,wr.Y,wr.Width,wr.Height,11.5f,MixColor(muted,Color(255,255,255,255),i==2?cm.hover:cm.hover*.6f),false,StringAlignmentCenter,true);
   Register(bid,wr,i==0?L"Minimize":(i==1?L"Maximize":L"Close"));
  }
  rx-=100.f;
 }
 Button(g,1006,RectF(rx-146.f,9.f,146.f,26.f),hoshi::Focus(appearance)?L"✦  Obsidian mode":L"✦  Immersive mode",!hoshi::Focus(appearance),false,true,true);
 {
  RectF pill(rx-314.f,9.f,160.f,26.f);
  const bool liveConn=connected&&!offlineMode;
  Round(g,pill,13.f,Color(185,5,9,24),Color(liveConn?95:70,liveConn?16:165,liveConn?185:180,liveConn?129:252));
  if(!motion.buildingChromeCache&&liveConn){
   const float sgA=60.f+45.f*MotionStarCorePulse();
   FillEllipse(g,RectF(pill.X+8.f,pill.Y+7.f,12.f,12.f),Color(BYTE(sgA),16,185,129));
  }
  FillEllipse(g,RectF(pill.X+11.f,pill.Y+10.f,6.f,6.f),liveConn?Color(255,16,185,129):(connected?cyan:Color(255,251,191,36)));
  Text(g,offlineMode?(connected?L"SCAN REQUIRED":L"OFFLINE PREVIEW"):(connected?L"SERVICE CONNECTED":L"DISCONNECTED"),pill.X+22.f,pill.Y,pill.Width-30.f,pill.Height,9.5f,liveConn?Color(255,110,231,183):muted,true,StringAlignmentNear,true);
 }
 Sidebar(g);
 GlassPanel(g,StageRect(),18.f,false);
 const float fy=H-48.f;Fill(g,RectF(0,fy,W,48.f),Color(hoshi::Focus(appearance)?250:170,4,6,18));Rule(g,0,fy,W);
 if(page==2&&hardwareView){
  Text(g,hardwareBound?L"Session bound · transport evidence ≠ optical confirmation":L"No production session · explicit scope required",16,fy+5,W-590,18,10.5f,muted,false,StringAlignmentNear,true);
  Text(g,L"Stop keeps light. OFF changes light. Release drops ownership.",16,fy+25,W-590,16,9.8f,muted,false,StringAlignmentNear,true);
  bool showStrimerGroupTest=false;if(!pilotCandidates.empty()){const auto&candidate=pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)];showStrimerGroupTest=candidate.record.adapterId==hoshizora::pilot::StrimerAdapterId&&pilotZone==hoshizora::pilot::strimer::Channel1GroupRegion;}
  const bool groupTestReady=showStrimerGroupTest&&!pilotBusy&&!hardwareBound&&!selfTest&&!launchSafePreview&&!pilotCandidates.empty()&&hardwareSelection==(1u<<pilotDevice)&&hoshizora::pilot::RegionAvailable(pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)].record.adapterId.c_str(),pilotReply.available,pilotZone);
  const float bx=W-564.f;
  Button(g,showStrimerGroupTest?1317:1302,RectF(bx,fy+3,134,20),showStrimerGroupTest?L"Test Ch1 group…":L"Preview",false,false,showStrimerGroupTest?groupTestReady:(!pilotBusy&&!pilotCandidates.empty()),true);
  Button(g,1303,RectF(bx+140,fy+3,134,20),L"Bind selected…",false,false,!pilotBusy&&!pilotCandidates.empty()&&!launchSafePreview&&!selfTest,true);
  Button(g,1304,RectF(bx+280,fy+3,134,20),L"Start selected…",false,true,!pilotBusy&&!pilotCandidates.empty()&&!launchSafePreview&&!selfTest,true);
  Button(g,1312,RectF(bx+420,fy+3,134,20),L"Refresh state",false,false,!pilotBusy&&hardwareBound,true);
  Button(g,1305,RectF(bx,fy+25,134,20),L"Stop effect",false,false,!pilotBusy&&hardwareBound,true);
  Button(g,1309,RectF(bx+140,fy+25,134,20),L"Turn OFF",false,false,!pilotBusy&&hardwareBound,true);
  Button(g,1310,RectF(bx+280,fy+25,134,20),L"Replay previous",false,false,!pilotBusy&&hardwareBound,true);
  Button(g,1311,RectF(bx+420,fy+25,134,20),L"Release control",false,false,!pilotBusy&&hardwareBound,true);
 }else if(page==2&&mockRuntimeView){
  const auto&s=mockSnapshot;Text(g,L"Mock #"+std::to_wstring(s.correlationId)+L" · "+(s.running?L"Running":L"Stopped")+L" · "+std::to_wstring(s.requestAcceptedCommands)+L" accepted",16,fy+5,W-590,18,11.f,cyan,false,StringAlignmentNear,true);
  Text(g,L"Output snapshot only · synthetic inputs · no physical LEDs",16,fy+25,W-590,16,9.8f,muted,false,StringAlignmentNear,true);
  const float mx=W-486.f;
  Button(g,1251,RectF(mx,fy+3,152,20),L"Stop effect",false,false,true,true);Button(g,1253,RectF(mx+158,fy+3,152,20),L"Turn off",false,false,true,true);Button(g,1254,RectF(mx+316,fy+3,156,20),L"Restore previous",false,false,true,true);
  Button(g,1255,RectF(mx,fy+25,152,20),L"Release control",false,false,true,true);Button(g,1252,RectF(mx+158,fy+25,152,20),L"Refresh output",false,false,true,true);Button(g,1250,RectF(mx+316,fy+25,156,20),L"Start / Update mock",false,true,mockTargetMask!=0,true);
 }else{
  const bool rgbPending=dirty||moonDirty||fanDirty||bootDirty;
  const std::wstring leftTop=L"✦ Personalize Your RGB  •  ◎ Sync Your Universe  •  "+std::wstring(rgbPending?L"Draft pending (Apply required)":(offlineMode?L"Preview mode · no hardware writes":(liveAuthorized?L"Service ready · Live RGB sync active":L"Read-only status · live inactive")));
  const std::wstring leftSub=page==5?(appearanceDirty?L"Appearance preview · unsaved":L"Appearance saved / default"):evidence.Label();
  const float rightReserved=(page==2||moonPage)?362.f:214.f;
  Text(g,leftTop,16,fy+6,W-rightReserved-24.f,18,10.8f,rgbPending?cyan:ink,false,StringAlignmentNear,true);
  Text(g,leftSub,16,fy+25,W-rightReserved-24.f,16,9.8f,muted,false,StringAlignmentNear,true);
  const bool canDiscover=connected&&!busy&&(!offlineMode||(!hoshizora::foundation::BetaSafe&&!launchSafePreview&&!last.moon.conflict));
  if(page==2||moonPage){
   Button(g,33,RectF(W-354,fy+8,142,32),moonPage?L"Refresh status":L"Rescan devices",false,false,moonPage?(!busy&&!launchSafePreview):canDiscover,true);
   Button(g,34,RectF(W-202,fy+8,188,32),busy?L"Working…":(moonPage?(moonTab==3?L"✦  Apply fan  →":L"✦  Apply hub  →"):L"✦  Apply lighting  →"),false,true,(moonPage?MoonCanApply():connected&&!busy)&&!offlineMode,true,true);
  }else if(page==6){
   const bool canApplyStrimer=connected&&!busy&&!offlineMode;
   Button(g,34,RectF(W-202,fy+8,188,32),busy?L"Working…":L"✦  Apply Strimer  →",false,true,canApplyStrimer,true,true);
  }else if(page!=5){
   Button(g,1008,RectF(W-202,fy+8,188,32),L"✦  Customize your sky  →",false,true,true,true,true);
  }
 }
 if(activeHitSink)activeHitSink=&hits;
}
void PaintStageLayer(Canvas&g){
 SyncPaletteColors();
 if(activeHitSink){activeHitSink=&stageHits;stageHits.clear();}
 const RectF sr=StageRect();
 g.PushClipRect(sr);
 if(moonPage)MoonPanel(g);else switch(page){case 0:OverviewPage(g);break;case 1:DevicesPage(g);break;case 2:LightingPage(g);break;case 4:DiagnosticsPage(g);break;case 5:AppearancePage(g);break;case 6:StrimerPage(g);break;}
 DrawEditPlaceholdersWhenHidden(g);
 g.PopClipRect();
 if(activeHitSink)activeHitSink=&hits;
}
void PaintChromeDynamicOverlay(Canvas&g){
 SyncPaletteColors();
 const float W=CanvasW+extraX,H=CanvasH+extraY;
 OrbitMark(g,16,10);
 if(connected&&!offlineMode){
  float rx=W-12.f;if(IsFramelessWindow(window))rx-=100.f;
  const float sgA=60.f+45.f*MotionStarCorePulse();
  FillEllipse(g,RectF(rx-314.f+8.f,16.f,12.f,12.f),Color(BYTE(sgA),16,185,129));
  FillEllipse(g,RectF(22.f,H-106.f,15.f,15.f),Color(BYTE(58.f+44.f*MotionStarCorePulse()),16,185,129));
 }
 PaintSidebarNavOverlay(g);
 for(const auto& ov:motion.chromeOverlays)PaintDynamicOverlayForCard(g,ov);
}
void PaintStageDynamicOverlay(Canvas&g){
 SyncPaletteColors();
 if(page==0&&!moonPage){
  RectF in=StageInner();
  const float heroH=188.f+extraY*.32f;
  const float cx=in.GetRight()-118.f,cy=126.f+heroH*.45f+MotionOrbitFloatPx();
  const float spin=MotionOrbitSpinDeg();
  g.SaveTx();
  g.Translate(cx,cy);
  for(int i=0;i<3;i++){
   g.SaveTx();
   g.Rotate(spin*(i%2==0?1.f:-0.65f)+i*18.f);
   DrawEllipse(g,RectF(-64.f-i*8.f,-44.f-i*11.f,128.f+i*16.f,88.f+i*22.f),Color(110,167,139,250),1.2f);
   g.RestoreTx();
  }
  g.RestoreTx();
  DrawSparkle(g,cx,cy,9.f+1.5f*MotionStarCorePulse(),accent);
  auto&p=Profile();
  if(MotionAmbientActive()&&(p.effect==9||p.effect==10||p.musicRainbow)){
   const float cardY=126.f+heroH+12.f,cardH=132.f,botY=cardY+cardH+12.f,botH=in.GetBottom()-botY;
   RectF r(in.X,botY,in.Width*.48f,botH);
   const float phase=MotionSpectrumPhase();
   const float gap=(r.Width-48)/15;
   for(int i=0;i<15;i++){
    Color c=SpectrumSampleColor(phase+i/15.f);
    float x=r.X+20+i*gap;
    FillEllipse(g,RectF(x,r.Y+46,8,8),c);
    DrawEllipse(g,RectF(x-4,r.Y+42,16,16),Color(75,c.GetR(),c.GetG(),c.GetB()),1.f);
   }
  }
 }
 for(const auto& ov:motion.stageOverlays)PaintDynamicOverlayForCard(g,ov);
}
void PaintDropdownLayer(Canvas&g){
 SyncPaletteColors();
 if(activeHitSink){activeHitSink=&dropdownHits;dropdownHits.clear();}
 DrawCosmicDropdown(g);
 if(activeHitSink)activeHitSink=&hits;
}
void Paint(Canvas&g){
 motion.gpuCompositing=false;
 auto transform=g.cpu->Save();g.cpu->ResetTransform();g.cpu->SetPageUnit(UnitPixel);g.cpu->SetSmoothingMode(SmoothingModeAntiAlias);g.cpu->SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
 {
  const auto comp=g.cpu->GetCompositingMode();
  g.cpu->SetCompositingMode(CompositingModeSourceCopy);
  background.Draw(*g.cpu,clientWidth,clientHeight,appearance,appearanceStore);
  g.cpu->SetCompositingMode(comp);
 }
 g.SetRoot(offsetX,offsetY,scale);
 g.cpu->TranslateTransform(offsetX,offsetY);g.cpu->ScaleTransform(scale,scale);
 {bool hasT=false;float tY=DropdownHighlightTargetY(hasT);MotionTick(activeDropdown.open,activeDropdown.closing,tY,hasT);}
 const float W=CanvasW+extraX,H=CanvasH+extraY;
 DrawAmbientStarlightVeil(g,W,H);
 PaintChromeLayer(g);
 PaintStageLayer(g);
 PaintDropdownLayer(g);
 RebuildHits();
 g.cpu->Restore(transform);
}
inline void Paint(Gdiplus::Graphics&gdip){
 Canvas cv;cv.cpu=&gdip;
 Paint(cv);
}
