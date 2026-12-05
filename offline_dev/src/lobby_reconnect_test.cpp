#include "local_pvp.h"
#include <cstdio>
using namespace reborn;
static unsigned checks=0;
static void check(bool value,const char* label){++checks;if(!value){fprintf(stderr,"FAILED %s\n",label);ExitProcess(1);}}
static pvp::Lobby snapshot(lan::LobbyClient& client){std::vector<BYTE> bytes;check(client.request(lan::LockLobby,bytes) && bytes.size()==sizeof(pvp::Lobby),"read lobby snapshot");pvp::Lobby value={};memcpy(&value,bytes.data(),sizeof(value));return value;}
static bool commit(lan::LobbyClient& client,const pvp::Lobby& value){std::vector<BYTE> reply;check(client.request(lan::CommitLobby,&value,sizeof(value),reply) && reply.size()==1,"commit reply survives transport loss");return reply[0]!=0;}
static void registerPeer(lan::LobbyClient& client,DWORD id,const char* name){lan::ChatRegistration value={};value.peer.id=id;strcpy_s(value.peer.name,name);std::vector<BYTE> reply;check(client.request(lan::ChatRegister,&value,sizeof(value),reply) && reply==std::vector<BYTE>{1},"register live account");}
int wmain(int argc,wchar_t** argv){
    if(argc==5 && !wcscmp(argv[2],L"--process")){
        SetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",argv[1]);
        lan::LobbyClient client;check(client.open(sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version),"new transport opens");
        check(client.bindAccount(argv[3],901),"account process restores encrypted lobby credential");
        registerPeer(client,901,"ProcessRecovery");
        auto value=snapshot(client);
        if(!wcscmp(argv[4],L"create")){
            auto& room=value.rooms[0];room.id=value.nextId++;room.owner=client.identity;room.slots=15;room.generation=1;
            room.members[0].pid=client.identity;room.members[0].id=901;strcpy_s(room.name,"OriginalProcess");++value.revision;
            check(commit(client,value),"first process persists original room");
            snapshot(client); // Deliberately die with an uncommitted snapshot.
        }else{
            check(value.rooms[0].owner==client.identity && value.rooms[0].members[0].id==901 &&
                !strcmp(value.rooms[0].name,"OriginalProcess"),"fresh process owns original room without a new identity");
            check(commit(client,value),"fresh process sequence is usable");
        }
        printf("PROCESS_READY identity=%lu checks=%u\n",client.identity,checks);fflush(stdout);getchar();
        client.close();printf("PROCESS_CLOSED\n");fflush(stdout);return 0;
    }
    if(argc!=2 && argc!=3)return 2;SetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",argv[1]);
    if(argc==3){
        lan::LobbyClient legacy;check(legacy.open(sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version),"legacy server opens without optional recovery capability");
        auto value=snapshot(legacy);check(commit(legacy,value),"legacy lobby keeps original request format");legacy.close();
        printf("legacy_passed=%u\n",checks);return 0;
    }
    lan::LobbyClient host,guest;
    check(host.open(sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version),"host lobby opens");
    check(guest.open(sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version),"guest lobby opens");
    registerPeer(host,100,"Host");registerPeer(guest,101,"Guest");
    printf("READY %lu %lu\n",host.identity,guest.identity);fflush(stdout);getchar();
    auto value=snapshot(host);auto& room=value.rooms[0];room.id=value.nextId++;room.owner=host.identity;room.slots=15;room.generation=1;
    room.members[0].pid=host.identity;room.members[0].id=100;strcpy_s(room.members[0].name,"Host");strcpy_s(room.name,"Recovery");++value.revision;
    check(commit(host,value),"room creation commits once after lost reply");
    value=snapshot(guest);auto& joined=value.rooms[0];joined.members[1].pid=guest.identity;joined.members[1].id=101;strcpy_s(joined.members[1].name,"Guest");++joined.generation;++value.revision;
    check(commit(guest,value),"guest joins original room after lost commit reply");
    lan::ChatMessage message={};message.sender=100;wcscpy_s(message.body,L"Lobby recovery");std::vector<BYTE> reply;
    check(host.request(lan::SocialChatSend,&message,sizeof(message),reply) && reply==std::vector<BYTE>{1},"social send replays cached reply");
    check(guest.request(lan::SocialChatPoll,reply) && reply.size()==sizeof(message),"destructive social poll retains one message");
    check(guest.request(lan::SocialChatPoll,reply) && reply.empty(),"social message not duplicated");
    message={};message.room=(ULONGLONG(host.identity)<<32)|room.id;message.sender=101;message.channel=1;wcscpy_s(message.body,L"Room recovery");
    check(guest.request(lan::RoomChatSend,&message,sizeof(message),reply) && reply==std::vector<BYTE>{1},"room send replays cached reply");
    check(host.request(lan::RoomChatPoll,reply) && reply.size()==sizeof(message),"destructive room poll retains one message");
    check(host.request(lan::RoomChatPoll,reply) && reply.empty(),"room message not duplicated");
    auto stale=snapshot(host);value=snapshot(guest);value.rooms[0].members[1].ready=1;++value.rooms[0].generation;++value.revision;
    check(commit(guest,value),"concurrent guest ready commits");
    strcpy_s(stale.rooms[0].name,"Stale mutation");++stale.rooms[0].generation;++stale.revision;
    check(!commit(host,stale),"stale host mutation cannot overwrite guest ready");
    value=snapshot(host);check(value.rooms[0].members[1].ready==1 && !strcmp(value.rooms[0].name,"Recovery"),"rejected conflict preserves authoritative room");check(commit(host,value),"read-only snapshot commits");
    check(host.recoveries==4 && guest.recoveries==3,"production clients recover seven actual applied-reply losses");
    ULONGLONG closeStart=GetTickCount64();host.close();
    check(GetTickCount64()-closeStart<4000,"lost close reply does not enter recovery retry loop");
    check(!host.identity && host.recoveries==4,"closed client retires identity without a recovery");
    value=snapshot(guest);check(!value.rooms[0].id,"explicit host close removes room immediately");check(commit(guest,value),"guest remains usable after host leaves");guest.close();
    {
        pvp::Shared<pvp::Lobby> first,second;
        check(first.open(L"Lobby.v4") && second.open(L"Lobby.v4"),"Shared clients open independent sessions");
        check(first.lock() && second.lock(),"snapshot locks do not block another client");
        first.data->revision+=1;second.data->revision+=2;
        check(first.unlock(),"Shared reports accepted snapshot");
        check(!second.unlock(),"Shared reports rejected stale snapshot");
        check(second.lock() && second.unlock(),"Shared remains usable after rejected snapshot");
    }
    printf("passed=%u host_recoveries=%lu guest_recoveries=%lu\n",checks,host.recoveries,guest.recoveries);return 0;
}
