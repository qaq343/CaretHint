#pragma once
#include <taskschd.h>
#include <sddl.h>
#include <shlobj.h>
#include <aclapi.h>
namespace hint::startup {
struct String {
    BSTR p{};
    explicit String(const wchar_t* s=nullptr):p(s?SysAllocString(s):nullptr){}
    String(const String&)=delete;
    ~String(){SysFreeString(p);}
};
constexpr wchar_t marker[]=L"CaretHint.Desktop.Logon.v1";
constexpr wchar_t folderAcl[]=L"O:BAD:P(A;OICI;FA;;;BA)(A;OICI;FA;;;SY)(A;OICI;FRFX;;;BU)";
constexpr wchar_t taskAcl[]=L"O:BAD:P(A;;GA;;;SY)(A;;GA;;;BA)";
inline bool sameRules(PACL expected,PACL actual){
    if(!expected || !actual || expected->AceCount!=actual->AceCount)return false;
    for(DWORD i=0;i<actual->AceCount;i++){
        void *a=nullptr,*b=nullptr;
        if(!GetAce(expected,i,&a)||!GetAce(actual,i,&b))return false;
        WORD n=((ACE_HEADER*)a)->AceSize;
        if(n!=((ACE_HEADER*)b)->AceSize || memcmp(a,b,n))return false;
    }
    return true;
}
enum class Status { None, Enabled, Disabled, Error };
struct Login {
    Com<ITaskService> service;
    Com<ITaskFolder> root;
    wchar_t task[224]{},sid[192]{},folder[MAX_PATH]{},file[MAX_PATH]{},previous[MAX_PATH]{};
    bool knownFile(const wchar_t* path)const {
        return path && *path && (!_wcsicmp(path,file) || !_wcsicmp(path,previous));
    }
    bool init(){
        HANDLE token{};
        if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return false;
        alignas(TOKEN_USER) BYTE raw[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE];
        DWORD size=0;
        BOOL ok=GetTokenInformation(token,TokenUser,raw,sizeof(raw),&size);
        CloseHandle(token);
        LPWSTR str=nullptr;
        if(!ok || !ConvertSidToStringSidW(((TOKEN_USER*)raw)->User.Sid,&str))return false;
        int n=swprintf(sid,192,L"%ls",str);
        LocalFree(str);
        if(n<=0 || n>=192)return false;
        wchar_t pf[MAX_PATH]{};
        if(FAILED(SHGetFolderPathW(nullptr,CSIDL_PROGRAM_FILES,nullptr,SHGFP_TYPE_CURRENT,pf)) ||
           wcslen(pf)+n+30>=MAX_PATH || pf[1]!=L':')return false;
        wchar_t drive[]={pf[0],L':',L'\\',0};
        if(GetDriveTypeW(drive)!=DRIVE_FIXED)return false;
        swprintf(task,224,L"CaretHint - %ls",sid);
        swprintf(folder,MAX_PATH,L"%ls\\CaretHint",pf);
        swprintf(previous,MAX_PATH,L"%ls\\CaretHint-%ls\\CaretHint.exe",pf,sid);
        swprintf(file,MAX_PATH,L"%ls\\CaretHint.exe",folder);
        VARIANT empty{};
        String path(L"\\");
        return path.p && SUCCEEDED(CoCreateInstance(__uuidof(TaskScheduler),nullptr,CLSCTX_INPROC_SERVER,
               __uuidof(ITaskService),service.addr())) &&
               SUCCEEDED(service->Connect(empty,empty,empty,empty)) &&
               SUCCEEDED(service->GetFolder(path.p,root.out()));
    }
    Status status(){
        if(!root)return Status::Error;
        Com<IRegisteredTask> job;
        String name(task);
        if(!name.p)return Status::Error;
        HRESULT hr=root->GetTask(name.p,job.out());
        if(hr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))return Status::None;
        Com<ITaskDefinition> def;
        Com<IRegistrationInfo> info;
        Com<IActionCollection> acts;
        Com<IAction> act;
        Com<IExecAction> exec;
        String src,path;
        VARIANT_BOOL enabled=VARIANT_FALSE;
        LONG count=0;
        if(FAILED(hr)||!job||FAILED(job->get_Definition(def.out()))||
           FAILED(def->get_RegistrationInfo(info.out()))||FAILED(info->get_Source(&src.p))||
           !src.p||wcscmp(src.p,marker)||FAILED(def->get_Actions(acts.out()))||
           FAILED(acts->get_Count(&count))||count!=1||FAILED(acts->get_Item(1,act.out()))||
           FAILED(act->QueryInterface(__uuidof(IExecAction),exec.addr()))||
           FAILED(exec->get_Path(&path.p))||!knownFile(path.p)||
           FAILED(job->get_Enabled(&enabled)))return Status::Error;
        return enabled ? Status::Enabled:Status::Disabled;
    }
    HRESULT definition(ITaskDefinition** result){
        Com<ITaskDefinition> def;
        Com<IRegistrationInfo> info;
        Com<IPrincipal> principal;
        Com<ITaskSettings> settings;
        Com<ITriggerCollection> triggers;
        Com<ITrigger> trigger;
        Com<ILogonTrigger> logon;
        Com<IActionCollection> actions;
        Com<IAction> action;
        Com<IExecAction> exe;
        String source(marker),desc(L"CaretHint 输入状态提示。可在托盘菜单中关闭开机自动启动。"),
               who(sid),delay(L"PT5S"),unlimited(L"PT0S"),path(file),dir(folder);
        if(!source.p||!desc.p||!who.p||!delay.p||!unlimited.p||!path.p||!dir.p)return E_OUTOFMEMORY;
#define CH_TRY(call) do { HRESULT v=(call); if(FAILED(v))return v; } while(false)
        CH_TRY(service->NewTask(0,def.out()));
        CH_TRY(def->get_RegistrationInfo(info.out()));
        CH_TRY(info->put_Source(source.p));
        CH_TRY(info->put_Description(desc.p));
        CH_TRY(def->get_Principal(principal.out()));
        CH_TRY(principal->put_UserId(who.p));
        CH_TRY(principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN));
        CH_TRY(principal->put_RunLevel(TASK_RUNLEVEL_HIGHEST));
        CH_TRY(def->get_Settings(settings.out()));
        CH_TRY(settings->put_DisallowStartIfOnBatteries(VARIANT_FALSE));
        CH_TRY(settings->put_StopIfGoingOnBatteries(VARIANT_FALSE));
        CH_TRY(settings->put_ExecutionTimeLimit(unlimited.p));
        CH_TRY(settings->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW));
        CH_TRY(settings->put_AllowDemandStart(VARIANT_FALSE));
        CH_TRY(settings->put_Enabled(VARIANT_TRUE));
        CH_TRY(def->get_Triggers(triggers.out()));
        CH_TRY(triggers->Create(TASK_TRIGGER_LOGON,trigger.out()));
        CH_TRY(trigger->QueryInterface(__uuidof(ILogonTrigger),logon.addr()));
        CH_TRY(logon->put_UserId(who.p));
        CH_TRY(logon->put_Delay(delay.p));
        CH_TRY(def->get_Actions(actions.out()));
        CH_TRY(actions->Create(TASK_ACTION_EXEC,action.out()));
        CH_TRY(action->QueryInterface(__uuidof(IExecAction),exe.addr()));
        CH_TRY(exe->put_Path(path.p));
        CH_TRY(exe->put_WorkingDirectory(dir.p));
#undef CH_TRY
        *result=def.p;
        def.p=nullptr;
        return S_OK;
    }

    // Install only our own binary. Do not preserve ACLs from a download directory.
    bool install(){
        wchar_t original[32768]{};
        if(!exePath(original,32768))return false;
        PSECURITY_DESCRIPTOR sd=nullptr;
        if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            folderAcl,SDDL_REVISION_1,&sd,nullptr))return false;
        SECURITY_ATTRIBUTES attr{sizeof(attr),sd,FALSE};
        bool made=CreateDirectoryW(folder,&attr)!=FALSE;
        bool exists=made || GetLastError()==ERROR_ALREADY_EXISTS;
        PACL expected=nullptr;BOOL present=FALSE,defaulted=FALSE;
        alignas(ACL) BYTE digest[512]{};
        DWORD len=0;
        if(GetSecurityDescriptorDacl(sd,&present,&expected,&defaulted) && present && expected &&
           expected->AclSize<=sizeof(digest)){
            len=expected->AclSize;
            memcpy(digest,expected,len);
        }
        LocalFree(sd);
        if(!exists || !len)return false;
        DWORD flags=GetFileAttributesW(folder);
        if(flags==INVALID_FILE_ATTRIBUTES || !(flags&FILE_ATTRIBUTE_DIRECTORY) ||
           (flags&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        PSID owner=nullptr;
        PACL actual=nullptr;
        if(GetNamedSecurityInfoW(folder,SE_FILE_OBJECT,OWNER_SECURITY_INFORMATION|DACL_SECURITY_INFORMATION,
           &owner,nullptr,&actual,nullptr,&sd)!=ERROR_SUCCESS)return false;
        bool protectedOwner=owner && IsWellKnownSid(owner,WinBuiltinAdministratorsSid) &&
            sameRules((PACL)digest,actual);
        LocalFree(sd);
        if(!protectedOwner)return false;
        if(!_wcsicmp(original,file))return true;
        wchar_t temp[MAX_PATH]{};
        if(swprintf(temp,MAX_PATH,L"%ls\\CaretHint.new",folder)<=0)return false;
        HANDLE input=CreateFileW(original,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if(input==INVALID_HANDLE_VALUE)return false;
        HANDLE output=CreateFileW(temp,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(output==INVALID_HANDLE_VALUE){CloseHandle(input);return false;}
        BYTE buffer[16384];
        DWORD n=0,w=0;
        bool ok=false;
        while(ReadFile(input,buffer,sizeof(buffer),&n,nullptr)){
            if(!n){ok=FlushFileBuffers(output)!=FALSE;break;}
            if(!WriteFile(output,buffer,n,&w,nullptr)||w!=n)break;
        }
        CloseHandle(output);CloseHandle(input);
        if(ok && MoveFileExW(temp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        DeleteFileW(temp);
        return false;
    }
    bool enable(Status prior){
        if((prior!=Status::None && prior!=Status::Disabled) || status()!=prior)return false;
        Com<ITaskDefinition> def;
        if(FAILED(definition(def.out())) || !install())return false;
        String label(task),who(sid),acl(taskAcl);
        if(!label.p||!who.p||!acl.p)return false;
        VARIANT user{},empty{},security{};
        user.vt=VT_BSTR;user.bstrVal=who.p;
        security.vt=VT_BSTR;security.bstrVal=acl.p;
        Com<IRegisteredTask> created;
        LONG flags=(prior==Status::None?TASK_CREATE:TASK_UPDATE)|TASK_DONT_ADD_PRINCIPAL_ACE;
        return SUCCEEDED(root->RegisterTaskDefinition(label.p,def.p,flags,user,empty,
                         TASK_LOGON_INTERACTIVE_TOKEN,security,created.out())) && status()==Status::Enabled;
    }
    bool disable(){
        String label(task);
        return label.p && status()==Status::Enabled && SUCCEEDED(root->DeleteTask(label.p,0)) && status()==Status::None;
    }
};
}

