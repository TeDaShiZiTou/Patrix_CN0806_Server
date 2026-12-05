#pragma once
#include "wire.h"
#include <wincrypt.h>
#pragma comment(lib,"crypt32.lib")

namespace reborn::lan {
class LobbyRecoveryFile {
    struct Record {
        DWORD version=1,role=0;
        wchar_t endpoint[128]={};
        ResumableLobbyOpen current={},previous={};
    };
    std::wstring path;
    DWORD role=0;
public:
    void bind(const std::wstring& account,DWORD id){path=account+L".lan-recovery";role=id;}
    void remove(){if(!path.empty())DeleteFileW(path.c_str());}
    bool load(ResumableLobbyOpen& current,ResumableLobbyOpen& previous){
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        DWORD size=GetFileSize(file,nullptr),read=0;std::vector<BYTE> bytes(size<=4096?size:0);
        bool ok=!bytes.empty() && ReadFile(file,bytes.data(),(DWORD)bytes.size(),&read,nullptr) && read==bytes.size();CloseHandle(file);
        if(!ok)return false;
        DATA_BLOB input={(DWORD)bytes.size(),bytes.data()},output={};
        if(!CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))return false;
        Record record;wchar_t endpoint[128]={};GetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",endpoint,_countof(endpoint));
        ok=output.cbData==sizeof(record);
        if(ok){memcpy(&record,output.pbData,sizeof(record));ok=record.version==1 && record.role==role &&
            wmemchr(record.endpoint,0,_countof(record.endpoint)) && !wcscmp(record.endpoint,endpoint) && record.current.identity;}
        SecureZeroMemory(output.pbData,output.cbData);LocalFree(output.pbData);
        if(ok){current=record.current;previous=record.previous;}return ok;
    }
    bool save(const ResumableLobbyOpen& current,const ResumableLobbyOpen& previous={}){
        if(path.empty())return true;
        Record record;record.role=role;record.current=current;record.previous=previous;
        DWORD length=GetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",record.endpoint,_countof(record.endpoint));
        if(!length || length>=_countof(record.endpoint))return false;
        DATA_BLOB input={sizeof(record),(BYTE*)&record},output={};
        if(!CryptProtectData(&input,L"Patrix lobby recovery",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))return false;
        std::wstring temporary=path+L".tmp";
        HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_HIDDEN,nullptr);
        DWORD written=0;bool ok=file!=INVALID_HANDLE_VALUE && WriteFile(file,output.pbData,output.cbData,&written,nullptr) &&
            written==output.cbData && FlushFileBuffers(file);
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        SecureZeroMemory(output.pbData,output.cbData);LocalFree(output.pbData);
        if(ok)ok=MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
        if(!ok)DeleteFileW(temporary.c_str());return ok;
    }
};
}
