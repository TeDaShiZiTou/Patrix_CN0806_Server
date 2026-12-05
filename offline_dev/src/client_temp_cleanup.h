#pragma once
#include <windows.h>
#include <string>

namespace client_temp {
constexpr DWORD leaseMagic=0x50435432, guardMagic=0x50474332;
constexpr wchar_t leaseName[]=L"launcher-owner.lock";
struct LeaseRecord {DWORD magic;wchar_t name[64];};
struct GuardRecord {
    DWORD magic;
    HANDLE child, parent, ready, lease, job;
    wchar_t directory[MAX_PATH];
};

inline bool validName(const std::wstring& name) {
    if(name.size()!=45 || name.compare(0,13,L"PatrixClient-"))return false;
    for(size_t i=13;i<name.size();++i)
        if(!((name[i]>=L'0' && name[i]<=L'9') || (name[i]>=L'A' && name[i]<=L'F')))return false;
    return true;
}

// An exclusive lease proves that neither a launcher, client nor cleanup worker
// still owns this directory. Unknown and reparse-point directories are retained.
inline bool cleanupDirectory(const std::wstring& directory, bool retry=false) {
    size_t split=directory.find_last_of(L"\\/");
    if(split==std::wstring::npos || !validName(directory.substr(split+1)))return false;
    DWORD attributes=GetFileAttributesW(directory.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY) ||
       (attributes&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    std::wstring marker=directory+L"\\"+leaseName;
    HANDLE lease=INVALID_HANDLE_VALUE;
    for(int i=0;i<(retry?150:1);++i) {
        lease=CreateFileW(marker.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,
                          FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(lease!=INVALID_HANDLE_VALUE || GetLastError()!=ERROR_SHARING_VIOLATION)break;
        if(retry)Sleep(20);
    }
    if(lease==INVALID_HANDLE_VALUE)return false;
    LeaseRecord record={};DWORD read=0;BY_HANDLE_FILE_INFORMATION info={};
    bool valid=GetFileInformationByHandle(lease,&info)!=FALSE &&
        !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) && !info.nFileSizeHigh &&
        info.nFileSizeLow==sizeof(record) && ReadFile(lease,&record,sizeof(record),&read,nullptr) &&
        read==sizeof(record) && record.magic==leaseMagic && record.name[63]==0 &&
        directory.substr(split+1)==record.name;
    if(!valid){CloseHandle(lease);return false;}
    std::wstring token=directory+L"\\clientcheck.dat";
    bool removed=false;
    for(int i=0;i<(retry?150:1);++i) {
        DWORD tokenAttributes=GetFileAttributesW(token.c_str());
        if(tokenAttributes!=INVALID_FILE_ATTRIBUTES && (tokenAttributes&FILE_ATTRIBUTE_REPARSE_POINT))break;
        if(DeleteFileW(token.c_str()) || GetLastError()==ERROR_FILE_NOT_FOUND){removed=true;break;}
        if(retry)Sleep(20);
    }
    CloseHandle(lease);
    if(!removed)return false; // Keep the marker so a later launch can retry.
    if(!DeleteFileW(marker.c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
    // The game may write other temporary files. Never delete them recursively.
    return RemoveDirectoryW(directory.c_str())!=FALSE;
}

inline void cleanupStale(const wchar_t* base) {
    WIN32_FIND_DATAW entry={};
    HANDLE find=FindFirstFileW((std::wstring(base)+L"PatrixClient-*").c_str(),&entry);
    if(find==INVALID_HANDLE_VALUE)return;
    do {
        if((entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) &&
           !(entry.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) && validName(entry.cFileName))
            cleanupDirectory(std::wstring(base)+entry.cFileName);
    } while(FindNextFileW(find,&entry));
    FindClose(find);
}

// Invoked before any login, LAN service or renderer is created. All capabilities
// arrive through a restricted inherited-handle list, not process IDs or paths.
inline bool runCleanup(int argc, wchar_t** argv, int& code) {
    if(!argv || argc<2 || wcscmp(argv[1],L"--patrix-client-cleanup"))return false;
    code=64;
    if(argc!=3 || !*argv[2])return true;
    for(const wchar_t* p=argv[2];*p;++p)if(*p<L'0' || *p>L'9')return true;
    wchar_t* end=nullptr;unsigned long long number=_wcstoui64(argv[2],&end,10);
    if(!number || *end || number>MAXULONG_PTR)return true;
    HANDLE mapping=(HANDLE)(ULONG_PTR)number;
    auto view=(const GuardRecord*)MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(GuardRecord));
    if(!view)return true;
    GuardRecord record=*view;UnmapViewOfFile(view);CloseHandle(mapping);
    if(record.magic!=guardMagic || record.directory[MAX_PATH-1]!=0 ||
       !GetProcessId(record.child) || !GetProcessId(record.parent) ||
       GetFileType(record.lease)!=FILE_TYPE_DISK)return true;
    HANDLE waits[]={record.child,record.ready,record.parent};
    DWORD outcome=WaitForMultipleObjects(3,waits,FALSE,INFINITE);
    if(outcome==WAIT_OBJECT_0+2) {
        // The launcher disappeared while its new client was still held at startup.
        if(WaitForSingleObject(record.ready,0)!=WAIT_OBJECT_0 &&
           WaitForSingleObject(record.child,0)!=WAIT_OBJECT_0)TerminateProcess(record.child,1);
    } else if(outcome!=WAIT_OBJECT_0 && outcome!=WAIT_OBJECT_0+1)return true;
    if(WaitForSingleObject(record.child,INFINITE)!=WAIT_OBJECT_0)return true;
    CloseHandle(record.child);CloseHandle(record.parent);CloseHandle(record.ready);
    CloseHandle(record.lease);CloseHandle(record.job);
    code=cleanupDirectory(record.directory,true)?0:65;
    return true;
}
}
