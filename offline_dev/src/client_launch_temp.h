#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include "client_temp_cleanup.h"

// Retail reads clientcheck.dat through GetTempPath. Give only the new child a
// private TEMP/TMP; other launchers and the caller's environment stay independent.
class ClientLaunchTemp {
    std::wstring directory_, token_;
    std::vector<wchar_t> environment_;
    bool ownsToken_=false;
    HANDLE lease_=INVALID_HANDLE_VALUE, ready_=nullptr, guardian_=nullptr, job_=nullptr;
public:
    ClientLaunchTemp()=default;
    ClientLaunchTemp(const ClientLaunchTemp&)=delete;
    ClientLaunchTemp& operator=(const ClientLaunchTemp&)=delete;
    ~ClientLaunchTemp() {
        if(lease_!=INVALID_HANDLE_VALUE)CloseHandle(lease_);
        if(job_)CloseHandle(job_);
        if(ready_)CloseHandle(ready_);
        if(guardian_) {
            WaitForSingleObject(guardian_,5000);CloseHandle(guardian_);
            client_temp::cleanupDirectory(directory_);
        } else {
            if(ownsToken_)DeleteFileW(token_.c_str());
            if(!directory_.empty()) {
                DeleteFileW((directory_+L"\\"+client_temp::leaseName).c_str());
                RemoveDirectoryW(directory_.c_str());
            }
        }
    }
    bool prepare() {
        if(!directory_.empty())return false;
        wchar_t base[MAX_PATH]={};
        DWORD length=GetTempPathW(MAX_PATH,base);
        if(!length || length>=MAX_PATH)return false;
        client_temp::cleanupStale(base);
        for(int attempt=0;attempt<8;++attempt) {
            ULONG random[4]={};
            if(BCryptGenRandom(nullptr,(PUCHAR)random,sizeof(random),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return false;
            wchar_t name[64]={};
            swprintf_s(name,L"PatrixClient-%08lX%08lX%08lX%08lX",random[0],random[1],random[2],random[3]);
            std::wstring candidate=std::wstring(base)+name;
            // Retail uses MAX_PATH buffers for both the directory and token.
            if(candidate.size()+1+wcslen(client_temp::leaseName)>=MAX_PATH)return false;
            if(CreateDirectoryW(candidate.c_str(),nullptr)) {directory_=std::move(candidate);break;}
            if(GetLastError()!=ERROR_ALREADY_EXISTS)return false;
        }
        if(directory_.empty())return false;
        SECURITY_ATTRIBUTES security={sizeof(security),nullptr,TRUE};
        job_=CreateJobObjectW(&security,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!job_ || !SetInformationJobObject(job_,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))return false;
        lease_=CreateFileW((directory_+L"\\"+client_temp::leaseName).c_str(),GENERIC_READ|GENERIC_WRITE,
                          0,&security,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(lease_==INVALID_HANDLE_VALUE)return false;
        client_temp::LeaseRecord owner={};owner.magic=client_temp::leaseMagic;
        wcscpy_s(owner.name,directory_.substr(directory_.find_last_of(L"\\")+1).c_str());
        DWORD ownerWritten=0;
        if(!WriteFile(lease_,&owner,sizeof(owner),&ownerWritten,nullptr) || ownerWritten!=sizeof(owner))return false;
        token_=directory_+L"\\clientcheck.dat";
        HANDLE file=CreateFileW(token_.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        ownsToken_=true;
        DWORD value=0x20070822,written=0;
        bool ok=WriteFile(file,&value,sizeof(value),&written,nullptr)!=FALSE && written==sizeof(value);
        CloseHandle(file);
        if(!ok)return false;
        std::unique_ptr<wchar_t,decltype(&FreeEnvironmentStringsW)> block(GetEnvironmentStringsW(),FreeEnvironmentStringsW);
        if(!block)return false;
        std::vector<std::wstring> variables;
        for(const wchar_t* entry=block.get();*entry;entry+=wcslen(entry)+1) {
            if(_wcsnicmp(entry,L"TEMP=",5) && _wcsnicmp(entry,L"TMP=",4))variables.emplace_back(entry);
        }
        variables.push_back(L"TEMP="+directory_);
        variables.push_back(L"TMP="+directory_);
        std::sort(variables.begin(),variables.end(),[](const std::wstring& a,const std::wstring& b){
            return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
        });
        for(const auto& entry:variables) {
            environment_.insert(environment_.end(),entry.begin(),entry.end());
            environment_.push_back(0);
        }
        environment_.push_back(0);
        return true;
    }
    wchar_t* environment() {return environment_.data();}
    HANDLE lease() const {return lease_;}
    HANDLE job() const {return job_;}
    bool running() {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};
        return ready_ && SetInformationJobObject(job_,JobObjectExtendedLimitInformation,&limits,sizeof(limits)) && SetEvent(ready_)!=FALSE;
    }
    bool guard(HANDLE child) {
        SECURITY_ATTRIBUTES security={sizeof(security),nullptr,TRUE};
        HANDLE parent=nullptr, observedChild=nullptr;
        HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,&security,PAGE_READWRITE,0,
                                          sizeof(client_temp::GuardRecord),nullptr);
        ready_=CreateEventW(&security,TRUE,FALSE,nullptr);
        bool ok=mapping && ready_ &&
            DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&parent,
                            SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,0) &&
            DuplicateHandle(GetCurrentProcess(),child,GetCurrentProcess(),&observedChild,
                            SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_TERMINATE,TRUE,0);
        auto view=ok?(client_temp::GuardRecord*)MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(client_temp::GuardRecord)):nullptr;
        ok=ok && view;
        if(view) {
            *view={};view->magic=client_temp::guardMagic;view->child=observedChild;
            view->parent=parent;view->ready=ready_;view->lease=lease_;view->job=job_;
            wcscpy_s(view->directory,directory_.c_str());UnmapViewOfFile(view);
        }
        SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);
        std::vector<BYTE> storage(size);
        auto attributes=(LPPROC_THREAD_ATTRIBUTE_LIST)storage.data();
        bool initialized=ok && InitializeProcThreadAttributeList(attributes,1,0,&size)!=FALSE;
        HANDLE handles[]={mapping,parent,observedChild,ready_,lease_,job_};
        ok=initialized && UpdateProcThreadAttribute(attributes,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                    handles,sizeof(handles),nullptr,nullptr)!=FALSE;
        wchar_t executable[MAX_PATH]={};DWORD length=GetModuleFileNameW(nullptr,executable,MAX_PATH);
        ok=ok && length && length<MAX_PATH;
        std::wstring arguments=L"\""+std::wstring(executable)+L"\" --patrix-client-cleanup "+
            std::to_wstring((ULONG_PTR)mapping);
        STARTUPINFOEXW startup={};startup.StartupInfo.cb=sizeof(startup);startup.lpAttributeList=attributes;
        PROCESS_INFORMATION process={};
        if(ok)ok=CreateProcessW(executable,arguments.data(),nullptr,nullptr,TRUE,
                               EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,nullptr,nullptr,
                               &startup.StartupInfo,&process)!=FALSE;
        if(ok){guardian_=process.hProcess;CloseHandle(process.hThread);}
        if(initialized)DeleteProcThreadAttributeList(attributes);
        if(mapping)CloseHandle(mapping);
        if(parent)CloseHandle(parent);
        if(observedChild)CloseHandle(observedChild);
        return ok;
    }
};
