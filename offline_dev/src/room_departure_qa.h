#pragma once
#ifdef REBORN_LOCAL_PVP_QA
// Private, opt-in commands on the disposable QA client's retail UI thread.
static bool qaRoomDepartureEnabled() {
    char flag[8]={};return GetEnvironmentVariableA("REBORN_QA_ROOM_DEPARTURE",flag,sizeof(flag))!=0;
}
static void qaRoomDepartureState(const char* prefix,const char* label="state") {
    reborn::pvp::Room room={};bool found=roomSnapshot(room);
    BYTE* begin=field<BYTE*>(va(0x5396bc),0);BYTE* end=field<BYTE*>(va(0x5396c0),0);
    unsigned count=begin && end>=begin?(unsigned)((end-begin)/28):0;
    fprintf(logFile,"QA departure %s label=%s ms=%lu found=%d room=%lu mask=%lu ready=%lu models=%u local=%lu sharedSeat=%lu hasRoom=%d ids=",
        prefix,label,GetTickCount(),found,found?room.id:0,found?reborn::pvp::occupied(room):0,
        found?reborn::pvp::readyMask(room):0,count,localUserId,sharedSeat,hasRoom);
    if(found)for(int i=0;i<reborn::maxPvpPlayers;++i)if(room.members[i].pid)fprintf(logFile,"%d:%lu,",i,room.members[i].id);
    fprintf(logFile,"\n");fflush(logFile);
}
static LRESULT qaRoomDepartureCommand(WPARAM operation,LPARAM phase) {
    if(!qaRoomDepartureEnabled() || accountFile.empty() || !characterCreated)return 0;
    alignas(4) BYTE request[700]={};
    auto send=[&](WORD code,DWORD value=0){*(WORD*)(request+4)=code;*(DWORD*)(request+28)=value;sendLocal(nullptr,nullptr,request);};
    if(operation==1) {
        static const char* labels[]={"full","hole","hole-stable","rejoined","rejoined-stable","outside","outside-stable","recreated","recreated-stable","ready","ready-stable"};
        if(phase<0 || phase>=(LPARAM)_countof(labels))return 0;
        qaRoomDepartureState("capture",labels[phase]);return qaLobbyCapture(labels[phase])?1:0;
    }
    char token[64]={},countText[8]={},modeText[8]={};
    GetEnvironmentVariableA("REBORN_QA_LOBBY_TOKEN",token,sizeof(token));
    GetEnvironmentVariableA("REBORN_QA_LOBBY_PLAYERS",countText,sizeof(countText));
    GetEnvironmentVariableA("REBORN_QA_LOBBY_MODE",modeText,sizeof(modeText));
    std::string name=std::string("NativeLedger-")+token;
    if(operation==2)send(0x2064);
    else if(operation==3) {
        DWORD id=0;if(lockLobby()){for(const auto& room:sharedLobby.data->rooms)if(room.id && name==room.name)id=room.id;sharedLobby.unlock();}
        if(!id)return 0;send(0x2061,id);
    } else if(operation==4) {
        int count=atoi(countText),mode=atoi(modeText);
        if(count<2 || count>reborn::maxPvpPlayers || !reborn::pvp::sharedMode(mode))return 0;
        *(DWORD*)(request+32)=(1u<<count)-1;text(request+36,name);text(request+64,"");
        text(request+92,"RoomMode=FreeMode|GameMode="+std::to_string(mode)+"|OverCondition=0|GameScene=4|Difficulty=0|ModeType=0");
        send(0x2065);
    } else if(operation==5) {
        if(!sharedRoomId || sharedSeat==0)return 0;send(0x2072,1);
    } else return 0;
    fprintf(logFile,"QA departure command operation=%llu local=%lu\n",(unsigned long long)operation,localUserId);fflush(logFile);
    return 1;
}
#endif
