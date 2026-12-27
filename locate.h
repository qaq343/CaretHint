#pragma once
#include <oleacc.h>
#include <uiautomation.h>
#include <imm.h>

namespace hint {
template<class T> struct Com {
    T* p = nullptr;
    Com()=default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com(){ if(p) p->Release(); }
    T* operator->() const { return p; }
    explicit operator bool() const { return p!=nullptr; }
    T** out(){ return &p; }
    void** addr(){ return reinterpret_cast<void**>(&p); }
};

struct Target {
    HWND top=nullptr, focus=nullptr;
    bool operator==(const Target& t) const {return top==t.top && focus==t.focus;}
    bool operator!=(const Target& t) const {return !(*this==t);}
};
inline Target current(GUITHREADINFO* info=nullptr) {
    HWND top=GetForegroundWindow();
    GUITHREADINFO g{sizeof(g)};
    DWORD pid=0, tid=GetWindowThreadProcessId(top,&pid);
    if (!tid || pid==GetCurrentProcessId() || IsIconic(top) ||
        !GetGUIThreadInfo(tid,&g) || !g.hwndFocus ||
        (g.flags&(GUI_INMENUMODE|GUI_SYSTEMMENUMODE|GUI_POPUPMENUMODE|GUI_INMOVESIZE))) return {};
    if (GetAncestor(g.hwndFocus,GA_ROOT)!=top) return {};
    if (info) *info=g;
    return {top,g.hwndFocus};
}
inline bool validRect(Target t, RECT r) {
    RECT frame{};
    if (r.bottom-r.top<4 || r.bottom-r.top>320 || r.right<r.left || r.right-r.left>64 ||
        !GetWindowRect(t.top,&frame)) return false;
    POINT p{r.left,(r.top+r.bottom)/2};
    return PtInRect(&frame,p) && MonitorFromPoint(p,MONITOR_DEFAULTTONULL)!=nullptr;
}
inline bool contains(RECT b,POINT p,int margin=0) {
    InflateRect(&b,margin,margin);
    return PtInRect(&b,p)!=FALSE;
}
inline bool inBox(RECT b, RECT r) {return contains(b,{r.left,(r.top+r.bottom)/2},6);}

inline bool nativeCaret(Target t, const GUITHREADINFO& g, RECT& r) {
    if (!g.hwndCaret || GetAncestor(g.hwndCaret,GA_ROOT)!=t.top ||
        (g.hwndCaret!=t.focus && !IsChild(t.focus,g.hwndCaret))) return false;
    r=g.rcCaret;
    MapWindowPoints(g.hwndCaret,nullptr,reinterpret_cast<POINT*>(&r),2);
    return validRect(t,r);
}
inline bool accessibleCaret(Target t, RECT& r) {
    Com<IAccessible> obj;
    if (FAILED(AccessibleObjectFromWindow(t.focus,OBJID_CARET,IID_IAccessible,obj.addr())) || !obj) return false;
    VARIANT child{};
    child.vt=VT_I4;
    child.lVal=CHILDID_SELF;
    LONG x=0,y=0,w=0,h=0;
    if (FAILED(obj->accLocation(&x,&y,&w,&h,child))) return false;
    r={x,y,x+w,y+h};
    return validRect(t,r);
}

// UIA sometimes returns no geometry for a zero-length range. Probe the
// edges of adjacent glyphs without reading their text or moving selection.
inline bool bounds(IUIAutomationTextRange* range, int direction, RECT& r) {
    SAFEARRAY* a=nullptr;
    if (FAILED(range->GetBoundingRectangles(&a)) || !a) return false;
    bool ok=false;
    double* v=nullptr;
    if (SafeArrayGetDim(a)==1 && a->rgsabound[0].cElements>=4 &&
        SafeArrayGetElemsize(a)==sizeof(double) && SUCCEEDED(SafeArrayAccessData(a,(void**)&v))) {
        if (v[0]>-1000000 && v[0]<1000000 && v[1]>-1000000 && v[1]<1000000 &&
            v[3]>=4 && v[3]<320 && v[2]>=0 && v[2]<(direction?320:65)) {
            LONG x=(LONG)round(v[0]+(direction<0?v[2]:0));
            r={x,(LONG)round(v[1]),x+1,(LONG)round(v[1]+v[3])};
            ok=true;
        }
        SafeArrayUnaccessData(a);
    }
    SafeArrayDestroy(a);
    return ok;
}
inline bool rangeRect(IUIAutomationTextRange* range,RECT& r) {
    if(bounds(range,0,r)) return true;
    for (int dir=1;dir>=-1;dir-=2) {
        Com<IUIAutomationTextRange> copy;
        int moved=0;
        if (SUCCEEDED(range->Clone(copy.out())) && copy &&
            SUCCEEDED(copy->MoveEndpointByUnit(dir>0?TextPatternRangeEndpoint_End:TextPatternRangeEndpoint_Start,
                TextUnit_Character,dir,&moved)) && moved && bounds(copy.p,dir,r)) return true;
    }
    return false;
}
inline bool caretRange(IUIAutomationElement* e, Com<IUIAutomationTextRange>& range) {
    Com<IUIAutomationTextPattern2> t2;
    if (SUCCEEDED(e->GetCurrentPatternAs(UIA_TextPattern2Id,__uuidof(IUIAutomationTextPattern2),t2.addr())) && t2) {
        BOOL active=FALSE;
        Com<IUIAutomationTextRange> c;
        if (SUCCEEDED(t2->GetCaretRange(&active,c.out())) && c) {
            if(!active) return false;
            range.p=c.p; c.p=nullptr;
            return true;
        }
    }
    Com<IUIAutomationTextPattern> t;
    Com<IUIAutomationTextRangeArray> ranges;
    int count=0, cmp=1;
    return SUCCEEDED(e->GetCurrentPatternAs(UIA_TextPatternId,__uuidof(IUIAutomationTextPattern),t.addr())) && t &&
        SUCCEEDED(t->GetSelection(ranges.out())) && ranges && SUCCEEDED(ranges->get_Length(&count)) && count==1 &&
        SUCCEEDED(ranges->GetElement(0,range.out())) && range &&
        SUCCEEDED(range->CompareEndpoints(TextPatternRangeEndpoint_Start,range.p,TextPatternRangeEndpoint_End,&cmp)) && cmp==0;
}

// Empty WinUI text boxes may expose a range with no screen rectangle.
// Compare endpoints only. Do not fetch the contents of the edit control.
inline bool emptyEdit(IUIAutomationElement* e) {
    Com<IUIAutomationTextPattern> pattern;
    Com<IUIAutomationTextRange> doc;
    int n=1;
    return SUCCEEDED(e->GetCurrentPatternAs(UIA_TextPatternId,__uuidof(IUIAutomationTextPattern),pattern.addr()))
        && pattern && SUCCEEDED(pattern->get_DocumentRange(doc.out())) && doc
        && SUCCEEDED(doc->CompareEndpoints(TextPatternRangeEndpoint_Start,doc.p,TextPatternRangeEndpoint_End,&n))
        && n==0;
}
enum class Source { None, Native, UIA, MSAA, Click, Empty };
struct Location { Source src=Source::None; RECT rect{}; };
inline Location locate(IUIAutomation* u,Target t, bool clicked, POINT pt) {
    GUITHREADINFO g{};
    if(!t.focus || current(&g)!=t) return {};
    wchar_t cls[100]{};
    GetClassNameW(t.focus,cls,100);
    const bool standard=!lstrcmpiW(cls,L"Edit") || !_wcsnicmp(cls,L"RichEdit",8);
    const bool chromium=!_wcsnicmp(cls,L"Chrome_",7);
    wchar_t root[100]{};
    GetClassNameW(t.top,root,100);
    // Terminal exposes its buffer as a read-only document even when its
    // input cursor is active. The range still tracks the console cursor.
    const bool console=!lstrcmpiW(root,L"ConsoleWindowClass") ||
                       !lstrcmpiW(root,L"CASCADIA_HOSTING_WINDOW_CLASS") ||
                       !lstrcmpiW(cls,L"TermControl");
    const bool word=!lstrcmpiW(cls,L"_WwG");
    RECT nat{}, frame{};
    bool native=nativeCaret(t,g,nat);
    GetWindowRect(t.focus,&frame);
    if(standard) {
        if ((GetWindowLongPtrW(t.focus,GWL_STYLE)&(ES_PASSWORD|ES_READONLY)) ||
            (clicked && !contains(frame,pt,3))) return {};
        if (native && inBox(frame,nat)) return {Source::Native,nat};
    }
    Com<IUIAutomationElement> e;
    bool editable=standard || console || word, verified=false, empty=false;
    if(u && SUCCEEDED(u->GetFocusedElement(e.out())) && e) {
        BOOL pass=FALSE, off=FALSE, focus=TRUE;
        int kind=0, pid=0;
        DWORD owner=0, outer=0;
        GetWindowThreadProcessId(t.focus,&owner);
        GetWindowThreadProcessId(t.top,&outer);
        e->get_CurrentProcessId(&pid);
        if(pid && (DWORD)pid!=owner && (DWORD)pid!=outer && !console) return {};
        e->get_CurrentIsPassword(&pass);
        e->get_CurrentIsOffscreen(&off);
        HRESULT focusResult=e->get_CurrentHasKeyboardFocus(&focus);
        if(pass || off || !focus) return {};
        e->get_CurrentControlType(&kind);
        RECT area{};
        if(SUCCEEDED(e->get_CurrentBoundingRectangle(&area)) && !IsRectEmpty(&area)) {
            frame=area;
            bool outside=clicked && !contains(frame,pt,5);
            if(!validClickTarget(outside, !_wcsnicmp(root,L"Chrome_",7),
                                 kind==UIA_EditControlTypeId,focusResult==S_OK && focus)) return {};
            // Only use geometry of the focused editor, never the tab button.
            if(outside) clicked=false;
        }
        bool edit=kind==UIA_EditControlTypeId;
        if(!edit && kind!=UIA_DocumentControlTypeId && !editable && !native &&
           kind!=UIA_CustomControlTypeId && kind!=UIA_ComboBoxControlTypeId) return {};
        Com<IUIAutomationValuePattern> value;
        if(SUCCEEDED(e->GetCurrentPatternAs(UIA_ValuePatternId,__uuidof(IUIAutomationValuePattern),value.addr())) && value) {
            BOOL ro=FALSE;
            if(SUCCEEDED(value->get_CurrentIsReadOnly(&ro))) {
                if(ro && !console) return {};
                verified=true;
            }
        }
        Com<IUIAutomationTextRange> range;
        bool has=caretRange(e.p,range);
        if(has) {
            VARIANT attr{};
            if(SUCCEEDED(range->GetAttributeValue(UIA_IsReadOnlyAttributeId,&attr)) && attr.vt==VT_BOOL) {
                bool readOnly=attr.boolVal!=VARIANT_FALSE;
                VariantClear(&attr);
                if(readOnly && !console) return {};
                verified=true;
            } else VariantClear(&attr);
        }
        editable=editable || edit || verified;
        if(!editable && (!native || chromium)) return {};
        RECT r{};
        if(has && rangeRect(range.p,r) && validRect(t,r) && inBox(frame,r))
            return {Source::UIA,r};
        if(edit && !native && !console && frame.bottom-frame.top<=scale(50,GetDpiForWindow(t.top)))
            empty=emptyEdit(e.p);
    }
    if(native && (!chromium || editable) && inBox(frame,nat)) return {Source::Native,nat};
    if(!editable) return {};
    RECT r{};
    if(accessibleCaret(t,r) && inBox(frame,r)) return {Source::MSAA,r};
    if(empty) {
        int inset=scale(11,GetDpiForWindow(t.top));
        int x=(GetWindowLongPtrW(t.focus,GWL_EXSTYLE)&WS_EX_LAYOUTRTL) ? frame.right-inset : frame.left+inset;
        int y=(frame.top+frame.bottom)/2;
        int half=clamp(scale(9,GetDpiForWindow(t.top)),2,(int)(frame.bottom-frame.top)/2);
        RECT start{x,y-half,x+1,y+half};
        if(contains(frame,{x,y}) && validRect(t,start)) return {Source::Empty,start};
    }
    if(clicked && !console && contains(frame,pt)) {
        int delta=scale(9,GetDpiForWindow(t.top));
        RECT approxRect{pt.x,pt.y-delta,pt.x+1,pt.y+delta};
        if(validRect(t,approxRect)) return {Source::Click,approxRect};
    }
    return {};
}

// Query the focused thread's IME, never the indicator thread's input context.
inline Mode inputMode(Target t,bool caps) {
    DWORD thread=GetWindowThreadProcessId(t.focus,nullptr);
    if(!thread) return Mode::Unknown;
    WORD lang=PRIMARYLANGID(LOWORD((ULONG_PTR)GetKeyboardLayout(thread)));
    bool zh=lang==LANG_CHINESE, en=lang==LANG_ENGLISH;
    DWORD_PTR opened=0, conversion=0;
    bool ok=false;
    if(zh && !caps) {
        HWND ime=ImmGetDefaultIMEWnd(t.focus);
        auto read=[&](WPARAM cmd,DWORD_PTR* val){
            return ime && SendMessageTimeoutW(ime,WM_IME_CONTROL,cmd,0,
                SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,65,val)!=0;
        };
        ok=read(5,&opened) && (!opened || read(1,&conversion));
    }
    return classify(en,zh,caps,ok,opened!=0,(unsigned)conversion);
}
}

