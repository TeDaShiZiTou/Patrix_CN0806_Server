#pragma once
#include <vector>
#include <algorithm>
#include <ctime>
#include "native_enhance_rules.h"
#include "native_team_icon.h"
#include "battle_stats.h"
#include "native_achievement_rules.h"

// Account-local state is committed in the same atomic file as gold/inventory.
// Gifts remain in the sender's committed outbox. Claim receipts and rewards are
// committed together in the recipient, so a restart cannot duplicate a grant.
struct NativeGift {
    DWORD serial=0,to=0,item=0,affection=0;
    std::string recipient,message;
};
struct NativeBoxReceipt {DWORD serial=0,box=0,item=0,gold=0,days=0,quantity=0;ULONGLONG time=0;};
struct NativeMail {DWORD serial=0,id=0,to=0;ULONGLONG time=0;std::string recipient,subject,body;};
struct NativeLanInbox {DWORD id=0;reborn::lan::MailEnvelope mail={};};
struct NativeSpecialState {
    std::map<DWORD,ULONGLONG> expires;
    std::map<DWORD,DWORD> bindings;
    std::map<DWORD,DWORD> friends,affection;
    std::set<DWORD> blacklist;
    std::map<DWORD,reborn::lan::ChatPeer> lanBlockedPeers;
    std::map<DWORD,reborn::lan::BuddyPeer> lanFriendPeers;
    // Only the first five distinct, fully confirmed partners of each type are
    // needed by the native 4039/4041 lifetime thresholds.
    std::set<DWORD> partnerHistory,coupleHistory;
    DWORD partnerKind=1;
    std::vector<NativeGift> outbox;
    std::vector<NativeMail> sentMail;
    std::set<DWORD> readMail,deletedMail;
    DWORD nextMail=1;
    std::set<ULONGLONG> lanRoutes;
    std::vector<reborn::lan::MailEnvelope> lanOutbox;
    std::vector<NativeLanInbox> lanInbox;
    std::set<std::wstring> receipts,deletedGifts;
    DWORD nextGift=1,partner=0,team=0,teamOwner=0;
    std::string teamName,teamMessage,teamIcon;
    DWORD iconHash=0;
    DWORD teamToken=0,nextTeamInvite=1;
    std::map<DWORD,DWORD> teamInvites,teamDeclined;
    DWORD teamRevision=0;
    std::set<DWORD> teamOfficers;
    DWORD nextLanTeamOperation=1;
    reborn::lan::TeamRequest lanTeamPaid={};
    std::string lanTeamEndpoint;
    DWORD nextBoxOpen=1;
    std::vector<NativeBoxReceipt> boxHistory;
    reborn::CombatHistory combat;
    DWORD goldSpent=0;
    std::set<DWORD> achievementEarned,achievementUnread;
};
static NativeSpecialState specialState;
static ULONGLONG specialNow() {return (ULONGLONG)std::time(nullptr);}
static std::wstring specialHex(const std::string& s) {
    if(s.empty())return L"-";
    const wchar_t* digits=L"0123456789abcdef";std::wstring out;
    for(unsigned char c:s){out+=digits[c>>4];out+=digits[c&15];}return out;
}
static std::string specialUnhex(const std::wstring& s) {
    if(s.size()%2)return {};std::string out;
    auto digit=[](wchar_t c)->int {return c>=L'0' && c<=L'9'?c-L'0':c>=L'a' && c<=L'f'?c-L'a'+10:-1;};
    for(size_t i=0;i<s.size();i+=2){int a=digit(s[i]),b=digit(s[i+1]);if(a<0 || b<0)return {};out+=(char)(a*16+b);}return out;
}
struct NativeSpecialSection {
    struct KeyLess {bool operator()(const std::wstring& a,const std::wstring& b)const{return _wcsicmp(a.c_str(),b.c_str())<0;}};
    std::wstring path;
    std::map<std::wstring,std::wstring,KeyLess> values;
    std::map<std::wstring,std::map<std::wstring,std::wstring,KeyLess>,KeyLess> sections;
    bool complete=false;
    explicit NativeSpecialSection(const std::wstring& file,bool correspondence=true,bool load=true):path(file) {
        if(!load)return;
        // Both Windows profile APIs truncate long values. One immutable,
        // share-delete file handle preserves complete receipt lines and avoids
        // rescanning the entire outbox for every MailN/GiftN key.
        HANDLE handle=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(handle==INVALID_HANDLE_VALUE)return;
        LARGE_INTEGER size={};if(!GetFileSizeEx(handle,&size) || size.QuadPart<0 || size.QuadPart>256ll*1024*1024){CloseHandle(handle);return;}
        std::vector<BYTE> bytes((size_t)size.QuadPart);DWORD read=0;
        bool ok=bytes.empty() || (ReadFile(handle,bytes.data(),(DWORD)bytes.size(),&read,nullptr) && read==bytes.size());CloseHandle(handle);if(!ok)return;
        std::wstring document;
        if(bytes.size()>=2 && bytes[0]==0xff && bytes[1]==0xfe){if(bytes.size()%2)return;
            document.resize(bytes.size()/2-1);if(!document.empty())memcpy(document.data(),bytes.data()+2,document.size()*2);
        }else if(!bytes.empty()){int n=MultiByteToWideChar(CP_ACP,0,(const char*)bytes.data(),(int)bytes.size(),nullptr,0);if(!n)return;
            document.resize(n);if(!MultiByteToWideChar(CP_ACP,0,(const char*)bytes.data(),(int)bytes.size(),document.data(),n))return;
        }
        auto trim=[](const std::wstring& text){size_t first=text.find_first_not_of(L" \t\r"),last=text.find_last_not_of(L" \t\r");return first==text.npos?std::wstring():text.substr(first,last-first+1);};
        std::wstring section;size_t start=0;
        while(start<document.size()){size_t end=document.find(L'\n',start);std::wstring row=trim(document.substr(start,end==document.npos?document.npos:end-start));start=end==document.npos?document.size():end+1;
            if(row.empty() || row[0]==L';')continue;
            if(row[0]==L'['){size_t close=row.find(L']');section=close==row.npos?std::wstring():trim(row.substr(1,close-1));continue;}
            if(section.empty())continue;size_t equals=row.find(L'=');if(equals==row.npos)continue;
            std::wstring key=trim(row.substr(0,equals));if(key.empty())continue;
            // Social/team queries need account metadata, not every stored body.
            // Only numbered correspondence rows are omitted; status/serials stay.
            if(!correspondence && !_wcsicmp(section.c_str(),L"Special")){const wchar_t* number=nullptr;
                if(!_wcsnicmp(key.c_str(),L"Mail",4) || !_wcsnicmp(key.c_str(),L"Gift",4))number=key.c_str()+4;
                if(number && *number && wcsspn(number,L"0123456789")==wcslen(number))continue;}
            if(!correspondence && !_wcsicmp(section.c_str(),L"Special") &&
                ((!_wcsnicmp(key.c_str(),L"LanInbox",8) && key.size()>8) || (!_wcsnicmp(key.c_str(),L"LanOutbox",9) && key.size()>9)))continue;
            std::wstring value=trim(row.substr(equals+1));
            // Keep profile-string case/space/outer-quote behavior and the first
            // occurrence of a duplicate key. Mail text itself remains hex.
            if(value.size()>=2 && (value.front()==L'"' || value.front()==L'\'') && value.back()==value.front())value=value.substr(1,value.size()-2);
            if(!_wcsicmp(section.c_str(),L"Special"))values.emplace(std::move(key),std::move(value));
            else sections[section].emplace(std::move(key),std::move(value));
        }
        complete=true;
    }
};
static thread_local const NativeSpecialSection* specialReadSection=nullptr;
struct NativeSpecialSectionScope {
    const NativeSpecialSection* previous;
    explicit NativeSpecialSectionScope(const NativeSpecialSection& section):previous(specialReadSection){specialReadSection=&section;}
    ~NativeSpecialSectionScope(){specialReadSection=previous;}
};
static std::wstring specialRead(const std::wstring& path,const wchar_t* section,const std::wstring& key) {
    if(specialReadSection && specialReadSection->complete && !_wcsicmp(path.c_str(),specialReadSection->path.c_str())){
        const auto* values=&specialReadSection->values;
        if(_wcsicmp(section,L"Special")){auto found=specialReadSection->sections.find(section);
            if(found==specialReadSection->sections.end())return {};values=&found->second;}
        auto found=values->find(key);return found==values->end()?std::wstring():found->second;
    }
    std::vector<wchar_t> buffer(65536);DWORD n=GetPrivateProfileStringW(section,key.c_str(),L"",buffer.data(),(DWORD)buffer.size(),path.c_str());
    return std::wstring(buffer.data(),n);
}
static UINT WINAPI specialProfileInt(LPCWSTR section,LPCWSTR key,INT fallback,LPCWSTR path) {
    if(!specialReadSection || !specialReadSection->complete || _wcsicmp(path,specialReadSection->path.c_str()))
        return GetPrivateProfileIntW(section,key,fallback,path);
    auto value=specialRead(path,section,key);if(value.empty())return (UINT)fallback;
    const wchar_t* p=value.c_str();while(*p && iswspace(*p))++p;
    bool negative=*p==L'-';if(*p==L'-' || *p==L'+')++p;
    unsigned base=10;
    if(*p==L'0' && p[1]){wchar_t prefix=p[1];
        if(prefix==L'x' || prefix==L'o' || prefix==L'b'){base=prefix==L'x'?16u:prefix==L'o'?8u:2u;p+=2;}}
    UINT result=0;
    for(;*p;++p){wchar_t ch=(wchar_t)towlower(*p);unsigned digit=ch>=L'0' && ch<=L'9'?(unsigned)(ch-L'0'):ch>=L'a' && ch<=L'f'?(unsigned)(ch-L'a'+10):16u;
        if(digit>=base)break;result=result*base+digit;}
    return negative?0u-result:result;
}
static std::vector<std::wstring> specialSplit(const std::wstring& s,wchar_t delimiter=L',') {
    std::vector<std::wstring> out;size_t start=0;
    while(start<s.size()){size_t end=s.find(delimiter,start);out.push_back(s.substr(start,end==s.npos?end:end-start));if(end==s.npos)break;start=end+1;}return out;
}
static std::set<DWORD> specialPartnerHistoryIds(const std::wstring& text) {
    std::set<DWORD> ids;
    for(const auto& token:specialSplit(text)) {
        if(ids.size()>=5)break;
        if(token.empty() || token[0]<L'0' || token[0]>L'9')continue;
        wchar_t* end=nullptr;ULONGLONG value=_wcstoui64(token.c_str(),&end,10);
        if(*end || !value || value>=0x80000000u)continue;
        ids.insert((DWORD)value);
    }
    return ids;
}
static ULONGLONG nativeLanRoute(DWORD kind,DWORD serial){return (ULONGLONG(kind)<<32)|serial;}
static std::wstring nativeLanEnvelopeText(const reborn::lan::MailEnvelope& m){
    std::wstring out;
    for(DWORD n:{m.from,m.to,m.serial,m.kind,m.item,m.affection})out+=std::to_wstring(n)+L":";
    return out+std::to_wstring(m.time)+L":"+specialHex(m.sender)+L":"+specialHex(m.recipient)+L":"+specialHex(m.subject)+L":"+specialHex(m.body);
}
static bool nativeReadLanEnvelope(const std::wstring& text,reborn::lan::MailEnvelope& m){
    auto parts=specialSplit(text,L':');if(parts.size()!=11)return false;m={};
    DWORD* fields[]={&m.from,&m.to,&m.serial,&m.kind,&m.item,&m.affection};
    for(size_t i=0;i<7;++i){wchar_t* end=nullptr;ULONGLONG n=_wcstoui64(parts[i].c_str(),&end,10);
        if(parts[i].empty() || parts[i][0]<L'0' || parts[i][0]>L'9' || *end || (i<6 && n>0xffffffffu))return false;
        if(i<6)*fields[i]=(DWORD)n;else m.time=n;}
    char* fieldsText[]={m.sender,m.recipient,m.subject,m.body};const size_t limits[]={sizeof(m.sender),sizeof(m.recipient),sizeof(m.subject),sizeof(m.body)};
    for(size_t i=0;i<4;++i){std::string value=specialUnhex(parts[i+7]);if(value.size()>=limits[i] || value.find('\0')!=std::string::npos)return false;memcpy(fieldsText[i],value.data(),value.size());}
    return reborn::lan::validMail(m);
}
static NativeSpecialState readSpecialState(const std::wstring& path,bool correspondence=true,const NativeSpecialSection* snapshot=nullptr) {
    NativeSpecialSection loaded(path,correspondence,snapshot==nullptr);NativeSpecialSectionScope scope(snapshot?*snapshot:loaded);
    NativeSpecialState s;
    s.combat=reborn::readCombatHistory(path,specialProfileInt);
    if(specialProfileInt(L"AchievementProgress",L"Version",0,path.c_str())==1){
        DWORD spent=specialProfileInt(L"AchievementProgress",L"GoldSpent",0xffffffffu,path.c_str());
        if(spent<=0x7fffffffu)s.goldSpent=spent;
    }
    if(specialProfileInt(L"Achievements",L"Version",0,path.c_str())==1) {
        for(const wchar_t* key:{L"Earned",L"Unread"})for(const auto& token:specialSplit(specialRead(path,L"Achievements",key))) {
            wchar_t* end=nullptr;DWORD code=wcstoul(token.c_str(),&end,10);
            if(token.empty() || token[0]<L'0' || token[0]>L'9' || !end || *end || !achievementSpec(code))continue;
            (!wcscmp(key,L"Earned")?s.achievementEarned:s.achievementUnread).insert(code);
        }
        for(auto it=s.achievementUnread.begin();it!=s.achievementUnread.end();) {
            if(!s.achievementEarned.count(*it))it=s.achievementUnread.erase(it);else ++it;
        }
    }
    s.nextBoxOpen=max(1u,specialProfileInt(L"BoxHistory",L"Next",1,path.c_str()));
    DWORD opens=min(64u,specialProfileInt(L"BoxHistory",L"Count",0,path.c_str()));
    for(DWORD i=0;i<opens;++i){auto section=L"BoxReceipt"+std::to_wstring(i);NativeBoxReceipt r;
        r.serial=specialProfileInt(section.c_str(),L"Serial",0,path.c_str());r.box=specialProfileInt(section.c_str(),L"Box",0,path.c_str());
        r.item=specialProfileInt(section.c_str(),L"Item",0,path.c_str());r.gold=specialProfileInt(section.c_str(),L"Gold",0,path.c_str());
        r.days=specialProfileInt(section.c_str(),L"Days",0,path.c_str());r.quantity=specialProfileInt(section.c_str(),L"Quantity",0,path.c_str());
        r.time=_wcstoui64(specialRead(path,section.c_str(),L"Time").c_str(),nullptr,10);
        if(r.serial && r.serial<s.nextBoxOpen && nativeShopItem(r.box))s.boxHistory.push_back(r);
    }
    s.nextGift=max(1u,specialProfileInt(L"Special",L"NextGift",1,path.c_str()));
    s.partner=specialProfileInt(L"Special",L"Partner",0,path.c_str());
    s.partnerKind=specialProfileInt(L"Special",L"PartnerKind",1,path.c_str());
    if(s.partnerKind!=1 && s.partnerKind!=2)s.partnerKind=1;
    if(specialProfileInt(L"Special",L"PartnerHistoryVersion",0,path.c_str())==1) {
        s.partnerHistory=specialPartnerHistoryIds(specialRead(path,L"Special",L"PartnerHistory2"));
        s.coupleHistory=specialPartnerHistoryIds(specialRead(path,L"Special",L"PartnerHistory1"));
    }
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"Blacklist"))) {
        DWORD id=wcstoul(token.c_str(),nullptr,10);if(id)s.blacklist.insert(id);
    }
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"LanBlockedPeers"))){
        auto parts=specialSplit(token,L':');if(parts.size()!=5 || s.lanBlockedPeers.size()>=512)continue;
        reborn::lan::ChatPeer peer={};DWORD* values[]={&peer.id,&peer.avatar,&peer.experience,&peer.sex};bool valid=true;
        for(int i=0;i<4;++i){wchar_t* end=nullptr;unsigned long long value=_wcstoui64(parts[i].c_str(),&end,10);
            if(parts[i].empty() || parts[i][0]<L'0' || parts[i][0]>L'9' || *end || value>0xffffffffu){valid=false;break;}*values[i]=(DWORD)value;}
        std::string name=specialUnhex(parts[4]);
        if(!valid || !s.blacklist.count(peer.id) || !peer.id || peer.sex>65535 || name.empty() || name.size()>=sizeof(peer.name) || name.find('\0')!=std::string::npos)continue;
        memcpy(peer.name,name.data(),name.size());s.lanBlockedPeers[peer.id]=peer;
    }
    s.team=specialProfileInt(L"Special",L"Team",0,path.c_str());
    s.nextLanTeamOperation=max(1u,specialProfileInt(L"Special",L"NextLanTeamOperation",1,path.c_str()));
    auto paid=specialUnhex(specialRead(path,L"Special",L"LanTeamPaid"));
    if(paid.size()==sizeof(s.lanTeamPaid))memcpy(&s.lanTeamPaid,paid.data(),paid.size());
    s.lanTeamEndpoint=specialUnhex(specialRead(path,L"Special",L"LanTeamEndpoint"));
    s.teamOwner=specialProfileInt(L"Special",L"TeamOwner",0,path.c_str());
    s.teamName=specialUnhex(specialRead(path,L"Special",L"TeamName"));
    s.teamMessage=specialUnhex(specialRead(path,L"Special",L"TeamMessage"));
    s.teamIcon=specialUnhex(specialRead(path,L"Special",L"TeamIcon"));
    s.iconHash=specialProfileInt(L"Special",L"IconHash",0,path.c_str());
    if(!s.teamIcon.empty())specialCompatibleIcon(s.teamIcon,s.iconHash);
    s.teamToken=specialProfileInt(L"Special",L"TeamToken",0,path.c_str());
    s.teamRevision=specialProfileInt(L"Special",L"TeamRevision",0,path.c_str());
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"TeamOfficers"))) {
        DWORD id=wcstoul(token.c_str(),nullptr,10);if(id)s.teamOfficers.insert(id);
    }
    s.nextTeamInvite=max(1u,specialProfileInt(L"Special",L"NextTeamInvite",1,path.c_str()));
    for(const wchar_t* key:{L"TeamInvites",L"TeamDeclined"})for(const auto& token:specialSplit(specialRead(path,L"Special",key))) {
        auto parts=specialSplit(token,L':');if(parts.size()!=2)continue;
        DWORD id=wcstoul(parts[0].c_str(),nullptr,10),serial=wcstoul(parts[1].c_str(),nullptr,10);
        if(id && serial)(!wcscmp(key,L"TeamInvites")?s.teamInvites:s.teamDeclined)[id]=serial;
    }
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"Bindings"))) {
        auto parts=specialSplit(token,L':');if(parts.size()==2){DWORD id=wcstoul(parts[0].c_str(),nullptr,10),target=wcstoul(parts[1].c_str(),nullptr,10);if(enhanceCompatible(id,target))s.bindings[id]=target;}
    }
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"Expires"))) {
        auto parts=specialSplit(token,L':');if(parts.size()==2)s.expires[wcstoul(parts[0].c_str(),nullptr,10)]=_wcstoui64(parts[1].c_str(),nullptr,10);
    }
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"Friends"))) {
        auto parts=specialSplit(token,L':');if(parts.size()==3){DWORD id=wcstoul(parts[0].c_str(),nullptr,10);s.friends[id]=wcstoul(parts[1].c_str(),nullptr,10);s.affection[id]=wcstoul(parts[2].c_str(),nullptr,10);}
    }
    // Read the friend map before accepting its remote metadata. retain only bounded metadata for actual friends.
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"LanFriendPeers"))){
        auto parts=specialSplit(token,L':');if(parts.size()!=8 || s.lanFriendPeers.size()>=512)continue;
        reborn::lan::BuddyPeer value={};auto& peer=value.peer;
        DWORD* values[]={&peer.id,&peer.avatar,&peer.experience,&peer.sex,&value.followsYou,&value.blockedYou,&value.partnerKind};bool valid=true;
        for(int i=0;i<7;++i){wchar_t* end=nullptr;unsigned long long number=_wcstoui64(parts[i].c_str(),&end,10);
            if(parts[i].empty() || parts[i][0]<L'0' || parts[i][0]>L'9' || *end || number>0xffffffffu){valid=false;break;}*values[i]=(DWORD)number;}
        std::string name=specialUnhex(parts[7]);
        if(!valid || !peer.id || peer.id>=0x80000000u || !s.friends.count(peer.id) || s.blacklist.count(peer.id) || peer.sex>65535 ||
           value.followsYou>1 || value.blockedYou>1 || value.partnerKind>2 || (value.blockedYou && (value.followsYou || value.partnerKind)) ||
           (!value.followsYou && value.partnerKind) || name.empty() || name.size()>=sizeof(peer.name) || name.find('\0')!=std::string::npos)continue;
        memcpy(peer.name,name.data(),name.size());s.lanFriendPeers[peer.id]=value;
    }
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"Receipts")))s.receipts.insert(token);
    for(const auto& token:specialSplit(specialRead(path,L"Special",L"DeletedGifts")))s.deletedGifts.insert(token);
    DWORD count=correspondence?min(4096u,specialProfileInt(L"Special",L"Gifts",0,path.c_str())):0;
    for(DWORD i=0;i<count;++i) {
        auto parts=specialSplit(specialRead(path,L"Special",L"Gift"+std::to_wstring(i)),L':');
        if(parts.size()!=6)continue;
        NativeGift g;g.serial=wcstoul(parts[0].c_str(),nullptr,10);g.to=wcstoul(parts[1].c_str(),nullptr,10);g.item=wcstoul(parts[2].c_str(),nullptr,10);g.affection=wcstoul(parts[3].c_str(),nullptr,10);g.recipient=specialUnhex(parts[4]);g.message=specialUnhex(parts[5]);
        if(g.serial && g.to && nativeShopItem(g.item))s.outbox.push_back(g);
    }
    s.nextMail=max(1u,specialProfileInt(L"Special",L"NextMail",1,path.c_str()));
    for(const wchar_t* key:{L"ReadMail",L"DeletedMail"})for(const auto& token:specialSplit(specialRead(path,L"Special",key))){
        DWORD id=wcstoul(token.c_str(),nullptr,10);if(id)(!wcscmp(key,L"ReadMail")?s.readMail:s.deletedMail).insert(id);}
    DWORD mailCount=correspondence?min(4096u,specialProfileInt(L"Special",L"Mails",0,path.c_str())):0;
    for(DWORD i=0;i<mailCount;++i){auto parts=specialSplit(specialRead(path,L"Special",L"Mail"+std::to_wstring(i)),L':');if(parts.size()!=7)continue;
        NativeMail m;m.serial=wcstoul(parts[0].c_str(),nullptr,10);m.id=wcstoul(parts[1].c_str(),nullptr,10);m.to=wcstoul(parts[2].c_str(),nullptr,10);m.time=_wcstoui64(parts[3].c_str(),nullptr,10);
        m.recipient=specialUnhex(parts[4]);m.subject=specialUnhex(parts[5]);m.body=specialUnhex(parts[6]);
        if(m.serial && m.id && m.to && m.subject.size()<=128 && m.body.size()<=4096)s.sentMail.push_back(m);}
    for(const auto& route:specialSplit(specialRead(path,L"Special",L"LanRoutes"))){wchar_t* end=nullptr;ULONGLONG n=_wcstoui64(route.c_str(),&end,10);
        if(!route.empty() && route[0]>=L'0' && route[0]<=L'9' && !*end && DWORD(n) && (n>>32)<=1)s.lanRoutes.insert(n);}
    if(correspondence){
        DWORD outgoing=min(8192u,specialProfileInt(L"Special",L"LanOutgoing",0,path.c_str()));
        for(DWORD i=0;i<outgoing;++i){reborn::lan::MailEnvelope m={};if(nativeReadLanEnvelope(specialRead(path,L"Special",L"LanOutbox"+std::to_wstring(i)),m) && s.lanRoutes.count(nativeLanRoute(m.kind,m.serial)))s.lanOutbox.push_back(m);}
        DWORD incoming=min(4096u,specialProfileInt(L"Special",L"LanIncoming",0,path.c_str()));std::set<DWORD> ids;
        for(DWORD i=0;i<incoming;++i){auto text=specialRead(path,L"Special",L"LanInbox"+std::to_wstring(i));size_t colon=text.find(L':');if(colon==text.npos)continue;
            NativeLanInbox entry;wchar_t* end=nullptr;std::wstring id=text.substr(0,colon);ULONGLONG n=_wcstoui64(id.c_str(),&end,10);
            if(id.empty() || id[0]<L'0' || id[0]>L'9' || *end || !n || n>0xffffffffu || !ids.insert((DWORD)n).second)continue;entry.id=(DWORD)n;
            if(nativeReadLanEnvelope(text.substr(colon+1),entry.mail) && (!entry.mail.kind || nativeShopItem(entry.mail.item)))s.lanInbox.push_back(entry);}
    }
    return s;
}
static std::wstring serializeSpecialState(const NativeSpecialState& s) {
    std::wstring out=L"[Special]\r\nVersion=1\r\nNextGift="+std::to_wstring(s.nextGift)+L"\r\nPartner="+std::to_wstring(s.partner)+L"\r\nTeam="+std::to_wstring(s.team)+L"\r\nTeamOwner="+std::to_wstring(s.teamOwner)+L"\r\nTeamName="+specialHex(s.teamName)+L"\r\nTeamMessage="+specialHex(s.teamMessage)+L"\r\nTeamIcon="+specialHex(s.teamIcon)+L"\r\nIconHash="+std::to_wstring(s.iconHash)+L"\r\nExpires=";
    for(const auto& e:s.expires)out+=std::to_wstring(e.first)+L":"+std::to_wstring(e.second)+L",";
    out+=L"\r\nBindings=";for(const auto& b:s.bindings)out+=std::to_wstring(b.first)+L":"+std::to_wstring(b.second)+L",";
    out+=L"\r\nTeamToken="+std::to_wstring(s.teamToken)+L"\r\nNextTeamInvite="+std::to_wstring(s.nextTeamInvite)+L"\r\nTeamInvites=";
    for(const auto& e:s.teamInvites)out+=std::to_wstring(e.first)+L":"+std::to_wstring(e.second)+L",";
    out+=L"\r\nTeamDeclined=";for(const auto& e:s.teamDeclined)out+=std::to_wstring(e.first)+L":"+std::to_wstring(e.second)+L",";
    out+=L"\r\nTeamRevision="+std::to_wstring(s.teamRevision)+L"\r\nTeamOfficers=";
    for(DWORD id:s.teamOfficers)out+=std::to_wstring(id)+L",";
    out+=L"\r\nNextLanTeamOperation="+std::to_wstring(s.nextLanTeamOperation)+L"\r\nLanTeamEndpoint="+specialHex(s.lanTeamEndpoint)+L"\r\nLanTeamPaid="+
        (s.lanTeamPaid.action?specialHex(std::string((const char*)&s.lanTeamPaid,sizeof(s.lanTeamPaid))):L"-");
    out+=L"\r\nFriends=";for(const auto& e:s.friends){auto a=s.affection.find(e.first);out+=std::to_wstring(e.first)+L":"+std::to_wstring(e.second)+L":"+std::to_wstring(a==s.affection.end()?0:a->second)+L",";}
    out+=L"\r\nPartnerKind="+std::to_wstring(s.partnerKind)+L"\r\nPartnerHistoryVersion=1\r\nPartnerHistory2=";
    for(DWORD id:s.partnerHistory)out+=std::to_wstring(id)+L",";
    out+=L"\r\nPartnerHistory1=";for(DWORD id:s.coupleHistory)out+=std::to_wstring(id)+L",";
    out+=L"\r\nBlacklist=";
    for(DWORD id:s.blacklist)out+=std::to_wstring(id)+L",";
    out+=L"\r\nLanBlockedPeers=";
    for(const auto& value:s.lanBlockedPeers)if(s.blacklist.count(value.first)){
        const auto& peer=value.second;out+=std::to_wstring(peer.id)+L":"+std::to_wstring(peer.avatar)+L":"+std::to_wstring(peer.experience)+L":"+std::to_wstring(peer.sex)+L":"+specialHex(peer.name)+L",";
    }
    out+=L"\r\nLanFriendPeers=";
    for(const auto& entry:s.lanFriendPeers)if(s.friends.count(entry.first) && !s.blacklist.count(entry.first)){
        const auto& value=entry.second;const auto& peer=value.peer;
        out+=std::to_wstring(peer.id)+L":"+std::to_wstring(peer.avatar)+L":"+std::to_wstring(peer.experience)+L":"+std::to_wstring(peer.sex)+L":"+
            std::to_wstring(value.followsYou)+L":"+std::to_wstring(value.blockedYou)+L":"+std::to_wstring(value.partnerKind)+L":"+specialHex(peer.name)+L",";
    }
    out+=L"\r\nReceipts=";for(const auto& key:s.receipts)out+=key+L",";
    out+=L"\r\nDeletedGifts=";for(const auto& key:s.deletedGifts)out+=key+L",";
    out+=L"\r\nGifts="+std::to_wstring(s.outbox.size())+L"\r\n";
    for(size_t i=0;i<s.outbox.size();++i){const auto& g=s.outbox[i];out+=L"Gift"+std::to_wstring(i)+L"="+std::to_wstring(g.serial)+L":"+std::to_wstring(g.to)+L":"+std::to_wstring(g.item)+L":"+std::to_wstring(g.affection)+L":"+specialHex(g.recipient)+L":"+specialHex(g.message)+L"\r\n";}
    out+=L"NextMail="+std::to_wstring(s.nextMail)+L"\r\nReadMail=";for(DWORD id:s.readMail)out+=std::to_wstring(id)+L",";
    out+=L"\r\nDeletedMail=";for(DWORD id:s.deletedMail)out+=std::to_wstring(id)+L",";
    out+=L"\r\nMails="+std::to_wstring(s.sentMail.size())+L"\r\n";
    for(size_t i=0;i<s.sentMail.size();++i){const auto& m=s.sentMail[i];out+=L"Mail"+std::to_wstring(i)+L"="+std::to_wstring(m.serial)+L":"+std::to_wstring(m.id)+L":"+std::to_wstring(m.to)+L":"+std::to_wstring(m.time)+L":"+specialHex(m.recipient)+L":"+specialHex(m.subject)+L":"+specialHex(m.body)+L"\r\n";}
    out+=L"LanRoutes=";for(ULONGLONG route:s.lanRoutes)out+=std::to_wstring(route)+L",";
    out+=L"\r\nLanOutgoing="+std::to_wstring(s.lanOutbox.size())+L"\r\n";
    for(size_t i=0;i<s.lanOutbox.size();++i)out+=L"LanOutbox"+std::to_wstring(i)+L"="+nativeLanEnvelopeText(s.lanOutbox[i])+L"\r\n";
    out+=L"LanIncoming="+std::to_wstring(s.lanInbox.size())+L"\r\n";
    for(size_t i=0;i<s.lanInbox.size();++i)out+=L"LanInbox"+std::to_wstring(i)+L"="+std::to_wstring(s.lanInbox[i].id)+L":"+nativeLanEnvelopeText(s.lanInbox[i].mail)+L"\r\n";
    out+=L"[BoxHistory]\r\nRules=Offline\r\nNext="+std::to_wstring(s.nextBoxOpen)+L"\r\nCount="+std::to_wstring(s.boxHistory.size())+L"\r\n";
    for(size_t i=0;i<s.boxHistory.size();++i){const auto& r=s.boxHistory[i];out+=L"[BoxReceipt"+std::to_wstring(i)+L"]\r\nSerial="+std::to_wstring(r.serial)+L"\r\nBox="+std::to_wstring(r.box)+L"\r\nItem="+std::to_wstring(r.item)+L"\r\nGold="+std::to_wstring(r.gold)+L"\r\nDays="+std::to_wstring(r.days)+L"\r\nQuantity="+std::to_wstring(r.quantity)+L"\r\nTime="+std::to_wstring(r.time)+L"\r\n";}
    out+=L"[Achievements]\r\nVersion=1\r\nEarned=";for(DWORD code:s.achievementEarned)if(achievementSpec(code))out+=std::to_wstring(code)+L",";
    out+=L"\r\nUnread=";for(DWORD code:s.achievementUnread)if(s.achievementEarned.count(code) && achievementSpec(code))out+=std::to_wstring(code)+L",";
    return out+L"\r\n[AchievementProgress]\r\nVersion=1\r\nGoldSpent="+std::to_wstring(s.goldSpent)+L"\r\n"+reborn::combatHistoryText(s.combat);
}
static void recordGoldSpend(DWORD amount) {
    specialState.goldSpent=(DWORD)min(0x7fffffffULL,ULONGLONG(specialState.goldSpent)+amount);
}
#include "native_team_store.h"
static bool specialActive(DWORD id,ULONGLONG now=specialNow()) {
    auto e=specialState.expires.find(id);
    return ownedItems.count(id) && (e==specialState.expires.end() || e->second>now) && (!itemCounts.count(id) || itemCounts.at(id)>0);
}
static DWORD specialMinutes(DWORD id) {
    auto e=specialState.expires.find(id);ULONGLONG now=specialNow();
    // Retail decrements remaining minutes at its inventory maintenance tick.
    // Use a bounded positive display duration for permanent account ownership.
    return e==specialState.expires.end()?14400000u:e->second<=now?0:(DWORD)min(14400000ULL,(e->second-now+59)/60);
}
static void specialSysInventoryRow(BYTE* row,DWORD id) {
    // CPlayerSysItemInfo: +8 quantity, +12 type, +16 remaining minutes.
    // Retail 44EFB0 / 4511D0 seed and decrement the +16 expiry countdown.
    field<DWORD>(row,8)=itemCounts.count(id)?itemCounts.at(id):1;
    field<DWORD>(row,12)=id;field<DWORD>(row,16)=specialMinutes(id);
}
static DWORD specialBonus(bool gold) {
    return specialActive(gold?412005:412004) || specialActive(gold?412007:412006)?2u:1u;
}
static bool specialNormalizeEquipment() {
    const DWORD defaults[]={210041500,220014000,230014500,240135000,0,0};bool changed=false;
    for(int slot=0;slot<6;++slot)if(equippedItems[slot] && !specialActive(equippedItems[slot])){equippedItems[slot]=defaults[slot];if(defaults[slot])ownedItems.insert(defaults[slot]);changed=true;}
    if(!specialActive(avatarId)){avatarId=150179999;ownedItems.insert(avatarId);changed=true;}return changed;
}
static DWORD specialAffection(DWORD id) {
    switch(id){case 414017:return 10;case 414016:return 15;case 414044:return 150;case 414045:return 100;default:return 0;}
}
static bool specialOpenable(DWORD id) {
    return (id>=414006 && id<=414010) || (id>=414013 && id<=414015) || id==414018 || (id>=414019 && id<=414043);
}
static DWORD specialFlags(DWORD id) {
    // CSysItemTypeInfo +20: bit 1 selects the native "get item" button,
    // bit 2 permits UseSysItem. Passive cards deliberately have neither bit.
    return specialOpenable(id) || id==414011 || id==414012?6u:0u;
}
struct NativeAccountRecord {
    DWORD id=0,avatar=0,experience=0;WORD sex=0;std::string name;std::wstring path;NativeSpecialState special;
    std::set<DWORD> owned;
};
struct NativeAccountMetadataCache {
    BY_HANDLE_FILE_INFORMATION stamp={};NativeAccountRecord record;
    size_t bytes=0;
};
static std::map<std::wstring,NativeAccountMetadataCache> specialMetadataCache;
static std::map<std::wstring,NativeAccountMetadataCache> specialCorrespondenceCache;
static size_t specialCorrespondenceCacheBytes=0;
static const size_t specialCorrespondenceCacheLimit=64u*1024*1024;
static size_t specialCorrespondenceBytes(const NativeAccountRecord& r) {
    size_t bytes=sizeof(r)+r.path.capacity()*sizeof(wchar_t)+r.name.capacity()+
        r.special.sentMail.capacity()*sizeof(NativeMail)+r.special.outbox.capacity()*sizeof(NativeGift);
    for(const auto& m:r.special.sentMail)bytes+=m.recipient.capacity()+m.subject.capacity()+m.body.capacity();
    for(const auto& g:r.special.outbox)bytes+=g.recipient.capacity()+g.message.capacity();
    return bytes;
}
static bool specialAccountStamp(const std::wstring& path,BY_HANDLE_FILE_INFORMATION& stamp) {
    HANDLE handle=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle==INVALID_HANDLE_VALUE)return false;bool ok=GetFileInformationByHandle(handle,&stamp)!=0;CloseHandle(handle);return ok;
}
static bool specialSameAccountStamp(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b) {
    return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber && a.nFileIndexHigh==b.nFileIndexHigh && a.nFileIndexLow==b.nFileIndexLow &&
        a.nFileSizeHigh==b.nFileSizeHigh && a.nFileSizeLow==b.nFileSizeLow &&
        a.ftLastWriteTime.dwHighDateTime==b.ftLastWriteTime.dwHighDateTime && a.ftLastWriteTime.dwLowDateTime==b.ftLastWriteTime.dwLowDateTime;
}
static std::vector<NativeAccountRecord> specialAccounts(bool correspondence=false) {
    reborn::StoreGate gate(root);if(!gate || !specialRecoverTeamTransfer())return {};
    std::vector<NativeAccountRecord> rows;WIN32_FIND_DATAW data={};
    std::wstring folder=std::wstring(root)+L"\\RebornData\\";
    HANDLE find=FindFirstFileW((folder+L"native-*.ini").c_str(),&data);if(find==INVALID_HANDLE_VALUE)return rows;
    do {
        std::wstring filename=data.cFileName;
        if(filename.size()!=27 || filename.substr(23)!=L".ini")continue;
        std::wstring path=folder+filename;
        auto& cache=correspondence?specialCorrespondenceCache:specialMetadataCache;
        BY_HANDLE_FILE_INFORMATION stamp={};bool stamped=specialAccountStamp(path,stamp);
        if(stamped){auto found=cache.find(path);
            if(found!=cache.end() && specialSameAccountStamp(found->second.stamp,stamp)){
                rows.push_back(found->second.record);continue;}}
        NativeSpecialSection section(path,correspondence);NativeSpecialSectionScope scope(section);
        if(!specialProfileInt(L"Character",L"Created",0,path.c_str()))continue;
        ULONGLONG hash=_wcstoui64(filename.substr(7,16).c_str(),nullptr,16);
        NativeAccountRecord r;r.id=(DWORD)((hash^(hash>>32))&0x7ffffffe)+1;r.path=path;
        r.name=ansi(specialRead(path,L"Character",L"Name"));if(r.name.empty())continue;
        r.avatar=specialProfileInt(L"Character",L"Avatar",150179999,path.c_str());r.sex=(WORD)specialProfileInt(L"Character",L"Sex",77,path.c_str());
        r.experience=specialProfileInt(L"Progress",L"Experience",0,path.c_str());
        r.special=readSpecialState(path,correspondence,&section);
        for(const auto& token:specialSplit(specialRead(path,L"Inventory",L"Owned"))){DWORD id=wcstoul(token.c_str(),nullptr,10);if(nativeShopItem(id))r.owned.insert(id);}
        if(stamped){
            // Atomic replacement invalidates both projections, including an
            // equal-size body update that preserves the previous timestamp.
            // Keep decoded correspondence separately with a 64 MiB budget.
            if(correspondence){size_t bytes=specialCorrespondenceBytes(r);auto old=cache.find(path);
                if(old!=cache.end()){specialCorrespondenceCacheBytes-=old->second.bytes;cache.erase(old);}
                if(bytes<=specialCorrespondenceCacheLimit){
                    if(cache.size()>=256 || specialCorrespondenceCacheBytes>specialCorrespondenceCacheLimit-bytes){cache.clear();specialCorrespondenceCacheBytes=0;}
                    cache[path]={stamp,r,bytes};specialCorrespondenceCacheBytes+=bytes;
                }
            }else{if(cache.size()>=256)cache.clear();cache[path]={stamp,r,0};}
        }
        rows.push_back(r);
    }while(FindNextFileW(find,&data));FindClose(find);return rows;
}
static DWORD specialEffectiveTeam(const NativeAccountRecord& member,const std::vector<NativeAccountRecord>& accounts) {
    if(reborn::lan::configured())return member.id==localUserId?specialState.team:0;
    if(!member.special.team)return 0;
    for(const auto& owner:accounts)if(owner.special.team==member.special.team && owner.special.teamOwner==owner.id) {
        if(owner.id==member.id)return member.special.team;
        auto invite=owner.special.teamInvites.find(member.id),declined=member.special.teamDeclined.find(member.special.team);
        if(invite!=owner.special.teamInvites.end() && invite->second==member.special.teamToken && member.special.teamToken &&
           (declined==member.special.teamDeclined.end() || declined->second!=invite->second))return member.special.team;
    }return 0;
}
static void specialClearTeam(NativeSpecialState& state) {
    state.team=state.teamOwner=state.teamToken=state.iconHash=0;
    state.teamName.clear();state.teamMessage.clear();state.teamIcon.clear();state.teamInvites.clear();
    state.teamOfficers.clear();
    // Keep invite serials and decline receipts across disband/re-create cycles.
}
static void specialRefreshTeam() {
    if(reborn::lan::configured())return;
    if(!specialRecoverTeamTransfer())return;
    specialSyncTeamState();
    if(!specialState.team)return;
    auto accounts=specialAccounts();NativeAccountRecord self;self.id=localUserId;self.special=specialState;
    if(!specialEffectiveTeam(self,accounts)){specialClearTeam(specialState);return;}
    if(specialState.teamOwner!=localUserId || !specialState.teamInvites.empty())for(const auto& owner:accounts)if(owner.special.team==specialState.team && owner.special.teamOwner==owner.id) {
        specialState.teamOwner=owner.id;
        specialState.teamName=owner.special.teamName;specialState.teamMessage=owner.special.teamMessage;
        specialState.teamIcon=owner.special.teamIcon;specialState.iconHash=owner.special.iconHash;specialState.teamOfficers=owner.special.teamOfficers;break;
    }
}
static bool specialRecordActive(const NativeSpecialState& state,const std::set<DWORD>& owned,DWORD id,ULONGLONG now) {
    auto expiry=state.expires.find(id);return owned.count(id) && (expiry==state.expires.end() || expiry->second>now);
}
static void specialEnhancementSnapshot(DWORD (&ids)[4],const NativeSpecialState& state,const std::set<DWORD>& owned,DWORD target,ULONGLONG now) {
    ZeroMemory(ids,sizeof(ids));if(!specialRecordActive(state,owned,target,now))return;
    unsigned index=0;std::set<DWORD> effects;
    for(const auto& b:state.bindings)if(index<4 && b.second==target && enhanceCompatible(b.first,target) && specialRecordActive(state,owned,b.first,now)) {
        if(effects.insert(enhanceEffect(b.first)).second)ids[index++]=b.first;
    }
}
