#pragma once
#include "application_foundation.h"
#include <commctrl.h>

namespace hoshizora::foundation {
// An ordinary native window with five steps. No installer or write command is
// reachable here. Only an explicit Live selection can request service Status.
inline std::wstring WrapPath(const std::wstring& path){
    std::wstring out;size_t column=0;for(wchar_t c:path){out+=c;++column;if(column>=58&&(c==L'\\'||c==L'/')){out+=L"\r\n";column=0;}}return out;
}
struct FirstRunWindow {
    HWND window{},parent{},title{},body{},preview{},live{},back{},next{},cancel{};
    HFONT font{},heading{};HBRUSH background{};int step=0;UINT dpi=96;
    bool done=false,finished=false,previewLocked=false;ControlMode selected=ControlMode::Preview;
    ServiceInspection service{};LiveReadiness readiness{};SessionStore* store=nullptr;
    std::wstring message;
    int Px(int v)const{return MulDiv(v,static_cast<int>(dpi),96);}
    void Layout() {
        RECT r{};GetClientRect(window,&r);int width=r.right,height=r.bottom;
        auto place=[&](HWND h,int x,int y,int w,int ht){MoveWindow(h,Px(x),Px(y),w<0?width-Px(x-w):Px(w),Px(ht),TRUE);};
        place(title,28,30,-28,42);place(body,28,92,-28,step==3?170:260);
        place(preview,28,284,-28,34);place(live,28,326,-28,34);
        MoveWindow(back,width-Px(328),height-Px(58),Px(88),Px(34),TRUE);MoveWindow(next,width-Px(230),height-Px(58),Px(100),Px(34),TRUE);MoveWindow(cancel,width-Px(120),height-Px(58),Px(92),Px(34),TRUE);
    }
    void Refresh() {
        static const wchar_t* titles[]={L"Welcome to HOSHIZORA",L"Your Windows environment",L"Lighting service",L"Check your connection",L"Your universe is ready"};
        SetWindowTextW(title,titles[step]);
        std::wstring text;
        if(step==0)text=L"One Universe. Every Light.\r\n\r\nA native lighting workspace for your devices and your personal sky.\r\n\r\nChoose how you want to use HOSHIZORA. Start in Preview to explore the app.";
        if(step==1){SYSTEM_INFO info{};GetNativeSystemInfo(&info);text=L"Native Windows application  -  x64\r\nDisplay scale: "+std::to_wstring(dpi*100/96)+L"%\r\nConfiguration: "+WrapPath(store->Root())+L"\r\n\r\nNo hardware driver or RGB device is required to open Preview. No USB scan, audio capture or hardware command runs during setup.";}
        if(step==2)text=service.description+L"\r\n\r\nThe lighting service keeps your lights active when the app is closed.\r\n\r\nStart with Windows applies to this service. The control center opens only when you launch it.";
        if(step==3)text=previewLocked?L"This application was launched with --offline. Preview is locked for this session: no IPC request or hardware write can be sent.\r\n\r\nClose the app and launch normally to choose Live control.":selected==ControlMode::Live&&readiness.allowed?L"Live controls are ready for this session. This check only read service status; it sent no lighting command. The devices remain unchanged until you choose Apply lighting.\r\n\r\n"+message:L"Preview edits a simulated workspace without IPC or hardware writes. Choose Enable Live controls to check service readiness. If the background service is running without scanned devices yet, you can still click Rescan devices or Connect hub after setup.\r\n\r\n"+message;
        if(step==3&&BetaSafe)text=L"Beta Safe keeps the normal workspace in Preview and blocks production service activation. Lighting Studio offers explicit production sessions for selected controllers. Binding-only never authorizes color changes. Fan/PWM, firmware, boot-memory and topology changes remain excluded.\r\n\r\nAfter setup, Diagnostics offers an explicit asynchronous read-only connection check. That check cannot authorize Live control.";
        if(step==4)text=selected==ControlMode::Live&&readiness.allowed?L"HOSHIZORA will open with Live controls enabled for this session. No LED command has been sent. Lighting changes only when you choose Apply lighting. The next launch starts in Preview and asks for a fresh readiness check.\r\n\r\nSelect Finish to save setup and open HOSHIZORA.":L"HOSHIZORA will open in Preview. Explore and edit without changing your device lighting.\r\n\r\nTo control devices, return to Diagnostics and choose Enable Live (status only). Readiness is checked again before commands are enabled.\r\n\r\nSelect Finish to save your setup preference and open HOSHIZORA.";
        if(step==4&&BetaSafe)text=L"HOSHIZORA will open in Preview. Explore and edit without changing device lighting.\r\n\r\nGeneral Live control and service activation are disabled. Lighting Studio requires explicit session scope before binding or color commands. Stop, OFF, host replay and Release are separate. Start with Windows refers to the background service only; this setup does not change its startup policy.\r\n\r\nSelect Finish to save your setup preference.";
        SetWindowTextW(body,text.c_str());ShowWindow(preview,step==3?SW_SHOW:SW_HIDE);ShowWindow(live,step==3?SW_SHOW:SW_HIDE);
        SendMessageW(preview,BM_SETCHECK,selected==ControlMode::Preview?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(live,BM_SETCHECK,selected==ControlMode::Live?BST_CHECKED:BST_UNCHECKED,0);
        EnableWindow(live,!previewLocked&&!BetaSafe);
        EnableWindow(back,step>0);SetWindowTextW(next,step==4?L"Finish":L"Next");Layout();InvalidateRect(window,nullptr,TRUE);
    }
    static LRESULT CALLBACK Proc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
        auto* self=reinterpret_cast<FirstRunWindow*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE){self=static_cast<FirstRunWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);self->window=h;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self)return DefWindowProcW(h,msg,wp,lp);
        switch(msg){
        case WM_CREATE:{
            self->dpi=GetDpiForWindow(h);self->background=CreateSolidBrush(RGB(14,20,36));
            self->font=CreateFontW(-self->Px(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
            self->heading=CreateFontW(-self->Px(25),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
            auto child=[&](const wchar_t* cls,const wchar_t* text,int id,DWORD style){HWND c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,h,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(self->font),TRUE);return c;};
            self->title=child(L"STATIC",L"",0,0);SendMessageW(self->title,WM_SETFONT,reinterpret_cast<WPARAM>(self->heading),TRUE);self->body=child(L"STATIC",L"",0,0);
            self->preview=child(L"BUTTON",L"Preview  -  no service or hardware requests",103,BS_AUTORADIOBUTTON|WS_TABSTOP|WS_GROUP);
            self->live=child(L"BUTTON",L"Enable Live controls  -  read-only readiness check",104,BS_AUTORADIOBUTTON|WS_TABSTOP);
            self->back=child(L"BUTTON",L"Back",100,BS_PUSHBUTTON|WS_TABSTOP|WS_GROUP);self->next=child(L"BUTTON",L"Next",101,BS_DEFPUSHBUTTON|WS_TABSTOP);self->cancel=child(L"BUTTON",L"Cancel",102,BS_PUSHBUTTON|WS_TABSTOP);self->Refresh();return 0;}
        case WM_COMMAND:
            switch(LOWORD(wp)){
            case 100:if(self->step>0)--self->step;self->Refresh();return 0;
            case 101:
                if(self->step==4){SessionSettings settings{true,BetaSafe?ControlMode::Preview:self->selected};std::wstring note;if(!self->store->Save(settings,note))MessageBoxW(h,note.c_str(),L"Session preference",MB_OK|MB_ICONINFORMATION);self->finished=true;DestroyWindow(h);return 0;}
                ++self->step;if(self->step==2)self->service=InspectService();self->Refresh();return 0;
            case 102:DestroyWindow(h);return 0;
            case 103:self->selected=ControlMode::Preview;self->readiness={};self->message=L"Preview: no IPC or hardware writes.";self->Refresh();return 0;
            case 104:
                if(self->previewLocked||BetaSafe){self->selected=ControlMode::Preview;self->readiness={};self->Refresh();return 0;}
                self->service=InspectService();SetCursor(LoadCursorW(nullptr,IDC_WAIT));self->readiness=ProbeLive(self->service,true);SetCursor(LoadCursorW(nullptr,IDC_ARROW));
                self->selected=self->readiness.allowed?ControlMode::Live:ControlMode::Preview;self->message=self->readiness.message;self->Refresh();return 0;
            }break;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:SetTextColor(reinterpret_cast<HDC>(wp),RGB(232,239,255));SetBkColor(reinterpret_cast<HDC>(wp),RGB(14,20,36));return reinterpret_cast<LRESULT>(self->background);
        case WM_ERASEBKGND:{RECT r{};GetClientRect(h,&r);FillRect(reinterpret_cast<HDC>(wp),&r,self->background);return 1;}
        case WM_SIZE:self->Layout();return 0;
        case WM_CLOSE:DestroyWindow(h);return 0;
        case WM_DESTROY:self->done=true;return 0;
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
};
inline bool RunFirstRun(HINSTANCE instance,SessionStore& store,ControlMode& mode,LiveReadiness& readiness,HWND parent=nullptr,bool previewLocked=false) {
    WNDCLASSEXW cls{};cls.cbSize=sizeof(cls);cls.hInstance=instance;cls.lpszClassName=L"HoshizoraFirstRunWindow";cls.lpfnWndProc=FirstRunWindow::Proc;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));RegisterClassExW(&cls);
    FirstRunWindow wizard;wizard.store=&store;wizard.parent=parent;wizard.previewLocked=previewLocked;UINT dpi=GetDpiForSystem();RECT rect{0,0,MulDiv(690,dpi,96),MulDiv(470,dpi,96)};AdjustWindowRectExForDpi(&rect,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE,0,dpi);
    if(parent)EnableWindow(parent,FALSE);
    HWND window=CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"HOSHIZORA Beta 12  -  First run",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,(GetSystemMetrics(SM_CXSCREEN)-(rect.right-rect.left))/2,(GetSystemMetrics(SM_CYSCREEN)-(rect.bottom-rect.top))/2,rect.right-rect.left,rect.bottom-rect.top,parent,nullptr,instance,&wizard);
    if(window){ShowWindow(window,SW_SHOWNORMAL);ShowWindow(window,SW_SHOW);SetFocus(wizard.next);MSG msg{};while(!wizard.done){BOOL result=GetMessageW(&msg,nullptr,0,0);if(result<=0){if(result==0)PostQuitMessage(static_cast<int>(msg.wParam));break;}if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}if(IsWindow(window))DestroyWindow(window);}
    if(parent){EnableWindow(parent,TRUE);SetForegroundWindow(parent);}if(wizard.font)DeleteObject(wizard.font);if(wizard.heading)DeleteObject(wizard.heading);if(wizard.background)DeleteObject(wizard.background);
    mode=wizard.selected;readiness=wizard.readiness;return wizard.finished;
}
} // namespace hoshizora::foundation
