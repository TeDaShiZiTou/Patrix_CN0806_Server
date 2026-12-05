#pragma once
#include "wire.h"
#include <algorithm>
#include <map>
#include <tuple>
#include <set>
#include <cstddef>

namespace reborn::lan {
// The caller serializes access. A durable reservation never enters a recipient
// inbox until the sender has saved its debit/outbox and commits the exact bytes.
class MailStore {
    using Key=std::tuple<DWORD,DWORD,DWORD>;
    struct Record {DWORD magic=0x4d4c4150,version=1,committed=0,padding=0;ULONGLONG sequence=0;MailEnvelope mail={};ULONGLONG hash=0;};
    struct Profile {DWORD magic=0x5050414c,version=1;ChatRegistration registration={};DWORD padding=0;ULONGLONG hash=0;};
    struct Card {DWORD magic=0x4341504c,version=1;PlayerProfile profile={};DWORD padding=0;ULONGLONG hash=0;};
    std::wstring directory;
    std::map<Key,Record> records;
    std::map<DWORD,ChatRegistration> profiles;
    std::map<DWORD,PlayerProfile> cards;
    ULONGLONG sequence=0;
    HANDLE owner=INVALID_HANDLE_VALUE;
    static Key key(const MailEnvelope& m){return {m.from,m.kind,m.serial};}
    static ULONGLONG hash(const void* data,size_t size){ULONGLONG n=14695981039346656037ull;for(size_t i=0;i<size;++i){n^=((const BYTE*)data)[i];n*=1099511628211ull;}return n;}
    std::wstring path(const MailEnvelope& m)const{return directory+L"\\"+std::to_wstring(m.from)+L"-"+std::to_wstring(m.kind)+L"-"+std::to_wstring(m.serial)+L".mail";}
    bool write(const std::wstring& target,const void* data,DWORD size){
        std::wstring temporary=target+L".tmp";
        HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;DWORD written=0;
        bool ok=WriteFile(file,data,size,&written,nullptr) && written==size && FlushFileBuffers(file);CloseHandle(file);
        if(ok)ok=MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
        if(!ok)DeleteFileW(temporary.c_str());return ok;
    }
    static bool read(const std::wstring& path,void* data,DWORD size){
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;LARGE_INTEGER length={};DWORD read=0;
        bool ok=GetFileSizeEx(file,&length) && length.QuadPart==size && ReadFile(file,data,size,&read,nullptr) && read==size;CloseHandle(file);return ok;
    }
    static bool validProfile(const ChatRegistration& r){
        if(!r.peer.id || r.peer.id>=0x80000000u || r.peer.sex>65535 || !mailText(r.peer.name,true) || r.blockedCount>512)return false;
        for(DWORD i=0;i<512;++i){if(i>=r.blockedCount){if(r.blocked[i])return false;}
            else if(!r.blocked[i] || r.blocked[i]==r.peer.id || (i && r.blocked[i]<=r.blocked[i-1]))return false;}return true;
    }
public:
    ~MailStore(){if(owner!=INVALID_HANDLE_VALUE)CloseHandle(owner);}
    bool open(const std::wstring& value){
        directory=value;if(!CreateDirectoryW(directory.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
        owner=CreateFileW((directory+L"\\owner.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(owner==INVALID_HANDLE_VALUE)return false;
        for(bool profile:{true,false}){
            WIN32_FIND_DATAW found={};HANDLE search=FindFirstFileW((directory+(profile?L"\\*.peer":L"\\*.mail")).c_str(),&found);
            if(search==INVALID_HANDLE_VALUE){if(GetLastError()!=ERROR_FILE_NOT_FOUND)return false;continue;}
            bool ok=true;std::set<ULONGLONG> sequences;
            do {if(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){ok=false;break;}
                std::wstring name=directory+L"\\"+found.cFileName;
                if(profile){Profile p={};ok=read(name,&p,sizeof(p)) && p.magic==0x5050414c && p.version==1 && !p.padding &&
                        p.hash==hash(&p,offsetof(Profile,hash)) && validProfile(p.registration) && profiles.size()<4096 &&
                        name==directory+L"\\"+std::to_wstring(p.registration.peer.id)+L".peer";
                    if(ok)ok=profiles.emplace(p.registration.peer.id,p.registration).second;
                }else{Record r={};ok=read(name,&r,sizeof(r)) && r.magic==0x4d4c4150 && r.version==1 && !r.padding && r.committed<=1 &&
                        r.hash==hash(&r,offsetof(Record,hash)) && validMail(r.mail) && name==path(r.mail) &&
                        (r.committed?(r.sequence && sequences.insert(r.sequence).second):!r.sequence) && records.size()<65536;
                    if(ok){ok=records.emplace(key(r.mail),r).second;sequence=(std::max)(sequence,r.sequence);}}
                if(!ok)break;
            }while(FindNextFileW(search,&found));DWORD error=GetLastError();FindClose(search);
            if(!ok || error!=ERROR_NO_MORE_FILES)return false;
        }
        WIN32_FIND_DATAW found={};HANDLE search=FindFirstFileW((directory+L"\\*.card").c_str(),&found);
        if(search==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
        bool ok=true;
        do {Card c={};std::wstring name=directory+L"\\"+found.cFileName;
            ok=!(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && read(name,&c,sizeof(c)) && c.magic==0x4341504c && c.version==1 && !c.padding &&
                c.hash==hash(&c,offsetof(Card,hash)) && validPlayerProfile(c.profile) && profiles.count(c.profile.peer.id) && cards.size()<4096 &&
                name==directory+L"\\"+std::to_wstring(c.profile.peer.id)+L".card";
            if(ok)ok=cards.emplace(c.profile.peer.id,c.profile).second;if(!ok)break;
        }while(FindNextFileW(search,&found));DWORD error=GetLastError();FindClose(search);
        return ok && error==ERROR_NO_MORE_FILES;
    }
    bool rememberCard(const ChatRegistration& source,const PlayerProfile& p){
        if(!validPlayerProfile(p) || memcmp(&source.peer,&p.peer,sizeof(p.peer)) || !remember(source))return false;
        auto old=cards.find(p.peer.id);if(old!=cards.end() && !memcmp(&old->second,&p,sizeof(p)))return true;
        if(old==cards.end() && cards.size()>=4096)return false;
        Card c={};c.profile=p;c.hash=hash(&c,offsetof(Card,hash));
        if(!write(directory+L"\\"+std::to_wstring(p.peer.id)+L".card",&c,sizeof(c)))return false;cards[p.peer.id]=p;return true;
    }
    bool lookupCard(DWORD sender,DWORD target,PlayerProfile& p)const{
        MailQuery q={};q.id=target;ChatPeer peer={};auto old=cards.find(target);
        if(old==cards.end() || !lookup(sender,q,peer))return false;p=old->second;return true;
    }
    bool remember(const ChatRegistration& r){
        if(!validProfile(r))return false;auto old=profiles.find(r.peer.id);
        if(old!=profiles.end() && !memcmp(&old->second,&r,sizeof(r)))return true;
        if(old==profiles.end() && profiles.size()>=4096)return false;
        Profile p={};p.registration=r;p.hash=hash(&p,offsetof(Profile,hash));
        if(!write(directory+L"\\"+std::to_wstring(r.peer.id)+L".peer",&p,sizeof(p)))return false;profiles[r.peer.id]=r;return true;
    }
    bool lookup(DWORD sender,const MailQuery& q,ChatPeer& peer)const{
        if(!mailText(q.name) || (!q.id && !q.name[0]))return false;unsigned count=0;
        for(const auto& entry:profiles){const auto& p=entry.second.peer;
            if((q.id?p.id==q.id && (!q.name[0] || !strcmp(p.name,q.name)):!strcmp(p.name,q.name))){peer=p;++count;}}
        if(count!=1 || peer.id==sender)return false;
        auto source=profiles.find(sender),target=profiles.find(peer.id);if(source==profiles.end() || target==profiles.end())return false;
        auto blocked=[](const ChatRegistration& r,DWORD id){return std::binary_search(r.blocked,r.blocked+r.blockedCount,id);};
        return !blocked(source->second,peer.id) && !blocked(target->second,sender);
    }
    bool reserve(DWORD sender,const MailEnvelope& m){
        if(sender!=m.from || !validMail(m))return false;auto old=records.find(key(m));
        if(old!=records.end() && old->second.committed)return !memcmp(&old->second.mail,&m,sizeof(m));
        MailQuery q={};q.id=m.to;memcpy(q.name,m.recipient,sizeof(q.name));ChatPeer target={};
        auto source=profiles.find(sender);
        if(source==profiles.end() || strcmp(source->second.peer.name,m.sender) || !lookup(sender,q,target))return false;
        if(old==records.end() && records.size()>=65536)return false;
        Record r={};r.mail=m;r.hash=hash(&r,offsetof(Record,hash));
        if(!write(path(m),&r,sizeof(r)))return false;records[key(m)]=r;return true;
    }
    bool commit(DWORD sender,const MailEnvelope& m){
        if(sender!=m.from || !validMail(m))return false;auto old=records.find(key(m));
        if(old==records.end() || memcmp(&old->second.mail,&m,sizeof(m)))return false;
        if(old->second.committed)return true;if(sequence==~ULONGLONG(0))return false;
        Record r=old->second;r.committed=1;r.sequence=sequence+1;r.hash=hash(&r,offsetof(Record,hash));
        if(!write(path(m),&r,sizeof(r)))return false;old->second=r;sequence=r.sequence;return true;
    }
    std::vector<MailDelivery> poll(DWORD recipient,ULONGLONG after)const{
        std::vector<MailDelivery> result;
        for(const auto& entry:records){const auto& r=entry.second;if(r.committed && r.mail.to==recipient && r.sequence>after)result.push_back({r.sequence,r.mail});}
        std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.sequence<b.sequence;});
        if(result.size()>32)result.resize(32);return result;
    }
};
}
