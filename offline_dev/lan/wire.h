#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <cstddef>
#include <bcrypt.h>
#pragma comment(lib,"ws2_32.lib")
#pragma comment(lib,"bcrypt.lib")

namespace reborn { namespace lan {
constexpr DWORD magic=0x4e414c50,version=1,maxPayload=512*1024;
enum Operation:DWORD { Hello=1,LockLobby,CommitLobby,OpenBattle,Ready,Poll,Send,Health,PublishResults,ReadResult,CloseBattle,RoomChatSend,RoomChatPoll,ChatRegister,SocialChatSend,SocialChatPoll,ChatDirectory,FriendsRegister,FriendsDirectory,MailProfile,MailLookup,MailReserve,MailCommit,MailPoll,PlayerProfileRegister,PlayerProfileLookup,TeamMutate,TeamPoll,TeamDirectory,TeamDetail,TeamChatSend,TeamChatPoll,TeamIconLookup,TeamContributionPublish,OpenResumableBattle,BattleRequest,OpenResumableLobby,LobbyRequest,CloseLobby };
struct Header { DWORD magic,version,operation,size; };
constexpr DWORD OpenReceiptBattle=40,ReadBattleReceipt=41;
constexpr DWORD OpenCheckpointBattle=42,ReenterCheckpointBattle=43,CheckCheckpointDemand=44,
    SubmitBattleCheckpoint=45,ReadBattleCheckpoint=46,AcknowledgeBattleCheckpoint=47,ResumeCheckpointTransport=48;
constexpr DWORD SaveAuthorityCheckpoint=49,ReadAuthorityCheckpoint=50,ClaimBattleAuthority=51,ReadBattleRole=52;
constexpr DWORD ReplaceLobbyProcess=53;
constexpr DWORD SendBatch=54;
struct HelloData { DWORD lobbySize,resultSize,pvpVersion; };
constexpr DWORD roomChatCapability=1;
constexpr DWORD socialChatCapability=2,chatCapabilities=roomChatCapability|socialChatCapability;
constexpr DWORD friendsCapability=4,mailCapability=8,playerProfileCapability=16,teamCapability=32;
constexpr DWORD cooperativePveCapability=64;
constexpr DWORD clientCapabilities=chatCapabilities|friendsCapability|mailCapability|playerProfileCapability|teamCapability|cooperativePveCapability;
constexpr DWORD battleResumeCapability=128;
constexpr DWORD lobbyResumeCapability=256;
constexpr DWORD battleReceiptCapability=512;
constexpr DWORD battleCheckpointCapability=1024;
constexpr DWORD lobbyProcessCapability=2048;
constexpr DWORD battleBatchCapability=4096;
constexpr DWORD serverCapabilities=clientCapabilities|battleResumeCapability|lobbyResumeCapability|battleReceiptCapability|battleCheckpointCapability|lobbyProcessCapability|battleBatchCapability;
constexpr ULONGLONG battleResumeGraceMs=20000;
constexpr ULONGLONG battleCheckpointRestoreMs=30000;
constexpr ULONGLONG battleCheckpointLoadMs=90000;
constexpr ULONGLONG lobbyResumeGraceMs=20000;
constexpr ULONGLONG battleReceiptLifetimeMs=300000;
struct ExtendedHelloData { HelloData hello; DWORD requiredCapabilities; };
struct ChatMessage {
    ULONGLONG sequence,room;
    DWORD pid,sender,target,channel;
    char name[64];
    wchar_t body[512];
};
static_assert(sizeof(ChatMessage)==1120,"LAN chat contains fixed-width inline data only");
struct ChatPeer { DWORD id,avatar,experience,sex; char name[64]; };
enum TeamAction:DWORD { TeamCreateReserve=1,TeamCreateCommit,TeamIconReserve,TeamIconCommit,TeamInvite,TeamJoin,TeamReject,TeamLeave,TeamDisband,TeamKick,TeamDuty,TeamAnnouncement,TeamPaidAbort };
struct TeamRequest {
    DWORD action,team,target,value,serial,iconSize,iconHash;
    char name[17],message[201];
    BYTE icon[4096];
};
struct TeamSummary { DWORD id,owner,revision,iconHash,members,wins,losses,draws,points;char name[17],message[201]; };
struct TeamContribution {DWORD team,wins,losses,draws,points;};
struct TeamMember { ChatPeer peer;DWORD duty,online,token; };
struct TeamView { TeamSummary summary;DWORD iconSize;BYTE icon[4096];TeamMember members[64]; };
struct TeamIcon {DWORD hash,size;BYTE bytes[4096];};
struct TeamPollReply { TeamView view;DWORD offeredTeam,offeredToken;char inviter[64],teamName[17];TeamRequest pending; };
static_assert(sizeof(TeamRequest)==4344 && sizeof(TeamSummary)==256 && sizeof(TeamView)==10244 && sizeof(TeamPollReply)==14680,"LAN team structures contain fixed-width inline bytes only");
struct ChatRegistration { ChatPeer peer; DWORD blockedCount,blocked[512]; };
static_assert(sizeof(ChatPeer)==80 && sizeof(ChatRegistration)==2132,"LAN social profiles use fixed-width inline data");
struct FriendsRegistration { DWORD count,friends[512],partner,partnerKind; };
// Only the relationship to the querying account is disclosed.
struct BuddyPeer { ChatPeer peer; DWORD followsYou,blockedYou,partnerKind; };
static_assert(sizeof(FriendsRegistration)==2060 && sizeof(BuddyPeer)==92,"LAN friends contain inline fixed-width data");
struct MailEnvelope {
    DWORD from,to,serial,kind,item,affection;
    ULONGLONG time;
    char sender[64],recipient[64],subject[129],body[4097];
};
struct MailQuery { DWORD id; char name[64]; };
struct MailDelivery { ULONGLONG sequence; MailEnvelope mail; };
static_assert(sizeof(MailEnvelope)==4392 && sizeof(MailDelivery)==4400,"LAN mail uses inline fixed-width bytes");
template<size_t N> inline bool mailText(const char (&text)[N],bool required=false){
    const char* end=(const char*)memchr(text,0,N);if(!end || (required && end==text))return false;
    for(const char* p=end+1;p<text+N;++p)if(*p)return false;return true;
}
struct PublicModeStats { DWORD mode,wins,games,kills,deaths; };
struct PublicWeaponStats { DWORD item,shots,hits,kills,finishers; };
struct PlayerProfile {
    ChatPeer peer;
    DWORD gold,team,seconds,bestWinStreak,modeCount,weaponCount;
    BYTE achievements[64];
    PublicModeStats modes[9];
    PublicWeaponStats weapons[512];
    DWORD equipment[6];
};
struct PlayerProfileView { DWORD online;PlayerProfile profile; };
static_assert(sizeof(PlayerProfile)==10612 && sizeof(PlayerProfileView)==10616,"Player cards contain inline fixed-width data only");
inline bool validPlayerProfile(const PlayerProfile& p){
    if(!p.peer.id || p.peer.id>=0x80000000u || p.peer.sex>65535 || !mailText(p.peer.name,true) ||
       p.team>=0x80000000u || p.seconds>10000000 || p.bestWinStreak>10000000 || p.modeCount>9 || p.weaponCount>512)return false;
    const PublicModeStats emptyMode={};const PublicWeaponStats emptyWeapon={};
    for(DWORD i=0;i<9;++i){const auto& m=p.modes[i];
        if(i>=p.modeCount){if(memcmp(&m,&emptyMode,sizeof(m)))return false;}
        else if(m.mode>8 || (i && m.mode<=p.modes[i-1].mode) || m.wins>m.games || m.games>10000000 || m.kills>10000000 || m.deaths>10000000)return false;}
    for(DWORD i=0;i<512;++i){const auto& w=p.weapons[i];
        if(i>=p.weaponCount){if(memcmp(&w,&emptyWeapon,sizeof(w)))return false;}
        else if(w.item<210000000 || w.item>=250000000 || (i && w.item<=p.weapons[i-1].item) ||
            w.shots>10000000 || w.hits>10000000 || w.kills>10000000 || w.finishers>10000000)return false;}
    for(DWORD i=0;i<6;++i)if(p.equipment[i] && p.equipment[i]/10000000!=21+i)return false;
    return true;
}
inline bool validMail(const MailEnvelope& m){
    for(size_t i=offsetof(MailEnvelope,body)+sizeof(m.body);i<sizeof(m);++i)if(((const BYTE*)&m)[i])return false;
    return m.from && m.from<0x80000000u && m.to && m.to<0x80000000u && m.from!=m.to && m.serial &&
        m.kind<=1 && m.time && mailText(m.sender,true) && mailText(m.recipient,true) &&
        mailText(m.subject,true) && mailText(m.body,true) &&
        (m.kind==0?(!m.item && !m.affection):(m.item && m.affection<=1000000 && strlen(m.body)<=200));
}
struct BattleOpen { char session[96];DWORD seat,mask; };
struct ResumableBattleOpen { BattleOpen battle;BYTE token[32]; };
struct ReceiptBattleOpen { ResumableBattleOpen resume;BYTE receipt[32]; };
struct BattleReceiptQuery { BattleOpen battle;BYTE receipt[32];DWORD roleId; };
struct CheckpointBattleOpen { ReceiptBattleOpen attachment;BYTE reentry[32]; };
struct BattleCheckpointHeader { ULONGLONG generation;DWORD seats,reserved; };
struct BattleRole { DWORD authority,retired,restore,barrier;ULONGLONG generation; };
static_assert(sizeof(BattleRole)==24,"Battle role contains no native pointers");
constexpr DWORD battleCheckpointMax=65536-sizeof(BattleCheckpointHeader);
constexpr ULONGLONG authorityCheckpointAgeMs=5000,authorityTransferDelayMs=15000;
static_assert(sizeof(CheckpointBattleOpen)==200 && sizeof(BattleCheckpointHeader)==16,"Battle checkpoint wire layout");
static_assert(sizeof(ReceiptBattleOpen)==168 && sizeof(BattleReceiptQuery)==140,"Battle receipt wire layout");
inline bool battleOpen(const std::wstring& session,DWORD seat,DWORD mask,BattleOpen& open){
    if(session.empty() || session.size()>=sizeof(open.session) || session.find_first_not_of(L"0123456789abcdefABCDEF-")!=std::wstring::npos)return false;
    open={};for(size_t i=0;i<session.size();++i)open.session[i]=(char)session[i];open.seat=seat;open.mask=mask;return true;
}
struct BattleRequestHeader { ULONGLONG sequence;DWORD operation,reserved; };
struct ResumableLobbyOpen { DWORD identity;BYTE token[32]; };
struct LobbyProcessOpen { ResumableLobbyOpen previous;BYTE next[32];DWORD roleId; };
static_assert(sizeof(LobbyProcessOpen)==72,"Lobby process replacement carries credentials and a public role only");
static_assert(sizeof(ResumableLobbyOpen)==36,"Lobby recovery wire layout");
static_assert(sizeof(ResumableBattleOpen)==136 && sizeof(BattleRequestHeader)==16,"Battle recovery wire layout");
struct DiscoveryQuery { DWORD magic,version,pvpVersion; };
struct DiscoveryReply { DWORD magic,version,pvpVersion,port,maxPlayers; };
constexpr DWORD discoveryMagic=0x444e4c50;
inline bool startup(){static const bool ok=[](){WSADATA data={};return WSAStartup(MAKEWORD(2,2),&data)==0;}();return ok;}
inline bool transfer(SOCKET socket,void* bytes,int size,bool writing){
    char* next=(char*)bytes;
    while(size>0){int n=writing?::send(socket,next,size,0):recv(socket,next,size,0);if(n<=0)return false;next+=n;size-=n;}return true;
}
inline bool sendFrame(SOCKET socket,DWORD operation,const void* bytes,DWORD size){
    if(size>maxPayload)return false;Header h={magic,version,operation,size};
    return transfer(socket,&h,sizeof(h),true) && (!size || transfer(socket,const_cast<void*>(bytes),(int)size,true));
}
inline bool readFrame(SOCKET socket,DWORD& operation,std::vector<BYTE>& bytes){
    Header h={};if(!transfer(socket,&h,sizeof(h),false) || h.magic!=magic || h.version!=version || h.size>maxPayload)return false;
    operation=h.operation;bytes.resize(h.size);return !h.size || transfer(socket,bytes.data(),(int)h.size,false);
}
inline bool configured(){wchar_t value[128]={};return GetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",value,_countof(value))!=0;}
inline bool endpoint(sockaddr_in& address){
    wchar_t text[128]={};DWORD n=GetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",text,_countof(text));if(!n || n>=_countof(text))return false;
    wchar_t* colon=wcsrchr(text,L':');if(!colon)return false;*colon++=0;wchar_t* end=nullptr;unsigned long port=wcstoul(colon,&end,10);
    if(!*colon || *end || !port || port>65535)return false;
    address={};address.sin_family=AF_INET;address.sin_port=htons((u_short)port);return InetPtonW(AF_INET,text,&address.sin_addr)==1;
}
class Connection {
    SOCKET socket_=INVALID_SOCKET;
public:
    DWORD identity=0;
    DWORD capabilities=0;
    bool connectTo(DWORD lobbySize,DWORD resultSize,DWORD pvpVersion,DWORD timeout=3000){
        close();
        if(!startup())return false;sockaddr_in address={};if(!endpoint(address))return false;
        socket_=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(socket_==INVALID_SOCKET)return false;
        BOOL yes=TRUE;setsockopt(socket_,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,sizeof(timeout));setsockopt(socket_,SOL_SOCKET,SO_SNDTIMEO,(char*)&timeout,sizeof(timeout));setsockopt(socket_,IPPROTO_TCP,TCP_NODELAY,(char*)&yes,sizeof(yes));
        u_long nonblocking=1;ioctlsocket(socket_,FIONBIO,&nonblocking);int result=connect(socket_,(sockaddr*)&address,sizeof(address));
        if(result==SOCKET_ERROR && WSAGetLastError()!=WSAEWOULDBLOCK){close();return false;}
        if(result==SOCKET_ERROR){fd_set writeSet,errorSet;FD_ZERO(&writeSet);FD_ZERO(&errorSet);FD_SET(socket_,&writeSet);FD_SET(socket_,&errorSet);timeval wait={(long)(timeout/1000),(long)((timeout%1000)*1000)};
            if(select(0,nullptr,&writeSet,&errorSet,&wait)<=0 || FD_ISSET(socket_,&errorSet)){close();return false;}
            int error=0,length=sizeof(error);if(getsockopt(socket_,SOL_SOCKET,SO_ERROR,(char*)&error,&length) || error){close();return false;}}
        nonblocking=0;ioctlsocket(socket_,FIONBIO,&nonblocking);
        ExtendedHelloData hello={{lobbySize,resultSize,pvpVersion},clientCapabilities};std::vector<BYTE> reply;
        if(!request(Hello,&hello,sizeof(hello),reply) || reply.size()!=8){close();return false;}
        memcpy(&identity,reply.data(),4);memcpy(&capabilities,reply.data()+4,4);
        if(!identity || (capabilities&hello.requiredCapabilities)!=hello.requiredCapabilities){close();return false;}
        return true;
    }
    bool request(DWORD operation,const void* data,DWORD size,std::vector<BYTE>& reply){
        DWORD response=0;if(socket_==INVALID_SOCKET || !sendFrame(socket_,operation,data,size) || !readFrame(socket_,response,reply) || response!=operation){close();return false;}return true;
    }
    bool request(DWORD operation,std::vector<BYTE>& reply){return request(operation,nullptr,0,reply);}
    void close(){if(socket_!=INVALID_SOCKET){shutdown(socket_,SD_BOTH);closesocket(socket_);socket_=INVALID_SOCKET;}identity=capabilities=0;}
    ~Connection(){close();}
    Connection()=default;
    Connection(const Connection&)=delete;
    Connection& operator=(const Connection&)=delete;
};
} }
