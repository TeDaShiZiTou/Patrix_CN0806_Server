#pragma once
struct PvPCheckPacket{DWORD seat,sequence,kind;};
static int pvpCheckPeer(const wchar_t* name,DWORD seat) {
    reborn::pvp::Transport peer;if(!peer.open(name,seat,15))return 11;
    peer.ready();DWORD started=GetTickCount();while(!peer.peerReady() && GetTickCount()-started<5000)Sleep(1);
    if(!peer.peerReady())return 12;
    for(DWORD n=0;n<64;++n){PvPCheckPacket packet={seat,n,0};if(!peer.send(&packet,sizeof(packet)))return 13;}
    std::vector<BYTE> packet;DWORD sequence=0;started=GetTickCount();
    while(sequence<80 && GetTickCount()-started<5000){if(!peer.receive(packet)){Sleep(1);continue;}
        if(packet.size()!=sizeof(PvPCheckPacket))return 14;auto value=(PvPCheckPacket*)packet.data();
        if(value->seat!=0 || value->sequence!=sequence++ || value->kind!=0)return 15;
    }
    if(sequence!=80)return 16;
    reborn::pvp::Result result={};started=GetTickCount();while(!peer.result(result) && GetTickCount()-started<5000)Sleep(1);
    if(result.id!=400+seat || result.experience!=100+seat || !result.complete)return 17;
    PvPCheckPacket ack={seat,0,1};if(!peer.send(&ack,sizeof(ack)))return 18;peer.close();return 0;
}
static void testPvPExpansion() {
    using namespace reborn::pvp;
    Room room={};room.id=1;room.owner=GetCurrentProcessId();room.slots=15;
    for(int i=0;i<reborn::maxPvpPlayers;++i){room.members[i].pid=GetCurrentProcessId();room.members[i].id=400+i;room.members[i].ready=1;}
    check(occupied(room)==15 && readyMask(room)==15 && allReady(room),"four occupied and ready seats use all four native bits");
    room.members[3].ready=0;check(!allReady(room),"four-player start waits for last guest");room.members[3].ready=1;
    check(kickGuest(room,GetCurrentProcessId(),400,402) && occupied(room)==11 && !readyMask(room) && room.members[3].id==403,"middle-seat kick preserves last seat and resets every ready flag");
    room.members[2]={};room.members[2].pid=GetCurrentProcessId();room.members[2].id=402;
    check(occupied(room)==15 && !allReady(room),"rejoined middle seat needs fresh readiness");
    std::wstring profile=reborn::rootPath()+L"\\pvp-profile-"+std::to_wstring(GetCurrentProcessId())+L".ini";
    for(DWORD mask:{3u,7u,15u,11u}){
        reborn::Profile p;p.pvpSession=L"abc-123";p.pvpMask=mask;p.pvpSeat=mask==11?3:1;
        for(int i=0;i<reborn::maxPvpPlayers;++i){p.pvpIds[i]=400+i;p.pvpNames[i]=L"原生玩家"+std::to_wstring(i);p.pvpItems[i][0]=210041500+i;p.enhancements[i][4][3]=i+77;}
        reborn::Profile loaded;check(reborn::saveProfile(profile,p) && reborn::loadProfile(profile,loaded) && loaded.pvpMask==mask && loaded.pvpSeat==p.pvpSeat && loaded.pvpIds[3]==403 && loaded.pvpNames[3]==p.pvpNames[3] && loaded.enhancements[3][4][3]==80,"two/three/four/sparse profiles preserve identities, equipment and enhancements");
        p.pvpIds[1]=400;check(reborn::saveProfile(profile,p) && !reborn::loadProfile(profile,loaded),"duplicate multiplayer identities rejected before native initialization");
    }
    DeleteFileW(profile.c_str());
    reborn::Profile inventory;inventory.inventoryMask=15;
    for(int seat=0;seat<4;++seat)inventory.inventoryItems[seat]={210041500,220014000,(DWORD)(seat==0?210051600:seat==1?210082500:seat==2?230154600:240145100)};
    reborn::Profile inventoryLoaded;
    check(reborn::saveProfile(profile,inventory) && reborn::loadProfile(profile,inventoryLoaded) && inventoryLoaded.inventoryMask==15 && inventoryLoaded.inventoryItems[0]==inventory.inventoryItems[0] && inventoryLoaded.inventoryItems[1]==inventory.inventoryItems[1] && inventoryLoaded.inventoryItems[2]==inventory.inventoryItems[2] && inventoryLoaded.inventoryItems[3]==inventory.inventoryItems[3],"match snapshots preserve distinct owned weapons for each native seat");
    DeleteFileW(profile.c_str());
    std::wstring token=std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(GetCurrentProcessId());
    {
        Transport peers[reborn::maxPvpPlayers];for(int i=0;i<reborn::maxPvpPlayers;++i)check(peers[i].open(token,i,15),"four destination inboxes opened");
        Transport duplicate,mismatch;check(!duplicate.open(token,3,15) && !mismatch.open(token,2,7),"occupied seat and inconsistent participant masks rejected");
        for(auto& peer:peers)peer.ready();check(peers[0].peerReady() && peers[3].healthy(),"load barrier requires every live participant");
        std::vector<BYTE> payload(65536),received;
        bool exact=true;for(int n=0;n<130;++n){memset(payload.data(),n,payload.size());exact=exact && peers[0].send(payload.data(),(DWORD)payload.size());for(int i=1;i<reborn::maxPvpPlayers;++i)exact=exact && peers[i].receive(received) && received==payload;}
        check(exact,"maximum command payload fans out byte-exact across two ring wraps");
        // Keep one real destination unread: preflight must reject a broadcast
        // atomically, leaving already drained destinations unchanged.
        for(int n=0;n<63;++n){check(peers[0].send(payload.data(),(DWORD)payload.size()),"bounded slow-guest queue accepts full packets");for(int i=1;i<3;++i)check(peers[i].receive(received),"other guest inboxes continue draining");}
        Shared<Battle> view;check(view.open(L"Battle.v6."+token) && view.lock(),"inspect pressure boundary under transport mutex");DWORD writes[2]={view.data->queue[1].write,view.data->queue[2].write};view.unlock();
        check(!peers[0].send(payload.data(),(DWORD)payload.size()),"slow-guest pressure produces explicit session failure");
        check(view.lock(),"inspect rejected atomic fanout");bool unchanged=view.data->queue[1].write==writes[0] && view.data->queue[2].write==writes[1] && view.data->error;view.unlock();check(unchanged,"rejected fanout never partially updates other guest inboxes");
    }
    token+=L"-1";Transport host;check(host.open(token,0,15),"cross-process four-player transport host opens");
    wchar_t executable[MAX_PATH];GetModuleFileNameW(nullptr,executable,MAX_PATH);PROCESS_INFORMATION children[3]={};
    for(int i=1;i<4;++i){std::wstring command=L"\""+std::wstring(executable)+L"\" --pvp-peer "+token+L" "+std::to_wstring(i);STARTUPINFOW startup={sizeof(startup)};check(CreateProcessW(executable,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&children[i-1])!=0,"independent command producer process starts");CloseHandle(children[i-1].hThread);}
    host.ready();DWORD started=GetTickCount();while(!host.peerReady() && GetTickCount()-started<5000)Sleep(1);check(host.peerReady(),"four real processes reach native transport barrier");
    DWORD counts[4]={};DWORD total=0;bool exact=true;std::vector<BYTE> bytes;started=GetTickCount();
    while(total<192 && GetTickCount()-started<5000){if(!host.receive(bytes)){Sleep(1);continue;}if(bytes.size()!=sizeof(PvPCheckPacket)){exact=false;break;}auto p=(PvPCheckPacket*)bytes.data();if(p->seat<1 || p->seat>3 || p->kind || p->sequence!=counts[p->seat]++){exact=false;break;}++total;}
    check(exact && total==192 && counts[1]==64 && counts[2]==64 && counts[3]==64,"three concurrent guest producers preserve all packets and per-guest order");
    for(DWORD n=0;n<80;++n){PvPCheckPacket packet={0,n,0};check(host.send(&packet,sizeof(packet)),"host broadcast admitted for all three guests");}
    Result results[reborn::maxPvpPlayers]={};for(int i=0;i<4;++i)results[i]={400u+i,100u+i,200u+i,1,1};check(host.publishResults(results),"host publishes four complete seat-specific results");
    DWORD acknowledgements=0;started=GetTickCount();while(acknowledgements!=14 && GetTickCount()-started<5000){if(!host.receive(bytes)){Sleep(1);continue;}auto p=(PvPCheckPacket*)bytes.data();if(p->seat>0 && p->seat<4 && p->kind==1)acknowledgements|=1u<<p->seat;}
    check(acknowledgements==14,"each independent guest reads only its own settlement");
    for(auto& child:children){DWORD code=1;bool exited=WaitForSingleObject(child.hProcess,6000)==WAIT_OBJECT_0 && GetExitCodeProcess(child.hProcess,&code) && code==0;if(!exited)TerminateProcess(child.hProcess,19);CloseHandle(child.hProcess);check(exited,"transport producer exits independently after verified fanout and settlement");}
    host.close();
}
