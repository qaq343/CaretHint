#define UNICODE 1
#define _UNICODE
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <shellapi.h>
#include <ole2.h>
#include <stdio.h>
#include "badge.h"
#include "locate.h"
#include "windows_startup.h"

namespace hint {
constexpr UINT TRAY=WM_APP+1, RESULT=WM_APP+2;
constexpr UINT_PTR TIMER=1, WATCH=2;
HWND win;
HINSTANCE instance;
UINT recreated;
HICON icon;
Session session;
Badge badge;
Target target, moving;
Foreground<HWND> foreground;
HWND downTop=nullptr;
Mode lastMode=Mode::Unknown;
Location last{};
DWORD lastDpi=0;
bool isVisible=false,menuOpen=false, pressed=false, wasVisible=false;
bool above=true, animate=true;
wchar_t ini[MAX_PATH]{};
Time downAt=0, recentClick=0, moveAt=0;
POINT down{},click{};
bool useClick=false;
bool shiftHeld=false, shiftUsed=false, switching=false, ctrlHeld=false, winHeld=false, altHeld=false;
unsigned misses=0;
Time now(){return GetTickCount64();}

struct Query { unsigned generation; Target t; bool caps,clicked; POINT pt; };
struct Answer { Query q; Mode mode; Location loc; };
SRWLOCK lock=SRWLOCK_INIT;
Query pending{};
Answer completed{};
HANDLE wake;
DWORD WINAPI worker(void*) {
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    Com<IUIAutomation> u;
    CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
                     __uuidof(IUIAutomation),u.addr());
    while(WaitForSingleObject(wake,INFINITE)==WAIT_OBJECT_0) {
        AcquireSRWLockExclusive(&lock);
        Query q=pending;
        ReleaseSRWLockExclusive(&lock);
        if (!q.t.focus || current()!=q.t) continue;
        Mode mode=inputMode(q.t,q.caps);
        Location loc=locate(u.p,q.t,q.clicked,q.pt);
        AcquireSRWLockExclusive(&lock);
        completed={q,mode,loc};
        ReleaseSRWLockExclusive(&lock);
        PostMessageW(win,RESULT,0,0);
    }
    return 0;
}
void hide(bool ease=false){
    if(ease) badge.dismiss(win,animate);
    else badge.reset(win);
    isVisible=false;
    last={};
}
void stop(){
    session.cancel();
    hide();
    KillTimer(win,TIMER);
}
void schedule(unsigned delay) {SetTimer(win,TIMER,delay,nullptr);}
void showLater(int delay,bool byClick=false){
    if(session.dragging || session.paused || menuOpen) return;
    session.start();
    foreground.changed(GetForegroundWindow());
    target=current();
    useClick=byClick && target.focus && downTop==target.top;
    misses=0;
    schedule(delay);
}
bool syncForeground(){
    if(session.paused || menuOpen || session.dragging) return false;
    HWND top=GetForegroundWindow();
    if(!top || top==win){hide();return false;}
    if(!foreground.changed(top)) return false;
    hide();
    recentClick=0;
    showLater(60);
    return true;
}
void refresh(){
    if(!session.active()) return;
    ++session.generation;
    useClick=false;
    misses=0;
    schedule(35);
}
void tick(){
    Time t=now();
    if(session.dragging){
        if (!(GetAsyncKeyState(VK_LBUTTON)&0x8000) && t-moveAt>400 && current().focus) {
            session.endMove(current()==moving); pressed=false;
            if(session.active()) refresh(); else stop();
        }
        return;
    }
    if(pressed) {
        if(t-downAt>1000 && !(GetAsyncKeyState(VK_LBUTTON)&0x8000)) { pressed=false; stop(); }
        return;
    }
    if(syncForeground()) return;
    if(!session.active() || menuOpen){stop();return;}
    Target cur=current();
    if(cur!=target){
        hide();
        ++session.generation;
        useClick=false;
        misses=0;
        target=cur;
    }
    if(!target.focus){schedule(retryInterval(misses)); if(misses<15) ++misses; return;}
    Query q{session.generation,target,(GetKeyState(VK_CAPITAL)&1)!=0,useClick,click};
    AcquireSRWLockExclusive(&lock);
    pending=q;
    ReleaseSRWLockExclusive(&lock);
    SetEvent(wake);
    // Safety retry when a provider is slow or focus changes during the query.
    schedule(900);
}
void accept(Answer a){
    if(!session.accepts(a.q.generation) || pressed || menuOpen || a.q.t!=current()) return;
    if(a.loc.src==Source::None || a.mode==Mode::Unknown){
        hide();
        schedule(retryInterval(misses));
        if(misses<15) ++misses;
        return;
    }
    misses=0;
    schedule(isVisible ? 700 : 150);
    UINT dpi=GetDpiForWindow(a.q.t.top);
    if(dpi<72 || dpi>768) dpi=96;
    if(isVisible && IsWindowVisible(win) && lastMode==a.mode && lastDpi==dpi && EqualRect(&a.loc.rect,&last.rect)) return;
    last=a.loc;
    lastMode=a.mode;
    lastDpi=dpi;
    isVisible=badge.present(win,last.rect,lastMode,above,dpi,animate);
}

void typing(){
    foreground.changed(GetForegroundWindow());
    target=current();
    session.type();
    hide(true);
    if(!session.dragging && !pressed) KillTimer(win,TIMER);
}
bool held(int key){ return (GetAsyncKeyState(key)&0x8000)!=0; }
void keyboard(const RAWKEYBOARD& k){
    const UINT vk=k.VKey;
    bool up=(k.Flags & RI_KEY_BREAK)!=0;
    if(vk==255 || !vk || session.paused || menuOpen) return;
    if(vk==VK_SHIFT || vk==VK_LSHIFT || vk==VK_RSHIFT) {
        if(!up) {
            if(!shiftHeld) shiftUsed=false;
            shiftHeld=true;
        } else {
            if(shiftHeld && !shiftUsed) showLater(70);
            shiftHeld=false;
        }
        return;
    }
    if(vk==VK_CAPITAL) { if(up) showLater(48); return; }
    if(vk==VK_CONTROL || vk==VK_LCONTROL || vk==VK_RCONTROL){ctrlHeld=!up;return;}
    if(vk==VK_LWIN || vk==VK_RWIN){winHeld=!up;return;}
    if(vk==VK_MENU || vk==VK_LMENU || vk==VK_RMENU){altHeld=!up;return;}
    if(!up && ((ctrlHeld && (vk=='F' || vk=='L' || vk=='E' || vk=='K' || vk=='N' || vk=='T')) ||
        (altHeld && vk=='D') || (winHeld && (vk=='R'||vk=='S')) || vk==VK_F6 || vk==VK_F3)) {
        if(shiftHeld) shiftUsed=true;
        hide();
        showLater(140);
        return;
    }
    if(vk==VK_SPACE && ((!up && (ctrlHeld||winHeld)) || switching)) {
        switching=!up;
        if(up) showLater(110);
        return;
    }
    if(shiftHeld && !up) shiftUsed=true;
    if(vk==VK_TAB && !held(VK_MENU)){
        if(up) showLater(60);
        else stop();
        return;
    }
    if(up) return;
    if(vk==VK_ESCAPE){stop();return;}
    bool shortcut=(ctrlHeld || altHeld || winHeld) && !(ctrlHeld && altHeld);
    bool edit=vk==VK_BACK || vk==VK_DELETE || vk==VK_RETURN ||
        (ctrlHeld && (vk=='V' || vk=='X' || vk=='Z' || vk=='Y')) ||
        (shiftHeld && vk==VK_INSERT);
    bool printable=(vk>='0' && vk<='9') || (vk>='A' && vk<='Z') ||
        (vk>=VK_NUMPAD0 && vk<=VK_DIVIDE) || vk==VK_SPACE ||
        (vk>=VK_OEM_1 && vk<=VK_OEM_3) || (vk>=VK_OEM_4 && vk<=VK_OEM_8) ||
        vk==VK_OEM_102 || vk==VK_PACKET || vk==VK_PROCESSKEY;
    if(edit || (!shortcut && printable)) typing();
    else refresh();
}
void mouse(const RAWMOUSE& m) {
    USHORT f=m.usButtonFlags;
    if(session.paused || menuOpen) return;
    if(f&(RI_MOUSE_WHEEL|RI_MOUSE_HWHEEL)){refresh();return;}
    if(f&(RI_MOUSE_RIGHT_BUTTON_DOWN|RI_MOUSE_MIDDLE_BUTTON_DOWN)){
        stop();return;
    }
    if(f&RI_MOUSE_LEFT_BUTTON_DOWN){
        downAt=now();
        pressed=true;
        GetCursorPos(&down);
        downTop=GetAncestor(WindowFromPoint(down),GA_ROOT);
        wasVisible=isVisible;
        hide();
        SetTimer(win,TIMER,35,nullptr);
    }
    if((f&RI_MOUSE_LEFT_BUTTON_UP) && pressed){
        pressed=false;
        if(session.dragging) return;
        GetCursorPos(&click);
        if(labs(click.x-down.x)>GetSystemMetrics(SM_CXDRAG) ||
           labs(click.y-down.y)>GetSystemMetrics(SM_CYDRAG) || now()-downAt>850) {stop();return;}
        recentClick=now();
        showLater(55,downTop==GetForegroundWindow());
    }
}
void CALLBACK changed(HWINEVENTHOOK,DWORD ev,HWND h,LONG,LONG,DWORD,DWORD) {
    if(session.paused || menuOpen || !h || h==win) return;
    Time t=now();
    if(ev==EVENT_SYSTEM_MOVESIZESTART && h==GetForegroundWindow()){
        moving=target;
        moveAt=t;
        session.beginMove(isVisible || (pressed && wasVisible));
        hide();
        SetTimer(win,TIMER,60,nullptr);
    } else if(ev==EVENT_SYSTEM_MOVESIZEEND && session.dragging) {
        pressed=false;
        session.endMove(current()==moving);
        if(session.active()) {
            target=moving;
            refresh();
        } else stop();
    } else if(!session.dragging && (ev==EVENT_SYSTEM_FOREGROUND || ev==EVENT_OBJECT_FOCUS)) {
        if (GetAncestor(h,GA_ROOT)!=GetForegroundWindow()) return;
        if(syncForeground()) return;
        Target cur=current();
        if(cur!=target) hide();
        if(pressed || t-recentClick<200 || session.quiet) return;
        // Editing, composition, and suggestion lists may generate focus events
        // for the original HWND. Never treat those as a fresh request.
        if(cur!=target || !session.active() || !isVisible) showLater(80);
        else refresh();
    }
}

void settings(bool save){
    if(!ini[0]) return;
    auto option=[&](const wchar_t* key,int val){
        if (!save) return (int)GetPrivateProfileIntW(L"CaretHint",key,val,ini);
        wchar_t buf[20]{};
        swprintf(buf,20,L"%d",val);
        WritePrivateProfileStringW(L"CaretHint",key,buf,ini);
        return val;
    };
    above=!!option(L"Above",above);
    animate=!!option(L"Motion",animate);
}
NOTIFYICONDATAW trayData() {
    NOTIFYICONDATAW n{sizeof(n)};
    n.hWnd=win; n.uID=1; n.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    n.hIcon=icon; n.uCallbackMessage=TRAY;
    lstrcpyW(n.szTip,L"CaretHint");
    return n;
}
bool tray(DWORD op) {
    auto n=trayData();
    return Shell_NotifyIconW(op,&n)!=0;
}
HMENU makeMenu(bool autostart){
    HMENU m=CreatePopupMenu();
    auto add=[&](UINT id,const wchar_t* title,bool check=false){
        AppendMenuW(m,MF_STRING|(check?MF_CHECKED:0),id,title);
    };
    auto line=[&](){AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
    add(1,session.paused?L"恢复提示":L"暂停提示");
    line();
    add(5,L"过渡动画",animate);
    add(3,L"显示在光标上方",above);
    add(6,L"开机自动启动",autostart);
    line();
    add(9,L"退出");
    return m;
}
void menu(){
    if(menuOpen) return;
    menuOpen=true;
    ctrlHeld=winHeld=altHeld=pressed=shiftHeld=switching=session.dragging=false;
    stop();
    startup::Option startupOption;
    HMENU m=makeMenu(startupOption.checked());
    POINT pt{}; GetCursorPos(&pt);
    SetForegroundWindow(win);
    int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,pt.x,pt.y,0,win,nullptr);
    DestroyMenu(m);
    switch(id){
        case 1: session.paused=!session.paused; tray(NIM_MODIFY); break;
        case 3: above=!above; break;
        case 5: animate=!animate; break;
        case 6: startupOption.change(win); break;
        case 9: DestroyWindow(win);return;
    }
    if(id==3 || id==5) settings(true);
    PostMessageW(win,WM_NULL,0,0);
    menuOpen=false;
    if(!session.paused) showLater(100);
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_TIMER:
            if(wp==FRAME){
                if(badge.attached && current()!=target)hide();
                else if(!badge.paint(win,animationTime()))isVisible=false;
            }
            else if(wp==WATCH) syncForeground();
            else if(wp==TIMER) tick();
            return 0;
        case WM_INPUT:{
            RAWINPUT in{};
            UINT size=sizeof(in);
            if(GetRawInputData((HRAWINPUT)lp,RID_INPUT,&in,&size,sizeof(RAWINPUTHEADER))!=(UINT)-1){
                if(in.header.dwType==RIM_TYPEKEYBOARD) keyboard(in.data.keyboard);
                else if(in.header.dwType==RIM_TYPEMOUSE && in.data.mouse.usButtonFlags) mouse(in.data.mouse);
            }
            break;
        }
        case TRAY:
            if(wp==1 && (lp==WM_RBUTTONUP || lp==WM_LBUTTONUP || lp==WM_CONTEXTMENU)) menu();
            return 0;
        case RESULT:{
            AcquireSRWLockShared(&lock);
            Answer a=completed;
            ReleaseSRWLockShared(&lock);
            accept(a);return 0;
        }
        case WM_DISPLAYCHANGE: hide(); refresh(); return 0;
        case WM_DESTROY: badge.reset(h); tray(NIM_DELETE); PostQuitMessage(0);return 0;
    }
    if(recreated && msg==recreated){tray(NIM_ADD);return 0;}
    return DefWindowProcW(h,msg,wp,lp);
}
int run(HINSTANCE inst){
    HANDLE single=CreateMutexW(nullptr,FALSE,L"Local\\CaretHint.Win32.v1");
    if(single && GetLastError()==ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr,L"已有一个版本正在运行。请先右键任务栏的蓝色光标图标，选择退出，再打开新版。",L"CaretHint",MB_OK);
        return 0;
    }
    instance=inst;
    wchar_t path[MAX_PATH]{};
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);
    if(n && n<MAX_PATH-25){
        lstrcatW(path,L"\\CaretHint");
        CreateDirectoryW(path,nullptr);
        lstrcpyW(ini,path); lstrcatW(ini,L"\\settings.ini");
        settings(false);
    }
    icon=(HICON)LoadImageW(inst,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),
                           GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR);
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc; wc.hInstance=inst; wc.lpszClassName=L"CaretHint.Overlay";
    wc.hIcon=icon;
    if(!RegisterClassW(&wc)) return 1;
    win=CreateWindowExW(WS_EX_LAYERED|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT|WS_EX_TOPMOST,
        wc.lpszClassName,L"CaretHint",WS_POPUP,0,0,0,0,nullptr,nullptr,inst,nullptr);
    if(!win) return 2;
    recreated=RegisterWindowMessageW(L"TaskbarCreated");
    // Explorer normally runs at medium integrity. Accept only tray callbacks and shell restarts.
    ChangeWindowMessageFilterEx(win,TRAY,MSGFLT_ALLOW,nullptr);
    if(recreated)ChangeWindowMessageFilterEx(win,recreated,MSGFLT_ALLOW,nullptr);
    wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    HANDLE thread=wake?CreateThread(nullptr,0,worker,nullptr,0,nullptr):nullptr;
    RAWINPUTDEVICE devices[2]={{1,6,RIDEV_INPUTSINK,win},{1,2,RIDEV_INPUTSINK,win}};
    auto hook=[](DWORD lo,DWORD hi) {
        return SetWinEventHook(lo,hi,nullptr,changed,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    };
    if(!thread || !RegisterRawInputDevices(devices,2,sizeof(devices[0])) ||
       !hook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND) ||
       !hook(EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND) ||
       !hook(EVENT_OBJECT_FOCUS,EVENT_OBJECT_FOCUS) || !tray(NIM_ADD)) {
        MessageBoxW(nullptr,L"无法初始化输入事件或任务栏图标，请在桌面加载完成后重试。",L"CaretHint",MB_ICONERROR);
        return 3;
    }
    CloseHandle(thread);
    SetTimer(win,WATCH,320,nullptr);
    showLater(100);
    MSG m{};
    while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
    return 0;
}
}
#ifndef CARET_TEST
int WINAPI wWinMain(HINSTANCE i,HINSTANCE,LPWSTR args,int){
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int code=hint::run(i);
    if(SUCCEEDED(hr))CoUninitialize();
    return code;
}
#endif


