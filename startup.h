#pragma once
#include <wchar.h>

namespace hint::startup {
constexpr int capacity=261;
enum class State { Off, Here, Elsewhere, Conflict, Unavailable };
inline bool command(const wchar_t* path,wchar_t (&out)[capacity]){
    if(!path || !*path || wcschr(path,L'"') || wcslen(path)>capacity-3) return false;
    return swprintf(out,capacity,L"\"%ls\"",path)>0;
}
inline State compare(const wchar_t* saved,const wchar_t* wanted){
    if(!saved)return State::Off;
    if(!wanted)return State::Unavailable;
    if(!_wcsicmp(saved,wanted))return State::Here;
    const wchar_t* tail=wcsrchr(saved,L'\\');
    if(saved[0]==L'"' && tail && !_wcsicmp(tail,L"\\CaretHint.exe\"") &&
       wcschr(saved+1,L'"')==saved+wcslen(saved)-1)return State::Elsewhere;
    return State::Conflict;
}
template<class Store> bool clearLegacy(Store& store,State previous,const wchar_t* cmd){
    if(previous!=State::Here && previous!=State::Elsewhere)return false;
    return store.read(cmd)==previous && store.remove() && store.read(cmd)==State::Off;
}
}
