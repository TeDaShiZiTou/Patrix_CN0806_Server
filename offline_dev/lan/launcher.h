#pragma once
#include "wire.h"
#include "supervision.h"

namespace reborn { namespace lan {
class HostProcess {
    HANDLE detachEvent=nullptr;
public:
    HostProcess()=default;
    HostProcess(const HostProcess&)=delete;
    HostProcess& operator=(const HostProcess&)=delete;

    bool start(const std::wstring& folder,unsigned port){
        if(!port || port>65535 || detachEvent)return false;
        SECURITY_ATTRIBUTES inherit={sizeof(inherit),nullptr,TRUE};
        Supervision handles;
        handles.detach=detachEvent=CreateEventW(&inherit,TRUE,FALSE,nullptr);
        handles.ready=CreateEventW(&inherit,TRUE,FALSE,nullptr);
        HANDLE supervisor=nullptr;
        HANDLE self=GetCurrentProcess();
        if(handles.detach && handles.ready && DuplicateHandle(self,self,self,&handles.owner,
            SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,0)){
            // Keep one installation-owned recovery guardian outside the
            // supervisor/worker pair. It can recreate both after a joint loss.
            supervisor=handles.spawn(folder+L"\\PatrixLanServer.exe",folder.c_str(),L"--guard",port);
            CloseHandle(handles.owner);
        }
        bool started=false;
        if(supervisor){
            HANDLE wait[]={supervisor,handles.ready};
            if(WaitForMultipleObjects(_countof(wait),wait,FALSE,5000)==WAIT_OBJECT_0+1){
                std::wstring address=L"127.0.0.1:"+std::to_wstring(port);
                Connection probe;
                started=SetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",address.c_str()) &&
                    probe.connectTo(sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version,1000) &&
                    WaitForSingleObject(supervisor,0)==WAIT_TIMEOUT;
            }
            CloseHandle(supervisor);
        }
        if(handles.ready)CloseHandle(handles.ready);
        if(!started && detachEvent)SetEvent(detachEvent);
        return started;
    }
    ~HostProcess(){if(detachEvent){SetEvent(detachEvent);CloseHandle(detachEvent);}}
};
} }
