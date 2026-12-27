#define CARET_TEST
#include "main.cpp"
using namespace hint;
using namespace hint::startup;
int inspectLogin(){
    Login job;
    if(!job.init()){puts("No task scheduler connection");return 1;}
    if(!job.knownFile(job.file) || !job.knownFile(job.previous) || job.knownFile(nullptr) ||
       job.knownFile(L"C:\\Users\\Public\\CaretHint.exe") || job.knownFile(L"") ||
       !wcsstr(job.file,L"\\CaretHint\\CaretHint.exe") || wcsstr(job.file,job.sid) ||
       !wcsstr(job.previous,job.sid) || !wcsstr(job.task,job.sid))return 11;
    Status before=job.status();
    printf("Task state %d, shell account %d\n",int(before),int(shellAccount()));
    const wchar_t* rules[]={folderAcl,taskAcl};
    for(auto rule:rules){
        PSECURITY_DESCRIPTOR sd=nullptr;
        if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(rule,SDDL_REVISION_1,&sd,nullptr))return 9;
        PACL dacl=nullptr;BOOL present=FALSE,defaulted=FALSE;
        if(!GetSecurityDescriptorDacl(sd,&present,&dacl,&defaulted)||!present||!sameRules(dacl,dacl))return 10;
        LocalFree(sd);
    }
    Com<ITaskDefinition> def;
    auto hr=job.definition(def.out());
    if(FAILED(hr)){printf("Definition error %08lx\n",hr);return 2;}
    String xml;
    hr=def->get_XmlText(&xml.p);
    if(FAILED(hr) || !xml.p){printf("XML error %08lx\n",hr);return 3;}
    const wchar_t* required[]={L"LogonTrigger",L"HighestAvailable",L"InteractiveToken",L"PT5S",L"\\CaretHint\\CaretHint.exe",L"CaretHint.Desktop.Logon.v1"};
    for(auto str:required)
        if(!wcsstr(xml.p,str)){printf("Missing %ls\n",str);return 4;}
    Com<ITaskDefinition> parsed;
    if(FAILED(job.service->NewTask(0,parsed.out())) || FAILED(parsed->put_XmlText(xml.p)))return 5;
    VARIANT empty{};
    String label(job.task);
    Com<IRegisteredTask> unused;
    hr=job.root->RegisterTaskDefinition(label.p,parsed.p,TASK_VALIDATE_ONLY,empty,empty,
                         TASK_LOGON_INTERACTIVE_TOKEN,empty,unused.out());
    if(FAILED(hr)){printf("Validation failed %08lx\n",hr);return 7;}
    if(job.status()!=before)return 8;
    puts("Native Task Scheduler XML roundtrip passed. No task registered.");
    return 0;
}
int main(){
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 6;
    int code=inspectLogin();
    CoUninitialize();
    return code;
}
