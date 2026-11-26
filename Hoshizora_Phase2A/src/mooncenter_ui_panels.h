// Native drawing inside the Center Cosmic Glass Stage.
void MoonFanRow(Canvas&g,float y,bool identify){
 const auto&h=last.moon;RectF in=StageInner();const float mx=in.X+16.f,mw=in.Width-32.f,width=mw/10.f;
 for(int port=0;port<10;port++){float x=mx+port*width;bool available=h.connected&&h.leds[port]>0;
  const int pid=(identify?700:520)+port;const bool canHit=available||(identify&&h.connected);
  const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
  const ControlMotion& cm=(canHit&&!caching)?MotionGetControl(pid):ControlMotion{};
  const float hv=(canHit&&!caching)?cm.hover:0.f;
  const bool selected=port==moonPort;
  const float liftY=(canHit&&!caching&&!motion.gpuCompositing&&!MotionReduced())?(-1.8f*hv):0.f;
  RectF box(x,y,width-5,64),drawBox(x,y+liftY,width-5,64);
  if(caching&&activeOverlaySink&&canHit)activeOverlaySink->push_back({pid,box,10.f,selected,false,false,true,true});
  if(selected)DrawGlowHalo(g,drawBox,10.f,Color(125,139,92,246),5.f,3);
  else if(canHit&&hv>0.04f)DrawGlowHalo(g,drawBox,10.f,Color(BYTE(70*hv),139,92,246),4.f,2);
  Color fill=selected?selectedSurface:MixColor(card,Color(195,38,48,104),hv);
  Color border=selected?Color(220,216,180,254):MixColor(Color(65,165,180,252),Color(165,167,139,250),hv);
  Round(g,drawBox,10,fill,border,selected?1.3f:1.f);
  if(canHit&&hv>0.04f)DrawRadialSheen(g,drawBox,10.f,hv);
  if(canHit&&cm.sweep>=0.f)DrawDiagonalSweep(g,drawBox,10.f,cm.sweep,18.f,Color(62,255,255,255),Color(24,120,231,248),0.4f);
  FillEllipse(g,RectF(x+7,y+liftY+7,5,5),available?Color(255,16,185,129):disabledInk);
  const Color fanCol=available?cyan:muted;float cx=x+(width-5)/2,cy=y+liftY+20;
  DrawEllipse(g,RectF(cx-13,cy-13,26,26),fanCol,1.8f);DrawEllipse(g,RectF(cx-2.5f,cy-2.5f,5,5),fanCol,1.8f);
  for(int blade=0;blade<4;blade++)DrawArc(g,RectF(cx-9,cy-9,18,18),blade*90.f,55.f,fanCol,1.8f);
  std::wstring label=L"P"+std::to_wstring(port+1);
  Text(g,label,x,y+liftY+35,width-5,15,10.5f,available?ink:muted,true,StringAlignmentCenter,true);
  Text(g,h.connected?L"Order "+std::to_wstring(h.order[port]+1):L"Order —",x,y+liftY+50,width-5,13,8.8f,muted,false,StringAlignmentCenter,true);
  if(canHit)Register(pid,box,(identify?L"Identify / configure physical port ":L"Edit fan ")+std::to_wstring(port+1));
  if(canHit&&keyboardFocus&&focus==pid)DrawFocusRing(g,drawBox,10.f);
 }
}
std::wstring MoonOrderSequence(bool physical){
 const auto&h=last.moon;const auto&p=MoonPreset();bool reverse=rgb::moon::Effects[MoonEffectIndex()].direction&&p.direction==0;
 std::wstring result;
 for(unsigned step=0;step<10;step++){unsigned rank=reverse?9-step:step;
  for(int port=0;port<10;port++)if(h.leds[port]&&h.order[port]==rank){
   if(!result.empty())result+=L" → ";result+=std::to_wstring(physical?port+1:rank+1);
  }
 }
 return result;
}
void MoonPresetControls(Canvas&g,float y){
 auto&p=MoonPreset();const auto&caps=rgb::moon::Effects[MoonEffectIndex()];
 RectF in=StageInner();const float mx=in.X+16.f,mw=in.Width-32.f,left=mw*0.47f;
 Slider(g,540,mx,y,left,L"Speed · 1 fastest / 6 slowest",p.speed,6,L"",1,MoonEditable()&&caps.speed);
 Slider(g,541,mx,y+54,left,L"Brightness",static_cast<int>(std::lround(p.brightness*100./255)),100,L"%",0,MoonEditable());
 float x=mx+left+22.f,w=mw-left-22.f;Text(g,caps.colors?L"EFFECT COLORS":L"AUTOMATIC RAINBOW",x,y,w,18,10.f,muted,true,StringAlignmentNear,true);
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 const bool editableColors=MoonEditable();
 for(int i=0;i<caps.colors;i++){
  float cw=(w-24)/4;auto*c=p.colors+i*3;RectF box(x+i*(cw+8),y+24,cw,34);
  const int cid=550+i;
  if(caching&&activeOverlaySink&&editableColors)activeOverlaySink->push_back({cid,box,7.f,false,false,false,true,false});
  if(editableColors)DrawGlowHalo(g,box,7.f,Color(55,c[0],c[1],c[2]),4.f,2);
  Round(g,box,7,Color(255,c[0],c[1],c[2]),line);
  Text(g,std::to_wstring(i+1),box.X,box.Y,box.Width,box.Height,11.5f,(c[0]*299+c[1]*587+c[2]*114>140000)?bg:ink,true,StringAlignmentCenter);
  if(editableColors){Register(cid,box,L"Choose effect color "+std::to_wstring(i+1));if(keyboardFocus&&focus==cid)DrawFocusRing(g,box,7.f);}
 }
 Button(g,542,RectF(x,y+68,116,28),L"Forward",p.direction==1,false,MoonEditable()&&caps.direction,true);
 Button(g,543,RectF(x+126,y+68,116,28),L"Reverse",p.direction==0,false,MoonEditable()&&caps.direction,true);
}
void MoonPanel(Canvas&g){
 const auto&h=last.moon;auto&config=state.moon;RectF in=StageInner();const float mx=in.X+16.f,mw=in.Width-32.f;
 const std::wstring title=h.connected?Utf8(h.product,sizeof(h.product)):L"Coolmoon V10 · USB hub";
 const std::wstring sub=h.conflict?L"Close Mooncenter to connect":(hoshizora::foundation::CurrentHubConnection(connected,statusReady,h)?L"Connected · FW "+Utf8(h.firmware,sizeof(h.firmware))+(moonDirty?L" · Draft pending":L" · Direct USB"):(h.connected?L"Last reported hub · connection unconfirmed":L"Direct USB control · click Connect hub"));
 StageHeader(g,title,sub,466.f);
 Button(g,502,RectF(in.GetRight()-456,in.Y+6,106,28),L"Connect hub",false,false,connected&&!busy,true);
 Button(g,503,RectF(in.GetRight()-344,in.Y+6,104,28),L"Import PC",false,false,connected&&!busy,true);
 Button(g,504,RectF(in.GetRight()-234,in.Y+6,102,28),L"Release hub",false,false,connected&&!busy&&(h.connected||config.mode!=0),true);
 Button(g,501,RectF(in.GetRight()-126,in.Y+6,126,28),L"Back to RGB",false,false,true,true);
 const wchar_t*tabs[]{L"Sync Effect",L"Async Effect",L"Merge Effect",L"Fan Speed",L"Ctrl Settings",L"HOSHIZORA Sync"};
 float tw=(mw+32.f-30.f)/6.f;
 for(int i=0;i<6;i++)Button(g,560+i,RectF(in.X+i*(tw+6),124,tw,28),tabs[i],moonTab==i,false,true,true);
 const float cardY=158.f,cardH=in.GetBottom()-cardY;GlassPanel(g,RectF(in.X,cardY,in.Width,cardH),12.f,true);
 if(moonTab<=2){
  Button(g,507,RectF(mx,168,128,26),config.enabled?L"Light On":L"Light Off",config.enabled,false,true,true);
  Button(g,566,RectF(mx+136,168,154,26),L"Light Sync MB",config.mode==3,false,true,true);
  Text(g,moonTab==0?L"One native effect across all fans":(moonTab==1?L"Independent effect & colors per fan":L"Native hub chase follows Ctrl Settings Order"),mx+302,168,mw-302,26,11.f,muted,false,StringAlignmentNear,true);
  float gridY=204.f;
  if(moonTab==1){
   MoonFanRow(g,200.f,false);
   bool layered=rgb::moon::LayeredType(h.type[moonPort]);
   Button(g,567,RectF(mx,270,196,24),std::wstring(rgb::moon::Regions[moonRegion])+L"  ▾",false,false,layered,true);
   Button(g,568,RectF(mx+206,270,156,24),L"Copy to all fans",false,false,MoonEditable(),true);
   Text(g,layered?L"Regional controls supported":L"Whole-fan effects supported",mx+372,270,mw-372,24,10.5f,muted,false,StringAlignmentNear,true);
   gridY=302.f;
  }
  auto&p=MoonPreset();int count=moonTab==2?10:15;float width=(mw-32.f)/5.f;
  for(int i=0;i<count;i++){int effect=moonTab==2?rgb::moon::MergeEffects[i]:i;Button(g,900+i,RectF(mx+(i%5)*(width+8),gridY+(i/5)*34,width,28),MoonEffectName(effect),p.effect==i,false,MoonEditable());}
  MoonPresetControls(g,moonTab==1?412.f:318.f);
  if(moonTab==2){
   bool directional=rgb::moon::Effects[MoonEffectIndex()].direction;
   Text(g,std::wstring(directional?(p.direction?L"Forward · Order: ":L"Reverse · Order: "):L"Order layout: ")+MoonOrderSequence(false),mx,in.GetBottom()-88,mw,20,11.f,cyan,false,StringAlignmentNear,true);
   Text(g,L"Physical ports: "+MoonOrderSequence(true),mx,in.GetBottom()-66,mw,20,10.5f,ink,false,StringAlignmentNear,true);
   Text(g,L"Order sets chase position; P1–P10 are USB hub connectors.",mx,in.GetBottom()-40,mw-245,22,10.f,muted,false,StringAlignmentNear,true);
  }else if(moonTab==0){
   Text(g,L"Effects run directly on the Coolmoon MCU; zero host animation loop required.",mx,in.GetBottom()-40,mw-245,22,11.f,muted,false,StringAlignmentNear,true);
  }
  Button(g,544,RectF(mx+mw-232,in.GetBottom()-38,232,26),L"Save effect to boot memory",false,false,MoonCanSave(),true);
 }else if(moonTab==3){
  auto&f=state.moonExtra.fan;Text(g,L"FAN SPEED · ALL HUB FANS",mx,170,400,22,10.5f,muted,true,StringAlignmentNear,true);
  const wchar_t*modes[]{L"Sync MB",L"Manual speed",L"GPU curve"};for(int i=0;i<3;i++)Button(g,570+i,RectF(mx+i*186,198,176,30),modes[i],f.mode==(unsigned)i,false,true,true);
  Text(g,f.mode==0?L"The motherboard PWM input controls fan speed.":(f.mode==1?L"Set a fixed duty for all hub fans.":L"NVIDIA GPU temperature controls fan duty. Sensor failure uses 100%."),mx,240,mw,24,12.f,ink);
  if(f.mode==1)Slider(g,590,mx,284,mw,L"Fan duty",f.duty,100,L"%",0,true);
  if(f.mode==2){float cw=mw/5;for(int i=0;i<5;i++){float x=mx+i*cw;Text(g,L"Point "+std::to_wstring(i+1),x,278,cw-10,20,11.f,muted,true);Button(g,810+i,RectF(x,304,cw-12,30),std::to_wstring(f.temperature[i])+L" °C  ▾");Button(g,820+i,RectF(x,344,cw-12,30),std::to_wstring(f.percent[i])+L"%  ▾");}}
  Text(g,L"CPU monitoring and CpuServer are not used.",mx,400,mw,22,11.f,muted);
  std::wstring live=h.fanApplied?(h.fanMode==0?L"Applied: motherboard PWM":L"Applied duty: "+std::to_wstring(h.fanDuty)+L"%"):L"Fan ownership has not been changed by HOSHIZORA";
  if(h.gpuTemperature>=0)live+=L" · GPU "+std::to_wstring(h.gpuTemperature)+L" °C";Text(g,live,mx,434,mw,24,12.f,cyan);
  Text(g,L"Apply fan speed changes PWM only. Refresh reads status without launching another process.",mx,in.GetBottom()-38,mw,24,10.5f,muted);
 }else if(moonTab==4){
  Text(g,L"PHYSICAL PORTS · SELECT TO CONFIGURE",mx,168,420,24,10.5f,muted,true,StringAlignmentNear,true);
  Button(g,617,RectF(mx+mw-366,166,190,26),L"Identify selected port",false,false,h.connected&&!busy&&h.leds[moonPort]>0,true);
  Button(g,600,RectF(mx+mw-168,166,168,26),L"Read hardware",false,false,h.connected&&!busy,true);
  MoonFanRow(g,198.f,true);
  bool edit=h.connected&&!busy;const float bw=(mw-32.f)/5.f;
  Button(g,601,RectF(mx,270,bw,28),L"LEDs: "+std::to_wstring(h.leds[moonPort]),false,false,edit);
  Button(g,602,RectF(mx+bw+8,270,bw,28),L"Order: "+std::to_wstring(h.order[moonPort]+1),false,false,edit);
  Button(g,603,RectF(mx+2*(bw+8),270,bw,28),h.direction[moonPort]?L"Flow: Reverse":L"Flow: Forward",h.direction[moonPort]!=0,false,edit);
  Button(g,604,RectF(mx+3*(bw+8),270,bw,28),L"Mult: "+std::to_wstring(h.multiplier[moonPort]),false,false,edit);
  Button(g,605,RectF(mx+4*(bw+8),270,bw,28),L"Auto Detect LEDs",false,false,edit);
  Rule(g,mx,312,mw);Text(g,L"BOOT EFFECT",mx,320,300,20,10.f,muted,true);
  Button(g,606,RectF(mx,346,136,28),L"Memory Mode",h.bootMode==255,false,edit,true);
  Button(g,607,RectF(mx+144,346,136,28),L"Fixed Mode",h.bootMode==1,false,edit&&config.mode==1&&!moonDirty,true);
  Button(g,608,RectF(mx+288,346,232,28),L"Use current preset for Fixed",false,false,config.mode==1,true);
  Button(g,613,RectF(mx+528,346,mw-528,28),L"Edit fixed boot settings  ▾",false,false,true,true);
  Button(g,544,RectF(mx,384,210,28),L"Save to boot memory",false,false,MoonCanSave(),true);
  Text(g,L"Hub boot: native presets only. HOSHIZORA + RAM/GPU resume on Windows sign-in. Click for details.",mx+222,384,mw-222,30,10.f,muted);Register(615,RectF(mx+222,384,mw-222,30),L"Explain hub boot memory and saved PC profiles");
  Rule(g,mx,424,mw);Text(g,L"HARDWARE INFO",mx,432,300,20,10.f,muted,true);
  Text(g,L"Device ID: "+Utf8(h.serial,sizeof(h.serial))+L"    Firmware: "+Utf8(h.firmware,sizeof(h.firmware)),mx,456,mw-260,22,11.5f,ink);
  Button(g,609,RectF(mx+mw-250,454,118,26),L"Reset Device",false,false,edit,true);
  Button(g,610,RectF(mx+mw-124,454,124,26),h.stable==255?L"Stable: On":L"Stable: Off",h.stable==255,false,edit,true);
  Text(g,L"RF pairing code: "+std::to_wstring(h.rf[0])+L" / "+std::to_wstring(h.rf[1])+L" / "+std::to_wstring(h.rf[2]),mx,492,mw-260,22,11.5f,muted);
  Button(g,611,RectF(mx+mw-250,490,118,26),L"Pair",false,false,edit,true);Button(g,612,RectF(mx+mw-124,490,124,26),L"Unpair",false,false,edit,true);
  Text(g,L"Physical port "+std::to_wstring(moonPort+1)+L" · Order "+std::to_wstring(h.order[moonPort]+1)+L". Order sets chase position.",mx,in.GetBottom()-34,mw,22,10.5f,muted);
 }else{
  Text(g,L"SYNC WITH RAM / GPU / PCB",mx,170,mw,24,10.5f,muted,true,StringAlignmentNear,true);
  Text(g,L"The hub follows the shared HOSHIZORA effect, including single-color and rainbow music.",mx,204,mw,32,14.5f,ink);
  Button(g,506,RectF(mx,254,218,34),L"Sync from HOSHIZORA",config.mode==2,false,MoonStreamReady(),true);
  Button(g,507,RectF(mx+230,254,164,34),config.enabled?L"Hub LED: On":L"Hub LED: Off",config.enabled,false,true,true);
  Text(g,MoonStreamReady()?L"Ready to link · Apply hub lighting starts synchronization":L"Enable Link devices in Global, apply RGB changes, then return here.",mx,304,mw,26,11.5f,muted);
  for(int i=0;i<3;i++)Button(g,710+i,RectF(mx+i*204,352,190,32),i==0?L"Identify GPU":(i==1?L"Identify RAM":L"Identify PCB"),false,false,connected&&!busy,true);
  Text(g,L"Identify shows white for four seconds and restores your saved settings.",mx,402,mw,24,11.5f,muted);
  Text(g,L"HOSHIZORA Sync uses the shared Global effect, including Music. Native Merge runs independently in the hub and can be saved to boot memory.",mx,442,mw,36,11.5f,muted);
 }
}
