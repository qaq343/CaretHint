#pragma once
#include "startup.h"

namespace hint::startup {
constexpr wchar_t key[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t name[]=L"CaretHint";
struct RunEntry {
    State read(const wchar_t* wanted){
        wchar_t value[capacity]{};
        DWORD size=sizeof(value);
        auto code=RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_SZ,nullptr,value,&size);
        if(code==ERROR_FILE_NOT_FOUND || code==ERROR_PATH_NOT_FOUND)return State::Off;
        if(code!=ERROR_SUCCESS || size!=(wcslen(value)+1)*sizeof(wchar_t))return State::Unavailable;
        return compare(value,wanted);
    }
    bool remove(){return RegDeleteKeyValueW(HKEY_CURRENT_USER,key,name)==ERROR_SUCCESS;}
};
inline bool exePath(wchar_t* path,DWORD capacity){
    DWORD n=GetModuleFileNameW(nullptr,path,capacity);
    return n>0 && n<capacity;
}
inline bool shellAccount(){
    DWORD pid=0;
    if(!GetWindowThreadProcessId(GetShellWindow(),&pid))return false;
    HANDLE shell=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!shell)return false;
    auto sid=[](HANDLE process, TOKEN_USER* user){
        HANDLE t=nullptr; DWORD n=0;
        if(!OpenProcessToken(process,TOKEN_QUERY,&t))return false;
        BOOL ok=GetTokenInformation(t,TokenUser,user,sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE,&n);
        CloseHandle(t);
        return ok!=FALSE;
    };
    alignas(TOKEN_USER) BYTE a[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE],b[sizeof(a)];
    auto u=(TOKEN_USER*)a,v=(TOKEN_USER*)b;
    bool same=sid(shell,u) && sid(GetCurrentProcess(),v) && EqualSid(u->User.Sid,v->User.Sid);
    CloseHandle(shell);
    return same;
}
}
#include "login.h"

namespace hint::startup {
struct Option {
    RunEntry entry;
    Login login;
    State legacy=State::Unavailable;
    Status state=Status::Error;
    bool sameAccount=shellAccount();
    wchar_t cmd[capacity]{};
    Option(){
        if(!sameAccount)return;
        wchar_t path[capacity]{};
        if(exePath(path,capacity) && command(path,cmd))legacy=entry.read(cmd);
        if(login.init())state=login.status();
    }
    bool old()const {return legacy==State::Here || legacy==State::Elsewhere;}
    bool checked()const {return state==Status::Enabled;}
    void change(HWND owner){
        if(!sameAccount){
            MessageBoxW(owner,L"请用当前登录的管理员账户设置开机自动启动。",name,MB_ICONWARNING);
            return;
        }
        if(state==Status::Error || legacy==State::Conflict || legacy==State::Unavailable){
            MessageBoxW(owner,L"无法核对启动项。请检查任务计划程序服务、程序路径和同名启动项。",name,MB_ICONWARNING);
            return;
        }
        bool turnOn=!checked();
        if(turnOn){
            const wchar_t* message=old()?
                L"要替换旧版自启动吗？\n\n将把 CaretHint 复制到 Program Files\\CaretHint 并为当前账户创建登录任务，登录时以管理员权限运行。系统 UAC 设置不变。":
                L"要开启自动启动吗？\n\n将把 CaretHint 复制到 Program Files\\CaretHint 并为当前账户创建登录任务，登录时以管理员权限运行。系统 UAC 设置不变。";
            if(MessageBoxW(owner,message,name,MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
        }
        if((turnOn && !login.enable(state)) || (!turnOn && !login.disable())){
            MessageBoxW(owner,L"未能确认更改。请检查任务计划程序、安装目录权限以及是否有其他版本在运行。",name,MB_ICONWARNING);
            return;
        }
        if(old() && !clearLegacy(entry,legacy,cmd)){
            if(turnOn)login.disable();
            MessageBoxW(owner,L"无法清理旧版自启动。请先在旧版中关闭自启动，再重试。",name,MB_ICONWARNING);
        }
    }
};
}

