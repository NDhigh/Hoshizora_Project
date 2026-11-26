// Small native numeric editor; no helper process and no browser runtime.
bool NumberPrompt(const wchar_t*title,int&value,int minimum,int maximum){
 static const wchar_t*name=L"LumaNumberPrompt";static bool registered=false;
 if(!registered){WNDCLASSW c{};c.lpfnWndProc=[](HWND h,UINT m,WPARAM w,LPARAM l)->LRESULT{if(m==WM_COMMAND){PostMessageW(h,WM_APP+99,LOWORD(w),0);return 0;}if(m==WM_CLOSE){PostMessageW(h,WM_APP+99,IDCANCEL,0);return 0;}return DefWindowProcW(h,m,w,l);};c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=name;c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);registered=RegisterClassW(&c)!=0;}
 RECT r{};GetWindowRect(window,&r);HWND dlg=CreateWindowExW(WS_EX_DLGMODALFRAME,name,title,WS_CAPTION|WS_SYSMENU|WS_POPUP,r.left+160,r.top+200,340,165,window,nullptr,GetModuleHandleW(nullptr),nullptr);if(!dlg)return false;
 std::wstring range=L"Value: "+std::to_wstring(minimum)+L" – "+std::to_wstring(maximum);
 CreateWindowW(L"STATIC",range.c_str(),WS_CHILD|WS_VISIBLE,18,12,290,22,dlg,nullptr,nullptr,nullptr);
 HWND edit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",std::to_wstring(value).c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_NUMBER|ES_AUTOHSCROLL,18,40,290,25,dlg,(HMENU)100,nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"OK",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,126,83,85,28,dlg,(HMENU)IDOK,nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Cancel",WS_CHILD|WS_VISIBLE|WS_TABSTOP,223,83,85,28,dlg,(HMENU)IDCANCEL,nullptr,nullptr);
 EnableWindow(window,FALSE);ShowWindow(dlg,SW_SHOW);SetFocus(edit);SendMessageW(edit,EM_SETSEL,0,-1);bool ok=false;MSG m{};
 while(IsWindow(dlg)&&GetMessageW(&m,nullptr,0,0)>0){bool accept=(m.message==WM_APP+99&&m.wParam==IDOK)||(m.message==WM_KEYDOWN&&m.wParam==VK_RETURN);
  if(accept){wchar_t text[20]{};GetWindowTextW(edit,text,20);wchar_t*end=nullptr;long n=wcstol(text,&end,10);if(text[0]&&end&&!*end&&n>=minimum&&n<=maximum){value=static_cast<int>(n);ok=true;break;}MessageBeep(MB_ICONWARNING);continue;}
  if((m.message==WM_APP+99&&m.wParam==IDCANCEL)||(m.message==WM_KEYDOWN&&m.wParam==VK_ESCAPE))break;
  if(!IsDialogMessageW(dlg,&m)){TranslateMessage(&m);DispatchMessageW(&m);}
 }
 EnableWindow(window,TRUE);if(IsWindow(dlg))DestroyWindow(dlg);SetForegroundWindow(window);SetFocus(window);return ok;
}
