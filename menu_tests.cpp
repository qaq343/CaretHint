#define CARET_TEST
#include "main.cpp"
int main(){
    using namespace hint;
    for(int v=0;v<2;v++){
        session.paused=v;
        if(wcscmp(trayData().szTip,L"CaretHint"))return 1;
        HMENU menu=makeMenu(v);
        if(!menu || GetMenuItemCount(menu)!=7)return 2;
        const wchar_t* expected[]={v?L"恢复提示":L"暂停提示",L"",L"过渡动画",L"显示在光标上方",L"开机自动启动",L"",L"退出"};
        for(int i=0;i<7;i++){
            wchar_t label[64]{};
            GetMenuStringW(menu,i,label,64,MF_BYPOSITION);
            if(wcscmp(label,expected[i]))return 3;
        }
        if(!!(GetMenuState(menu,6,MF_BYCOMMAND)&MF_CHECKED)!=v)return 4;
        DestroyMenu(menu);
    }
    puts("Tray name and native menu checked in both states.");
    Glass g;
    const UINT scales[]={96,120,144,168,192,240,288};
    for(auto dpi:scales){
        if(!g.prepare(dpi))return 5;
        for(int i=1;i<=3;i++){
            g.draw(Pose::solid(Mode(i)),true);
            int ink=0;
            for(int y=0;y<g.h;y++)for(int x=0;x<g.w;x++){
                DWORD pixel=g.bits[y*g.w+x];
                if((pixel>>24)>192 && (pixel&255)<125){
                    ink++;
                    if(abs(x-g.w/2)>scale(Glass::width/2-3,dpi) ||
                       abs(y-g.h/2)>scale(Glass::height/2-2,dpi))return 6;
                }
            }
            if(ink<12)return 7;
        }
    }
    puts("All 3 labels rendered with margins at 7 DPI settings.");
}
