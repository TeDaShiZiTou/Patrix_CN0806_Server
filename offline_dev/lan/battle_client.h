#pragma once
#include "wire.h"
#include <deque>

namespace reborn { namespace lan {
class BattleClient {
    Connection connection;
    DWORD seat=0;
    bool failed=false;
    bool resumable=false;
    bool batchSend=false;
    bool checkpoint=false,restoring=false,restoreReady=false,authority=false;
    ResumableBattleOpen attachment={};
    DWORD sizes[3]={};
    ULONGLONG sequence=0;
    std::deque<std::vector<BYTE>> pending;
    std::vector<BYTE> outBatch;
    bool request(DWORD operation,const void* data,DWORD size,std::vector<BYTE>& reply){
        if(failed)return false;
        if(!resumable)return connection.request(operation,data,size,reply);
        BattleRequestHeader header={sequence+1,operation,0};
        std::vector<BYTE> envelope(sizeof(header)+size);memcpy(envelope.data(),&header,sizeof(header));
        if(size)memcpy(envelope.data()+sizeof(header),data,size);
        if(connection.request(BattleRequest,envelope.data(),(DWORD)envelope.size(),reply)){++sequence;return true;}
        // Retry the identical request. The broker caches the last reply before
        // writing it, including destructive polls and reward publications.
        ULONGLONG deadline=GetTickCount64()+15000;
        while(GetTickCount64()<deadline){
            Sleep(250);std::vector<BYTE> attached;
            if(connection.connectTo(sizes[0],sizes[1],sizes[2]) &&
               (connection.capabilities&battleResumeCapability) &&
               connection.request(checkpoint?ResumeCheckpointTransport:OpenResumableBattle,&attachment,sizeof(attachment),attached) && attached.size()==1 && attached[0] &&
               connection.request(BattleRequest,envelope.data(),(DWORD)envelope.size(),reply)){
                ++sequence;++recoveries;return true;
            }
            connection.close();
        }
        failed=true;return false;
    }
    bool request(DWORD operation,std::vector<BYTE>& reply){return request(operation,nullptr,0,reply);}
    bool boolean(DWORD operation,const void* data=nullptr,DWORD size=0){
        std::vector<BYTE> reply;
        if(!request(operation,data,size,reply) || reply.size()!=1 || !reply[0]){failed=true;return false;}return true;
    }
    bool readCheckpointReply(DWORD operation,BattleCheckpointHeader& header,std::vector<BYTE>& state){
        std::vector<BYTE> reply;if(!request(operation,reply))return false;
        state.clear();header={};if(reply.empty())return true;
        if(reply.size()<=sizeof(header) || reply.size()>sizeof(header)+battleCheckpointMax)return false;
        memcpy(&header,reply.data(),sizeof(header));if(header.reserved || header.seats!=(1u<<seat) || !header.generation)return false;
        state.assign(reply.begin()+sizeof(header),reply.end());return true;
    }
public:
    DWORD recoveries=0;
    bool open(const std::wstring& session,DWORD localSeat,DWORD mask,DWORD lobbySize,DWORD resultSize,DWORD pvpVersion,
              const BYTE (*receipt)[32]=nullptr,const BYTE (*reentry)[32]=nullptr,bool replace=false){
        BattleOpen value={};if(!battleOpen(session,localSeat,mask,value) || !connection.connectTo(lobbySize,resultSize,pvpVersion))return false;
        seat=localSeat;authority=!seat;
        sizes[0]=lobbySize;sizes[1]=resultSize;sizes[2]=pvpVersion;sequence=0;failed=false;pending.clear();outBatch.clear();recoveries=0;restoring=replace;restoreReady=false;
        resumable=(connection.capabilities&battleResumeCapability)!=0;
        batchSend=(connection.capabilities&battleBatchCapability)!=0;
        checkpoint=resumable && receipt && reentry && (connection.capabilities&battleCheckpointCapability);
        if(replace && (!checkpoint || !seat))return false;
        if(resumable){
            attachment={};attachment.battle=value;
            if(BCryptGenRandom(nullptr,attachment.token,sizeof(attachment.token),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return false;
            std::vector<BYTE> reply;
            if(checkpoint){
                CheckpointBattleOpen open={};open.attachment.resume=attachment;memcpy(open.attachment.receipt,*receipt,32);memcpy(open.reentry,*reentry,32);
                const DWORD operation=replace?ReenterCheckpointBattle:OpenCheckpointBattle;
                const ULONGLONG deadline=GetTickCount64()+(replace?5000:0);
                do {
                    if(connection.request(operation,&open,sizeof(open),reply) && reply.size()==1 && reply[0])return true;
                    // An attach can commit before its reply is lost. Reattach
                    // with the new token without starting a different battle.
                    if(connection.connectTo(lobbySize,resultSize,pvpVersion,500) && (connection.capabilities&battleCheckpointCapability) &&
                       connection.request(ResumeCheckpointTransport,&attachment,sizeof(attachment),reply) && reply.size()==1 && reply[0])return true;
                    if(!replace || GetTickCount64()>=deadline)break;
                    Sleep(100);
                }while(connection.connectTo(lobbySize,resultSize,pvpVersion,500) && (connection.capabilities&battleCheckpointCapability));
                return false;
            }
            if(receipt && (connection.capabilities&battleReceiptCapability)){
                ReceiptBattleOpen open={};open.resume=attachment;memcpy(open.receipt,*receipt,sizeof(open.receipt));
                return connection.request(OpenReceiptBattle,&open,sizeof(open),reply) && reply.size()==1 && reply[0];
            }
            return connection.request(OpenResumableBattle,&attachment,sizeof(attachment),reply) && reply.size()==1 && reply[0];
        }
        return boolean(OpenBattle,&value,sizeof(value));
    }
    bool checkpointDemand(BattleCheckpointHeader& header){
        std::vector<BYTE> reply;if(!checkpoint || !authority || !request(CheckCheckpointDemand,reply) || reply.size()!=sizeof(header))return false;
        memcpy(&header,reply.data(),sizeof(header));return !header.reserved && (!header.seats || header.generation);
    }
    bool submitCheckpoint(const BattleCheckpointHeader& header,const std::vector<BYTE>& state){
        if(!flush())return false;
        if(!checkpoint || !authority || header.reserved || !header.seats || !header.generation || state.empty() || state.size()>battleCheckpointMax)return false;
        std::vector<BYTE> bytes(sizeof(header)+state.size()),reply;memcpy(bytes.data(),&header,sizeof(header));
        memcpy(bytes.data()+sizeof(header),state.data(),state.size());
        return request(SubmitBattleCheckpoint,bytes.data(),(DWORD)bytes.size(),reply) && reply.size()==1 && reply[0];
    }
    bool readCheckpoint(BattleCheckpointHeader& header,std::vector<BYTE>& state){
        if(checkpoint && restoring && !restoreReady && !ready())return false;
        return checkpoint && restoring && seat && readCheckpointReply(ReadBattleCheckpoint,header,state);
    }
    bool acknowledgeCheckpoint(ULONGLONG generation){
        std::vector<BYTE> reply;
        if(!checkpoint || !restoring || !seat || !generation ||
           !request(AcknowledgeBattleCheckpoint,&generation,sizeof(generation),reply) || reply.size()!=1 || !reply[0])return false;
        restoring=false;return true;
    }
    bool saveAuthorityCheckpoint(const std::vector<BYTE>& state){
        if(!flush())return false;
        std::vector<BYTE> reply;
        return checkpoint && authority && !state.empty() && state.size()<=battleCheckpointMax &&
            request(SaveAuthorityCheckpoint,state.data(),(DWORD)state.size(),reply) && reply.size()==1 && reply[0];
    }
    bool readAuthorityCheckpoint(BattleCheckpointHeader& header,std::vector<BYTE>& state){
        return checkpoint && !authority && !restoring && pending.empty() && readCheckpointReply(ReadAuthorityCheckpoint,header,state);
    }
    bool claimAuthority(ULONGLONG generation){
        std::vector<BYTE> reply;
        if(!checkpoint || authority || restoring || !generation || !pending.empty() ||
           !request(ClaimBattleAuthority,&generation,sizeof(generation),reply) || reply.size()!=1 || !reply[0])return false;
        authority=true;return true;
    }
    bool isAuthority()const{return authority;}
    bool role(BattleRole& value){
        std::vector<BYTE> reply;
        if(!checkpoint || !request(ReadBattleRole,reply) || reply.size()!=sizeof(value))return false;
        memcpy(&value,reply.data(),sizeof(value));
        if(value.authority>=4 || value.restore>1 || (value.retired&(1u<<value.authority)) || (value.retired&(1u<<seat)))return false;
        authority=value.authority==seat;
        if(value.restore){restoring=true;restoreReady=true;pending.clear();outBatch.clear();}
        return true;
    }
    bool ready(){std::vector<BYTE> reply;if(!request(Ready,reply) || reply.size()!=1){failed=true;return false;}if(reply[0])restoreReady=true;return reply[0]!=0;}
    bool healthy(bool requireReady=false){std::vector<BYTE> reply;if(failed || !request(Health,reply) || reply.size()!=2){failed=true;return false;}return reply[0] && (!requireReady || reply[1]);}
    bool send(const void* data,DWORD size){
        if(restoring || !size || size>65536)return false;
        if(!outBatch.empty() && !flush())return false;
        std::vector<BYTE> reply;
        if(!request(Send,data,size,reply) || reply.size()!=1 || (reply[0]!=1 && reply[0]!=2)){failed=true;return false;}
        if(reply[0]==2)pending.clear();
        return true;
    }
    bool queueSend(const void* data,DWORD size){
        if(restoring || !size || size>65536)return false;
        if(!batchSend || size+4>65536)return send(data,size);
        if(!outBatch.empty() && outBatch.size()+4+size>65536){if(!flush())return false;}
        size_t at=outBatch.size();outBatch.resize(at+4+size);
        memcpy(outBatch.data()+at,&size,4);memcpy(outBatch.data()+at+4,data,size);
        return true;
    }
    bool flush(){
        if(outBatch.empty())return !failed;
        if(restoring){outBatch.clear();return false;}
        std::vector<BYTE> payload;payload.swap(outBatch);
        std::vector<BYTE> reply;
        if(!request(SendBatch,payload.data(),(DWORD)payload.size(),reply) || reply.size()!=1 || (reply[0]!=1 && reply[0]!=2)){failed=true;return false;}
        if(reply[0]==2)pending.clear();
        return true;
    }
    bool hasPending()const{return !pending.empty();}
    bool receive(std::vector<BYTE>& packet){
        if(restoring)return false;
        if(pending.empty()){
            std::vector<BYTE> reply;if(failed || !request(Poll,reply)){failed=true;return false;}
            size_t at=0;while(at<reply.size()){
                DWORD n=0;if(reply.size()-at<4){failed=true;return false;}memcpy(&n,reply.data()+at,4);at+=4;
                if(!n || n>65536 || n>reply.size()-at){failed=true;return false;}
                pending.emplace_back(reply.begin()+at,reply.begin()+at+n);at+=n;
            }
        }
        if(pending.empty())return false;packet=std::move(pending.front());pending.pop_front();return true;
    }
    template<class T> bool publish(const T& results){return flush() && authority && boolean(PublishResults,&results,sizeof(results));}
    template<class T> bool result(T& value){std::vector<BYTE> reply;if(!request(ReadResult,reply) || reply.size()!=sizeof(value)){failed=true;return false;}memcpy(&value,reply.data(),sizeof(value));return value.complete!=0;}
    void close(){if(connection.identity && !failed){flush();std::vector<BYTE> reply;connection.request(CloseBattle,reply);}outBatch.clear();connection.close();}
    void detach(){connection.close();}
};
} }
