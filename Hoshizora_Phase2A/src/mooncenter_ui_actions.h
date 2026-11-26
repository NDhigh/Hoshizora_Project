void MoonControl(rgb::MoonAction action,unsigned port=0,unsigned field=0,unsigned value=0){
 if(action!=rgb::MoonAction::Read){
  std::wstring title=L"Confirm controller command",impact;
  const auto&h=last.moon;const std::wstring physical=L"physical port "+std::to_wstring(port+1);
  switch(action){
  case rgb::MoonAction::Identify:title=L"Identify selected physical port";impact=L"Show the identification color on "+physical+L" for four seconds, then restore the previously applied hub effect. This changes real LEDs temporarily.";break;
  case rgb::MoonAction::PortSetting:{
   if(port>=10||field>3)return;
   const wchar_t*labels[]{L"LED count",L"LED multiplier",L"RGB Flow",L"Order"};
   unsigned before=field==0?h.leds[port]:(field==1?h.multiplier[port]:(field==2?h.direction[port]:h.order[port]));
   std::wstring oldValue=field==2?(before?L"Reverse":L"Forward"):std::to_wstring(before+(field==3));
   std::wstring newValue=field==2?(value?L"Reverse":L"Forward"):std::to_wstring(value+(field==3));
   title=L"Apply physical hub configuration";impact=std::wstring(labels[field])+L" for "+physical+L": "+oldValue+L" → "+newValue+L".\n\nThis writes the controller immediately and reads back its configuration. ";
   impact+=field==3?L"The firmware may also reassign another port's Order. ":L"The running lighting layout may change. ";
   impact+=L"Boot persistence is a separate Save to boot memory action.";break;}
  case rgb::MoonAction::AutoDetect:title=L"Auto Detect LEDs";impact=L"Run the hub's Auto Detect command. It can change the detected LED configuration and restart the USB controller. Reconnect and read back its configuration afterward.";break;
  case rgb::MoonAction::BootMode:title=value==1?L"Apply Fixed boot mode":L"Apply Memory boot mode";
   impact=value==1?L"Switch the controller to Fixed boot mode and display the fixed preset now. This changes the real hub lighting. Use Save to boot memory separately for persistence.":L"Switch the controller to Memory boot policy now. An active identification preview may be restored first. Use Save to boot memory separately for persistence.";break;
  case rgb::MoonAction::Stable:title=L"Change controller Stable setting";impact=std::wstring(L"Change Stable from ")+(h.stable==255?L"On":L"Off")+L" to "+(value==255?L"On":L"Off")+L" on the physical hub. This controller setting has not been validated by the current offline tests.";break;
  case rgb::MoonAction::Pair:title=L"Pair RF remote";impact=L"Send the physical hub's RF pairing command. This can change which remote controls the hub; read back its pairing state afterward.";break;
  case rgb::MoonAction::Unpair:title=L"Unpair RF remote";impact=L"Remove the physical hub's RF remote pairing. The remote may stop controlling the hub until paired again.";break;
  case rgb::MoonAction::Reset:title=L"Reset Coolmoon controller";impact=L"Reset the physical controller. Device settings may return to defaults and the USB connection will restart. Current topology may be lost.";break;
  case rgb::MoonAction::Restore:title=L"Restore applied hub effect";impact=L"End the temporary preview and resend the previously applied real hub effect.";break;
  default:return;
  }
  if(!ConfirmHardware(title.c_str(),impact.c_str()))return;
 }
 rgb::MoonControl c{static_cast<uint32_t>(action),port,field,value};Request(rgb::Command::MoonControl,c);
}
void StashMoonPreset(){
 if(!MoonEditable())return;auto&e=state.moonExtra;rgb::InitializeMoonCaches(state.moon,e);auto&p=MoonPreset();
 if(state.moon.perPort==1)e.asyncCache[moonPort][moonRegion][p.effect]=rgb::PackMoonPreset(p);
 else if(state.moon.perPort==2){e.merge=p;e.mergeCache[std::clamp(p.effect,0,9)]=rgb::PackMoonPreset(p);}
 else{e.sync=p;e.syncCache[p.effect]=rgb::PackMoonPreset(p);}
}
void SelectMoonEffect(int effect){
 if(!MoonEditable()||effect<0||effect>(state.moon.perPort==2?9:14))return;StashMoonPreset();auto&e=state.moonExtra;
 MoonPreset()=rgb::UnpackMoonPreset(state.moon.perPort==1?e.asyncCache[moonPort][moonRegion][effect]:(state.moon.perPort==2?e.mergeCache[effect]:e.syncCache[effect]),effect);MoonDirty();
}

bool MoonAction(int id){
 if(id>=560&&id<=565){if(moonTab!=id-560)MotionStartStageTransition((id-560)>=moonTab?1.f:-1.f,true);StashMoonPreset();moonTab=id-560;moonRegion=5;
  if(moonTab<=2){state.moon.mode=1;state.moon.perPort=moonTab;state.moon.portMask=1023;
   if(moonTab==1){if(!state.moonExtra.asyncEnabled)for(int i=0;i<10;i++)state.moonExtra.ports[i].regions[5]=state.moon.ports[i];state.moonExtra.asyncEnabled=1;}
   else {state.moon.preset=moonTab==2?state.moonExtra.merge:state.moonExtra.sync;if(moonTab==2)state.moon.preset.effect=std::clamp(state.moon.preset.effect,0,9);}MoonDirty();}
  InvalidateRect(window,nullptr,FALSE);return true;}
 if(id>=900&&id<=914){SelectMoonEffect(id-900);return true;}
 if(id>=700&&id<710){moonPort=id-700;status=last.moon.connected?(last.moon.leds[moonPort]?L"Selected physical port "+std::to_wstring(moonPort+1)+L". Use Identify selected port to locate its real LEDs; selecting it changes no lighting.":L"Selected physical port has no LEDs configured. Set its physical LED count to configure attached lighting."):L"Selected physical port. Connect the hub and read its configuration before editing.";InvalidateRect(window,nullptr,FALSE);return true;}
 if(id>=710&&id<=712){const wchar_t*devices[]{L"GPU",L"RAM",L"PCB"};std::wstring impact=std::wstring(L"Show white on the ")+devices[id-710]+L" for four seconds, then restore the saved lighting. Hub streaming may pause during identification.";if(ConfirmHardware(L"Identify RGB device",impact.c_str()))Request(rgb::Command::IdentifyRgb,{0,static_cast<uint32_t>(id-710),0,0});return true;}
 if(id>=570&&id<=572){state.moonExtra.fan.mode=id-570;fanDirty=true;++moonRevision;InvalidateRect(window,nullptr,FALSE);return true;}
 if((id>=810&&id<815)||(id>=820&&id<825)){auto&f=state.moonExtra.fan;bool temperature=id<820;int index=id-(temperature?810:820);int&v=temperature?f.temperature[index]:f.percent[index];int low=temperature&&index?f.temperature[index-1]+1:0,high=temperature?(index==4?110:f.temperature[index+1]-1):100;if(NumberPrompt(temperature?L"GPU temperature (C)":L"Fan duty (%)",v,low,high)){fanDirty=true;++moonRevision;InvalidateRect(window,nullptr,FALSE);}return true;}
 switch(id){
 case 566:StashMoonPreset();state.moon.mode=state.moon.mode==3?1:3;MoonDirty();return true;
 case 567:{if(!rgb::moon::LayeredType(last.moon.type[moonPort]))return true;OpenDropdownFor(567);return true;}
 case 568:StashMoonPreset();for(int i=0;i<10;i++)if(rgb::moon::LayeredType(last.moon.type[i])==rgb::moon::LayeredType(last.moon.type[moonPort])){state.moonExtra.ports[i]=state.moonExtra.ports[moonPort];for(int r=0;r<6;r++)for(int e=0;e<15;e++)state.moonExtra.asyncCache[i][r][e]=state.moonExtra.asyncCache[moonPort][r][e];}state.moon.portMask=1023;MoonDirty();return true;
 case 600:MoonControl(rgb::MoonAction::Read);return true;
 case 617:if(last.moon.connected&&!busy&&last.moon.leds[moonPort])MoonControl(rgb::MoonAction::Identify,moonPort);return true;
 case 601:{int n=last.moon.leds[moonPort];if(NumberPrompt(L"LED count",n,0,120))MoonControl(rgb::MoonAction::PortSetting,moonPort,0,n);return true;}
 case 602:{int n=last.moon.order[moonPort]+1;if(NumberPrompt(L"Fan order",n,1,10))MoonControl(rgb::MoonAction::PortSetting,moonPort,3,n-1);return true;}
 case 603:MoonControl(rgb::MoonAction::PortSetting,moonPort,2,!last.moon.direction[moonPort]);return true;
 case 604:{int n=last.moon.multiplier[moonPort];if(NumberPrompt(L"LED multiplier (0 = reported default)",n,0,4))MoonControl(rgb::MoonAction::PortSetting,moonPort,1,n);return true;}
 case 605:MoonControl(rgb::MoonAction::AutoDetect);return true;
 case 606:MoonControl(rgb::MoonAction::BootMode,0,0,255);return true;
 case 607:MoonControl(rgb::MoonAction::BootMode,0,0,1);return true;
 case 608:state.moonExtra.boot=MoonPreset();state.moonExtra.boot.effect=10;bootDirty=true;++moonRevision;InvalidateRect(window,nullptr,FALSE);return true;
 case 613:{OpenDropdownFor(613);return true;}
 case 615:MessageBoxW(window,L"The Coolmoon hub can save its native lighting preset and fan-chain configuration for power-on. The verified save command exposes no separate Mooncenter/HOSHIZORA profile banks; Memory and Fixed are boot policies.\n\nHOSHIZORA music, screen and GPU-temperature effects are generated by Windows. The available hub interface cannot save their running code or audio/screen inputs.\n\nRAM and GPU use separate controllers. Saving settings in the Coolmoon hub cannot make it control them before Windows starts.\n\nHOSHIZORA saves your applied profiles on this PC. Start with Windows restores them through the service. To save a standalone hub preset, apply a native effect, then choose Save to boot memory.",L"What boot memory can save",MB_OK|MB_ICONINFORMATION);return true;
 case 609:MoonControl(rgb::MoonAction::Reset);return true;
 case 610:MoonControl(rgb::MoonAction::Stable,0,0,last.moon.stable==255?1:255);return true;
 case 611:MoonControl(rgb::MoonAction::Pair);return true;
 case 612:MoonControl(rgb::MoonAction::Unpair);return true;
 default:return false;}
}
