#pragma once
#include <windows.h>
#include <string>
#include <cwctype>

namespace reborn {
// A writer session lasts from successful login until account switch/process exit.
// Windows closes the lease even after a crash; there is no stale PID lock to clear.
class AccountLease {
    HANDLE file=INVALID_HANDLE_VALUE;
    std::wstring path;
public:
    AccountLease()=default;
    AccountLease(const AccountLease&)=delete;
    AccountLease& operator=(const AccountLease&)=delete;
    ~AccountLease(){release();}
    bool owns(const std::wstring& account)const{return file!=INVALID_HANDLE_VALUE && !_wcsicmp(path.c_str(),account.c_str());}
    bool acquire(const std::wstring& account) {
        if(owns(account))return true;
        HANDLE next=CreateFileW((account+L".session.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_HIDDEN|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        if(next==INVALID_HANDLE_VALUE)return false;
        release();file=next;path=account;return true;
    }
    void release(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);file=INVALID_HANDLE_VALUE;path.clear();}
};
// Serialize cross-account social decisions (name uniqueness, invite and join)
// with saves. The account lease still prevents stale in-memory account writers.
class StoreGate {
    HANDLE mutex=nullptr;bool held=false;
public:
    explicit StoreGate(const std::wstring& directory) {
        unsigned long long hash=14695981039346656037ULL;
        for(wchar_t ch:directory){hash^=(unsigned)towlower(ch);hash*=1099511628211ULL;}
        wchar_t name[96];swprintf_s(name,L"Local\\PatrixReborn.Store.%016llx",hash);
        mutex=CreateMutexW(nullptr,FALSE,name);
        if(mutex){DWORD r=WaitForSingleObject(mutex,5000);held=r==WAIT_OBJECT_0 || r==WAIT_ABANDONED;}
    }
    ~StoreGate(){if(held)ReleaseMutex(mutex);if(mutex)CloseHandle(mutex);}
    explicit operator bool()const{return held;}
    StoreGate(const StoreGate&)=delete;
};
}
