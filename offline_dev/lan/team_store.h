#pragma once
#include "wire.h"
#include "../src/native_team_icon.h"
#include "../src/native_team_image.h"
#include <algorithm>
#include <array>
#include <map>
#include <set>

namespace reborn::lan {
// The broker serializes access. Each mutation replaces exactly one team file,
// so membership and leadership never require a cross-file transaction.
class TeamStore {
    struct Invite {DWORD id,token;};
    struct Paid {DWORD actor,committed;TeamRequest request;};
    struct Record {
        DWORD magic=0x544c4150,version=1,status=0,nextToken=1;
        TeamView view={};Invite invites[512]={};Paid create={},icon={};
        DWORD padding=0;ULONGLONG hash=0;
    };
    struct ChatEntry {ChatMessage message={};std::map<DWORD,DWORD> recipients;};
    struct Score {DWORD magic=0x5354414c,version=1,actor=0;TeamContribution value={};ULONGLONG hash=0;};
    std::wstring directory;
    std::map<DWORD,Record> teams;
    std::map<std::pair<DWORD,DWORD>,Score> scores;
    std::array<ChatEntry,128> chat={};
    ULONGLONG sequence_=0;
    static ULONGLONG hash(const void* bytes,size_t size){ULONGLONG n=14695981039346656037ull;for(size_t i=0;i<size;++i){n^=((const BYTE*)bytes)[i];n*=1099511628211ull;}return n;}
    std::wstring path(DWORD id)const{return directory+L"\\"+std::to_wstring(id)+L".team";}
    std::wstring scorePath(DWORD actor,DWORD team)const{return directory+L"\\"+std::to_wstring(actor)+L"-"+std::to_wstring(team)+L".team-score";}
    static bool validScore(const TeamContribution& s){return identity(s.team) && s.wins<=10000000 && s.losses<=10000000 && s.draws<=10000000 && s.points<=10000000;}
    TeamSummary summary(const Record& r)const{
        auto result=r.view.summary;
        for(const auto& e:scores){const auto& value=e.second.value;if(value.team!=result.id)continue;
            result.wins=(std::min<DWORD>)(10000000,result.wins+value.wins);result.losses=(std::min<DWORD>)(10000000,result.losses+value.losses);
            result.draws=(std::min<DWORD>)(10000000,result.draws+value.draws);result.points=(std::min<DWORD>)(10000000,result.points+value.points);}
        return result;
    }
    bool save(Record next){
        next.hash=hash(&next,offsetof(Record,hash));auto target=path(next.view.summary.id),temporary=target+L".tmp";
        HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;DWORD written=0;
        bool ok=WriteFile(file,&next,sizeof(next),&written,nullptr) && written==sizeof(next) && FlushFileBuffers(file);CloseHandle(file);
        if(ok)ok=MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
        if(!ok){DeleteFileW(temporary.c_str());return false;}teams[next.view.summary.id]=next;return true;
    }
    static bool identity(DWORD id){return id && id<0x80000000u;}
    static TeamMember* member(Record& r,DWORD id){for(auto& m:r.view.members)if(m.peer.id==id)return &m;return nullptr;}
    static const TeamMember* member(const Record& r,DWORD id){for(const auto& m:r.view.members)if(m.peer.id==id)return &m;return nullptr;}
    static bool validRequest(const TeamRequest& q){
        if(q.action<TeamCreateReserve || q.action>TeamPaidAbort || !mailText(q.name) || !mailText(q.message) || q.iconSize>4096)return false;
        TeamRequest expected={};expected.action=q.action;expected.team=q.team;
        if(q.action==TeamCreateReserve || q.action==TeamCreateCommit){
            if(!identity(q.team) || !q.serial || strlen(q.name)<3 || strlen(q.name)>16 || strpbrk(q.name,"\r\n=|"))return false;
            expected.serial=q.serial;memcpy(expected.name,q.name,sizeof(q.name));
        }else if(q.action==TeamIconReserve || q.action==TeamIconCommit){
            std::string bytes((const char*)q.icon,q.iconSize);
            if(!q.serial || q.iconSize<100 || !q.iconHash || specialIconHash(bytes)!=q.iconHash || !specialValidImage(bytes))return false;
            expected.serial=q.serial;expected.iconSize=q.iconSize;expected.iconHash=q.iconHash;memcpy(expected.icon,q.icon,q.iconSize);
        }else if(q.action==TeamInvite || q.action==TeamKick || q.action==TeamDuty){
            if(!identity(q.target) || (q.action==TeamDuty && q.value>2))return false;
            expected.target=q.target;if(q.action==TeamDuty)expected.value=q.value;
        }else if(q.action==TeamJoin || q.action==TeamReject){if(!q.value)return false;expected.value=q.value;}
        else if(q.action==TeamAnnouncement){if(strlen(q.message)>200)return false;memcpy(expected.message,q.message,sizeof(q.message));}
        else if(q.action==TeamPaidAbort){if(!q.serial)return false;expected.serial=q.serial;}
        return identity(q.team) && !memcmp(&expected,&q,sizeof(q));
    }
    static bool paidMatches(const Paid& p,DWORD actor,TeamRequest q){
        q.action=p.request.action;return p.actor==actor && !memcmp(&p.request,&q,sizeof(q));
    }
    static bool validRecord(const Record& r){
        const auto& s=r.view.summary;
        if(r.magic!=0x544c4150 || r.version!=1 || r.status>3 || !r.nextToken || r.padding || !identity(s.id) || !identity(s.owner) || !s.revision ||
           !mailText(s.name,true) || strlen(s.name)<3 || strlen(s.name)>16 || strpbrk(s.name,"\r\n=|") || !mailText(s.message) || !s.members || s.members>64 || s.wins || s.losses || s.draws || s.points || r.view.iconSize>4096 ||
           !r.create.actor || r.create.committed>1 || r.create.request.action!=TeamCreateReserve || r.create.request.team!=s.id ||
           !validRequest(r.create.request) || ((r.status==0 || r.status==3)?r.create.committed:!r.create.committed))return false;
        std::set<DWORD> ids,tokens;DWORD owners=0;
        for(DWORD i=0;i<64;++i){const auto& m=r.view.members[i];TeamMember empty={};
            if(i>=s.members){if(memcmp(&m,&empty,sizeof(m)))return false;continue;}
            if(!identity(m.peer.id) || !mailText(m.peer.name,true) || m.peer.sex>65535 || m.online || m.duty>2 || !m.token || m.token>=r.nextToken ||
               !ids.insert(m.peer.id).second || !tokens.insert(m.token).second || ((m.duty==2)!=(m.peer.id==s.owner)))return false;
            owners+=m.duty==2;
        }
        if(owners!=1)return false;
        std::set<DWORD> invited;
        for(const auto& i:r.invites)if((i.id || i.token) && (!identity(i.id) || !i.token || i.token>=r.nextToken || !invited.insert(i.id).second || !tokens.insert(i.token).second))return false;
        if(r.view.iconSize){if(r.view.iconSize<100 || specialIconHash(std::string((const char*)r.view.icon,r.view.iconSize))!=s.iconHash)return false;}
        else if(s.iconHash)return false;
        for(size_t i=r.view.iconSize;i<sizeof(r.view.icon);++i)if(r.view.icon[i])return false;
        Paid empty={};if(!r.icon.actor)return !memcmp(&r.icon,&empty,sizeof(empty));
        return identity(r.icon.actor) && r.icon.committed<=1 && r.icon.request.action==TeamIconReserve && r.icon.request.team==s.id && validRequest(r.icon.request);
    }
public:
    bool open(const std::wstring& value){
        directory=value;WIN32_FIND_DATAW found={};HANDLE search=FindFirstFileW((directory+L"\\*.team").c_str(),&found);
        if(search==INVALID_HANDLE_VALUE){if(GetLastError()!=ERROR_FILE_NOT_FOUND)return false;return openScores();}
        bool ok=true;std::set<DWORD> members;std::set<std::string> names;
        do {Record r={};auto name=directory+L"\\"+found.cFileName;
            HANDLE file=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);DWORD count=0;LARGE_INTEGER size={};
            ok=!(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&size) && size.QuadPart==sizeof(r) &&
               ReadFile(file,&r,sizeof(r),&count,nullptr) && count==sizeof(r);if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
            ok=ok && validRecord(r) && r.hash==hash(&r,offsetof(Record,hash)) && name==path(r.view.summary.id) && teams.size()<512;
            if(ok && r.status<2){std::string key=r.view.summary.name;for(auto& c:key)c=(char)toupper((unsigned char)c);
                ok=names.insert(key).second;
                for(DWORD i=0;i<r.view.summary.members;++i)if(!members.insert(r.view.members[i].peer.id).second)ok=false;}
            if(ok)ok=teams.emplace(r.view.summary.id,r).second;if(!ok)break;
        }while(FindNextFileW(search,&found));DWORD error=GetLastError();FindClose(search);return ok && error==ERROR_NO_MORE_FILES && openScores();
    }
    bool openScores(){
        WIN32_FIND_DATAW found={};HANDLE search=FindFirstFileW((directory+L"\\*.team-score").c_str(),&found);
        if(search==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;bool ok=true;
        do{Score s={};auto name=directory+L"\\"+found.cFileName;HANDLE file=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            DWORD count=0;LARGE_INTEGER size={};ok=!(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&size) && size.QuadPart==sizeof(s) &&
                ReadFile(file,&s,sizeof(s),&count,nullptr) && count==sizeof(s);if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
            ok=ok && s.magic==0x5354414c && s.version==1 && identity(s.actor) && validScore(s.value) && teams.count(s.value.team) &&
                s.hash==hash(&s,offsetof(Score,hash)) && name==scorePath(s.actor,s.value.team) && scores.size()<65536;
            if(ok)ok=scores.emplace(std::make_pair(s.actor,s.value.team),s).second;if(!ok)break;
        }while(FindNextFileW(search,&found));DWORD error=GetLastError();FindClose(search);return ok && error==ERROR_NO_MORE_FILES;
    }
    bool contribute(DWORD actor,const TeamContribution& value){
        if(teamOf(actor)!=value.team || !validScore(value))return false;
        auto key=std::make_pair(actor,value.team);auto existing=scores.find(key);
        if(existing!=scores.end()){
            const auto& old=existing->second.value;if(!memcmp(&old,&value,sizeof(value)))return true;
            if(value.wins<old.wins || value.losses<old.losses || value.draws<old.draws || value.points<old.points)return false;
        }else if(scores.size()>=65536)return false;
        Score next={};next.actor=actor;next.value=value;next.hash=hash(&next,offsetof(Score,hash));auto target=scorePath(actor,value.team),temporary=target+L".tmp";
        HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(file==INVALID_HANDLE_VALUE)return false;
        DWORD written=0;bool ok=WriteFile(file,&next,sizeof(next),&written,nullptr) && written==sizeof(next) && FlushFileBuffers(file);CloseHandle(file);
        if(ok)ok=MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
        if(!ok){DeleteFileW(temporary.c_str());return false;}scores[key]=next;return true;
    }
    DWORD teamOf(DWORD actor,bool reserved=false)const{
        for(const auto& e:teams)if((e.second.status==1 || (reserved && e.second.status==0)) && member(e.second,actor))return e.first;return 0;
    }
    DWORD token(DWORD actor)const{auto team=teams.find(teamOf(actor));auto m=team==teams.end()?nullptr:member(team->second,actor);return m?m->token:0;}
    DWORD ownerOf(DWORD id)const{auto team=teams.find(id);return team!=teams.end() && team->second.status==1?team->second.view.summary.owner:0;}
    ULONGLONG sequence()const{return sequence_;}
    template<class Record> void checkpointChat(Record& r)const{
        r.put(sequence_);for(const auto& entry:chat){r.put(entry.message);r.put((DWORD)entry.recipients.size());
            for(const auto& pair:entry.recipients){r.put(pair.first);r.put(pair.second);}}
    }
    template<class Record> bool restoreChat(Record& r){
        if(!r.get(sequence_))return false;
        for(auto& entry:chat){DWORD count=0;if(!r.get(entry.message) || !r.get(count) || count>64)return false;
            for(DWORD i=0;i<count;++i){DWORD role=0,token=0;if(!r.get(role) || !r.get(token) || !entry.recipients.emplace(role,token).second)return false;}}
        return true;
    }
    bool mutate(const ChatPeer& actor,const TeamRequest& q,const ChatPeer* target=nullptr){
        if(!identity(actor.id) || !validRequest(q))return false;
        auto existing=teams.find(q.team);
        if(q.action==TeamCreateReserve){
            if(existing!=teams.end())return existing->second.status!=3 && paidMatches(existing->second.create,actor.id,q);
            if(teamOf(actor.id,true) || teams.size()>=512)return false;
            for(const auto& e:teams)if(e.second.status<2 && !_stricmp(e.second.view.summary.name,q.name))return false;
            Record r={};auto& s=r.view.summary;s.id=q.team;s.owner=actor.id;s.revision=1;s.members=1;memcpy(s.name,q.name,sizeof(s.name));
            r.view.members[0]={actor,2,0,r.nextToken++};r.create.actor=actor.id;r.create.request=q;return save(r);
        }
        if(existing==teams.end())return false;Record next=existing->second;auto& s=next.view.summary;
        if(q.action==TeamPaidAbort){
            if(next.create.actor==actor.id && next.create.request.serial==q.serial && !next.create.committed && (next.status==0 || next.status==3)){
                next.status=3;return save(next);
            }
            if(next.icon.actor!=actor.id || next.icon.request.serial!=q.serial || next.icon.committed)return false;
            next.icon={};return save(next);
        }
        if(q.action==TeamCreateCommit){
            if(next.status==3 || !paidMatches(next.create,actor.id,q))return false;if(next.create.committed)return true;
            next.create.committed=1;next.status=1;return save(next);
        }
        if(q.action==TeamIconCommit){
            if(!paidMatches(next.icon,actor.id,q))return false;if(next.icon.committed)return true;
            if(next.status!=1 || s.owner!=actor.id)return false;
            next.view.iconSize=q.iconSize;s.iconHash=q.iconHash;memcpy(next.view.icon,q.icon,sizeof(q.icon));next.icon.committed=1;
        }else{
            if(next.status!=1)return false;bool owner=s.owner==actor.id;
            if(q.action==TeamIconReserve){
                if(paidMatches(next.icon,actor.id,q))return true;
                if(!owner || (next.icon.actor && !next.icon.committed))return false;
                next.icon={};next.icon.actor=actor.id;next.icon.request=q;return save(next);
            }
            // A paid icon intent cannot lose its leader before it commits.
            if(next.icon.actor && !next.icon.committed && (q.action==TeamDisband || (q.action==TeamDuty && q.value==2)))return false;
            if(q.action==TeamInvite){
                if(!owner || !target || target->id!=q.target || target->id==actor.id || teamOf(q.target,true) || next.nextToken==0xffffffffu)return false;
                Invite* slot=nullptr;for(auto& i:next.invites)if(i.id==q.target){slot=&i;break;}else if(!i.id && !slot)slot=&i;
                if(!slot)return false;*slot={q.target,next.nextToken++};
            }else if(q.action==TeamJoin || q.action==TeamReject){
                Invite* invite=nullptr;for(auto& i:next.invites)if(i.id==actor.id && i.token==q.value)invite=&i;
                if(!invite)return false;
                if(q.action==TeamJoin){if(teamOf(actor.id,true) || s.members>=64)return false;next.view.members[s.members++]={actor,0,0,invite->token};}
                *invite={};
            }else if(q.action==TeamLeave || q.action==TeamKick){
                DWORD id=q.action==TeamLeave?actor.id:q.target;
                if(id==s.owner || (q.action==TeamKick && !owner))return false;
                DWORD index=0;while(index<s.members && next.view.members[index].peer.id!=id)++index;if(index==s.members)return false;
                for(DWORD i=index;i+1<s.members;++i)next.view.members[i]=next.view.members[i+1];next.view.members[--s.members]={};
            }else if(q.action==TeamDisband){if(!owner)return false;next.status=2;}
            else if(q.action==TeamDuty){
                auto m=member(next,q.target);if(!owner || !m || q.target==actor.id)return false;
                if(q.value==2){member(next,actor.id)->duty=0;s.owner=q.target;}m->duty=q.value;
            }else if(q.action==TeamAnnouncement){if(!owner)return false;memcpy(s.message,q.message,sizeof(s.message));}
            else return false;
        }
        if(s.revision==0xffffffffu)return false;++s.revision;return save(next);
    }
    std::vector<TeamSummary> directoryView()const{std::vector<TeamSummary> result;for(const auto& e:teams)if(e.second.status==1)result.push_back(summary(e.second));return result;}
    bool icon(DWORD id,TeamIcon& value)const{
        auto found=teams.find(id);if(found==teams.end() || found->second.status!=1)return false;
        const auto& view=found->second.view;value={};value.hash=view.summary.iconHash;value.size=view.iconSize;memcpy(value.bytes,view.icon,sizeof(value.bytes));return true;
    }
    bool detail(DWORD actor,DWORD id,TeamView& result,const std::vector<ChatPeer>& online)const{
        auto found=teams.find(id);if(found==teams.end() || found->second.status!=1 || !member(found->second,actor))return false;
        result=found->second.view;result.summary=summary(found->second);
        for(auto& m:result.members)if(m.peer.id)for(const auto& p:online)if(p.id==m.peer.id){m.peer=p;m.online=1;break;}return true;
    }
    TeamPollReply poll(DWORD actor,const std::vector<ChatPeer>& online)const{
        TeamPollReply result={};
        for(const auto& e:teams){const auto& r=e.second;
            if(r.status==0 && r.create.actor==actor)result.pending=r.create.request;
            if(r.status==1 && r.icon.actor==actor && !r.icon.committed)result.pending=r.icon.request;
        }
        DWORD id=teamOf(actor);if(id){detail(actor,id,result.view,online);return result;}
        for(const auto& e:teams)if(e.second.status==1)for(const auto& i:e.second.invites)if(i.id==actor){
            result.offeredTeam=e.first;result.offeredToken=i.token;const auto& s=e.second.view.summary;memcpy(result.teamName,s.name,sizeof(result.teamName));
            const auto* owner=member(e.second,s.owner);if(owner)memcpy(result.inviter,owner->peer.name,sizeof(result.inviter));return result;}
        return result;
    }
    template<class Social> bool publish(const Social& social,DWORD connection,const ChatMessage& input){
        ChatRegistration source={};if(!social.registration(connection,source))return false;DWORD team=teamOf(source.peer.id);
        if(!team || input.sender!=source.peer.id || input.room!=team || input.channel!=8 || input.target || sequence_==~ULONGLONG(0))return false;
        size_t n=0;while(n<_countof(input.body) && input.body[n])++n;if(!n || n==_countof(input.body))return false;
        for(size_t i=n+1;i<_countof(input.body);++i)if(input.body[i])return false;
        ChatEntry entry={};entry.message=input;entry.message.pid=connection;memcpy(entry.message.name,source.peer.name,sizeof(input.name));
        for(const auto& peer:social.directory())if(peer.id!=source.peer.id && teamOf(peer.id)==team && social.mailAllowed(source.peer.id,peer.id))entry.recipients[peer.id]=token(peer.id);
        entry.message.sequence=++sequence_;chat[sequence_%chat.size()]=std::move(entry);return true;
    }
    template<class Social> std::vector<ChatMessage> pollChat(const Social& social,DWORD connection,ULONGLONG& cursor)const{
        std::vector<ChatMessage> result;ChatRegistration recipient={};if(!social.registration(connection,recipient))return result;
        if(sequence_>cursor && sequence_-cursor>chat.size())cursor=sequence_-chat.size();
        while(cursor<sequence_){const auto& entry=chat[++cursor%chat.size()];auto found=entry.recipients.find(recipient.peer.id);
            if(entry.message.sequence!=cursor || found==entry.recipients.end() || found->second!=token(recipient.peer.id) || entry.message.room!=teamOf(recipient.peer.id) ||
               teamOf(entry.message.sender)!=entry.message.room || !social.mailAllowed(entry.message.sender,recipient.peer.id))continue;
            result.push_back(entry.message);
        }return result;
    }
};
}
