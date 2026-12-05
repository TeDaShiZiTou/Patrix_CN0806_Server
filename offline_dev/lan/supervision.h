#pragma once
#include <string>
#include <vector>

namespace reborn { namespace lan {
// Both children inherit only the handles needed to follow the same launcher
// and to report readiness. Its PID can be recycled after it exits.
struct Supervision {
    HANDLE owner=nullptr,detach=nullptr,ready=nullptr;

    static ULONGLONG number(const wchar_t* arg){
        if(!*arg)return 0;
        for(const wchar_t* p=arg;*p;++p)if(*p<L'0' || *p>L'9')return 0;
        return _wcstoui64(arg,nullptr,10);
    }
    bool parse(int argc,wchar_t** argv,unsigned& port){
        if(argc!=6)return false;
        auto p=number(argv[2]),a=number(argv[3]),b=number(argv[4]),c=number(argv[5]);
        if(!p || p>65535 || !a || !b || !c || a>MAXULONG_PTR || b>MAXULONG_PTR || c>MAXULONG_PTR || a==b || a==c || b==c)return false;
        port=static_cast<unsigned>(p);
        owner=reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(a));
        detach=reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(b));
        ready=reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(c));
        DWORD flags=0;
        return GetProcessId(owner) && GetHandleInformation(detach,&flags) && GetHandleInformation(ready,&flags);
    }
    HANDLE spawn(const std::wstring& application,const wchar_t* directory,const wchar_t* mode,unsigned port)const{
        std::wstring command=L"\""+application+L"\" "+mode+L" "+std::to_wstring(port)+L" "+
            std::to_wstring(reinterpret_cast<ULONG_PTR>(owner))+L" "+std::to_wstring(reinterpret_cast<ULONG_PTR>(detach))+L" "+
            std::to_wstring(reinterpret_cast<ULONG_PTR>(ready));
        SIZE_T size=0;
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        if(!size)return nullptr;
        std::vector<BYTE> bytes(size);
        STARTUPINFOEXW info={};info.StartupInfo.cb=sizeof(info);
        info.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(bytes.data());
        if(!InitializeProcThreadAttributeList(info.lpAttributeList,1,0,&size))return nullptr;
        HANDLE handles[]={owner,detach,ready};
        PROCESS_INFORMATION child={};
        bool started=UpdateProcThreadAttribute(info.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof(handles),nullptr,nullptr) &&
            CreateProcessW(application.c_str(),command.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,
                           nullptr,directory,&info.StartupInfo,&child);
        DeleteProcThreadAttributeList(info.lpAttributeList);
        if(!started)return nullptr;
        CloseHandle(child.hThread);
        return child.hProcess;
    }
};
} }
