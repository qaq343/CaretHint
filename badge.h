#pragma once
#include "glass.h"

namespace hint {
constexpr UINT_PTR FRAME=3;
inline Time animationTime(){
    LARGE_INTEGER n,f;
    QueryPerformanceCounter(&n);QueryPerformanceFrequency(&f);
    return Time(n.QuadPart/f.QuadPart)*1000+Time(n.QuadPart%f.QuadPart)*1000/f.QuadPart;
}
inline bool canAnimate(bool enabled){
    BOOL play=TRUE;
    if(!enabled)return false;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&play,0);
    return play!=FALSE;
}
struct Badge {
    Motion motion{};
    Glass surface;
    POINT goal{};
    bool above=true,attached=false,leaving=false;
    Mode mode=Mode::Unknown;
    void reset(HWND wnd){
        KillTimer(wnd,FRAME);
        if(attached)ShowWindow(wnd,SW_HIDE);
        attached=false;leaving=false;motion={};mode=Mode::Unknown;
    }
    bool paint(HWND wnd,Time t){
        if(mode==Mode::Unknown)return false;
        bool more=motion.running(t);
        if(leaving && !motion.running(t)){reset(wnd);return false;}
        Pose p=motion.sample(t);
        surface.draw(p,above);
        POINT at=goal,zero{};
        SIZE size{surface.w,surface.h};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if(!UpdateLayeredWindow(wnd,nullptr,&at,&size,surface.dc,&zero,0,&blend,ULW_ALPHA)){
            reset(wnd);return false;
        }
        if(!attached || !IsWindowVisible(wnd)){
            SetWindowPos(wnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER);
            attached=true;
        }
        if(!more)KillTimer(wnd,FRAME);
        return true;
    }
    bool startFrames(HWND wnd,Time t){
        if(motion.running(t)){
            if(!SetTimer(wnd,FRAME,12,nullptr))t+=300;
        }
        return paint(wnd,t);
    }
    void dismiss(HWND wnd,bool animate){
        if(!attached || !canAnimate(animate)){reset(wnd);return;}
        if(leaving)return;
        Time t=animationTime();
        motion.dismiss(t,true);
        leaving=true;
        startFrames(wnd,t);
    }
    bool present(HWND wnd,RECT r,Mode next,bool preferAbove,UINT dpi,bool animate){
        if(surface.dpi!=dpi)reset(wnd);
        if(!surface.prepare(dpi))return false;
        MONITORINFO mi{sizeof(mi)};
        if(!GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi))return false;
        int w=scale(Glass::width,dpi),h=scale(Glass::height,dpi);
        auto b=mi.rcWork;
        Pos pos=position({r.left,r.top,r.right,r.bottom},{b.left,b.top,b.right,b.bottom},
                         w,h,scale(BadgeStyle::caretGap,dpi),preferAbove);
        POINT dest{pos.x-(surface.w-w)/2,pos.y-(surface.h-h)/2};
        bool up=pos.y<r.top,play=canAnimate(animate);
        Time t=animationTime();
        goal=dest;
        if(!attached || leaving || mode!=next)motion.show(next,t,play);
        mode=next;above=up;leaving=false;
        return startFrames(wnd,t);
    }
};
}
