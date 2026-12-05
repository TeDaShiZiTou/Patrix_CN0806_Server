#include "wire.h"
#include <mstcpip.h>
#include "../src/local_pvp.h"
#include "room_chat.h"
#include "social_chat.h"
#include "mail_store.h"
#include "team_store.h"
#include "restart_store.h"
#include "supervision.h"
#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <thread>
#include <stdio.h>

using namespace reborn;
static std::recursive_mutex lobbyMutex;
static std::mutex battleMutex,connectionsMutex;
static pvp::Lobby lobby={};
static lan::RoomChatHistory roomChat;
static lan::SocialChatHistory socialChat;
static lan::MailStore mailStore;
static lan::TeamStore teamStore;
static std::set<DWORD> identities;
static std::set<SOCKET> sockets;
static std::atomic<bool> running{true};
static std::atomic<bool> recoveryWriteFailed{false};
static std::atomic<DWORD> nextIdentity{1};
static SOCKET listener=INVALID_SOCKET;
struct ClientWorker {
    std::thread thread;
    std::shared_ptr<std::atomic<bool>> finished;
};
struct LobbySession {
    std::mutex mutex;
    DWORD identity=0;BYTE token[32]={},previousToken[32]={};SOCKET socket=0;
    ULONGLONG detachedAt=0,sequence=0,chatCursor=0,socialCursor=0,teamCursor=0,checkpointAt=0;
    bool closed=false,hasSnapshot=false;
    pvp::Lobby snapshot={};
    std::vector<BYTE> request,reply;
};
static std::mutex lobbySessionsMutex;
static std::map<DWORD,std::shared_ptr<LobbySession>> lobbySessions;
struct Battle {
    DWORD mask=0,ready=0,closed=0,error=0;
    SOCKET sockets[maxPvpPlayers]={};
    ULONGLONG heartbeat[maxPvpPlayers]={};
    std::deque<std::vector<BYTE>> queues[maxPvpPlayers];
    size_t queued[maxPvpPlayers]={};
    pvp::Result results[maxPvpPlayers]={};
    struct Recovery {
        BYTE token[32]={};bool enabled=false;
        BYTE receipt[32]={};
        BYTE reentry[32]={};
        ULONGLONG sequence=0;
        std::vector<BYTE> request,reply;
    } recovery[maxPvpPlayers];
    ULONGLONG checkpointGeneration=0;
    struct Checkpoint {
        enum Phase:DWORD { Idle,Waiting,Staged,Read,Loading };
        DWORD phase=Idle;
        ULONGLONG generation=0,expires=0;
        std::vector<BYTE> data;
    } checkpoint[maxPvpPlayers];
    DWORD authority=0,retired=0;
    ULONGLONG authorityGeneration=0,authorityStamp=0;
    ULONGLONG handoffGeneration=0;
    std::vector<BYTE> authorityState;
};
static std::map<std::string,std::shared_ptr<Battle>> battles;
struct PublishedBattleReceipt {
    ULONGLONG expires=0;
    DWORD mask=0;
    BYTE tokens[maxPvpPlayers][32]={};
    pvp::Result results[maxPvpPlayers]={};
};
static std::map<std::string,PublishedBattleReceipt> publishedReceipts;
static lan::RestartStore restartStore;
enum RestartKind { RestartLobby=1, RestartSession, RestartBattle, RestartReceipt, RestartRoomChat, RestartSocialChat, RestartTeamChat };
static ULONGLONG nextLeaseCheckpoint=0;
static bool hasToken(const BYTE (&token)[32]){
    return std::any_of(token,token+sizeof(token),[](BYTE value){return value!=0;});
}
static bool battleRequestOperation(DWORD operation){
    return (operation>=lan::Ready && operation<=lan::ReadResult) ||
        (operation>=lan::CheckCheckpointDemand && operation<=lan::AcknowledgeBattleCheckpoint) ||
        (operation>=lan::SaveAuthorityCheckpoint && operation<=lan::ReadBattleRole) ||
        operation==lan::SendBatch;
}
static bool checkpointEnabled(const Battle& b){
    for(int i=0;i<maxPvpPlayers;++i)if((b.mask&(1u<<i)) && !hasToken(b.recovery[i].reentry))return false;
    return true;
}
static DWORD checkpointDemand(const Battle& b){
    DWORD mask=0;
    for(int i=1;i<maxPvpPlayers;++i)if(b.checkpoint[i].phase==Battle::Checkpoint::Waiting)mask|=1u<<i;
    return mask;
}
static DWORD checkpointQuarantine(const Battle& b){
    DWORD mask=checkpointDemand(b);
    for(int i=1;i<maxPvpPlayers;++i)if(b.checkpoint[i].phase==Battle::Checkpoint::Loading)mask|=1u<<i;
    return mask;
}
static DWORD handoffBarrier(const Battle& b){
    DWORD mask=0;
    for(int i=0;i<maxPvpPlayers;++i)if(b.handoffGeneration && b.checkpoint[i].generation==b.handoffGeneration &&
       b.checkpoint[i].phase!=Battle::Checkpoint::Idle)mask|=1u<<i;
    return mask;
}
static bool validBattleOpen(const lan::BattleOpen& open){
    return memchr(open.session,0,sizeof(open.session)) && open.session[0] && strspn(open.session,"0123456789abcdefABCDEF-")==strlen(open.session) &&
        open.seat<maxPvpPlayers && (open.mask&1) && open.mask!=1 && !(open.mask&~pvpSeatMask) && (open.mask&(1u<<open.seat));
}
static bool storeFailure(){
    fprintf(stderr,"PATRIX LAN RECOVERY STORE WRITE FAILED\n");fflush(stderr);
    recoveryWriteFailed=true;running=false;return false;
}
static bool readReplay(lan::RestartRecord& row,ULONGLONG sequence,std::vector<BYTE>& request,std::vector<BYTE>& reply,DWORD outer){
    if(!row.getBytes(request,lan::maxPayload) || !row.getBytes(reply,lan::maxPayload))return false;
    if(!sequence)return request.empty() && reply.empty();
    lan::BattleRequestHeader header={};if(request.size()<sizeof(header))return false;
    memcpy(&header,request.data(),sizeof(header));
    return header.sequence==sequence && !header.reserved &&
        (outer==lan::BattleRequest?battleRequestOperation(header.operation):
        (header.operation==lan::LockLobby || header.operation==lan::CommitLobby || (header.operation>=lan::RoomChatSend && header.operation<=lan::TeamContributionPublish)));
}
static ULONGLONG restoreAge(ULONGLONG stamp,ULONGLONG limit){
    ULONGLONG now=lan::restartWallMs();return stamp && stamp<=now?now-stamp:limit+1;
}
static bool saveLobby(lan::RestartStore::Write& write){
    lan::RestartRecord row;row.put(pvp::version);row.put(lobby);row.put(nextIdentity.load());return write.set(RestartLobby,"lobby",row);
}
static bool saveSession(lan::RestartStore::Write& write,LobbySession& session,bool uncertain=false){
    auto key=std::to_string(session.identity);
    if(session.closed)return write.erase(RestartSession,key);
    lan::RestartRecord row;row.put(pvp::version);row.put(session.identity);row.put(session.token);
    if(session.socket || !session.checkpointAt)session.checkpointAt=lan::restartWallMs();
    row.put(session.checkpointAt);row.put(session.sequence);row.put(session.chatCursor);row.put(session.socialCursor);row.put(session.teamCursor);
    row.put(DWORD(session.hasSnapshot));if(session.hasSnapshot)row.put(session.snapshot);
    row.bytes(session.request);row.bytes(session.reply);
    lan::ChatRegistration profile={};lan::FriendsRegistration friends={};
    socialChat.registration(session.identity,profile);socialChat.friendsRegistration(session.identity,friends);
    row.put(profile);row.put(friends);row.put(DWORD(uncertain));row.put(session.previousToken);
    return write.set(RestartSession,key,row);
}
static bool saveBattle(lan::RestartStore::Write& write,const std::string& key,const Battle& b){
    lan::RestartRecord row;row.put(pvp::version);row.put(b.mask);row.put(b.ready);row.put(b.closed);row.put(b.error);row.put(b.results);
    auto wall=lan::restartWallMs(),tick=GetTickCount64();
    for(int i=0;i<maxPvpPlayers;++i){const auto& r=b.recovery[i];
        row.put(r.token);row.put(r.receipt);row.put(DWORD(r.enabled));
        ULONGLONG age=tick>=b.heartbeat[i]?tick-b.heartbeat[i]:0;
        row.put(b.heartbeat[i] && age<wall?wall-age:0);row.put(r.sequence);row.bytes(r.request);row.bytes(r.reply);
        row.put((DWORD)b.queues[i].size());for(const auto& packet:b.queues[i])row.bytes(packet);
    }
    bool optIn=false;for(const auto& r:b.recovery)optIn|=hasToken(r.reentry);
    if(optIn){
        row.put(DWORD(4));row.put(b.checkpointGeneration);
        for(int i=0;i<maxPvpPlayers;++i){const auto& cp=b.checkpoint[i];
            row.put(b.recovery[i].reentry);row.put(cp.phase);row.put(cp.generation);row.put(cp.expires);row.bytes(cp.data);
        }
        row.put(b.authority);row.put(b.retired);row.put(b.authorityGeneration);row.put(b.authorityStamp);row.bytes(b.authorityState);
        row.put(b.handoffGeneration);
    }
    return write.set(RestartBattle,key,row);
}
static bool saveReceipt(lan::RestartStore::Write& write,const std::string& key,const PublishedBattleReceipt& receipt){
    auto tick=GetTickCount64();lan::RestartRecord row;row.put(pvp::version);
    row.put(lan::restartWallMs()+(receipt.expires>tick?receipt.expires-tick:0));
    row.put(receipt.mask);row.put(receipt.tokens);row.put(receipt.results);return write.set(RestartReceipt,key,row);
}
static std::vector<std::pair<int,std::string>> staleRecords;
static bool activeRecoveryLease=false;
static bool loadRestart(int kind,const std::string& key,lan::RestartRecord row){
    DWORD version=0;ULONGLONG tick=GetTickCount64();
    if(!row.get(version) || version!=pvp::version)return false;
    if(kind==RestartLobby){
        DWORD next=0;if(key!="lobby" || !row.get(lobby) || !row.get(next) || lobby.version!=pvp::version || !next || next>=0x80000000u || !row.done())return false;
        nextIdentity=next;return true;
    }
    if(kind==RestartRoomChat)return key=="chat" && roomChat.restore(row) && row.done();
    if(kind==RestartSocialChat)return key=="chat" && socialChat.restore(row) && row.done();
    if(kind==RestartTeamChat)return key=="chat" && teamStore.restoreChat(row) && row.done();
    if(kind==RestartSession){
        auto s=std::make_shared<LobbySession>();DWORD snapshot=0,uncertain=0;ULONGLONG stamp=0;
        lan::ChatRegistration profile={};lan::FriendsRegistration friends={};
        if(!row.get(s->identity) || !(s->identity&0x80000000u) || key!=std::to_string(s->identity) ||
           !row.get(s->token) || !hasToken(s->token) || !row.get(stamp) || !row.get(s->sequence) ||
           !row.get(s->chatCursor) || !row.get(s->socialCursor) || !row.get(s->teamCursor) || !row.get(snapshot) || snapshot>1 ||
           (snapshot && (!row.get(s->snapshot) || s->snapshot.version!=pvp::version)) ||
           !readReplay(row,s->sequence,s->request,s->reply,lan::LobbyRequest) ||
           !row.get(profile) || !row.get(friends) || !row.get(uncertain) || uncertain>1)return false;
        if(!row.done() && !row.get(s->previousToken))return false;
        if(!row.done())return false;
        auto age=restoreAge(stamp,lan::lobbyResumeGraceMs);
        if(age>lan::lobbyResumeGraceMs || uncertain){staleRecords.emplace_back(kind,key);return true;}
        if(lobbySessions.size()>=64)return false;
        s->hasSnapshot=snapshot!=0;s->detachedAt=tick-(std::min)(age,tick);s->checkpointAt=stamp;
        ULONGLONG ignored=0;
        if((profile.peer.id && !socialChat.registerPeer(s->identity,profile,ignored)) ||
           (friends.partnerKind && !socialChat.registerFriends(s->identity,friends)))return false;
        identities.insert(s->identity);lobbySessions.emplace(s->identity,s);activeRecoveryLease=true;
        nextIdentity=(std::max)(nextIdentity.load(),(s->identity&0x7fffffffu)+1);return true;
    }
    lan::BattleOpen open={};if(key.size()>=sizeof(open.session) || key.find('\0')!=std::string::npos)return false;
    memcpy(open.session,key.data(),key.size());
    if(kind==RestartReceipt){
        PublishedBattleReceipt r;ULONGLONG expires=0;auto wall=lan::restartWallMs();
        if(!row.get(expires) || !row.get(r.mask) || !row.get(r.tokens) || !row.get(r.results) || !row.done())return false;
        open.mask=r.mask;if(!validBattleOpen(open))return false;
        if(expires<=wall || expires-wall>lan::battleReceiptLifetimeMs){staleRecords.emplace_back(kind,key);return true;}
        if(publishedReceipts.size()>=128)return false;
        r.expires=tick+expires-wall;return publishedReceipts.emplace(key,r).second;
    }
    if(kind!=RestartBattle)return false;
    auto entry=std::make_shared<Battle>();auto& b=*entry;
    if(!row.get(b.mask) || !row.get(b.ready) || !row.get(b.closed) || !row.get(b.error) || !row.get(b.results) ||
       ((b.ready|b.closed)&~b.mask) || b.error>1)return false;
    open.mask=b.mask;if(!validBattleOpen(open))return false;
    bool active=false;DWORD expiredSeats=0;
    for(int i=0;i<maxPvpPlayers;++i){auto& r=b.recovery[i];DWORD enabled=0,count=0;ULONGLONG stamp=0;
        if(!row.get(r.token) || !row.get(r.receipt) || !row.get(enabled) || enabled>1 || (enabled && (!(b.mask&(1u<<i)) || !hasToken(r.token))) ||
           !row.get(stamp) || !row.get(r.sequence) || (!enabled && r.sequence) || !readReplay(row,r.sequence,r.request,r.reply,lan::BattleRequest) ||
           !row.get(count) || count>=pvp::queueSize/5)return false;
        auto age=restoreAge(stamp,lan::battleResumeGraceMs);
        b.heartbeat[i]=tick-age;
        r.enabled=enabled!=0;
        if((b.mask&(1u<<i)) && stamp && (!r.enabled || age>lan::battleResumeGraceMs))expiredSeats|=1u<<i;
        if(r.enabled && !(b.closed&(1u<<i)))active=true;
        for(DWORD j=0;j<count;++j){std::vector<BYTE> packet;
            if(!row.getBytes(packet,65536) || packet.empty() || (b.queued[i]+=packet.size()+4)>=pvp::queueSize)return false;
            b.queues[i].push_back(std::move(packet));
        }
    }
    if(!row.done()){
        DWORD extension=0;if(!row.get(extension) || (extension!=2 && extension!=3 && extension!=4) || !row.get(b.checkpointGeneration))return false;
        for(int i=0;i<maxPvpPlayers;++i){auto& r=b.recovery[i];auto& cp=b.checkpoint[i];
            if(!row.get(r.reentry) || !row.get(cp.phase) || cp.phase>Battle::Checkpoint::Loading ||
               !row.get(cp.generation) || !row.get(cp.expires) || !row.getBytes(cp.data,lan::battleCheckpointMax))return false;
            if(hasToken(r.reentry) && (!r.enabled || !hasToken(r.receipt) || !memcmp(r.reentry,r.receipt,32) || !memcmp(r.reentry,r.token,32)))return false;
            if(cp.phase!=Battle::Checkpoint::Idle && (!i || !hasToken(r.reentry) || !cp.generation || cp.generation>b.checkpointGeneration))return false;
            if((cp.phase==Battle::Checkpoint::Staged || cp.phase==Battle::Checkpoint::Read)!=!cp.data.empty() ||
               (cp.phase==Battle::Checkpoint::Idle && (cp.generation || cp.expires)) ||
               (cp.phase!=Battle::Checkpoint::Idle && (!cp.expires || cp.expires>lan::restartWallMs()+lan::battleCheckpointLoadMs)) ||
               ((cp.phase==Battle::Checkpoint::Waiting || cp.phase==Battle::Checkpoint::Loading) && !b.queues[i].empty()))return false;
            if(cp.phase!=Battle::Checkpoint::Idle && cp.expires>lan::restartWallMs())expiredSeats&=~(1u<<i);
        }
        if(extension>=3 && (!row.get(b.authority) || !row.get(b.retired) || !row.get(b.authorityGeneration) ||
           !row.get(b.authorityStamp) || !row.getBytes(b.authorityState,lan::battleCheckpointMax) || b.authority>=maxPvpPlayers ||
           !(b.mask&(1u<<b.authority)) || (b.retired&~b.mask) || (b.retired&(1u<<b.authority)) ||
           (b.retired && (!b.authority || !(b.retired&1))) || (!b.retired && b.authority) ||
           ((b.authorityStamp!=0)!=!b.authorityState.empty()) || (b.authorityStamp && !b.authorityGeneration) ||
           (b.authorityGeneration && !checkpointEnabled(b))))return false;
        if(extension==4 && (!row.get(b.handoffGeneration) || b.handoffGeneration>b.checkpointGeneration ||
           (b.handoffGeneration && !b.retired)))return false;
        if(!row.done() || (b.checkpointGeneration && !checkpointEnabled(b)))return false;
    }
    b.closed|=expiredSeats&~b.retired;active=false;
    for(int i=0;i<maxPvpPlayers;++i)if(b.recovery[i].enabled && !(b.closed&(1u<<i)))active=true;
    if(!active){staleRecords.emplace_back(kind,key);return true;}
    activeRecoveryLease=true;
    return battles.size()<128 && battles.emplace(key,entry).second;
}
static std::wstring recoveryStoreDirectory(){
    wchar_t configured[MAX_PATH]={};DWORD n=GetEnvironmentVariableW(L"REBORN_LAN_MAIL_STORE",configured,_countof(configured));
    if(n && n<_countof(configured))return configured;
    wchar_t executable[MAX_PATH]={};n=GetModuleFileNameW(nullptr,executable,_countof(executable));
    if(!n || n>=_countof(executable))return {};
    wchar_t* slash=wcsrchr(executable,L'\\');if(!slash)return {};*slash=0;
    return std::wstring(executable)+L"\\RebornData\\LanMail";
}
static bool hasRecoverableLobbyLease(unsigned port){
    auto directory=recoveryStoreDirectory();if(directory.empty())return false;
    const std::wstring path=directory+L"\\restart-v1-"+std::to_wstring(port)+L".sqlite";
    DWORD attributes=GetFileAttributesW(path.c_str());if(attributes==INVALID_FILE_ATTRIBUTES || (attributes&FILE_ATTRIBUTE_DIRECTORY))return false;
    lan::RestartStore store;if(!store.openReadOnly(path))return false;
    bool active=false;
    bool valid=store.load([&](int kind,const std::string& key,lan::RestartRecord row){
        DWORD version=0;if(!row.get(version) || version!=pvp::version)return false;
        if(kind!=RestartSession)return true;
        DWORD identity=0,snapshot=0,uncertain=0;BYTE token[32]={};ULONGLONG stamp=0,sequence=0,cursor=0;
        pvp::Lobby state={};std::vector<BYTE> request,reply;
        lan::ChatRegistration profile={};lan::FriendsRegistration friends={};BYTE previous[32]={};
        if(!row.get(identity) || !(identity&0x80000000u) || key!=std::to_string(identity) ||
           !row.get(token) || !std::any_of(std::begin(token),std::end(token),[](BYTE value){return value!=0;}) ||
           !row.get(stamp) || !row.get(sequence) || !row.get(cursor) || !row.get(cursor) || !row.get(cursor) ||
           !row.get(snapshot) || snapshot>1 || (snapshot && (!row.get(state) || state.version!=pvp::version)) ||
           !readReplay(row,sequence,request,reply,lan::LobbyRequest) || !row.get(profile) || !row.get(friends) ||
           !row.get(uncertain) || uncertain>1)return false;
        if(!row.done() && !row.get(previous))return false;
        if(!row.done())return false;
        const ULONGLONG age=restoreAge(stamp,lan::lobbyResumeGraceMs);
        if(!uncertain && age<=lan::lobbyResumeGraceMs)active=true;
        return true;
    });
    return valid && active;
}
// Caller holds battleMutex. Keep receipts independent of live queue ownership.
static void retainReceipts(lan::RestartStore::Write& write,const std::string& session,const Battle& battle){
    ULONGLONG now=GetTickCount64();
    for(auto it=publishedReceipts.begin();it!=publishedReceipts.end();){
        if(it->second.expires<=now){write.erase(RestartReceipt,it->first);it=publishedReceipts.erase(it);}else ++it;
    }
    if(publishedReceipts.count(session))return;
    PublishedBattleReceipt record;record.expires=now+lan::battleReceiptLifetimeMs;record.mask=battle.mask;
    bool any=false;
    for(int i=0;i<maxPvpPlayers;++i)if(hasToken(battle.recovery[i].receipt)){
        any=true;memcpy(record.tokens[i],battle.recovery[i].receipt,sizeof(record.tokens[i]));record.results[i]=battle.results[i];
    }
    if(!any)return;
    if(publishedReceipts.size()>=128){
        auto oldest=std::min_element(publishedReceipts.begin(),publishedReceipts.end(),[](const auto& a,const auto& b){return a.second.expires<b.second.expires;});
        write.erase(RestartReceipt,oldest->first);publishedReceipts.erase(oldest);
    }
    saveReceipt(write,session,record);publishedReceipts.emplace(session,std::move(record));
}
static bool battleHealthy(const Battle& b);
static std::string roomBattleKey(const pvp::Room& room){char key[96];sprintf_s(key,"%lx-%lx-%lx",room.owner,room.id,room.started);return key;}
// Called with lobbyMutex, then battleMutex, in that order throughout the server.
static void finishRoomHandoff(pvp::Room& room,DWORD retired=0){
    DWORD host=pvp::hostSeat(room);
    for(DWORD i=0;i<maxPvpPlayers;++i)if((retired&(1u<<i)) || !identities.count(room.members[i].pid))room.members[i]={};
    if(!room.members[host].pid){host=0;while(host<maxPvpPlayers && !room.members[host].pid)++host;}
    if(host==maxPvpPlayers){room={};return;}
    if(host)std::swap(room.members[0],room.members[host]);
    room.owner=room.members[0].pid;room.slots|=pvp::occupied(room)|1u;
    for(auto& member:room.members){member.padding=0;member.ready=0;}
}
static void sweepLobby(){
    for(auto& room:lobby.rooms)if(room.id){
        if(room.started){
            std::lock_guard<std::mutex> lock(battleMutex);auto found=battles.find(roomBattleKey(room));
            if(found!=battles.end() && checkpointEnabled(*found->second)){
                const auto& battle=*found->second;bool changed=false;
                if(battle.retired)for(DWORD i=0;i<maxPvpPlayers;++i){BYTE flag=i==battle.authority?1:0;
                    if(room.members[i].padding!=flag){room.members[i].padding=flag;changed=true;}}
                if(battleHealthy(battle) || battle.results[0].complete){if(changed){++room.generation;++lobby.revision;}continue;}
                room.started=0;finishRoomHandoff(room,battle.retired);++room.generation;++lobby.revision;
                if(!room.id)continue;
            }
        }
        if(!identities.count(room.owner)){room={};++lobby.revision;continue;}
        for(int i=1;i<maxPvpPlayers;++i)if(room.members[i].pid && !identities.count(room.members[i].pid)){
            room.members[i]={};pvp::resetReady(room);room.started=0;++room.generation;++lobby.revision;
        }
    }
}
static void sweepLobbySessions(){
    std::lock_guard<std::mutex> registry(lobbySessionsMutex);
    for(auto it=lobbySessions.begin();it!=lobbySessions.end();){
        auto retained=it->second;auto& session=*retained;std::unique_lock<std::mutex> guard(session.mutex,std::try_to_lock);
        if(!guard.owns_lock() || (!session.closed && (session.socket || GetTickCount64()-session.detachedAt<=lan::lobbyResumeGraceMs))){++it;continue;}
        {std::lock_guard<std::recursive_mutex> lock(lobbyMutex);
            identities.erase(session.identity);socialChat.disconnect(session.identity);sweepLobby();session.closed=true;
            lan::RestartStore::Write write(restartStore);saveLobby(write);saveSession(write,session);
            if(!write.commit()){storeFailure();return;}}
        it=lobbySessions.erase(it);
    }
}
static bool validLobby(const pvp::Lobby& next,DWORD identity){
    if(next.version!=pvp::version || next.nextId<lobby.nextId)return false;
    std::set<DWORD> ids,roomIds,participants;
    for(const auto& room:next.rooms)if(room.id){
        if(!memchr(room.name,0,sizeof(room.name)) || !memchr(room.password,0,sizeof(room.password)) || !memchr(room.options,0,sizeof(room.options)))return false;
        for(const auto& member:room.members)if(member.pid && (!memchr(member.name,0,sizeof(member.name)) || member.inventoryCount>200))return false;
    }
    for(int index=0;index<16;++index){const auto& before=lobby.rooms[index];const auto& after=next.rooms[index];
        for(int i=0;i<maxPvpPlayers;++i)if(after.members[i].padding!=(before.id && before.members[i].pid==after.members[i].pid?before.members[i].padding:0))return false;
        if(!memcmp(&before,&after,sizeof(after)))continue;
        if(!before.id){if(after.id && (after.owner!=identity || after.id<lobby.nextId || pvp::occupied(after)!=1 || after.started || after.generation!=1))return false;}
        else if(before.owner!=identity){
            if(!after.id || before.id!=after.id || before.owner!=after.owner || before.slots!=after.slots || strcmp(before.name,after.name) || strcmp(before.password,after.password))return false;
            if(after.generation!=before.generation+1)return false;
            bool rosterChange=false;
            for(int i=1;i<maxPvpPlayers;++i)if(before.members[i].pid!=after.members[i].pid && (before.members[i].pid==identity || after.members[i].pid==identity))rosterChange=true;
            bool stopped=before.started && !after.started && !pvp::readyMask(after);
            if(before.started && !stopped)return false;
            if(stopped && std::none_of(std::begin(before.members),std::end(before.members),
                [identity](const pvp::Member& member){return member.pid==identity;}))return false;
            if(strcmp(before.options,after.options)){
                bool resolved=false;
                if(!before.started && after.started && pvp::allReady(after)){
                    std::string expected=before.options;auto random=expected.find("GameScene=-1");
                    bool pve=expected.find("GameMode=6|")!=std::string::npos || expected.size()>=10 && expected.compare(expected.size()-10,10,"GameMode=6")==0;
                    if(random!=std::string::npos)for(int scene=0;scene<(pve?2:7);++scene){auto choice=expected;choice.replace(random,12,"GameScene="+std::to_string(scene));if(choice==after.options)resolved=true;}
                }
                if(!resolved)return false;
            }
            int changed=0;
            for(int i=0;i<maxPvpPlayers;++i)if(memcmp(&before.members[i],&after.members[i],sizeof(pvp::Member))){
                ++changed;
                if(before.members[i].pid!=identity && after.members[i].pid!=identity){
                    auto a=before.members[i],b=after.members[i];a.ready=b.ready=0;
                    if(memcmp(&a,&b,sizeof(a)) || after.members[i].ready || !(rosterChange || stopped))return false;
                    continue;
                }
                if(i==0 || (before.members[i].pid && before.members[i].pid!=identity) || (after.members[i].pid && after.members[i].pid!=identity))return false;
                if(after.members[i].pid && !(after.slots&(1u<<i)))return false;
                if(before.members[i].pid && after.members[i].pid && before.members[i].id!=after.members[i].id)return false;
            }
            // Ready reset after a guest departure, join or seat switch may clear other members' flags.
            if(changed>1){
                if(!rosterChange && !stopped)return false;
                for(int i=0;i<maxPvpPlayers;++i){auto a=before.members[i],b=after.members[i];a.ready=b.ready=0;if(a.pid!=identity && b.pid!=identity && memcmp(&a,&b,sizeof(a)))return false;}
            }
            if(after.started && (!pvp::allReady(after) || after.started!=after.generation))return false;
        }
        if(before.id && before.owner==identity && after.id)for(int i=1;i<maxPvpPlayers;++i)if(after.members[i].pid){
            auto a=before.members[i],b=after.members[i];a.ready=b.ready=0;
            if(memcmp(&a,&b,sizeof(a)))return false;
        }
    }
    for(const auto& room:next.rooms)if(room.id){
        if(!roomIds.insert(room.id).second || !(room.slots&1) || (room.slots&~0xffffu) || room.owner!=room.members[0].pid)return false;
        if(!memchr(room.name,0,sizeof(room.name)) || !memchr(room.password,0,sizeof(room.password)) || !memchr(room.options,0,sizeof(room.options)))return false;
        for(const auto& member:room.members)if(member.pid){
            bool retained=false;
            if(!identities.count(member.pid))for(const auto& old:lobby.rooms)if(old.id==room.id && old.started)
                for(const auto& original:old.members)if(original.pid==member.pid){auto a=original,b=member;a.ready=b.ready=0;retained=!memcmp(&a,&b,sizeof(a));}
            if((!identities.count(member.pid) && !retained) || !participants.insert(member.pid).second || !member.id || !ids.insert(member.id).second || !memchr(member.name,0,sizeof(member.name)) || member.ready>1)return false;
        }
    }
    return true;
}
static bool battleHealthy(const Battle& b){
    if(b.error)return false;ULONGLONG now=GetTickCount64(),wall=lan::restartWallMs();
    DWORD active=b.mask&~b.retired;bool loaded=(b.ready&active)==active;
    for(int seat=0;seat<maxPvpPlayers;++seat)if(active&(1u<<seat)){
        if(b.closed&(1u<<seat))return false;
        if(b.checkpoint[seat].expires && wall>=b.checkpoint[seat].expires)return false;
        if(!b.sockets[seat] && b.recovery[seat].enabled && b.checkpoint[seat].phase==Battle::Checkpoint::Idle && now-b.heartbeat[seat]>lan::battleResumeGraceMs)return false;
        if(loaded && b.sockets[seat] && b.checkpoint[seat].phase==Battle::Checkpoint::Idle && now-b.heartbeat[seat]>15000)return false;
    }
    return true;
}
static void invalidateAuthorityCheckpoint(Battle& b){b.authorityStamp=0;b.authorityState.clear();}
static DWORD nextBattleAuthority(const Battle& b){
    const DWORD peers=b.mask&~b.retired&~(1u<<b.authority);
    const ULONGLONG detachedFor=GetTickCount64()-b.heartbeat[b.authority];
    const ULONGLONG wall=lan::restartWallMs();
    if(b.error || b.results[0].complete || !b.authorityStamp || (b.closed&(1u<<b.authority)) ||
       b.sockets[b.authority] || detachedFor<lan::authorityTransferDelayMs || detachedFor>lan::battleResumeGraceMs ||
       b.authorityStamp>wall || wall-b.authorityStamp>detachedFor+lan::authorityCheckpointAgeMs)return maxPvpPlayers;
    DWORD next=maxPvpPlayers;
    for(DWORD i=0;i<maxPvpPlayers;++i)if(peers&(1u<<i)){
        if(!b.sockets[i] || (b.closed&(1u<<i)) || !(b.ready&(1u<<i)) ||
           GetTickCount64()-b.heartbeat[i]>15000 || b.checkpoint[i].phase!=Battle::Checkpoint::Idle)return maxPvpPlayers;
        if(next==maxPvpPlayers)next=i;
    }
    return next;
}
static bool handleAuthorityCheckpoint(Battle& b,DWORD seat,DWORD op,const std::vector<BYTE>& request,std::vector<BYTE>& reply){
    if(!checkpointEnabled(b))return false;
    if(op==lan::SaveAuthorityCheckpoint && !request.empty() && request.size()<=lan::battleCheckpointMax){
        bool save=seat==b.authority && battleHealthy(b) && !b.results[0].complete && (b.ready&b.mask)==b.mask &&
            b.authorityGeneration!=~ULONGLONG(0);
        for(int i=0;i<maxPvpPlayers;++i)if(b.checkpoint[i].phase!=Battle::Checkpoint::Idle)save=false;
        if(save){++b.authorityGeneration;b.authorityStamp=lan::restartWallMs();b.authorityState=request;}
        reply.push_back(save);return true;
    }
    if(op==lan::ReadAuthorityCheckpoint && request.empty()){
        if(seat==nextBattleAuthority(b)){
            lan::BattleCheckpointHeader h={b.authorityGeneration,1u<<seat,0};
            reply.resize(sizeof(h));memcpy(reply.data(),&h,sizeof(h));
            reply.insert(reply.end(),b.authorityState.begin(),b.authorityState.end());
        }
        return true;
    }
    if(op==lan::ClaimBattleAuthority && request.size()==sizeof(ULONGLONG)){
        ULONGLONG generation=0;memcpy(&generation,request.data(),sizeof(generation));
        const auto& recovery=b.recovery[seat];
        // Claim the generation returned to this socket's operation stream,
        // and fence the old authority in the same persisted transaction.
        bool claim=generation==b.authorityGeneration && seat==nextBattleAuthority(b) && recovery.request.size()==sizeof(lan::BattleRequestHeader) &&
            recovery.reply.size()==sizeof(lan::BattleCheckpointHeader)+b.authorityState.size();
        if(claim){
            lan::BattleRequestHeader previous={};lan::BattleCheckpointHeader observed={};
            memcpy(&previous,recovery.request.data(),sizeof(previous));memcpy(&observed,recovery.reply.data(),sizeof(observed));
            claim=previous.operation==lan::ReadAuthorityCheckpoint && observed.generation==generation && observed.seats==(1u<<seat);
        }
        if(claim && b.checkpointGeneration==~ULONGLONG(0))claim=false;
        if(claim){
            // Every survivor returns to the same committed simulation boundary.
            // Packets beyond that boundary belong to the retired authority.
            b.retired|=1u<<b.authority;b.authority=seat;
            b.handoffGeneration=++b.checkpointGeneration;
            for(int i=0;i<maxPvpPlayers;++i){
                b.queues[i].clear();b.queued[i]=0;
                if((b.mask&~b.retired)&(1u<<i)){
                    auto& cp=b.checkpoint[i];cp.phase=Battle::Checkpoint::Staged;
                    cp.generation=b.handoffGeneration;cp.expires=lan::restartWallMs()+lan::battleCheckpointRestoreMs;cp.data=b.authorityState;
                }
            }
            invalidateAuthorityCheckpoint(b);
        }
        reply.push_back(claim);return true;
    }
    if(op==lan::ReadBattleRole && request.empty()){
        const auto phase=b.checkpoint[seat].phase;
        lan::BattleRole role={b.authority,b.retired,DWORD(phase==Battle::Checkpoint::Staged || phase==Battle::Checkpoint::Read),
            handoffBarrier(b),b.handoffGeneration};
        reply.resize(sizeof(role));memcpy(reply.data(),&role,sizeof(role));return true;
    }
    return false;
}
// Only the detached guest can replace its transport credential. The original
// settlement receipt is preserved; it never authorizes a writable attachment.
static bool replaceGuestTransport(Battle& b,const lan::CheckpointBattleOpen& open){
    const auto seat=open.attachment.resume.battle.seat;
    const auto& next=open.attachment.resume.token;
    auto& r=b.recovery[seat];
    if(seat==b.authority || (b.retired&(1u<<seat)) || b.sockets[seat] || !b.sockets[b.authority] || b.results[0].complete ||
       (b.ready&b.mask)!=b.mask || !battleHealthy(b) || !checkpointEnabled(b) ||
       memcmp(r.reentry,open.reentry,32) || memcmp(r.receipt,open.attachment.receipt,32) ||
       !memcmp(r.token,next,32) || b.checkpointGeneration==~ULONGLONG(0))return false;
    auto& cp=b.checkpoint[seat];const auto expires=cp.expires;cp={};cp.phase=Battle::Checkpoint::Waiting;
    cp.phase=Battle::Checkpoint::Loading;
    cp.generation=++b.checkpointGeneration;cp.expires=expires?expires:lan::restartWallMs()+lan::battleCheckpointLoadMs;
    invalidateAuthorityCheckpoint(b);
    memcpy(r.token,next,32);r.sequence=0;r.request.clear();r.reply.clear();
    b.queues[seat].clear();b.queued[seat]=0;
    return true;
}

static bool handleBattleCheckpoint(Battle& b,DWORD seat,DWORD operation,const std::vector<BYTE>& request,std::vector<BYTE>& reply){
    using Phase=Battle::Checkpoint;
    auto& cp=b.checkpoint[seat];
    if(operation==lan::CheckCheckpointDemand && seat==b.authority && request.empty()){
        lan::BattleCheckpointHeader header={b.checkpointGeneration,checkpointDemand(b),0};
        reply.resize(sizeof(header));memcpy(reply.data(),&header,sizeof(header));return true;
    }
    if(!checkpointEnabled(b))return false;
    if(operation==lan::SubmitBattleCheckpoint && seat==b.authority && request.size()>sizeof(lan::BattleCheckpointHeader)){
        lan::BattleCheckpointHeader header={};memcpy(&header,request.data(),sizeof(header));
        // The authority captures on its command thread. All queues for the
        // waiting seats start at the first send after accepting this snapshot.
        bool accepted=!header.reserved && header.seats && header.seats==checkpointDemand(b) &&
            header.generation==b.checkpointGeneration && !b.results[0].complete && battleHealthy(b);
        if(accepted)for(int i=1;i<maxPvpPlayers;++i)if(header.seats&(1u<<i)){
            auto& destination=b.checkpoint[i];destination.phase=Phase::Staged;
            destination.data.assign(request.begin()+sizeof(header),request.end());
        }
        reply.push_back(accepted);return true;
    }
    if(operation==lan::ReadBattleCheckpoint && request.empty()){
        if(cp.phase!=Phase::Staged && cp.phase!=Phase::Read)return true;
        lan::BattleCheckpointHeader header={cp.generation,1u<<seat,0};
        reply.resize(sizeof(header));memcpy(reply.data(),&header,sizeof(header));
        reply.insert(reply.end(),cp.data.begin(),cp.data.end());cp.phase=Phase::Read;return true;
    }
    if(operation==lan::AcknowledgeBattleCheckpoint && request.size()==sizeof(ULONGLONG)){
        ULONGLONG generation=0;memcpy(&generation,request.data(),sizeof(generation));
        bool accepted=cp.phase==Phase::Read && generation==cp.generation && battleHealthy(b);
        if(accepted)cp={};
        reply.push_back(accepted);return true;
    }
    return false;
}
// Called under lobbyMutex after validating a room commit. A stopped room
// cannot resume its old native match; finish any published results normally.
static bool stopBattles(const pvp::Lobby& next,lan::RestartStore::Write& write){
    for(int i=0;i<16;++i){
        const auto& before=lobby.rooms[i];const auto& after=next.rooms[i];
        if(!before.id || !before.started || (before.id==after.id && before.started==after.started))continue;
        char session[96];sprintf_s(session,"%lx-%lx-%lx",before.owner,before.id,before.started);
        auto found=battles.find(session);
        if(found==battles.end())continue;
        auto& battle=*found->second;
        if(!battle.results[0].complete){battle.closed|=battle.mask;if(!saveBattle(write,session,battle))return false;}
    }
    pvp::Lobby normalized=next;
    for(int i=0;i<16;++i)if(lobby.rooms[i].started && normalized.rooms[i].id==lobby.rooms[i].id && !normalized.rooms[i].started){
        auto found=battles.find(roomBattleKey(lobby.rooms[i]));
        if(found!=battles.end() && found->second->retired)finishRoomHandoff(normalized.rooms[i],found->second->retired);
    }
    lobby=normalized;return true;
}
static bool persistLobbyRequest(LobbySession* session,DWORD operation,const pvp::Lobby* next=nullptr){
    std::unique_lock<std::mutex> lock(battleMutex,std::defer_lock);if(next)lock.lock();
    lan::RestartStore::Write write(restartStore);
    if(next && !stopBattles(*next,write))return storeFailure();
    if(operation==lan::CommitLobby || operation==lan::CloseLobby)saveLobby(write);
    if(session)saveSession(write,*session);
    if(operation==lan::RoomChatSend || operation==lan::SocialChatSend || operation==lan::TeamChatSend){
        lan::RestartRecord row;row.put(pvp::version);int kind=RestartRoomChat;
        if(operation==lan::RoomChatSend)roomChat.checkpoint(row);
        else if(operation==lan::SocialChatSend){kind=RestartSocialChat;socialChat.checkpoint(row);}
        else{kind=RestartTeamChat;teamStore.checkpointChat(row);}
        write.set(kind,"chat",row);
    }
    return write.commit() || storeFailure();
}
static bool checkpointLobbyLeases(){
    auto now=lan::restartWallMs();
    std::lock_guard<std::mutex> registry(lobbySessionsMutex);
    for(auto& pair:lobbySessions){auto& session=*pair.second;
        std::unique_lock<std::mutex> guard(session.mutex,std::try_to_lock);
        if(!guard.owns_lock() || session.closed || !session.socket || now-session.checkpointAt<2000)continue;
        std::unique_lock<std::recursive_mutex> lock(lobbyMutex,std::try_to_lock);if(!lock.owns_lock())return true;
        lan::RestartStore::Write write(restartStore);saveSession(write,session);
        if(!write.commit())return storeFailure();
    }
    return true;
}
static bool receiveClientBytes(SOCKET socket,void* bytes,int size){
    DWORD timeout=0;int length=sizeof(timeout);
    if(getsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,&length))return false;
    ULONGLONG deadline=GetTickCount64()+timeout;
    char* next=(char*)bytes;
    while(size>0 && running){
        // On Windows, shutdown(SD_BOTH) can leave another thread blocked in
        // recv until the peer closes. Bound readiness waits so server shutdown
        // can join live workers without depending on remote cooperation.
        ULONGLONG now=GetTickCount64();
        if(timeout && now>=deadline)return false;
        DWORD wait=timeout?(DWORD)min(200ull,deadline-now):200;
        fd_set readable;FD_ZERO(&readable);FD_SET(socket,&readable);
        timeval interval={0,(long)wait*1000};
        int ready=select(0,&readable,nullptr,nullptr,&interval);
        if(ready<0)return false;
        if(!ready)continue;
        int received=recv(socket,next,size,0);if(received<=0)return false;
        next+=received;size-=received;deadline=GetTickCount64()+timeout;
    }
    return size==0;
}
static bool readClientFrame(SOCKET socket,DWORD& operation,std::vector<BYTE>& bytes){
    lan::Header header={};
    if(!receiveClientBytes(socket,&header,sizeof(header)) || header.magic!=lan::magic ||
       header.version!=lan::version || header.size>lan::maxPayload)return false;
    operation=header.operation;bytes.resize(header.size);
    return !header.size || receiveClientBytes(socket,bytes.data(),(int)header.size);
}
static void client(SOCKET socket){
    DWORD identity=0,seat=0;ULONGLONG chatCursor=0,socialCursor=0,teamCursor=0;std::shared_ptr<Battle> battle;std::string battleSession;
    std::shared_ptr<LobbySession> lobbySession;
    std::unique_lock<std::recursive_mutex> transaction(lobbyMutex,std::defer_lock);
    std::vector<BYTE> request;DWORD operation=0;
    while(running && readClientFrame(socket,operation,request)){
        DWORD replyOperation=operation;
        bool ok=true;std::vector<BYTE> reply;
        std::unique_lock<std::mutex> sessionLock;
        std::unique_lock<std::recursive_mutex> lobbyWriteLock;
        pvp::Lobby* updatedLobby=nullptr;
        std::unique_ptr<pvp::Lobby> proposedLobby;
        std::vector<BYTE> lobbyEnvelope;lan::BattleRequestHeader lobbyHeader={};
        bool lobbyWrapped=operation==lan::LobbyRequest;
        if(lobbyWrapped){
            if(!lobbySession || battle || request.size()<sizeof(lobbyHeader))break;
            sessionLock=std::unique_lock<std::mutex>(lobbySession->mutex);
            auto& session=*lobbySession;
            if(session.closed || session.socket!=socket)break;
            memcpy(&lobbyHeader,request.data(),sizeof(lobbyHeader));
            DWORD inner=lobbyHeader.operation;
            if(!lobbyHeader.sequence || lobbyHeader.reserved ||
               !(inner==lan::LockLobby || inner==lan::CommitLobby || (inner>=lan::RoomChatSend && inner<=lan::TeamContributionPublish) || inner==lan::CloseLobby))break;
            if(lobbyHeader.sequence==session.sequence){
                if(request!=session.request)break;
                reply=session.reply;sessionLock.unlock();
                if(!lan::sendFrame(socket,replyOperation,reply.data(),(DWORD)reply.size()))break;
                continue;
            }
            if(lobbyHeader.sequence!=session.sequence+1)break;
            if(session.hasSnapshot && inner!=lan::CommitLobby && inner!=lan::CloseLobby)break;
            lobbyEnvelope=std::move(request);request.assign(lobbyEnvelope.begin()+sizeof(lobbyHeader),lobbyEnvelope.end());operation=inner;
            chatCursor=session.chatCursor;socialCursor=session.socialCursor;teamCursor=session.teamCursor;
            lobbyWriteLock=std::unique_lock<std::recursive_mutex>(lobbyMutex);
            // Team mutations use independent durable files. If interrupted
            // between stores, retire this credential instead of replaying a
            // mutation whose effect may already have been committed.
            if(operation==lan::TeamMutate && request.size()==sizeof(lan::TeamRequest)){
                lan::RestartStore::Write write(restartStore);saveSession(write,session,true);
                if(!write.commit()){storeFailure();break;}
            }
        }else if(lobbySession)break;
        if(operation==lan::Hello && !identity && (request.size()==sizeof(lan::HelloData) || request.size()==sizeof(lan::ExtendedHelloData))){
            lan::HelloData hello={};memcpy(&hello,request.data(),sizeof(hello));
            if(hello.lobbySize!=sizeof(lobby) || hello.resultSize!=sizeof(pvp::Result) || hello.pvpVersion!=pvp::version)break;
            bool extended=request.size()==sizeof(lan::ExtendedHelloData);
            DWORD required=0;if(extended)memcpy(&required,request.data()+sizeof(hello),4);
            if(required&~lan::serverCapabilities)break;
            identity=0x80000000u|nextIdentity.fetch_add(1);
            {std::lock_guard<std::recursive_mutex> lock(lobbyMutex);identities.insert(identity);chatCursor=roomChat.sequence();}
            DWORD idle=0;setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(char*)&idle,sizeof(idle));
            reply.resize(extended?8:4);memcpy(reply.data(),&identity,4);
            if(extended){DWORD capabilities=lan::serverCapabilities;memcpy(reply.data()+4,&capabilities,4);}
        }else if(!identity)break;
        else if(operation==lan::ReplaceLobbyProcess && !battle && !transaction.owns_lock() && request.size()==sizeof(lan::LobbyProcessOpen)){
            lan::LobbyProcessOpen open={};memcpy(&open,request.data(),sizeof(open));
            std::lock_guard<std::mutex> registry(lobbySessionsMutex);
            auto found=lobbySessions.find(open.previous.identity);bool accepted=false;
            if(found!=lobbySessions.end()){
                auto candidate=found->second;std::lock_guard<std::mutex> guard(candidate->mutex);
                std::lock_guard<std::recursive_mutex> lock(lobbyMutex);lan::ChatRegistration profile={};
                bool owner=socialChat.registration(candidate->identity,profile) && profile.peer.id==open.roleId;
                bool initial=!memcmp(candidate->token,open.previous.token,32) && memcmp(open.next,open.previous.token,32);
                bool replay=!memcmp(candidate->token,open.next,32) && !memcmp(candidate->previousToken,open.previous.token,32);
                accepted=owner && !candidate->closed && !candidate->socket && hasToken(open.next) &&
                    GetTickCount64()-candidate->detachedAt<=lan::lobbyResumeGraceMs && (initial || replay);
                if(accepted){
                    identities.erase(identity);identity=candidate->identity;
                    if(initial){memcpy(candidate->previousToken,candidate->token,32);memcpy(candidate->token,open.next,32);}
                    candidate->sequence=0;candidate->request.clear();candidate->reply.clear();candidate->hasSnapshot=false;
                    candidate->socket=socket;lobbySession=candidate;
                    lan::RestartStore::Write write(restartStore);saveSession(write,*candidate);
                    if(!write.commit()){storeFailure();break;}
                }
            }
            if(accepted){reply.resize(4);memcpy(reply.data(),&identity,4);}else reply.push_back(0);
        }
        else if(operation==lan::OpenResumableLobby && !battle && !transaction.owns_lock() && request.size()==sizeof(lan::ResumableLobbyOpen)){
            lan::ResumableLobbyOpen open={};memcpy(&open,request.data(),sizeof(open));bool any=false;for(BYTE byte:open.token)any=any||byte;if(!any)break;
            std::lock_guard<std::mutex> registry(lobbySessionsMutex);
            std::shared_ptr<LobbySession> candidate;
            if(open.identity){auto found=lobbySessions.find(open.identity);if(found==lobbySessions.end())break;candidate=found->second;}
            else {if(lobbySessions.size()>=64)break;candidate=std::make_shared<LobbySession>();candidate->identity=identity;memcpy(candidate->token,open.token,sizeof(open.token));candidate->chatCursor=chatCursor;}
            std::lock_guard<std::mutex> guard(candidate->mutex);
            if(candidate->closed || memcmp(candidate->token,open.token,sizeof(open.token)) ||
               (open.identity && !candidate->socket && GetTickCount64()-candidate->detachedAt>lan::lobbyResumeGraceMs))break;
            if(candidate->socket)shutdown(candidate->socket,SD_BOTH);
            if(open.identity){std::lock_guard<std::recursive_mutex> lock(lobbyMutex);identities.erase(identity);identity=candidate->identity;}
            else lobbySessions.emplace(identity,candidate);
            candidate->socket=socket;lobbySession=candidate;
            {std::lock_guard<std::recursive_mutex> lock(lobbyMutex);
                lan::RestartStore::Write write(restartStore);saveSession(write,*candidate);
                if(!write.commit()){storeFailure();break;}}
            reply.resize(4);memcpy(reply.data(),&identity,4);
        }
        else if(lobbyWrapped && operation==lan::LockLobby && request.empty()){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);sweepLobby();
            lobbySession->snapshot=lobby;lobbySession->hasSnapshot=true;
            reply.resize(sizeof(lobby));memcpy(reply.data(),&lobby,sizeof(lobby));
        }else if(lobbyWrapped && operation==lan::CommitLobby && request.size()==sizeof(lobby) && lobbySession->hasSnapshot){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);sweepLobby();
            // Do not hold the global lobby lock across a detached connection.
            // Read-only commits are harmless; stale mutations must refresh.
            proposedLobby=std::make_unique<pvp::Lobby>();memcpy(proposedLobby.get(),request.data(),sizeof(lobby));
            bool unchanged=!memcmp(proposedLobby.get(),&lobbySession->snapshot,sizeof(lobby));
            ok=unchanged || (!memcmp(&lobby,&lobbySession->snapshot,sizeof(lobby)) && validLobby(*proposedLobby,identity));
            if(ok && !unchanged)updatedLobby=proposedLobby.get();
            lobbySession->hasSnapshot=false;reply.push_back(ok?1:0);
        }else if(lobbyWrapped && operation==lan::CloseLobby && request.empty()){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);lobbySession->closed=true;
            identities.erase(identity);socialChat.disconnect(identity);sweepLobby();reply.push_back(1);
        }
        else if(operation==lan::LockLobby && request.empty() && !transaction.owns_lock() && !battle){
            transaction.lock();DWORD wait=3000;setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(char*)&wait,sizeof(wait));sweepLobby();reply.resize(sizeof(lobby));memcpy(reply.data(),&lobby,sizeof(lobby));
        }else if(operation==lan::CommitLobby && transaction.owns_lock() && request.size()==sizeof(lobby)){
            pvp::Lobby next={};memcpy(&next,request.data(),sizeof(next));ok=validLobby(next,identity);
            if(ok && !persistLobbyRequest(nullptr,operation,&next))break;
            transaction.unlock();DWORD wait=0;setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(char*)&wait,sizeof(wait));reply.push_back(ok?1:0);
        }else if(transaction.owns_lock())break;
        else if(operation==lan::ChatRegister && !battle && request.size()==sizeof(lan::ChatRegistration)){
            lan::ChatRegistration registration={};memcpy(&registration,request.data(),sizeof(registration));
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);lan::ChatRegistration previous={};bool registered=socialChat.registration(identity,previous);
            bool accepted=socialChat.registerPeer(identity,registration,socialCursor);if(accepted && !registered)teamCursor=teamStore.sequence();reply.push_back(accepted?1:0);
        }else if(operation>=lan::TeamMutate && operation<=lan::TeamContributionPublish && !battle){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);lan::ChatRegistration source={};if(!socialChat.registration(identity,source))break;
            if(operation==lan::TeamMutate && request.size()==sizeof(lan::TeamRequest)){
                lan::TeamRequest mutation={};memcpy(&mutation,request.data(),sizeof(mutation));lan::ChatPeer target={};lan::MailQuery query={};query.id=mutation.target;
                bool allowed=mutation.action!=lan::TeamInvite || (mailStore.lookup(source.peer.id,query,target) && socialChat.mailAllowed(source.peer.id,mutation.target));
                if(mutation.action==lan::TeamJoin){lan::MailQuery owner={};owner.id=teamStore.ownerOf(mutation.team);lan::ChatPeer peer={};
                    allowed=owner.id && mailStore.lookup(source.peer.id,owner,peer) && socialChat.mailAllowed(source.peer.id,owner.id);}
                reply.push_back(allowed && teamStore.mutate(source.peer,mutation,target.id?&target:nullptr)?1:0);
            }else if(operation==lan::TeamPoll && request.empty()){
                auto value=teamStore.poll(source.peer.id,socialChat.directory());reply.resize(sizeof(value));memcpy(reply.data(),&value,sizeof(value));
            }else if(operation==lan::TeamDirectory && request.empty()){
                auto values=teamStore.directoryView();reply.resize(values.size()*sizeof(lan::TeamSummary));if(!reply.empty())memcpy(reply.data(),values.data(),reply.size());
            }else if(operation==lan::TeamDetail && request.size()==sizeof(DWORD)){
                DWORD id=0;memcpy(&id,request.data(),sizeof(id));lan::TeamView value={};
                if(teamStore.detail(source.peer.id,id,value,socialChat.directory())){reply.resize(sizeof(value));memcpy(reply.data(),&value,sizeof(value));}
            }else if(operation==lan::TeamChatSend && request.size()==sizeof(lan::ChatMessage)){
                lan::ChatMessage message={};memcpy(&message,request.data(),sizeof(message));reply.push_back(teamStore.publish(socialChat,identity,message)?1:0);
            }else if(operation==lan::TeamChatPoll && request.empty()){
                auto messages=teamStore.pollChat(socialChat,identity,teamCursor);reply.resize(messages.size()*sizeof(lan::ChatMessage));if(!reply.empty())memcpy(reply.data(),messages.data(),reply.size());
            }else if(operation==lan::TeamIconLookup && request.size()==sizeof(DWORD)){
                DWORD id=0;memcpy(&id,request.data(),sizeof(id));lan::TeamIcon value={};
                if(teamStore.icon(id,value)){reply.resize(sizeof(value));memcpy(reply.data(),&value,sizeof(value));}
            }else if(operation==lan::TeamContributionPublish && request.size()==sizeof(lan::TeamContribution)){
                lan::TeamContribution value={};memcpy(&value,request.data(),sizeof(value));reply.push_back(teamStore.contribute(source.peer.id,value)?1:0);
            }else break;
        }else if(operation>=lan::MailProfile && operation<=lan::MailPoll && !battle){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);lan::ChatRegistration source={};
            if(!socialChat.registration(identity,source))break;
            if(operation==lan::MailProfile && request.size()==sizeof(source)){
                lan::ChatRegistration incoming={};memcpy(&incoming,request.data(),sizeof(incoming));
                reply.push_back(!memcmp(&incoming,&source,sizeof(source)) && mailStore.remember(incoming)?1:0);
            }else if(operation==lan::MailLookup && request.size()==sizeof(lan::MailQuery)){
                lan::MailQuery query={};memcpy(&query,request.data(),sizeof(query));lan::ChatPeer peer={};
                if(mailStore.lookup(source.peer.id,query,peer) && socialChat.mailAllowed(source.peer.id,peer.id)){reply.resize(sizeof(peer));memcpy(reply.data(),&peer,sizeof(peer));}
            }else if((operation==lan::MailReserve || operation==lan::MailCommit) && request.size()==sizeof(lan::MailEnvelope)){
                lan::MailEnvelope mail={};memcpy(&mail,request.data(),sizeof(mail));
                reply.push_back((operation==lan::MailReserve?(socialChat.mailAllowed(source.peer.id,mail.to) && mailStore.reserve(source.peer.id,mail)):mailStore.commit(source.peer.id,mail))?1:0);
            }else if(operation==lan::MailPoll && request.size()==sizeof(ULONGLONG)){
                ULONGLONG after=0;memcpy(&after,request.data(),sizeof(after));auto letters=mailStore.poll(source.peer.id,after);
                reply.resize(letters.size()*sizeof(lan::MailDelivery));if(!reply.empty())memcpy(reply.data(),letters.data(),reply.size());
            }else break;
        }else if(operation==lan::PlayerProfileRegister && !battle && request.size()==sizeof(lan::PlayerProfile)){
            lan::PlayerProfile profile={};memcpy(&profile,request.data(),sizeof(profile));
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);lan::ChatRegistration source={};
            reply.push_back(socialChat.registration(identity,source) && mailStore.rememberCard(source,profile)?1:0);
        }else if(operation==lan::PlayerProfileLookup && !battle && request.size()==sizeof(DWORD)){
            DWORD target=0;memcpy(&target,request.data(),sizeof(target));
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);lan::ChatRegistration source={};lan::PlayerProfileView view={};
            if(socialChat.registration(identity,source) && socialChat.mailAllowed(source.peer.id,target) && mailStore.lookupCard(source.peer.id,target,view.profile)){
                for(const auto& peer:socialChat.directory())if(peer.id==target)view.online=1;
                reply.resize(sizeof(view));memcpy(reply.data(),&view,sizeof(view));
            }
        }else if(operation==lan::FriendsRegister && !battle && request.size()==sizeof(lan::FriendsRegistration)){
            lan::FriendsRegistration registration={};memcpy(&registration,request.data(),sizeof(registration));
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);reply.push_back(socialChat.registerFriends(identity,registration)?1:0);
        }else if(operation==lan::FriendsDirectory && !battle && request.empty()){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);std::vector<lan::BuddyPeer> peers;
            if(!socialChat.friendsDirectory(identity,peers))break;
            reply.resize(peers.size()*sizeof(lan::BuddyPeer));if(!reply.empty())memcpy(reply.data(),peers.data(),reply.size());
        }else if(operation==lan::SocialChatSend && !battle && request.size()==sizeof(lan::ChatMessage)){
            lan::ChatMessage message={};memcpy(&message,request.data(),sizeof(message));
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);reply.push_back(socialChat.publish(identity,message)?1:0);
        }else if(operation==lan::SocialChatPoll && !battle && request.empty()){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);auto messages=socialChat.poll(identity,socialCursor);
            reply.resize(messages.size()*sizeof(lan::ChatMessage));if(!reply.empty())memcpy(reply.data(),messages.data(),reply.size());
        }else if(operation==lan::ChatDirectory && !battle && request.empty()){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);auto peers=socialChat.directory();
            reply.resize(peers.size()*sizeof(lan::ChatPeer));if(!reply.empty())memcpy(reply.data(),peers.data(),reply.size());
        }
        else if(operation==lan::RoomChatSend && !battle && request.size()==sizeof(lan::ChatMessage)){
            lan::ChatMessage message={};memcpy(&message,request.data(),sizeof(message));
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);sweepLobby();
            reply.push_back(roomChat.publish(lobby,identity,message)?1:0);
        }else if(operation==lan::RoomChatPoll && !battle && request.empty()){
            std::lock_guard<std::recursive_mutex> lock(lobbyMutex);sweepLobby();
            auto messages=roomChat.poll(lobby,identity,chatCursor);
            reply.resize(messages.size()*sizeof(lan::ChatMessage));
            if(!reply.empty())memcpy(reply.data(),messages.data(),reply.size());
        }
        else if(operation==lan::ReadBattleReceipt && !battle && !transaction.owns_lock() && request.size()==sizeof(lan::BattleReceiptQuery)){
            lan::BattleReceiptQuery query={};memcpy(&query,request.data(),sizeof(query));
            reply.push_back(0);
            if(validBattleOpen(query.battle) && hasToken(query.receipt) && query.roleId){
                std::lock_guard<std::mutex> lock(battleMutex);
                auto found=publishedReceipts.find(query.battle.session);
                if(found!=publishedReceipts.end()){
                    const auto& record=found->second;DWORD owner=query.battle.seat;
                    if(record.expires>GetTickCount64() && record.mask==query.battle.mask && record.results[owner].complete==1 &&
                       record.results[owner].id==query.roleId && !memcmp(record.tokens[owner],query.receipt,sizeof(query.receipt))){
                        reply.resize(sizeof(pvp::Result));memcpy(reply.data(),&record.results[owner],reply.size());
                    }
                }
            }
        }
        else if(!battle && ((operation==lan::OpenBattle && request.size()==sizeof(lan::BattleOpen)) ||
                           ((operation==lan::OpenResumableBattle || operation==lan::ResumeCheckpointTransport) && request.size()==sizeof(lan::ResumableBattleOpen)) ||
                           (operation==lan::OpenReceiptBattle && request.size()==sizeof(lan::ReceiptBattleOpen)) ||
                           ((operation==lan::OpenCheckpointBattle || operation==lan::ReenterCheckpointBattle) && request.size()==sizeof(lan::CheckpointBattleOpen)))){
            lan::BattleOpen open={};memcpy(&open,request.data(),sizeof(open));
            bool resumable=operation!=lan::OpenBattle,checkpoint=operation==lan::OpenCheckpointBattle || operation==lan::ReenterCheckpointBattle;
            bool reenter=operation==lan::ReenterCheckpointBattle,checkpointResume=operation==lan::ResumeCheckpointTransport;
            BYTE token[32]={},receipt[32]={};
            if(resumable){memcpy(token,request.data()+sizeof(open),sizeof(token));if(!hasToken(token))break;}
            if(operation==lan::OpenReceiptBattle || checkpoint){
                memcpy(receipt,request.data()+sizeof(lan::ResumableBattleOpen),sizeof(receipt));
                if(!hasToken(receipt) || !memcmp(token,receipt,sizeof(token)))break;
            }
            lan::CheckpointBattleOpen checkpointOpen={};
            if(checkpoint){
                memcpy(&checkpointOpen,request.data(),sizeof(checkpointOpen));
                if(!hasToken(checkpointOpen.reentry) || !memcmp(token,checkpointOpen.reentry,32) || !memcmp(receipt,checkpointOpen.reentry,32))break;
            }
            if(!validBattleOpen(open))break;
            std::lock_guard<std::mutex> lock(battleMutex);
            lan::RestartStore::Write write(restartStore);
            for(auto it=battles.begin();it!=battles.end();){bool active=false;for(int i=0;i<maxPvpPlayers;++i)if(it->second->sockets[i] || (it->second->recovery[i].enabled && !(it->second->closed&(1u<<i)) && GetTickCount64()-it->second->heartbeat[i]<=lan::battleResumeGraceMs))active=true;if(!active){write.erase(RestartBattle,it->first);it=battles.erase(it);}else ++it;}
            if(!write.commit()){storeFailure();break;}
            if(!battles.count(open.session)){
                if(reenter || checkpointResume)break;
                auto published=publishedReceipts.find(open.session);
                if(published!=publishedReceipts.end() && published->second.expires>GetTickCount64())break;
            }
            auto& entry=battles[open.session];if(!entry){if(battles.size()>128){battles.erase(open.session);break;}entry=std::make_shared<Battle>();entry->mask=open.mask;}
            auto& recovery=entry->recovery[open.seat];
            if(entry->retired&(1u<<open.seat))break;
            bool returning=resumable && recovery.enabled;
            if(checkpointResume && (!returning || !hasToken(recovery.reentry)))break;
            if(entry->mask!=open.mask || entry->error || ((entry->closed&~entry->retired) && !(returning && entry->results[open.seat].complete && !(entry->closed&(1u<<open.seat)))))break;
            if(reenter){
                if(!returning || !replaceGuestTransport(*entry,checkpointOpen))break;
            }else if(returning){
                ULONGLONG elapsed=GetTickCount64()-entry->heartbeat[open.seat];
                bool restoringLease=entry->checkpoint[open.seat].phase!=Battle::Checkpoint::Idle && entry->checkpoint[open.seat].expires>lan::restartWallMs();
                if(memcmp(token,recovery.token,sizeof(token)) || (elapsed>lan::battleResumeGraceMs && !restoringLease) ||
                   (checkpoint && (memcmp(checkpointOpen.reentry,recovery.reentry,32) || memcmp(receipt,recovery.receipt,32))) ||
                   (entry->sockets[open.seat] && (entry->ready&entry->mask)==entry->mask && elapsed>15000 && !restoringLease))break;
                if(entry->sockets[open.seat])shutdown(entry->sockets[open.seat],SD_BOTH);
            }else if(entry->sockets[open.seat] || recovery.enabled)break;
            if(resumable && !returning){recovery.enabled=true;memcpy(recovery.token,token,sizeof(token));memcpy(recovery.receipt,receipt,sizeof(receipt));memcpy(recovery.reentry,checkpointOpen.reentry,32);}
            // The native map loader cannot poll while loading. Keep its socket
            // alive beyond the former one-minute receive deadline; active
            // matches still use the existing 15-second heartbeat health check.
            battle=entry;battleSession=open.session;seat=open.seat;battle->sockets[seat]=socket;battle->heartbeat[seat]=GetTickCount64();
            DWORD wait=battle->checkpoint[seat].phase==Battle::Checkpoint::Loading?DWORD(lan::battleCheckpointLoadMs):(battle->ready&battle->mask)==battle->mask?60000:180000;
            setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(char*)&wait,sizeof(wait));reply.push_back(1);
            lan::RestartStore::Write attach(restartStore);saveBattle(attach,battleSession,*battle);
            if(!attach.commit()){storeFailure();break;}
        }else if(battle){
            std::unique_lock<std::mutex> lock(battleMutex);Battle& b=*battle;
            if(b.sockets[seat]!=socket || (b.retired&(1u<<seat)))break;
            auto& recovery=b.recovery[seat];bool wrapped=operation==lan::BattleRequest;
            lan::BattleRequestHeader header={};std::vector<BYTE> envelope;
            if(wrapped){
                if(!recovery.enabled || request.size()<sizeof(header) || request.size()>sizeof(header)+65536)break;
                memcpy(&header,request.data(),sizeof(header));
                if(!header.sequence || header.reserved || !battleRequestOperation(header.operation))break;
                if(header.sequence==recovery.sequence){
                    if(request!=recovery.request)break;
                    b.heartbeat[seat]=GetTickCount64();reply=recovery.reply;
                    lock.unlock();
                    if(!lan::sendFrame(socket,replyOperation,reply.data(),(DWORD)reply.size()))break;
                    continue;
                }
                if(header.sequence!=recovery.sequence+1)break;
                envelope=request;request.assign(envelope.begin()+sizeof(header),envelope.end());operation=header.operation;
            }else if(recovery.enabled && operation!=lan::CloseBattle)break;
            b.heartbeat[seat]=GetTickCount64();
            bool newlyPublished=false;
            if(operation>=lan::SaveAuthorityCheckpoint && operation<=lan::ReadBattleRole){
                if(!wrapped || !handleAuthorityCheckpoint(b,seat,operation,request,reply))break;
            }else if(operation>=lan::CheckCheckpointDemand && operation<=lan::AcknowledgeBattleCheckpoint){
                if(!wrapped || !handleBattleCheckpoint(b,seat,operation,request,reply))break;
            }else if(operation==lan::Ready && request.empty()){
                auto& cp=b.checkpoint[seat];
                if(cp.phase==Battle::Checkpoint::Loading && battleHealthy(b)){
                    cp.phase=Battle::Checkpoint::Waiting;
                    cp.expires=(std::min)(cp.expires,lan::restartWallMs()+lan::battleCheckpointRestoreMs);
                }
                bool loaded=(b.ready&b.mask)==b.mask;b.ready|=1u<<seat;
                if(!loaded && (b.ready&b.mask)==b.mask)for(int i=0;i<maxPvpPlayers;++i)if(b.mask&(1u<<i)) {
                    b.heartbeat[i]=GetTickCount64();DWORD wait=60000;
                    setsockopt(b.sockets[i],SOL_SOCKET,SO_RCVTIMEO,(char*)&wait,sizeof(wait));
                }
                reply.push_back((b.ready&b.mask)==b.mask && battleHealthy(b));
            }
            else if(operation==lan::Health && request.empty()){reply.push_back(battleHealthy(b));reply.push_back((b.ready&b.mask)==b.mask);}
            else if(operation==lan::Send && !request.empty() && request.size()<=65536){
                if(handoffBarrier(b)){reply.push_back(2);}
                else if(b.checkpoint[seat].phase!=Battle::Checkpoint::Idle){reply.push_back(0);}
                else {
                    DWORD destinations=seat==b.authority?(b.mask&~b.retired&~(1u<<seat))&~checkpointQuarantine(b):1u<<b.authority;
                    ok=battleHealthy(b);
                    for(int i=0;i<maxPvpPlayers;++i)if(destinations&(1u<<i))ok=ok && (b.sockets[i] || b.recovery[i].enabled) && b.queued[i]+request.size()+4<pvp::queueSize;
                    if(ok){for(int i=0;i<maxPvpPlayers;++i)if(destinations&(1u<<i)){b.queues[i].push_back(request);b.queued[i]+=request.size()+4;}}
                    else b.error=1;reply.push_back(ok?1:0);
                }
            }else if(operation==lan::SendBatch && !request.empty() && request.size()<=65536){
                std::vector<std::pair<size_t,DWORD>> slices;
                size_t at=0,totalBytes=0;bool validBatch=true;
                while(at<request.size()){
                    if(request.size()-at<4){validBatch=false;break;}
                    DWORD len=0;memcpy(&len,request.data()+at,4);at+=4;
                    if(!len || len>65536 || len>request.size()-at){validBatch=false;break;}
                    slices.emplace_back(at,len);totalBytes+=len+4;at+=len;
                }
                if(!validBatch || slices.empty())break;
                if(handoffBarrier(b)){reply.push_back(2);}
                else if(b.checkpoint[seat].phase!=Battle::Checkpoint::Idle){reply.push_back(0);}
                else {
                    DWORD destinations=seat==b.authority?(b.mask&~b.retired&~(1u<<seat))&~checkpointQuarantine(b):1u<<b.authority;
                    ok=battleHealthy(b);
                    for(int i=0;i<maxPvpPlayers;++i)if(destinations&(1u<<i))ok=ok && (b.sockets[i] || b.recovery[i].enabled) && b.queued[i]+totalBytes<pvp::queueSize;
                    if(ok){
                        for(const auto& slice:slices){
                            std::vector<BYTE> pkt(request.begin()+slice.first,request.begin()+slice.first+slice.second);
                            for(int i=0;i<maxPvpPlayers;++i)if(destinations&(1u<<i)){b.queues[i].push_back(pkt);b.queued[i]+=slice.second+4;}
                        }
                    }else b.error=1;
                    reply.push_back(ok?1:0);
                }
            }else if(operation==lan::Poll && request.empty()){
                if(!handoffBarrier(b) && b.checkpoint[seat].phase==Battle::Checkpoint::Idle)while(!b.queues[seat].empty() && reply.size()+b.queues[seat].front().size()+4<=lan::maxPayload){auto& packet=b.queues[seat].front();DWORD size=(DWORD)packet.size();size_t at=reply.size();reply.resize(at+size+4);memcpy(reply.data()+at,&size,4);memcpy(reply.data()+at+4,packet.data(),size);b.queued[seat]-=size+4;b.queues[seat].pop_front();}
            }else if(operation==lan::PublishResults && seat==b.authority && request.size()==sizeof(b.results)){
                pvp::Result incoming[maxPvpPlayers]={};memcpy(incoming,request.data(),sizeof(incoming));
                bool published=b.results[0].complete!=0;
                ok=published?!memcmp(b.results,incoming,sizeof(incoming)):(battleHealthy(b) && !handoffBarrier(b) && (b.ready&b.mask)==b.mask);
                std::set<DWORD> resultIds;
                for(int i=0;i<maxPvpPlayers;++i)if(b.mask&(1u<<i))ok=ok && incoming[i].complete==1 && incoming[i].id && resultIds.insert(incoming[i].id).second && incoming[i].experience<=10000000 && incoming[i].gold<=10000000 && incoming[i].won<=1;
                if(ok && !published){
                    memcpy(b.results,incoming,sizeof(incoming));
                    newlyPublished=true;
                }
                reply.push_back(ok?1:0);
            }else if(operation==lan::ReadResult && request.empty()){reply.resize(sizeof(pvp::Result));memcpy(reply.data(),&b.results[seat],reply.size());}
            else if(operation==lan::CloseBattle && request.empty()){b.closed|=1u<<seat;reply.push_back(1);}
            else break;
            if(wrapped){recovery.sequence=header.sequence;recovery.request=std::move(envelope);recovery.reply=reply;}
            lan::RestartStore::Write write(restartStore);
            if(newlyPublished)retainReceipts(write,battleSession,b);
            saveBattle(write,battleSession,b);
            if(!write.commit()){storeFailure();break;}
        }else break;
        if(lobbyWrapped){auto& session=*lobbySession;
            session.sequence=lobbyHeader.sequence;session.request=std::move(lobbyEnvelope);session.reply=reply;
            session.chatCursor=chatCursor;session.socialCursor=socialCursor;session.teamCursor=teamCursor;
            if(!persistLobbyRequest(&session,operation,updatedLobby))break;
            lobbyWriteLock.unlock();
        }
        if(sessionLock.owns_lock())sessionLock.unlock();
        if(!running || !lan::sendFrame(socket,replyOperation,reply.data(),(DWORD)reply.size()))break;
    }
    if(transaction.owns_lock())transaction.unlock();
    if(battle){std::lock_guard<std::mutex> lock(battleMutex);if(battle->sockets[seat]==socket){
        if(!battle->recovery[seat].enabled)battle->closed|=1u<<seat;
        battle->sockets[seat]=0;battle->heartbeat[seat]=GetTickCount64();
        if(running){lan::RestartStore::Write write(restartStore);saveBattle(write,battleSession,*battle);if(!write.commit())storeFailure();}
    }}
    if(lobbySession){std::lock_guard<std::mutex> lock(lobbySession->mutex);
        if(lobbySession->socket==socket){lobbySession->socket=0;lobbySession->detachedAt=GetTickCount64();lobbySession->checkpointAt=lan::restartWallMs();
            if(running){std::lock_guard<std::recursive_mutex> lobbyLock(lobbyMutex);lan::RestartStore::Write write(restartStore);
                saveSession(write,*lobbySession);if(!write.commit())storeFailure();}}
    }else if(identity){std::lock_guard<std::recursive_mutex> lock(lobbyMutex);identities.erase(identity);socialChat.disconnect(identity);sweepLobby();}
    {std::lock_guard<std::mutex> lock(connectionsMutex);sockets.erase(socket);}
    shutdown(socket,SD_BOTH);closesocket(socket);
}
static BOOL WINAPI interrupt(DWORD){running=false;if(listener!=INVALID_SOCKET)closesocket(listener);return TRUE;}
static int supervise(unsigned port,const lan::Supervision& handles){
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    wchar_t application[MAX_PATH]={};DWORD length=GetModuleFileNameW(nullptr,application,_countof(application));
    if(!length || length>=_countof(application))return 2;
    unsigned quickFailures=0;
    for(;;){
        if(!ResetEvent(handles.ready))return 2;
        const auto started=GetTickCount64();
        HANDLE worker=handles.spawn(application,nullptr,L"--managed-worker",port);
        DWORD code=1;
        if(worker){
            bool exited=WaitForSingleObject(worker,INFINITE)==WAIT_OBJECT_0 && GetExitCodeProcess(worker,&code);
            CloseHandle(worker);
            if(!exited)return 1;
        }
        // A drained worker exits normally, even when its original launcher no
        // longer exists. Permanent startup failures must not retry indefinitely.
        if(!code || (code>=2 && code<=7))return static_cast<int>(code);
        if(GetTickCount64()-started>=10000)quickFailures=0;
        if(++quickFailures>=4)return static_cast<int>(code);
        Sleep(250);
    }
}
static bool serviceHealthy(unsigned port){
    (void)port;
    lan::Connection probe;
    return probe.connectTo(sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version,500);
}
static int guard(unsigned port,const lan::Supervision& handles){
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    wchar_t application[MAX_PATH]={};DWORD length=GetModuleFileNameW(nullptr,application,_countof(application));
    if(!length || length>=_countof(application))return 2;
    const std::wstring localEndpoint=L"127.0.0.1:"+std::to_wstring(port);
    if(!SetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",localEndpoint.c_str()))return 2;
    bool initial=true,readyObserved=false;unsigned quickFailures=0;
    for(;;){
        // A supervisor can be killed while its worker survives. Leave that
        // worker alone; once its real endpoint disappears, recreate the pair.
        if(!initial && serviceHealthy(port)){Sleep(250);continue;}
        initial=false;
        HANDLE supervisor=handles.spawn(application,nullptr,L"--supervise",port);
        if(!supervisor)return 1;
        const auto started=GetTickCount64();DWORD code=1;bool exited=false;
        while(!exited){
            if(!readyObserved){
                HANDLE wait[]={supervisor,handles.ready};
                DWORD result=WaitForMultipleObjects(_countof(wait),wait,FALSE,250);
                if(result==WAIT_OBJECT_0+1)readyObserved=true;
                else if(result==WAIT_OBJECT_0){exited=GetExitCodeProcess(supervisor,&code)!=FALSE;break;}
                else if(result!=WAIT_TIMEOUT){CloseHandle(supervisor);return 1;}
            }else{
                DWORD result=WaitForSingleObject(supervisor,250);
                if(result==WAIT_OBJECT_0){exited=GetExitCodeProcess(supervisor,&code)!=FALSE;break;}
                if(result!=WAIT_TIMEOUT){CloseHandle(supervisor);return 1;}
            }
        }
        CloseHandle(supervisor);if(!exited)return 1;
        // A clean drain is terminal. A startup failure before the first ready
        // signal belongs to HostProcess and must be reported to it unchanged.
        if(!code || !readyObserved)return static_cast<int>(code);
        // The old worker may outlive its supervisor. Keep watching its actual
        // endpoint rather than launching competing workers on the same port.
        if(serviceHealthy(port)){quickFailures=0;continue;}
        if(!hasRecoverableLobbyLease(port))return static_cast<int>(code);
        if(GetTickCount64()-started>=10000)quickFailures=0;
        if(++quickFailures>=4)return static_cast<int>(code);
        Sleep(250);
    }
}
static bool retainedLobbySessions(){
    std::lock_guard<std::mutex> registry(lobbySessionsMutex);
    for(const auto& entry:lobbySessions){
        const auto& session=*entry.second;
        std::unique_lock<std::mutex> guard(entry.second->mutex,std::try_to_lock);
        if(!guard.owns_lock() || (!session.closed && (session.socket || GetTickCount64()-session.detachedAt<=lan::lobbyResumeGraceMs)))return true;
    }
    return false;
}
int wmain(int argc,wchar_t** argv){
    unsigned port=31415;DWORD parent=0;
    std::wstring mailDirectory;
    const bool managed=argc>=2 && !wcscmp(argv[1],L"--managed-worker");
    const bool supervisor=argc>=2 && !wcscmp(argv[1],L"--supervise");
    const bool guardian=argc>=2 && !wcscmp(argv[1],L"--guard");
    lan::Supervision handles;
    if(managed || supervisor || guardian){
        if(!handles.parse(argc,argv,port))return 2;
        if(supervisor)return supervise(port,handles);
        if(guardian)return guard(port,handles);
    }else for(int i=1;i<argc;++i){if(!wcscmp(argv[i],L"--port") && i+1<argc)port=wcstoul(argv[++i],nullptr,10);else if(!wcscmp(argv[i],L"--parent") && i+1<argc)parent=wcstoul(argv[++i],nullptr,10);else if(!wcscmp(argv[i],L"--mail-store") && i+1<argc)mailDirectory=argv[++i];else return 2;}
    if(!port || port>65535 || !lan::startup())return 2;
    lobby.version=pvp::version;lobby.nextId=1;SetConsoleCtrlHandler(interrupt,TRUE);
    listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(listener==INVALID_SOCKET)return 3;
    BOOL exclusive=TRUE;setsockopt(listener,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&exclusive,sizeof(exclusive));
    sockaddr_in address={};address.sin_family=AF_INET;address.sin_port=htons((u_short)port);address.sin_addr.s_addr=htonl(INADDR_ANY);
    if(bind(listener,(sockaddr*)&address,sizeof(address)) || listen(listener,16)){closesocket(listener);return 4;}
    SOCKET discovery=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(discovery!=INVALID_SOCKET){
        setsockopt(discovery,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&exclusive,sizeof(exclusive));
        if(bind(discovery,(sockaddr*)&address,sizeof(address))){closesocket(discovery);discovery=INVALID_SOCKET;}
    }
    HANDLE parentHandle=managed?handles.owner:(parent?OpenProcess(SYNCHRONIZE,FALSE,parent):nullptr);
    if(parent && !parentHandle){closesocket(listener);if(discovery!=INVALID_SOCKET)closesocket(discovery);return 5;}
    wchar_t eventName[96];swprintf_s(eventName,L"Local\\PatrixReborn.LanStop.%lu",parent);
    HANDLE stopEvent=managed?handles.detach:(parent?OpenEventW(SYNCHRONIZE,FALSE,eventName):nullptr);
    if(mailDirectory.empty()){
        wchar_t configured[MAX_PATH]={};DWORD n=GetEnvironmentVariableW(L"REBORN_LAN_MAIL_STORE",configured,_countof(configured));
        if(n && n<_countof(configured))mailDirectory=configured;
        else {wchar_t executable[MAX_PATH]={};GetModuleFileNameW(nullptr,executable,_countof(executable));wchar_t* slash=wcsrchr(executable,L'\\');if(!slash)return 6;*slash=0;
            mailDirectory=std::wstring(executable)+L"\\RebornData";CreateDirectoryW(mailDirectory.c_str(),nullptr);mailDirectory+=L"\\LanMail";}
    }
    if(!mailStore.open(mailDirectory)){fprintf(stderr,"PATRIX LAN MAIL STORE FAILED error=%lu\n",GetLastError());return 6;}
    if(!teamStore.open(mailDirectory)){fprintf(stderr,"PATRIX LAN TEAM STORE FAILED error=%lu\n",GetLastError());return 6;}
    if(!restartStore.open(mailDirectory+L"\\restart-v1-"+std::to_wstring(port)+L".sqlite") || !restartStore.load(loadRestart)){
        fprintf(stderr,"PATRIX LAN RECOVERY STORE INVALID\n");return 7;
    }
    sweepLobby();
    {lan::RestartStore::Write write(restartStore);for(const auto& key:staleRecords)write.erase(key.first,key.second);
        staleRecords.clear();saveLobby(write);if(!write.commit())return 7;}
    if(managed){if(!SetEvent(handles.ready))return 2;CloseHandle(handles.ready);}
    printf("PATRIX LAN READY port=%u version=%lu\n",port,lan::version);fflush(stdout);
    std::vector<ClientWorker> workers;
    bool detachedParent=false;
    while(running){
        if(!detachedParent && ((parentHandle && WaitForSingleObject(parentHandle,0)!=WAIT_TIMEOUT) ||
           (stopEvent && WaitForSingleObject(stopEvent,0)!=WAIT_TIMEOUT)))detachedParent=true;
        if(detachedParent && !retainedLobbySessions())break;
        // Reconnects create new workers. Join completed workers continuously so
        // their Windows thread handles do not accumulate until server exit.
        // The flag is published after client() releases its sockets and locks;
        // never join a worker while holding a connection/session mutex.
        for(auto it=workers.begin();it!=workers.end();){
            if(it->finished->load()){it->thread.join();it=workers.erase(it);}
            else ++it;
        }
        sweepLobbySessions();
        auto now=GetTickCount64();if(now>=nextLeaseCheckpoint){nextLeaseCheckpoint=now+1000;if(!checkpointLobbyLeases())break;}
        fd_set readSet;FD_ZERO(&readSet);FD_SET(listener,&readSet);if(discovery!=INVALID_SOCKET)FD_SET(discovery,&readSet);timeval timeout={0,200000};
        int ready=select(0,&readSet,nullptr,nullptr,&timeout);if(ready<=0)continue;
        if(discovery!=INVALID_SOCKET && FD_ISSET(discovery,&readSet)){
            BYTE buffer[64]={};sockaddr_in peer={};int length=sizeof(peer);
            int received=recvfrom(discovery,(char*)buffer,sizeof(buffer),0,(sockaddr*)&peer,&length);
            lan::DiscoveryQuery query={};if(received==sizeof(query)){
                memcpy(&query,buffer,sizeof(query));
                if(query.magic==lan::discoveryMagic && query.version==lan::version && query.pvpVersion==pvp::version){
                    lan::DiscoveryReply reply={lan::discoveryMagic,lan::version,pvp::version,port,maxPvpPlayers};
                    sendto(discovery,(const char*)&reply,sizeof(reply),0,(sockaddr*)&peer,length);
                }
            }
        }
        if(!FD_ISSET(listener,&readSet))continue;
        SOCKET socket=accept(listener,nullptr,nullptr);if(socket==INVALID_SOCKET)continue;
        {std::lock_guard<std::mutex> lock(connectionsMutex);if(sockets.size()>=64){closesocket(socket);continue;}sockets.insert(socket);}
        DWORD wait=5000;BOOL yes=TRUE;setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(char*)&wait,sizeof(wait));setsockopt(socket,SOL_SOCKET,SO_SNDTIMEO,(char*)&wait,sizeof(wait));setsockopt(socket,IPPROTO_TCP,TCP_NODELAY,(char*)&yes,sizeof(yes));
        tcp_keepalive keepalive={1,20000,2000};DWORD returned=0;
        if(WSAIoctl(socket,SIO_KEEPALIVE_VALS,&keepalive,sizeof(keepalive),nullptr,0,&returned,nullptr,nullptr)){std::lock_guard<std::mutex> lock(connectionsMutex);sockets.erase(socket);closesocket(socket);continue;}
        auto finished=std::make_shared<std::atomic<bool>>(false);
        workers.push_back({std::thread([socket,finished]{client(socket);finished->store(true);}),finished});
    }
    running=false;closesocket(listener);listener=INVALID_SOCKET;
    if(discovery!=INVALID_SOCKET)closesocket(discovery);
    {std::lock_guard<std::mutex> lock(connectionsMutex);for(SOCKET socket:sockets)shutdown(socket,SD_BOTH);}
    for(auto& worker:workers)worker.thread.join();
    if(parentHandle)CloseHandle(parentHandle);
    if(stopEvent)CloseHandle(stopEvent);
    return managed && recoveryWriteFailed?8:0;
}
