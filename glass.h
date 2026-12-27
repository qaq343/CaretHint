#pragma once
#include <math.h>
#include "motion.h"

namespace hint {
// 浮窗尺寸均以 100% 系统缩放为基准。调整后运行 build.cmd 重新编译。
struct BadgeStyle {
    static constexpr int width=50;
    static constexpr int height=26;
    static constexpr int fontSize=13;
    static constexpr int caretGap=8;
};
static_assert(BadgeStyle::width>=BadgeStyle::height && BadgeStyle::height>=BadgeStyle::fontSize+6);
inline int scale(int n,UINT dpi){return MulDiv(n,(int)dpi,96);}
inline HBITMAP canvas(int w,int h,DWORD** bits){
    BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=w; bi.bmiHeader.biHeight=-h;
    bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32;
    return CreateDIBSection(nullptr,&bi,DIB_RGB_COLORS,(void**)bits,nullptr,0);
}
struct Color {
    double r,g,b;
    Color operator+(Color c) const{return {r+c.r,g+c.g,b+c.b};}
    Color operator*(double k) const{return {r*k,g*k,b*k};}
};
inline Color mix(Color a,Color b,double k){k=unit(k);return a*(1-k)+b*k;}
constexpr Color white={255,255,255};
inline double sq(double x){return x*x;}
inline double spot(double x,double y){double q=x*x+y*y;return q>10?0:exp(-q);}
struct Pixel {
    Color rgb{}; double alpha=0;
    void layer(Color c,double a){
        a=unit(a);
        rgb=rgb*(1-a)+c*a;alpha+=a*(1-alpha);
    }
    DWORD argb(double k) const{
        return DWORD(alpha*k*255+.5)<<24 | DWORD(rgb.r*k+.5)<<16 |
               DWORD(rgb.g*k+.5)<<8 | DWORD(rgb.b*k+.5);
    }
};

// Each glyph is rasterized only once per size. Taking the ink bounds of the
// mask keeps the labels optically centered as the label changes.
struct Ink {
    HBITMAP map=nullptr; DWORD* bits=nullptr;
    int w=0,h=0; double cx=0,cy=0;
    void clear(){if(map)DeleteObject(map);map=nullptr;bits=nullptr;}
    bool build(int i,UINT dpi){
        const auto label=modeLabel(static_cast<Mode>(i+1));
        w=scale(BadgeStyle::width*3,dpi);h=scale(BadgeStyle::height*3,dpi);
        map=canvas(w,h,&bits);
        HDC dc=CreateCompatibleDC(nullptr);
        HFONT font=CreateFontW(-scale(BadgeStyle::fontSize*3,dpi),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            0,0,ANTIALIASED_QUALITY,0,L"Microsoft YaHei UI");
        bool ok=false;
        if(map && dc && font){
            auto old=SelectObject(dc,map), oldFont=SelectObject(dc,font);
            PatBlt(dc,0,0,w,h,BLACKNESS);
            SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
            RECT box{0,0,w,h};
            DrawTextW(dc,label,-1,&box,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
            GdiFlush();
            SelectObject(dc,oldFont);SelectObject(dc,old);
            int x0=w,y0=h,x1=0,y1=0;
            for(int y=0;y<h;y++)for(int x=0;x<w;x++)if((bits[y*w+x]&255)>48){
                if(x<x0)x0=x;if(x>x1)x1=x;if(y<y0)y0=y;if(y>y1)y1=y;
            }
            cx=(x0+x1)*.5; cy=(y0+y1)*.5; ok=x1>=x0;
        }
        if(font)DeleteObject(font);if(dc)DeleteDC(dc);
        return ok;
    }
    double get(double x,double y) const{
        int a=(int)floor(cx+x*3+.5),b=(int)floor(cy+y*3+.5);
        if(a<1||b<1||a>=w-1||b>=h-1)return 0;
        int sum=0;
        for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)
            sum+=bits[(b+j)*w+a+i]&255;
        return sum/2295.;
    }
};
struct Glass {
    HDC dc=nullptr;
    HBITMAP map=nullptr;
    HGDIOBJ original=nullptr;
    DWORD* bits=nullptr;
    int w=0,h=0;
    UINT dpi=0;
    static constexpr int width=BadgeStyle::width,height=BadgeStyle::height;
    Ink ink[3];
    Glass()=default;
    Glass(const Glass&)=delete;
    Glass& operator=(const Glass&)=delete;
    ~Glass(){clear();}
    void clear(){
        if(dc && original)SelectObject(dc,original);
        if(dc)DeleteDC(dc);if(map)DeleteObject(map);
        for(auto& i:ink)i.clear();
        dc=nullptr;map=nullptr;bits=nullptr;original=nullptr;dpi=0;
    }
    bool prepare(UINT d){
        if(dpi==d && dc)return true;
        clear();
        w=scale(width+22,d);h=scale(height+22,d);
        dc=CreateCompatibleDC(nullptr);
        map=canvas(w,h,&bits);
        if(!map||!dc){clear();return false;}
        original=SelectObject(dc,map);
        for(int i=0;i<3;i++)if(!ink[i].build(i,d)){clear();return false;}
        dpi=d;return true;
    }
    void draw(const Pose& p,bool){
        if(!p.opacity || p.mode==Mode::Unknown){ZeroMemory(bits,w*h*sizeof(DWORD));return;}
        const double d=dpi/96., halfH=height*.5;
        const double halfW=width*.5;
        const double aa=d;
        // A continuous curve joins the quiet, flat center to each corner.
        // All light and shadow terms are analytic: no desktop pixels are read.
        const double span=halfW-halfH;
        for(int iy=0;iy<h;iy++)for(int ix=0;ix<w;ix++){
            const double x=(ix+.5-w*.5)/d;
            const double y=(iy+.5-h*.5)/d;
            const double u=x/halfW,v=y/halfH;
            const double q=fmax(0.,fabs(x)-span);
            auto curve=[q,halfH](double dy){
                // Blend a circle and a fourth-order superellipse.
                double a=q*q,b=dy*dy;
                return halfH-.48*sqrt(a+b)-.52*sqrt(sqrt(a*a+b*b));
            };
            double edge=curve(y);
            double coverage=unit(.5+edge*aa);
            Pixel pix;
            double drop=fmax(0.,-curve(y-2.0));
            if(drop<10)pix.layer({21,26,42},.069*exp(-.051*drop*drop)+.030*exp(-.61*drop*drop));
            // A hairline for separation on white, and two grazing reflections
            // on opposite sides of the transparent lip.
            double outer=unit(.5+(edge+.53)*aa);
            pix.layer({27,30,44},.115*outer*(1-coverage));
            if(coverage>0){
                double light=unit(.52-.35*v-.22*u);
                double bevel=exp(-sq((edge-.45)/.63));
                double reflection=exp(-sq((edge-1.26)/1.28));
                Color body=mix({238,241,245},{255,255,255},light);
                body=mix(body,{202,213,233},reflection*(.12+.08*u));
                body=mix(body,white,spot((u-.57)/.52,(v-.87)/.14)*.52);
                pix.layer(body,coverage*(.66+.12*light));
                double shine=unit(.18+.86*light+.80*spot((u-.8)/.44,(v-.65)/.62));
                pix.layer(white,coverage*bevel*shine);
                double mask=ink[int(p.mode)-1].get(x*d,y*d);
                pix.layer({25,26,30},unit(mask*1.08)*coverage);
            }
            bits[iy*w+ix]=pix.argb(unit(p.opacity));
        }
    }
};
}

