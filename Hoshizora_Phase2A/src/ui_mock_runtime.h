// Included after UI primitives. This editor never calls the production IPC.
std::wstring MockText(const std::string& value){return hoshi::FromUtf8(value);}
void MockRuntimePanel(Canvas&g){
 const auto& snap=mockSnapshot;RectF in=StageInner();const float panY=124.f,panH=StageGridBottom()-panY;
 GlassPanel(g,RectF(in.X,panY,in.Width,panH),12.f,true);
 const wchar_t* effectName=L"Unknown";for(const auto&e:effects)if(e.id==mockProfile.effect)effectName=e.name;
 Button(g,1201,RectF(in.X+14,panY+8,200,26),std::wstring(effectName)+L"  ▾",false,false,true,true);
 Text(g,L"Mock sinks only · synthetic audio/screen/temp · refreshes at up to 2 Hz",in.X+226,panY+8,in.Width-240,26,10.5f,cyan,false,StringAlignmentNear,true);
 const float cardY=panY+40.f,cardH=panH-48.f,w=(in.Width-28.f-24.f)/5.f;
 for(size_t i=0;i<5;i++){
  const auto& d=snap.devices[i];float x=in.X+14.f+i*(w+6.f);bool selected=(mockTargetMask&(1u<<i))!=0;
  Round(g,RectF(x,cardY,w,cardH),10,selected?selectedSurface:card,selected?accent:line);
  Button(g,1210+static_cast<int>(i),RectF(x+6,cardY+6,w-12,24),std::wstring(1,L'A'+static_cast<wchar_t>(i))+L"  "+(selected?L"Included":L"Excluded"),selected,false,true,true);
  static const wchar_t* labels[]{L"Single RGB",L"White dimmer · 5",L"8 RGB zones",L"Unsupported",L"Conflict test"};
  Text(g,labels[i],x+8,cardY+34,w-16,18,10.5f,ink,true,StringAlignmentNear,true);
  auto id=hoshizora::EffectId::Lighting;hoshizora::FromLegacyV7Effect(mockProfile.effect,id);
  auto plan=hoshizora::PlanEffect(id,d.record.lighting,hoshizora::AudioInput|hoshizora::ScreenInput|hoshizora::SensorInput,mockProfile.musicRainbow!=0);
  Text(g,MockText(hoshizora::runtime::SupportName(plan.support))+L" · "+std::to_wstring(d.commands)+L" cmd",x+8,cardY+52,w-16,16,9.5f,cyan,false,StringAlignmentNear,true);
  Text(g,MockText(d.error.empty()?plan.reason:d.error),x+8,cardY+68,w-16,28,9.2f,muted);
  if(d.output.count){unsigned n=d.output.kind==hoshizora::OutputKind::RgbFrame?d.output.count/3:1;float sw=(w-16)/n;for(unsigned j=0;j<n;j++){auto&b=d.output.bytes;Color c=d.output.kind==hoshizora::OutputKind::RgbFrame?Color(255,b[j*3],b[j*3+1],b[j*3+2]):Color(255,b[0],b[0],b[0]);Fill(g,RectF(x+8+j*sw,cardY+cardH-74,sw-1.5f,14),c);}}
  else Text(g,L"No accepted output",x+8,cardY+cardH-74,w-16,16,9.5f,muted,false,StringAlignmentNear,true);
  bool present=d.record.connection!=hoshizora::ConnectionState::Disconnected;
  Button(g,1220+static_cast<int>(i),RectF(x+6,cardY+cardH-52,w-12,22),present?L"Disconnect":L"Reconnect",false,false,true,true);
  if(i==4)Button(g,1240,RectF(x+6,cardY+cardH-26,w-12,22),d.conflict?L"Clear conflict":L"Sim conflict",false,false,true,true);
  else Button(g,1230+static_cast<int>(i),RectF(x+6,cardY+cardH-26,w-12,22),d.record.ownsLighting?L"Release":L"Claim",d.record.ownsLighting,false,i!=3&&present,true);
 }
}
bool MockEffectSupported(int legacy){
 hoshizora::EffectId effect;if(!hoshizora::FromLegacyV7Effect(legacy,effect))return false;
 for(size_t i=0;i<5;i++)if(mockTargetMask&(1u<<i)){
  const auto&d=mockSnapshot.devices[i];if(d.record.connection!=hoshizora::ConnectionState::Available||d.conflict)continue;
  if(hoshizora::PlanEffect(effect,d.record.lighting,hoshizora::AudioInput|hoshizora::ScreenInput|hoshizora::SensorInput,mockProfile.musicRainbow!=0).support!=hoshizora::Support::Unsupported)return true;
 }
 return false;
}
void ManageMockRefresh(){
 if(!window)return;
 if(page==2&&mockRuntimeView&&!IsIconic(window)&&mockSnapshot.workerActive)SetTimer(window,44,500,nullptr);else KillTimer(window,44);
}
void RefreshMockOutput(){
 if(page!=2||!mockRuntimeView||IsIconic(window)){KillTimer(window,44);return;}
 auto next=mockRuntime.Inspect();bool changed=next.acceptedCommands!=mockSnapshot.acceptedCommands||next.workerActive!=mockSnapshot.workerActive||next.running!=mockSnapshot.running;
 mockSnapshot=std::move(next);ManageMockRefresh();if(changed)InvalidateRect(window,nullptr,FALSE);
}
bool MockAction(int id){
 if(id==1200){MotionStartStageTransition(mockRuntimeView?-1.f:1.f,true);mockRuntimeView=!mockRuntimeView;if(mockRuntimeView)hardwareView=false;mockSnapshot=mockRuntime.Inspect();Layout();UpdateEdits();ManageMockRefresh();InvalidateRect(window,nullptr,FALSE);return true;}
 if(!mockRuntimeView||page!=2)return false;
 if(id==1201){OpenDropdownFor(1201);return true;}
 if(id>=1210&&id<1215)mockTargetMask^=1u<<(id-1210);
 else if(id>=1220&&id<1225){size_t i=id-1220;auto snapshot=mockRuntime.Inspect();mockRuntime.SetConnected(i,snapshot.devices[i].record.connection==hoshizora::ConnectionState::Disconnected);}
 else if(id>=1230&&id<1235){size_t i=id-1230;mockRuntime.SetClaim(i,!mockRuntime.Inspect().devices[i].record.ownsLighting);}
 else if(id==1240)mockRuntime.SetConflict(4,!mockRuntime.Inspect().devices[4].conflict);
 else if(id==1250)mockRuntime.Start(mockProfile,mockTargetMask,true);
 else if(id==1251)mockRuntime.StopEffect();
 else if(id==1253)mockRuntime.SetStaticState(mockTargetMask,false);
 else if(id==1254)mockRuntime.SetStaticState(mockTargetMask,true);
 else if(id==1255)mockRuntime.ReleaseControl();
 else if(id!=1252)return false;
 mockSnapshot=mockRuntime.Inspect();UpdateEdits();ManageMockRefresh();InvalidateRect(window,nullptr,FALSE);return true;
}
