void AppearanceChanged(bool dirtyStage=true,bool dirtyChrome=true){hoshi::Normalize(appearance);appearanceDirty=appearance!=savedAppearance;ScheduleUiRepaint(motion.gpuCompositing?dirtyStage:true,motion.gpuCompositing?dirtyChrome:true);}
bool HexPrompt(uint32_t& color){
 static const wchar_t* cls=L"HoshizoraHexPrompt";static bool registered=false;
 if(!registered){WNDCLASSW c{};c.lpfnWndProc=[](HWND h,UINT m,WPARAM w,LPARAM l)->LRESULT{if(m==WM_COMMAND){PostMessageW(h,WM_APP+98,LOWORD(w),0);return 0;}if(m==WM_CLOSE){PostMessageW(h,WM_APP+98,IDCANCEL,0);return 0;}return DefWindowProcW(h,m,w,l);};c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=cls;c.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);c.hCursor=LoadCursorW(nullptr,IDC_ARROW);registered=RegisterClassW(&c)!=0;}
 UINT dpi=GetDpiForWindow(window);auto dp=[&](int v){return MulDiv(v,dpi,96);};RECT r{};GetWindowRect(window,&r);HWND d=CreateWindowExW(WS_EX_DLGMODALFRAME,cls,L"Appearance accent · HEX",WS_CAPTION|WS_SYSMENU|WS_POPUP,r.left+dp(150),r.top+dp(120),dp(340),dp(170),window,nullptr,GetModuleHandleW(nullptr),nullptr);if(!d)return false;
 wchar_t text[9];swprintf(text,9,L"#%06X",color);CreateWindowW(L"STATIC",L"Six hexadecimal digits: #RRGGBB",WS_CHILD|WS_VISIBLE,dp(18),dp(12),dp(290),dp(24),d,nullptr,nullptr,nullptr);
 HWND e=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,dp(18),dp(43),dp(290),dp(28),d,(HMENU)100,nullptr,nullptr);SendMessageW(e,EM_SETLIMITTEXT,7,0);CreateWindowW(L"BUTTON",L"OK",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,dp(125),dp(85),dp(85),dp(28),d,(HMENU)IDOK,nullptr,nullptr);CreateWindowW(L"BUTTON",L"Cancel",WS_CHILD|WS_VISIBLE|WS_TABSTOP,dp(222),dp(85),dp(85),dp(28),d,(HMENU)IDCANCEL,nullptr,nullptr);
 EnableWindow(window,FALSE);ShowWindow(d,SW_SHOW);SetFocus(e);SendMessageW(e,EM_SETSEL,0,-1);bool ok=false;MSG m{};while(GetMessageW(&m,nullptr,0,0)>0){if((m.message==WM_APP+98&&m.wParam==IDOK)||(m.message==WM_KEYDOWN&&m.wParam==VK_RETURN)){GetWindowTextW(e,text,9);auto*p=text[0]==L'#'?text+1:text;bool valid=wcslen(p)==6;for(auto*q=p;*q;q++)valid=valid&&iswxdigit(*q);if(valid){color=wcstoul(p,nullptr,16);ok=true;break;}MessageBeep(MB_ICONWARNING);continue;}if((m.message==WM_APP+98&&m.wParam==IDCANCEL)||(m.message==WM_KEYDOWN&&m.wParam==VK_ESCAPE))break;if(!IsDialogMessageW(d,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
 EnableWindow(window,TRUE);DestroyWindow(d);SetForegroundWindow(window);SetFocus(window);return ok;
}
bool HoshiAction(int id){
 if(id>=1000&&id<=1005){CloseDropdown(true);const int newSlot=id-1000,oldSlot=ActiveNavSlot();if(newSlot!=oldSlot)MotionStartStageTransition(newSlot>=oldSlot?1.f:-1.f,false);page=newSlot;if(page==2)hardwareView=false;moonPage=page==3;hover=focus=-1;scrollX=scrollY=0;Layout();UpdateEdits();ScheduleUiRepaint(true,true);return true;}
 if(id==1009){CloseDropdown(true);const int oldSlot=ActiveNavSlot();if(oldSlot!=6)MotionStartStageTransition(1.f,false);page=6;moonPage=false;hover=focus=-1;scrollX=scrollY=0;Layout();UpdateEdits();ScheduleUiRepaint(true,true);return true;}
 if(id==1006)return HoshiAction(1104);if(id==1007||id==1008)return HoshiAction(1005);
 if(id>=1020&&id<=1022){HoshiAction(1002);Activate(15+id-1020);return true;}
 if(id==1030){std::wstring info=L"HOSHIZORA · protocol v7\r\n"+std::wstring(offlineMode?L"Offline (IPC disabled)":connected?L"Last transport connected":L"Transport unavailable")+L"\r\n"+status+L"\r\n"+evidence.Label()+L"\r\n"+evidence.message+L"\r\nOptical validation: not confirmed by this GUI.\r\n";if(OpenClipboard(window)){EmptyClipboard();auto mem=GlobalAlloc(GMEM_MOVEABLE,(info.size()+1)*sizeof(wchar_t));if(mem){void*dest=GlobalLock(mem);if(dest){memcpy(dest,info.c_str(),(info.size()+1)*sizeof(wchar_t));GlobalUnlock(mem);if(!SetClipboardData(CF_UNICODETEXT,mem))GlobalFree(mem);}else GlobalFree(mem);}CloseClipboard();status=L"Diagnostics copied; device serial numbers excluded.";}ScheduleUiRepaint(true,true);return true;}
 if(id>=1100&&id<=1103){appearance.theme=id-1100;appearance.focus=id==1103;AppearanceChanged();return true;}
 if(id>=1140&&id<=1145){appearance.accentMode=1;appearance.palette=id-1140;AppearanceChanged();return true;}
 switch(id){
 case 1104:appearance.focus=!hoshi::Focus(appearance);if(appearance.theme==3&&!appearance.focus)appearance.theme=0;break;
 case 1105:appearance.reduceMotion=!appearance.reduceMotion;if(appearance.reduceMotion)MotionSnapAll();break;
 case 1106:{if(selfTest)return true;wchar_t path[32768]{};OPENFILENAMEW f{};f.lStructSize=sizeof(f);f.hwndOwner=window;f.lpstrFilter=L"PNG and JPEG\0*.png;*.jpg;*.jpeg\0\0";f.lpstrFile=path;f.nMaxFile=32768;f.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;f.lpstrTitle=L"Import a private wallpaper";if(GetOpenFileNameW(&f))appearanceStore.Import(path,appearance,appearanceMessage);break;}
 case 1107:appearance.wallpaper.clear();appearance.source.clear();break;
 case 1108:case 1109:appearance.fit=id-1108;break;
 case 1110:case 1111:case 1112:{const bool wasDirty=appearanceDirty;appearance.blur=id-1110;hoshi::Normalize(appearance);const bool nowDirty=appearance!=savedAppearance;AppearanceChanged(true,wasDirty!=nowDirty);return true;}
 case 1113:appearance.accentMode=0;break;
 case 1115:if(!selfTest&&HexPrompt(appearance.customAccent))appearance.accentMode=2;break;
 case 1116:if(!selfTest&&appearanceStore.Save(appearance,appearanceMessage))savedAppearance=appearance;break;
 case 1117:appearance=savedAppearance;appearanceMessage=L"Appearance draft undone. RGB draft unchanged.";break;
 case 1118:appearance={};appearanceMessage=L"Default appearance preview. Apply appearance to save.";break;
 default:return false;}
 AppearanceChanged();return true;
}
bool HoshiDrag(int id,float x){
 const RectF in=StageInner();const float lw=(in.Width-12.f)*.49f,rx=in.X+lw+12.f,rw=in.GetRight()-rx;
 const float halfLw=(lw-42.f)/2.f;
 int* value=nullptr;float origin=in.X+16.f,width=lw-32.f;int lo=0,hi=100;
 switch(id){
 case 1120:value=&appearance.dim;hi=90;break;
 case 1121:value=&appearance.opacity;origin=rx+16.f;width=rw-32.f;lo=70;break;
 case 1122:value=&appearance.focalX;origin=in.X+16.f;width=halfLw;break;
 case 1123:value=&appearance.focalY;origin=in.X+26.f+halfLw;width=halfLw;break;
 default:return false;}
 const int next=SliderValueAt(x,origin,width,lo,hi);
 if(*value!=next){
  const bool wasDirty=appearanceDirty;
  *value=next;
  hoshi::Normalize(appearance);
  const bool nowDirty=appearance!=savedAppearance;
  const bool needsChrome=(id==1121)||(wasDirty!=nowDirty);
  AppearanceChanged(true,needsChrome);
 }
 return true;
}
bool HoshiArrow(int id,int delta){int*value=nullptr;int lo=0,hi=100;switch(id){case 1120:value=&appearance.dim;hi=90;break;case 1121:value=&appearance.opacity;lo=70;break;case 1122:value=&appearance.focalX;break;case 1123:value=&appearance.focalY;break;default:return false;}
 const int next=std::clamp(*value+delta,lo,hi);
 if(*value!=next){
  const bool wasDirty=appearanceDirty;
  *value=next;
  hoshi::Normalize(appearance);
  const bool nowDirty=appearance!=savedAppearance;
  const bool needsChrome=(id==1121)||(wasDirty!=nowDirty);
  AppearanceChanged(true,needsChrome);
 }
 return true;
}
