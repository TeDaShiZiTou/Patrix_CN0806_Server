#include "local_pvp.h"
#include <cstdio>
static unsigned checks=0;
static void check(bool value,const char* label){++checks;if(!value){fprintf(stderr,"FAILED %s\n",label);ExitProcess(1);}}
static int checkpointProcess(const wchar_t* session,const wchar_t* mode){
    using namespace reborn;
    lan::BattleClient client;
    bool host=!wcscmp(mode,L"checkpoint-host"),replacement=!wcscmp(mode,L"checkpoint-new");
    DWORD seat=host?0:1;
    // Test credentials are independent and constant only in this console fixture.
    BYTE receipt[32]={BYTE(1+seat)},reentry[32]={BYTE(3+seat)};
    check(client.open(session,seat,3,sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version,&receipt,&reentry,replacement),"checkpoint transport attached");
    const BYTE before[]={1,2,3},after[]={4,5,6},input[]={7,8,9};
    const std::vector<BYTE> snapshot{0x53,0x4e,0x50,0x01};
    lan::BattleCheckpointHeader header={};std::vector<BYTE> data;
    if(!replacement){
        client.ready();auto deadline=GetTickCount64()+5000;
        while(!client.healthy(true) && GetTickCount64()<deadline)Sleep(25);
        check(client.healthy(true),"original load barrier");
        if(!host){puts("GUEST_READY");fflush(stdout);Sleep(15000);return 3;}
        check(client.send(before,sizeof(before)),"pre-checkpoint send");
        puts("HOST_READY");fflush(stdout);
        deadline=GetTickCount64()+10000;
        do {
            check(client.checkpointDemand(header),"demand read");
            if(!header.seats)Sleep(25);
        }while(!header.seats && GetTickCount64()<deadline);
        check(header.seats==2 && client.submitCheckpoint(header,snapshot),"authority submits snapshot");
        check(client.send(after,sizeof(after)),"post-checkpoint send");
        deadline=GetTickCount64()+10000;
        while(!client.receive(data) && GetTickCount64()<deadline)Sleep(25);
        check(data==std::vector<BYTE>(input,input+sizeof(input)),"guest input after restore");
        check(!client.receive(data),"guest input delivered once");
    }else{
        check(!client.send(input,sizeof(input)) && !client.receive(data),"client gates traffic until restore");
        auto deadline=GetTickCount64()+8000;
        do {
            check(client.readCheckpoint(header,data),"guest reads checkpoint");
            if(data.empty())Sleep(25);
        }while(data.empty() && GetTickCount64()<deadline);
        check(data==snapshot && header.seats==2,"guest receives authority snapshot");
        check(client.acknowledgeCheckpoint(header.generation),"guest acknowledges restore");
        deadline=GetTickCount64()+5000;
        while(!client.receive(data) && GetTickCount64()<deadline)Sleep(25);
        check(data==std::vector<BYTE>(after,after+sizeof(after)),"no pre-checkpoint traffic survives");
        check(!client.receive(data),"post-checkpoint traffic delivered once");
        check(client.send(input,sizeof(input)),"guest input after acknowledgement");
        check(client.recoveries==2,"both committed guest replies recovered");
    }
    printf("checkpoint passed=%u recoveries=%lu\n",checks,client.recoveries);return 0;
}
static int takeoverProcess(const wchar_t* session,const wchar_t* mode){
    using namespace reborn;
    const bool host=!wcscmp(mode,L"takeover-host"), successor=!wcscmp(mode,L"takeover-successor"),
               replacement=!wcscmp(mode,L"takeover-new");
    const DWORD seat=host?0:successor?1:2;
    BYTE receipt[32]={BYTE(1+seat)},reentry[32]={BYTE(5+seat)};
    pvp::Transport transport;
    check(transport.open(session,seat,7,&receipt,&reentry,replacement),"takeover transport attached");
    const std::vector<BYTE> original{1,2,3}, migrated{4,5,6}, input{7,8,9}, output{10,11,12};
    lan::BattleCheckpointHeader header={};std::vector<BYTE> data;
    auto wait=[&](DWORD ms,auto probe){
        const auto deadline=GetTickCount64()+ms;
        do {if(probe())return true;Sleep(25);}while(GetTickCount64()<deadline);
        return false;
    };
    if(!replacement){
        transport.ready();check(wait(5000,[&]{return transport.peerReady();}),"original three-seat load barrier");
        if(host)check(transport.saveAuthorityCheckpoint(original),"host saves authority state");
        puts("TAKEOVER_READY");fflush(stdout);
    }
    if(host || (!successor && !replacement)){
        wait(40000,[&]{
            check(transport.healthy(),"original process healthy before termination");
            lan::BattleRole role={};check(transport.role(role),"original process reads the authority role");
            if(role.restore){
                check(transport.readCheckpoint(header,data) && data==original,"surviving guest receives the common handoff state");
                check(transport.acknowledgeCheckpoint(header.generation),"surviving guest acknowledges handoff state");
            }
            return false;
        });return 3;
    }
    if(successor){
        check(wait(21000,[&]{
            check(transport.readAuthorityCheckpoint(header,data),"read takeover state");
            return !data.empty();
        }),"takeover window reached");
        check(header.seats==2 && data==original,"successor receives the original state");
        check(transport.claimAuthority(header.generation),"successor claims despite a lost reply");
        lan::BattleRole role={};
        check(transport.role(role) && role.authority==seat && role.restore,"successor enters the shared restore barrier");
        check(transport.readCheckpoint(header,data) && data==original,"successor restores the claimed boundary");
        check(transport.acknowledgeCheckpoint(header.generation),"successor acknowledges its restoration");
        check(wait(8000,[&]{return transport.role(role) && !role.barrier;}),"all survivors acknowledge the same boundary");
        puts("TAKEOVER_CLAIMED");fflush(stdout);
        check(wait(8000,[&]{
            check(transport.checkpointDemand(header),"new authority reads replacement demand");
            return header.seats!=0;
        }) && header.seats==4,"replacement demand reaches the new authority");
        check(transport.submitCheckpoint(header,migrated),"new authority sends replacement state");
        check(transport.send(output.data(),(DWORD)output.size()),"new authority sends post-restore command");
        check(wait(8000,[&]{return transport.receive(data);}) && data==input,"new authority receives guest input");
        check(!transport.receive(data),"input delivered once");
        pvp::Result results[maxPvpPlayers]={};
        for(DWORD i=0;i<3;++i){results[i].id=100+i;results[i].gold=500+i;results[i].complete=1;}
        check(transport.publishResults(results) && transport.publishResults(results),"new authority publishes a stable original-roster result");
    }else{
        check(!transport.send(input.data(),(DWORD)input.size()) && !transport.receive(data),"replacement gates input before restore");
        check(wait(8000,[&]{
            check(transport.readCheckpoint(header,data),"replacement reads new authority state");
            return !data.empty();
        }) && header.seats==4 && data==migrated,"replacement receives migrated state");
        check(transport.acknowledgeCheckpoint(header.generation),"replacement acknowledges migrated state");
        check(wait(5000,[&]{return transport.receive(data);}) && data==output,"replacement receives post-restore command");
        check(!transport.receive(data),"post-restore command delivered once");
        check(transport.send(input.data(),(DWORD)input.size()),"replacement sends input to new authority");
        pvp::Result own={};
        check(wait(8000,[&]{return transport.result(own);}) && own.id==102 && own.gold==502,"replacement keeps the original seat's reward");
    }
    printf("takeover passed=%u\n",checks);return 0;
}
int wmain(int argc,wchar_t** argv){
    if(argc!=3 && argc!=4)return 2;
    SetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",argv[1]);
    if(argc==4){
        if(!wcscmp(argv[3],L"takeover-host") || !wcscmp(argv[3],L"takeover-successor") ||
           !wcscmp(argv[3],L"takeover-old") || !wcscmp(argv[3],L"takeover-new"))return takeoverProcess(argv[2],argv[3]);
        if(wcscmp(argv[3],L"checkpoint-host") && wcscmp(argv[3],L"checkpoint-old") && wcscmp(argv[3],L"checkpoint-new"))return 2;
        return checkpointProcess(argv[2],argv[3]);
    }
    reborn::lan::BattleClient host,guest;
    check(host.open(argv[2],0,3,sizeof(reborn::pvp::Lobby),sizeof(reborn::pvp::Result),reborn::pvp::version),"host attaches");
    check(guest.open(argv[2],1,3,sizeof(reborn::pvp::Lobby),sizeof(reborn::pvp::Result),reborn::pvp::version),"guest attaches");
    host.ready();check(guest.ready() && host.healthy(true),"ready barrier");
    const BYTE command[]={1,3,5,7,9};std::vector<BYTE> packet;
    check(guest.send(command,sizeof(command)),"guest send resumes after applied reply lost");
    check(host.receive(packet) && packet==std::vector<BYTE>(command,command+sizeof(command)),"host destructive poll resumes without losing command");
    check(!host.receive(packet),"guest command delivered once");
    check(host.send(command,sizeof(command)),"host fanout resumes after applied reply lost");
    check(guest.receive(packet) && packet==std::vector<BYTE>(command,command+sizeof(command)),"guest destructive poll resumes without losing command");
    check(!guest.receive(packet),"host command delivered once");
    reborn::pvp::Result results[4]={};
    for(int i=0;i<2;++i){results[i].id=100+i;results[i].experience=200+i;results[i].gold=300+i;results[i].complete=1;}
    check(host.publish(results),"result publication recovers after applied reply lost");
    reborn::pvp::Result own={};
    check(guest.result(own) && !memcmp(&own,&results[1],sizeof(own)),"own reward recovers after reply lost");
    check(host.publish(results),"identical publication remains idempotent");
    check(guest.result(own) && own.gold==301,"reward read remains stable");
    check(host.recoveries==3 && guest.recoveries==3,"production clients each recover three actual TCP losses");
    host.close();check(guest.result(own) && own.id==101,"completed guest result survives host close");guest.close();
    printf("passed=%u host_recoveries=%lu guest_recoveries=%lu\n",checks,host.recoveries,guest.recoveries);return 0;
}
