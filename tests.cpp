#include "motion.h"
#include "startup.h"
#include <stdio.h>
#include <wchar.h>
using namespace hint;
int checks=0;
#define CHECK(x) do { checks++; if (!(x)) {printf("FAIL line %d: %s\n",__LINE__,#x); return 1;} } while(false)
int main() {
    CHECK(wcscmp(modeLabel(Mode::Chinese),L"中文")==0);
    CHECK(wcscmp(modeLabel(Mode::Lower),L"abc")==0);
    CHECK(wcscmp(modeLabel(Mode::Upper),L"ABC")==0);
    CHECK(modeLabel(Mode::Unknown)[0]==0);
    CHECK(classify(false,true,false,true,true,1025)==Mode::Chinese);
    CHECK(classify(false,true,false,true,true,1024)==Mode::Lower);
    CHECK(classify(false,true,false,true,false,1)==Mode::Lower);
    CHECK(classify(false,true,true,true,true,1)==Mode::Upper);
    CHECK(classify(true,false,false,false,false,0)==Mode::Lower);
    CHECK(classify(true,false,true,false,false,0)==Mode::Upper);
    CHECK(classify(false,true,false,false,false,1)==Mode::Unknown);
    CHECK(classify(false,false,true,false,false,1)==Mode::Unknown);
    using namespace startup;
    struct TestEntry {
        wchar_t value[capacity]{};
        bool deny=false;
        State read(const wchar_t* wanted){return compare(*value?value:nullptr,wanted);}
        bool set(const wchar_t* line){if(deny)return false;wcscpy(value,line);return true;}
        bool remove(){if(deny)return false;value[0]=0;return true;}
    } test;
    wchar_t cmd[capacity]{};
    auto path=L"C:\\本地 软件\\CaretHint.exe";
    CHECK(command(path,cmd) && !wcscmp(cmd,L"\"C:\\本地 软件\\CaretHint.exe\""));
    CHECK(!command(L"",cmd) && !command(L"xxx\"bad",cmd));
    wchar_t longPath[300]{};
    wmemset(longPath,L'a',259);
    CHECK(!command(longPath,cmd));
    CHECK(test.read(cmd)==State::Off && !clearLegacy(test,State::Off,cmd));
    test.set(cmd);
    CHECK(test.read(cmd)==State::Here && !clearLegacy(test,State::Elsewhere,cmd));
    test.deny=true;
    CHECK(!clearLegacy(test,State::Here,cmd) && test.read(cmd)==State::Here);
    test.deny=false;
    CHECK(clearLegacy(test,State::Here,cmd) && test.read(cmd)==State::Off);
    test.set(L"\"D:\\Old\\CaretHint.exe\"");
    CHECK(test.read(cmd)==State::Elsewhere);
    CHECK(clearLegacy(test,State::Elsewhere,cmd));
    test.set(L"\"D:\\another.exe\"");
    CHECK(test.read(cmd)==State::Conflict && !clearLegacy(test,State::Conflict,cmd));
    CHECK(!clearLegacy(test,State::Here,cmd) && !wcscmp(test.value,L"\"D:\\another.exe\""));
    Session s;
    CHECK(!s.active());
    s.start();
    auto first=s.generation;
    CHECK(s.accepts(first));
    // No clock can expire an active session, even after many refresh cycles.
    for(unsigned i=0;i<10000;i++) if(!s.accepts(first)) return 1;
    CHECK(s.active());
    s.type();
    CHECK(!s.accepts(first) && !s.active() && s.quiet);
    s.start();
    CHECK(!s.accepts(first));
    CHECK(s.accepts(s.generation) && !s.quiet);
    s.beginMove(true);
    CHECK(!s.active());
    s.endMove(true);
    CHECK(s.active());
    s.beginMove(true); s.endMove(false);
    CHECK(!s.active());
    s.start();
    s.beginMove(true); s.type(); s.endMove(true);
    CHECK(!s.active());
    s.start(); s.beginMove(false); s.endMove(true);
    CHECK(!s.active());
    s.paused=true; s.start();
    CHECK(!s.active());
    s.paused=false;
    Foreground<int> windows;
    auto activate=[&](int h) {if(windows.changed(h)) s.start();};
    activate(101);
    CHECK(s.active());
    auto oldRequest=s.generation;
    s.type();
    activate(101);
    CHECK(!s.active());
    activate(0);
    CHECK(!s.active() && windows.top==101);
    activate(102);
    CHECK(s.active() && !s.accepts(oldRequest));
    auto second=s.generation;
    for(unsigned miss=0;miss<20;++miss) {
        if(!retryInterval(miss) || !s.accepts(second)) return 1;
    }
    CHECK(s.accepts(second));
    activate(101);
    CHECK(s.active() && !s.accepts(second));
    s.type(); s.start();
    CHECK(s.active() && !s.quiet);
    CHECK(validClickTarget(true,true,true,true));
    CHECK(!validClickTarget(true,true,true,false));
    CHECK(!validClickTarget(true,true,false,true));
    CHECK(!validClickTarget(true,false,true,true));
    CHECK(validClickTarget(false,false,true,true));
    CHECK(validClickTarget(false,true,true,true));
    Box work{-1920,-40,0,1040};
    Pos a=position({-1919,-38,-1918,-18},work,60,24,5,true);
    CHECK(a.x==-1920 && a.y==-13);
    Pos b=position({-2,1018,-1,1038},work,60,24,5,false);
    CHECK(b.x==-60 && b.y==989);
    Pos c=position({-500,170,-499,190},work,60,24,5,true);
    CHECK(c.x==-530 && c.y==141);
    Motion m;
    m.show(Mode::Chinese,0,true);
    CHECK(m.sample(0).opacity==0 && m.running(0));
    CHECK(m.sample(100).opacity>.8 && m.sample(100).opacity<1);
    CHECK(!m.running(215) && m.sample(215).opacity==1);
    CHECK(m.sample(600000).mode==Mode::Chinese && m.sample(600000).opacity==1);
    m.show(Mode::Lower,600001,true);
    CHECK(m.sample(600001).mode==Mode::Lower && !m.running(600001));
    CHECK(m.sample(600001).opacity==1);
    m.show(Mode::Upper,600115,true);
    CHECK(m.sample(600115).mode==Mode::Upper && !m.running(600115));
    CHECK(m.sample(600300).opacity==1);
    m.dismiss(600301,true);
    CHECK(m.sample(600321).opacity<1 && m.sample(600321).opacity>0);
    CHECK(m.sample(600386).opacity==0 && !m.running(600386));
    m.show(Mode::Lower,610000,false);
    CHECK(m.sample(610000).opacity==1 && !m.running(610000));
    m.dismiss(610010,false);
    CHECK(m.sample(610010).opacity==0);
    m.show(Mode::Chinese,610100,true);
    double before=m.sample(610132).opacity;
    m.show(Mode::Lower,610132,true);
    CHECK(m.sample(610132).mode==Mode::Lower && m.sample(610132).opacity==before);
    m.dismiss(610132,true);
    CHECK(m.sample(610132).opacity==before);
    CHECK(!m.running(610218) && m.sample(610218).opacity==0);
    printf("%d checks passed\n",checks);
}
