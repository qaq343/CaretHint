#pragma once
#include "logic.h"

namespace hint {
inline double unit(double x){return x<0?0:x>1?1:x;}
inline double lerp(double a,double b,double t){return a+(b-a)*t;}
inline double smooth(double x){x=unit(x);return x*x*(3-2*x);}
// Only opacity changes. A mode change updates the label immediately.
struct Pose {
    Mode mode=Mode::Unknown;
    double opacity=0;
    static Pose solid(Mode m){return {m,m==Mode::Unknown?0.:1.};}
};
struct Motion {
    Mode mode=Mode::Unknown;
    double from=0,to=0;
    Time start=0;
    unsigned duration=0;
    bool running(Time t) const {return duration && t-start<duration;}
    Pose sample(Time t) const {
        return {mode,running(t)?lerp(from,to,smooth(double(t-start)/duration)):to};
    }
    void show(Mode next,Time t,bool animate){
        mode=next;
        if(animate && to==1)return;
        from=sample(t).opacity;
        to=1; start=t;
        duration=animate?unsigned(120*(1-from)):0;
    }
    void dismiss(Time t,bool animate){
        from=sample(t).opacity;
        to=0; start=t;
        duration=animate?unsigned(80*from):0;
    }
};
}
