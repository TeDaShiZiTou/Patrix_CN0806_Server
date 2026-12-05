#pragma once
#include "wire.h"
#include "lobby_recovery_file.h"
#include <atomic>

namespace reborn::lan {
// Shared<Lobby> serializes requests. The account lease serializes processes.
class LobbyClient {
    Connection connection;
    ResumableLobbyOpen attachment={};
    DWORD sizes[3]={};
    ULONGLONG sequence=0;
    bool resumable=false,failed=false;
    std::atomic<bool> closing{false};
    LobbyRecoveryFile recoveryFile;
    bool accountBound=false;
public:
    DWORD identity=0,recoveries=0;
    void requestClosing(){closing.store(true,std::memory_order_release);}
    bool open(DWORD lobbySize,DWORD resultSize,DWORD pvpVersion){
        closing.store(false,std::memory_order_release);
        failed=false;sequence=0;attachment={};
        if(!connection.connectTo(lobbySize,resultSize,pvpVersion))return false;
        identity=connection.identity;sizes[0]=lobbySize;sizes[1]=resultSize;sizes[2]=pvpVersion;
        resumable=(connection.capabilities&lobbyResumeCapability)!=0;
        if(!resumable)return true;
        if(BCryptGenRandom(nullptr,attachment.token,sizeof(attachment.token),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return false;
        std::vector<BYTE> reply;
        if(!connection.request(OpenResumableLobby,&attachment,sizeof(attachment),reply) || reply.size()!=4)return false;
        memcpy(&attachment.identity,reply.data(),4);return attachment.identity==identity;
    }
    bool bindAccount(const std::wstring& account,DWORD roleId){
        if(!(connection.capabilities&lobbyProcessCapability))return true;
        // Retire the anonymous pre-login connection before adopting an account.
        close();accountBound=false;recoveryFile.bind(account,roleId);
        ResumableLobbyOpen stored={},previous={};bool saved=recoveryFile.load(stored,previous);
        if(saved){
            if(!previous.identity){
                previous=stored;
                if(BCryptGenRandom(nullptr,stored.token,sizeof(stored.token),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0 ||
                   !recoveryFile.save(stored,previous))return false;
            }
            LobbyProcessOpen replace={};replace.previous=previous;replace.roleId=roleId;memcpy(replace.next,stored.token,32);
            std::vector<BYTE> reply;
            if(!connection.connectTo(sizes[0],sizes[1],sizes[2]) ||
               !connection.request(ReplaceLobbyProcess,&replace,sizeof(replace),reply))return false;
            if(reply.size()==4 && !memcmp(reply.data(),&stored.identity,4)){
                identity=stored.identity;attachment=stored;sequence=0;failed=false;resumable=true;accountBound=true;
                return recoveryFile.save(attachment);
            }
            if(reply.size()!=1 || reply[0])return false;
            recoveryFile.remove();
        }
        if(!open(sizes[0],sizes[1],sizes[2]))return false;
        accountBound=true;return recoveryFile.save(attachment);
    }
    bool request(DWORD operation,const void* data,DWORD size,std::vector<BYTE>& reply){
        if(failed || closing.load(std::memory_order_acquire))return false;
        if(!resumable)return connection.request(operation,data,size,reply);
        if(size>maxPayload-sizeof(BattleRequestHeader))return false;
        BattleRequestHeader header={sequence+1,operation,0};
        std::vector<BYTE> envelope(sizeof(header)+size);memcpy(envelope.data(),&header,sizeof(header));
        if(size)memcpy(envelope.data()+sizeof(header),data,size);
        if(connection.request(LobbyRequest,envelope.data(),(DWORD)envelope.size(),reply)){++sequence;return true;}
        ULONGLONG deadline=GetTickCount64()+15000;
        while(!closing.load(std::memory_order_acquire) && GetTickCount64()<deadline){
            for(int slice=0;slice<5 && !closing.load(std::memory_order_acquire);++slice)Sleep(50);
            if(closing.load(std::memory_order_acquire))break;
            std::vector<BYTE> attached;
            if(connection.connectTo(sizes[0],sizes[1],sizes[2],closing.load(std::memory_order_acquire)?250:1000) &&
               (connection.capabilities&lobbyResumeCapability) &&
               connection.request(OpenResumableLobby,&attachment,sizeof(attachment),attached) && attached.size()==4 &&
               !memcmp(attached.data(),&identity,4) && connection.request(LobbyRequest,envelope.data(),(DWORD)envelope.size(),reply)){
                ++sequence;++recoveries;return true;
            }
            connection.close();
        }
        failed=true;return false;
    }
    bool request(DWORD operation,std::vector<BYTE>& reply){return request(operation,nullptr,0,reply);}
    void close(){
        closing.store(true,std::memory_order_release);
        // Closing invalidates the token on the server. A lost close reply must
        // never enter the recovery loop with credentials already retired.
        if(resumable && connection.identity && !failed){
            BattleRequestHeader header={sequence+1,CloseLobby,0};std::vector<BYTE> reply;
            connection.request(LobbyRequest,&header,sizeof(header),reply);
        }
        connection.close();identity=0;failed=true;
        if(accountBound){recoveryFile.remove();accountBound=false;}
    }
    // A DLL can be detached under the loader lock, or terminated without C++
    // teardown. Normal UI destruction closes explicitly before that point.
    ~LobbyClient(){connection.close();}
};
}
