#pragma once
// Populate and commit CosmicDropdown menus once all workspace/panel helpers are defined.

inline void CommitDropdownChoice(DropdownKind kind,int choice){
 switch(kind){
 case DropdownKind::SpaceEffect:
  if(choice)Activate(choice);
  break;
 case DropdownKind::PcbZone:
  if(choice==400)SelectPcbZone(-1);
  else if(choice>=401&&choice<=432)SelectPcbZone(choice-401);
  break;
 case DropdownKind::MoonPortMode:
  if(MoonEditable()&&choice>=601&&choice<=603){
   state.moon.perPort=choice-601;
   if(state.moon.perPort==2)state.moon.portMask=1023;
   MoonDirty();
  }
  break;
 case DropdownKind::MoonEffect:
  if(MoonEditable()&&choice>=620&&choice<=620+rgb::MoonNativeEffectMaximum)
   SelectMoonEffect(choice-620);
  break;
 case DropdownKind::MoonRegion:
  if(choice>=1&&choice<=6){
   StashMoonPreset();moonRegion=choice-1;
   auto&cat=state.moonExtra.ports[moonPort].category;
   if(moonRegion)cat=moonRegion==1?1:(moonRegion==2?2:(moonRegion<5?3:4));
   MoonDirty();
  }
  break;
 case DropdownKind::MoonBootEdit:{
  auto&p=state.moonExtra.boot;
  if(choice==200)NumberPrompt(L"Fixed boot speed",p.speed,1,6);
  else if(choice==201)NumberPrompt(L"Fixed boot brightness",p.brightness,0,255);
  else if(choice==202)p.direction=!p.direction;
  else if(choice==210){
   auto*c=p.colors;static COLORREF custom[16]{};
   CHOOSECOLORW cc{};cc.lStructSize=sizeof(cc);cc.hwndOwner=window;cc.lpCustColors=custom;cc.rgbResult=RGB(c[0],c[1],c[2]);cc.Flags=CC_FULLOPEN|CC_RGBINIT;
   if(ChooseColorW(&cc)){c[0]=GetRValue(cc.rgbResult);c[1]=GetGValue(cc.rgbResult);c[2]=GetBValue(cc.rgbResult);}
  }
  bootDirty=true;++moonRevision;status=L"Fixed boot draft edited. Click Fixed Mode to send it to the hub.";
  break;
 }
 case DropdownKind::StrimerMatrix:
  if(choice==1300){state.strimer.studioMatrixMode=0;Dirty();}
  else if(choice>1300&&choice<=1343&&hoshizora::pilot::strimer::IsValidNativeMode(static_cast<uint8_t>(choice-1300))){
   state.strimer.studioMatrixMode=static_cast<uint32_t>(choice-1300);Dirty();
  }
  break;
 case DropdownKind::MockEffect:
  if(choice){Activate(choice);mockSnapshot=mockRuntime.Inspect();UpdateEdits();ManageMockRefresh();}
  break;
 case DropdownKind::PilotTarget:
  if(choice>=1&&choice-1<(int)pilotCandidates.size()){
   pilotDevice=choice-1;pilotZone=pilotCandidates[pilotDevice].defaultRegion;pilotReply={};
  }
  break;
 case DropdownKind::PilotRegion:
  if(choice>=1)pilotZone=choice-1;
  break;
 default:break;
 }
 if(window)InvalidateRect(window,nullptr,FALSE);
}

inline void OpenDropdownFor(int id){
 if(IsDropdownOpenFor(id)){CloseDropdown();return;}
 std::vector<CosmicDropdownItem> items;
 if(id==62){
  for(auto&e:effects)if(SpaceSupported(e.id))items.push_back({100+e.id,e.name,e.id==state.global.effect,false,false});
  OpenCosmicDropdown(id,DropdownKind::SpaceEffect,RectF(StageInner().GetRight()-276.f,122.f,276.f,26.f),std::move(items));
 }else if(id==76){
  auto zones=PcbZones();
  if(zones.empty()){status=L"No PCB zones have been detected. Connect the service, then Rescan devices; only reported zones will be selectable.";InvalidateRect(window,nullptr,FALSE);return;}
  items.push_back({400,L"All detected PCB zones",state.pcbZoneMask==0xFFFFFFFFu,false,false});
  items.push_back({0,L"",false,true,true});
  for(auto*d:zones)items.push_back({401+d->index,Utf8(d->name,128)+L" • "+std::to_wstring(d->leds)+L" LEDs",(state.pcbZoneMask&(uint32_t{1}<<d->index))!=0,false,false});
  const RectF sc=SettingsCardRect();
  OpenCosmicDropdown(id,DropdownKind::PcbZone,RectF(sc.GetRight()-224.f,sc.Y+9.f,210.f,26.f),std::move(items));
 }else if(id==508&&MoonEditable()){
  const wchar_t* names[]{L"Shared preset",L"Individual ports",L"Merged ports"};
  for(int i=0;i<3;i++)items.push_back({601+i,names[i],state.moon.perPort==(uint32_t)i,false,false});
  OpenCosmicDropdown(id,DropdownKind::MoonPortMode,RectF(StageInner().X+16.f,578.f,200.f,26.f),std::move(items));
 }else if(id==509&&MoonEditable()){
  for(int i=0;i<=rgb::MoonNativeEffectMaximum&&i<(int)std::size(moonEffects);i++)
   items.push_back({620+i,moonEffects[i],MoonPreset().effect==i,false,false});
  OpenCosmicDropdown(id,DropdownKind::MoonEffect,RectF(StageInner().X+226.f,578.f,210.f,26.f),std::move(items));
 }else if(id==567){
  const wchar_t* names[]{L"Center",L"Parallel",L"Series",L"Left",L"Right",L"All"};
  for(int i=0;i<6;i++)items.push_back({1+i,names[i],moonRegion==i,false,false});
  OpenCosmicDropdown(id,DropdownKind::MoonRegion,RectF(StageInner().X+16.f,270.f,196.f,24.f),std::move(items));
 }else if(id==613){
  const auto&p=state.moonExtra.boot;
  items.push_back({200,L"Speed  (current: "+std::to_wstring(p.speed)+L")",false,false,false});
  items.push_back({201,L"Brightness  (current: "+std::to_wstring(p.brightness)+L")",false,false,false});
  items.push_back({202,L"Reverse direction",p.direction==0,false,false});
  items.push_back({210,L"Color…",false,false,false});
  OpenCosmicDropdown(id,DropdownKind::MoonBootEdit,RectF(StageInner().X+16.f+528.f,346.f,(StageInner().Width-32.f)-528.f,28.f),std::move(items));
 }else if(id==1208&&page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio)){
  using namespace hoshizora::pilot::strimer;
  items.push_back({1300,L"None · Standard HOSHIZORA effect",state.strimer.studioMatrixMode==0,false,false});
  items.push_back({0,L"",false,true,true});
  for(const auto&e:NativeEffects)if(e.mode==37){
   items.push_back({1337,L"Drizzling (Complete · Shooting Stars)",state.strimer.studioMatrixMode==37,false,false});break;
  }
  for(int i=0;i<11;i++){
   const auto&e=NativeEffects[i];if(e.mode==37)continue;
   items.push_back({1300+e.mode,std::wstring(e.name)+L" (Complete 2D)",state.strimer.studioMatrixMode==e.mode,false,false});
  }
  items.push_back({0,L"",false,true,true});
  for(int i=11;i<24;i++){
   const auto&e=NativeEffects[i];if(e.mode==1)continue;
   items.push_back({1300+e.mode,std::wstring(e.name)+L" (Per-Strip)",state.strimer.studioMatrixMode==e.mode,false,false});
  }
  OpenCosmicDropdown(id,DropdownKind::StrimerMatrix,StrimerMatrixButtonRect(),std::move(items));
 }else if(id==1201&&page==2&&mockRuntimeView){
  for(auto&e:effects)items.push_back({100+e.id,e.name,e.id==mockProfile.effect,!MockEffectSupported(e.id),false});
  OpenCosmicDropdown(id,DropdownKind::MockEffect,RectF(StageInner().X+14.f,132.f,200.f,26.f),std::move(items));
 }else if((id==1307||id==1308)&&!pilotCandidates.empty()){
  const RectF in=StageInner();
  if(id==1307){
   for(size_t i=0;i<pilotCandidates.size();i++)
    items.push_back({1+(int)i,hoshi::FromUtf8(pilotCandidates[i].record.name),(int)i==pilotDevice,false,false});
   OpenCosmicDropdown(id,DropdownKind::PilotTarget,RectF(in.X+170.f,134.f,174.f,28.f),std::move(items));
  }else{
   const auto&cand=pilotCandidates[std::clamp(pilotDevice,0,(int)pilotCandidates.size()-1)];
   for(unsigned z=0;z<cand.regionNames.size();z++)
    if(hoshizora::pilot::RegionAvailable(cand.record.adapterId.c_str(),pilotReply.available,z))
     items.push_back({1+(int)z,cand.regionNames[z],(int)z==pilotZone,false,false});
   OpenCosmicDropdown(id,DropdownKind::PilotRegion,RectF(in.X+16.f,200.f,370.f,28.f),std::move(items));
  }
 }
}
