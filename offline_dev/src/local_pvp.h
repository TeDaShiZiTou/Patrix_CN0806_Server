#pragma once
#include "../lan/battle_client.h"
#include "../lan/lobby_client.h"
#include <windows.h>
#include <string>
#include <vector>
#include <memory>
#include <type_traits>
#include <chrono>
#include "battle_stats.h"
#include "pvp_limits.h"

// Local sessions deliberately carry retail serialized commands, never pointers.
namespace reborn { namespace pvp {
constexpr DWORD version=0x52505606, queueSize=4*1024*1024;
// Retail 0 (激斗/道具战) and 5 (团队激斗) settle by the two side scores.
// Retail 4 (金币模式) settles FFA by each player's native coin count (patrix_md.dll role+0x88).
// PvE (6) shares the retail command transport with a cooperative outcome handler.
inline bool sharedMode(int mode){return mode==0 || mode==4 || mode==5 || mode==6;}
struct CoinOutcome { DWORD won=0,outcome=0; };
inline CoinOutcome coinModeOutcomeN(const int* coins,const bool* valid,int count,int seat) {
    if(!coins || !valid || count<=0 || seat<0 || seat>=count || !valid[seat])return {0,0};
    int best=coins[seat],leaders=0;
    for(int i=0;i<count;++i)if(valid[i] && coins[i]>best)best=coins[i];
    if(coins[seat]<best)return {0,0};
    for(int i=0;i<count;++i)if(valid[i] && coins[i]==best)++leaders;
    return leaders==1?CoinOutcome{1u,1u}:CoinOutcome{0u,2u};
}
inline CoinOutcome coinModeOutcome(const int (&coins)[maxPvpPlayers],const bool (&valid)[maxPvpPlayers],int seat) {
    return coinModeOutcomeN(coins,valid,maxPvpPlayers,seat);
}
struct Member { DWORD pid,id,avatar,items[4]; WORD sex; BYTE ready,padding; char name[64]; DWORD inventoryCount,inventory[200],enhancements[5][4]; };
struct Room { DWORD id,owner,slots,generation,started; char name[128],password[128],options[512]; Member members[maxPvpPlayers]; };
struct Lobby { DWORD version,nextId,revision; Room rooms[16]; };
inline DWORD occupied(const Room& room){DWORD mask=0;for(int i=0;i<maxPvpPlayers;++i)if(room.members[i].pid)mask|=1u<<i;return mask;}
inline DWORD hostSeat(const Room& room){for(DWORD i=0;i<maxPvpPlayers;++i)if(room.members[i].pid && (room.members[i].padding&1))return i;return 0;}
inline DWORD readyMask(const Room& room){DWORD mask=0;for(int i=0;i<maxPvpPlayers;++i)if(room.members[i].pid && room.members[i].ready)mask|=1u<<i;return mask;}
inline bool allReady(const Room& room){DWORD mask=occupied(room);return (mask&1) && readyMask(room)==mask;}
inline void resetReady(Room& room){for(auto& member:room.members)member.ready=0;}
inline bool kickGuest(Room& room,DWORD actorPid,DWORD actorId,DWORD targetId) {
    if(!room.id || room.started || room.owner!=actorPid || room.members[0].pid!=actorPid ||
       room.members[0].id!=actorId || !targetId || targetId==actorId)return false;
    for(int i=1;i<maxPvpPlayers;++i)if(room.members[i].pid && room.members[i].id==targetId){
        ZeroMemory(&room.members[i],sizeof(room.members[i]));
        resetReady(room);++room.generation;return true;
    }
    return false;
}
struct Queue { DWORD read,write; BYTE bytes[queueSize]; };
struct Result { DWORD id,experience,gold,won,complete; BattleStats stats; };
// One inbox per destination: guests send to host, host fans out atomically.
struct Battle { DWORD version,mask,pid[maxPvpPlayers],ready[maxPvpPlayers],closed[maxPvpPlayers],error; ULONGLONG heartbeat[maxPvpPlayers]; Result results[maxPvpPlayers]; Queue queue[maxPvpPlayers]; };
inline DWORD lanParticipant=0;
inline DWORD participantId(){return lan::configured()?lanParticipant:GetCurrentProcessId();}
inline bool alive(DWORD pid) {
    if(lan::configured() && (pid&0x80000000u))return true; // The broker removes disconnected lobby members.
    if(!pid)return false;HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,pid);
    if(!h)return GetLastError()==ERROR_ACCESS_DENIED;
    bool result=WaitForSingleObject(h,0)==WAIT_TIMEOUT;CloseHandle(h);return result;
}
template<class T> class Shared {
    HANDLE mapping=nullptr,mutex=nullptr;
    std::unique_ptr<T> remote;
    lan::LobbyClient connection;
    std::timed_mutex remoteMutex;
public:
    T* data=nullptr;
    bool open(const std::wstring& name) {
        if constexpr(std::is_same<T,Lobby>::value){
            if(lan::configured()){
                if(!connection.open(sizeof(Lobby),sizeof(Result),version))return false;
                remote=std::make_unique<T>();data=remote.get();lanParticipant=connection.identity;return true;
            }
        }
        std::wstring scoped=name;if constexpr(std::is_same<T,Lobby>::value)scoped+=L"."+std::to_wstring(sizeof(T));
        mutex=CreateMutexW(nullptr,FALSE,(L"Local\\PatrixReborn."+scoped+L".lock").c_str());
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(T),(L"Local\\PatrixReborn."+scoped).c_str());
        if(mapping)data=(T*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(T));
        return data && mutex;
    }
    bool lock(DWORD timeout=100) {
        if(remote){if(!remoteMutex.try_lock_for(std::chrono::milliseconds(timeout)))return false;std::vector<BYTE> bytes;
            if(!connection.request(lan::LockLobby,bytes) || bytes.size()!=sizeof(T)){remoteMutex.unlock();return false;}
            memcpy(data,bytes.data(),sizeof(T));return true;}
        DWORD r=WaitForSingleObject(mutex,timeout);return r==WAIT_OBJECT_0 || r==WAIT_ABANDONED;
    }
    bool unlock(){
        if(remote){std::vector<BYTE> bytes;bool received=connection.request(lan::CommitLobby,data,sizeof(T),bytes) && bytes.size()==1;
            if(!received)connection.close();remoteMutex.unlock();return received && bytes[0]!=0;}
        return ReleaseMutex(mutex)!=FALSE;
    }
    bool networkRequest(DWORD operation,const void* bytes,DWORD size,std::vector<BYTE>& reply) {
        if(!remote || !remoteMutex.try_lock_for(std::chrono::milliseconds(100)))return false;
        bool ok=connection.request(operation,bytes,size,reply);
        remoteMutex.unlock();return ok;
    }
    DWORD networkRecoveries(){std::lock_guard<std::timed_mutex> lock(remoteMutex);return connection.recoveries;}
    bool bindAccount(const std::wstring& account,DWORD roleId){
        if(!remote)return true;
        std::lock_guard<std::timed_mutex> lock(remoteMutex);
        bool ok=connection.bindAccount(account,roleId);if(ok)lanParticipant=connection.identity;return ok;
    }
    void requestClosing(){
        if(remote)connection.requestClosing();
    }
    bool closeNetwork(){
        if(!remote)return true;
        connection.requestClosing();
        if(!remoteMutex.try_lock_for(std::chrono::milliseconds(1000)))return false;
        connection.close();remoteMutex.unlock();return true;
    }
    ~Shared(){if(data && !remote)UnmapViewOfFile(data);if(mapping)CloseHandle(mapping);if(mutex)CloseHandle(mutex);}
};
class Transport {
    Shared<Battle> shared;DWORD seat=0,mask=3;
    std::unique_ptr<lan::BattleClient> network;
    static void copyOut(Queue& q,DWORD at,void* out,DWORD n){DWORD first=min(n,queueSize-at);memcpy(out,q.bytes+at,first);if(n>first)memcpy((BYTE*)out+first,q.bytes,n-first);}
    static void copyIn(Queue& q,DWORD at,const void* in,DWORD n){DWORD first=min(n,queueSize-at);memcpy(q.bytes+at,in,first);if(n>first)memcpy(q.bytes,(const BYTE*)in+first,n-first);}
public:
    DWORD sent=0,received=0;
    DWORD recoveries()const{return network?network->recoveries:0;}
    bool open(const std::wstring& session,DWORD localSeat,DWORD members=3,const BYTE (*receipt)[32]=nullptr,
              const BYTE (*reentry)[32]=nullptr,bool replace=false) {
        if(localSeat>=maxPvpPlayers || !(members&1) || members&~pvpSeatMask || !(members&(1u<<localSeat)) || members==1 || session.empty() || session.find_first_not_of(L"0123456789abcdefABCDEF-")!=std::wstring::npos)return false;
        if(lan::configured()){seat=localSeat;mask=members;network=std::make_unique<lan::BattleClient>();return network->open(session,seat,mask,sizeof(Lobby),sizeof(Result),version,receipt,reentry,replace);}
        if(replace)return false;
        seat=localSeat;mask=members;if(!shared.open(L"Battle.v6."+session) || !shared.lock())return false;
        Battle& b=*shared.data;
        bool ok=!b.version || (b.version==version && b.mask==mask);
        if(b.pid[seat] && alive(b.pid[seat]))ok=false;
        if(ok){b.version=version;b.mask=mask;b.pid[seat]=GetCurrentProcessId();b.heartbeat[seat]=GetTickCount64();}
        shared.unlock();return ok;
    }
    bool checkpointDemand(lan::BattleCheckpointHeader& header){return network && network->checkpointDemand(header);}
    bool submitCheckpoint(const lan::BattleCheckpointHeader& header,const std::vector<BYTE>& state){return network && network->submitCheckpoint(header,state);}
    bool readCheckpoint(lan::BattleCheckpointHeader& header,std::vector<BYTE>& state){return network && network->readCheckpoint(header,state);}
    bool acknowledgeCheckpoint(ULONGLONG generation){return network && network->acknowledgeCheckpoint(generation);}
    bool saveAuthorityCheckpoint(const std::vector<BYTE>& state){return network && network->saveAuthorityCheckpoint(state);}
    bool readAuthorityCheckpoint(lan::BattleCheckpointHeader& header,std::vector<BYTE>& state){return network && network->readAuthorityCheckpoint(header,state);}
    bool claimAuthority(ULONGLONG generation){return network && network->claimAuthority(generation);}
    bool isAuthority()const{return network?network->isAuthority():seat==0;}
    bool role(lan::BattleRole& value){return network && network->role(value);}
    bool ready(){if(network)return network->ready();if(!shared.lock())return false;shared.data->ready[seat]=1;shared.data->heartbeat[seat]=GetTickCount64();shared.unlock();return peerReady();}
    bool peerReady(){if(network)return network->healthy(true);if(!shared.lock())return false;Battle& b=*shared.data;b.heartbeat[seat]=GetTickCount64();bool ok=!b.error;for(int i=0;i<maxPvpPlayers;++i)if((mask&(1u<<i)) && i!=(int)seat)ok=ok && b.ready[i] && !b.closed[i] && alive(b.pid[i]);shared.unlock();return ok;}
    bool send(const void* data,DWORD size) {
        if(network){bool ok=network->send(data,size);if(ok)++sent;return ok;}
        if(!size || size>65536 || !shared.lock())return false;
        Battle& b=*shared.data;DWORD destinations=seat==0?mask&~1u:1u;bool ok=!b.error;
        for(int i=0;i<maxPvpPlayers;++i)if(destinations&(1u<<i)){Queue& q=b.queue[i];DWORD used=(q.write+queueSize-q.read)%queueSize;ok=ok && !b.closed[i] && queueSize-used>size+4;}
        if(ok){for(int i=0;i<maxPvpPlayers;++i)if(destinations&(1u<<i)){Queue& q=b.queue[i];copyIn(q,q.write,&size,4);copyIn(q,(q.write+4)%queueSize,data,size);q.write=(q.write+size+4)%queueSize;}++sent;}
        else b.error=1;
        shared.unlock();return ok;
    }
    bool sendQueued(const void* data,DWORD size) {
        if(network){bool ok=network->queueSend(data,size);if(ok)++sent;return ok;}
        return send(data,size);
    }
    bool flush() { return network?network->flush():true; }
    bool hasPending()const { return network?network->hasPending():false; }
    bool receive(std::vector<BYTE>& packet) {
        if(network){bool ok=network->receive(packet);if(ok)++received;return ok;}
        if(!shared.lock())return false;Battle& b=*shared.data;Queue& q=b.queue[seat];bool ok=q.read!=q.write && !b.error;
        if(ok){DWORD size=0;copyOut(q,q.read,&size,4);DWORD used=(q.write+queueSize-q.read)%queueSize;
            ok=size && size<=65536 && size+4<=used;
            if(ok){packet.resize(size);copyOut(q,(q.read+4)%queueSize,packet.data(),size);q.read=(q.read+size+4)%queueSize;++received;}
            else b.error=1;
        }
        shared.unlock();return ok;
    }
    bool healthy(){if(network)return network->healthy();if(!shared.lock())return false;Battle& b=*shared.data;b.heartbeat[seat]=GetTickCount64();bool ok=!b.error;for(int i=0;i<maxPvpPlayers;++i)if((mask&(1u<<i)) && i!=(int)seat)ok=ok && !b.closed[i] && (!b.pid[i] || (alive(b.pid[i]) && GetTickCount64()-b.heartbeat[i]<15000));shared.unlock();return ok;}
    bool publishResults(const Result (&results)[maxPvpPlayers]) {
        if(!network && seat!=0)return false;for(int i=0;i<maxPvpPlayers;++i)if((mask&(1u<<i)) && !results[i].complete)return false;
        if(network)return network->publish(results);
        if(!shared.lock())return false;
        memcpy(shared.data->results,results,sizeof(results));shared.unlock();return true;
    }
    bool result(Result& value) {
        if(network)return network->result(value);
        if(!shared.lock())return false;value=shared.data->results[seat];shared.unlock();return value.complete!=0;
    }
    void close(){if(network){network->close();return;}if(shared.data && shared.lock()){shared.data->closed[seat]=1;shared.unlock();}}
    void detach(){if(network)network->detach();else close();}
};
} }
