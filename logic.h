#pragma once

namespace hint {
using Time = unsigned long long;
enum class Mode { Unknown, Chinese, Lower, Upper };
constexpr const wchar_t* modeLabel(Mode mode) {
    switch(mode) {
    case Mode::Chinese: return L"中文";
    case Mode::Lower: return L"abc";
    case Mode::Upper: return L"ABC";
    default: return L"";
    }
}
inline Mode classify(bool english, bool chinese, bool caps, bool valid, bool open, unsigned conversion) {
    if (!english && !chinese) return Mode::Unknown;
    if (caps) return Mode::Upper;
    if (english) return Mode::Lower;
    if (!valid) return Mode::Unknown;
    return open && (conversion & 1) ? Mode::Chinese : Mode::Lower;
}

struct Box { int left, top, right, bottom; };
struct Pos { int x,y; };
inline int clamp(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
inline Pos position(Box r, Box work, int width, int height, int gap, bool above) {
    const int high = r.top - height - gap, low = r.bottom + gap;
    if (above && high < work.top) above = false;
    else if (!above && low + height > work.bottom) above = true;
    return {clamp(r.left - width/2, work.left, work.right-width),
            clamp(above ? high : low, work.top, work.bottom-height)};
}

// Only explicit user intent can end suppression. A late location result
// belongs to its original generation even when the same HWND is reused.
struct Session {
    unsigned generation = 1;
    bool quiet = false, paused = false, dragging = false;
    bool armed = false, restore = false;
    bool active() const { return armed && !quiet && !paused && !dragging; }
    void cancel() { ++generation; armed = false; restore = false; }
    void type() { cancel(); quiet = true; }
    void start() {
        if (paused || dragging) return;
        quiet = false;
        ++generation;
        armed = true;
    }
    bool accepts(unsigned request) const {
        return request == generation && active();
    }
    void beginMove(bool visible) {
        restore = visible && active();
        dragging = true;
        ++generation;
        armed = false;
    }
    void endMove(bool same) {
        dragging = false;
        armed = same && !quiet && !paused && restore;
        restore = false;
    }
};

// The foreground HWND, not the process, owns the current suppression state.
// A short gap with no foreground window is normal during activation.
template<class Handle> struct Foreground {
    Handle top{};
    bool changed(Handle next) {
        if (!next || next==top) return false;
        top=next;
        return true;
    }
};
inline unsigned retryInterval(unsigned misses) {
    return misses<3 ? 90 : misses<8 ? 240 : misses<14 ? 600 : 2200;
}
// Opening a tab by mouse moves keyboard focus into the address bar, even
// when both the old and new tab share the exact same native focus HWND.
inline bool validClickTarget(bool outside, bool browser, bool edit, bool focused) {
    return !outside || (browser && edit && focused);
}
}
