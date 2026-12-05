#pragma once
#ifdef REBORN_LOCAL_PVP_QA
// Drives only a disposable opt-in QA client's native command/response flow.
// Called through an opt-in private window message on the retail UI thread.
static bool qaLobbyCapture(const char* label) {
    BYTE* begin=field<BYTE*>(va(0x5396bc),0);BYTE* end=field<BYTE*>(va(0x5396c0),0);
    fprintf(logFile,"QA room models label=%s count=%u ms=%lu handles=",label,begin && end>=begin?(unsigned)((end-begin)/28):0,GetTickCount());
    for(BYTE* row=begin;row && row<end;row+=28)fprintf(logFile,"%lu,",field<DWORD>(row,8));
    fprintf(logFile,"\n");fflush(logFile);return qaPvPCapture(label);
}
#include "room_departure_qa.h"
// Every QA participant must observe the completed ledger before any starts
// preparing the next round. An early Ready hides the stopped-room observation
// from participants whose native result screens are still closing.
static bool qaCompletedRoundBarrier(const char* token,DWORD round,int seat,int count,bool arrived) {
    static DWORD observedRound=0;
    static HANDLE events[reborn::maxPvpPlayers]={};
    if(observedRound!=round) {
        for(auto& event:events){if(event)CloseHandle(event);event=nullptr;}
        observedRound=round;
    }
    for(int i=0;i<count;++i)if(!events[i]) {
        std::string name=std::string("Local\\PatrixQaLedger.")+token+"."+std::to_string(round)+"."+std::to_string(i);
        events[i]=CreateEventA(nullptr,TRUE,FALSE,name.c_str());
        if(!events[i])return false;
    }
    if(arrived && !SetEvent(events[seat]))return false;
    return WaitForMultipleObjects(count,events,TRUE,0)==WAIT_OBJECT_0;
}
static void qaNativeLobbyTick() {
    char token[64]={},seatText[8]={};
    if(!GetEnvironmentVariableA("REBORN_QA_LOBBY_TOKEN",token,sizeof(token)) || !GetEnvironmentVariableA("REBORN_QA_LOBBY_SEAT",seatText,sizeof(seatText)))return;
    static bool observed=false;
    if(!observed){observed=true;fprintf(logFile,"QA native lobby tick created=%d account=%ls\n",characterCreated,accountFile.c_str());fflush(logFile);}
    if(accountFile.empty() || !characterCreated)return;
    static DWORD stage=0,stageAt=GetTickCount(),completedRounds=0;
    static DWORD tickAuditAt=0;
    if(GetTickCount()-tickAuditAt>5000){tickAuditAt=GetTickCount();fprintf(logFile,"QA lobby tick stage=%lu round=%lu running=%ld\n",stage,completedRounds,InterlockedCompareExchange(&matchRunning,0,0));fflush(logFile);}
    static std::wstring previousSettlement;
    if(GetTickCount()-stageAt<1500)return;
    int seat=atoi(seatText);char countText[8]={};GetEnvironmentVariableA("REBORN_QA_LOBBY_PLAYERS",countText,sizeof(countText));
    int count=atoi(countText);if(count<2 || count>reborn::maxPvpPlayers)count=2;DWORD expectedMask=(1u<<count)-1;
    alignas(4) BYTE request[200]={};
    auto send=[&](WORD code,DWORD value=0){*(WORD*)(request+4)=code;*(DWORD*)(request+28)=value;sendLocal(nullptr,nullptr,request);};
    std::string name=std::string("NativeLedger-")+token;
    if(stage==0) {
        if(GetTickCount()-stageAt<3500)return;
        send(0x7017,1);send(0x2017,1);stage=1;stageAt=GetTickCount();
    } else if(stage==1) {
        if(seat==0) {
            *(DWORD*)(request+32)=expectedMask;text(request+36,name);text(request+64,"");
            char modeText[8]={};GetEnvironmentVariableA("REBORN_QA_LOBBY_MODE",modeText,sizeof(modeText));
            int mode=atoi(modeText);if(!reborn::pvp::sharedMode(mode))return;
            char switchMode[2]={};if(GetEnvironmentVariableA("REBORN_QA_LOBBY_SWITCH_MODE",switchMode,sizeof(switchMode)))mode=0;
            std::string options="RoomMode=FreeMode|GameMode="+std::to_string(mode)+"|OverCondition=0|GameScene=4|Difficulty=0|ModeType=0";
            text(request+92,options);
            send(0x2065);stage=2;stageAt=GetTickCount();
        } else {
            DWORD id=0;
            if(lockLobby()){for(const auto& room:sharedLobby.data->rooms)if(room.id && name==room.name)id=room.id;sharedLobby.unlock();}
            if(id){send(0x2061,id);stage=2;stageAt=GetTickCount();}
        }
    } else if(stage==2) {
        if(qaRoomDepartureEnabled()){qaRoomDepartureState("state");return;}
        if(completedRounds && !qaCompletedRoundBarrier(token,completedRounds,seat,count,false))return;
        reborn::pvp::Room room={};
        static DWORD auditAt=0;
        if(GetTickCount()-auditAt>3000){auditAt=GetTickCount();bool found=roomSnapshot(room);fprintf(logFile,"QA lobby barrier seat=%d round=%lu found=%d mask=%lu ready=%lu started=%lu\n",seat,completedRounds,found,found?reborn::pvp::occupied(room):0,found?reborn::pvp::readyMask(room):0,room.started);fflush(logFile);}
        static bool roomCaptured=false;static DWORD fullAt=0;
        char kickText[8]={};bool kickTest=count==4 && GetEnvironmentVariableA("REBORN_QA_LOBBY_KICK",kickText,sizeof(kickText))!=0;
        static HANDLE gate=nullptr,rejoinGate=nullptr;static DWORD kickAt=0,kickedId=0,rejoinedAt=0,holeAt=0,holeFrameAt=0,rejoinedFrameAt=0;static bool holeCaptured=false,holeFrame=false,holeStable=false,rejoinedFrame=false;
        if(kickTest) {
            if(!gate){std::string event=std::string("Local\\PatrixQaKick.")+token;gate=CreateEventA(nullptr,TRUE,FALSE,event.c_str());event+= ".rejoin";rejoinGate=CreateEventA(nullptr,TRUE,FALSE,event.c_str());}
            if(!gate || !rejoinGate)return;
            if(seat==2 && !roomSnapshot(room)){
                if(WaitForSingleObject(rejoinGate,0)==WAIT_OBJECT_0){DWORD id=0;if(lockLobby()){for(const auto& candidate:sharedLobby.data->rooms)if(candidate.id && name==candidate.name)id=candidate.id;sharedLobby.unlock();}if(id){send(0x2061,id);fprintf(logFile,"QA kicked member rejoin id=%lu seat=%lu\n",id,sharedSeat);fflush(logFile);}}
                fullAt=0;return;
            }
            if(seat!=2 && roomSnapshot(room) && reborn::pvp::occupied(room)==11) {
                if(!holeAt)holeAt=GetTickCount();
                if(!holeFrame && GetTickCount()-holeAt>=500){holeFrame=true;qaLobbyCapture("room-hole");holeFrameAt=GetTickCount();}
                if(!holeStable && holeFrame && GetTickCount()-holeFrameAt>=250){holeStable=true;qaLobbyCapture("room-hole-stable");}
            }
            if(seat==0 && kickAt && !holeCaptured){
                if(GetTickCount()-kickAt>=2000 && holeStable && roomSnapshot(room) && reborn::pvp::occupied(room)==11){holeCaptured=true;fprintf(logFile,"QA middle hole mask=11 lastSeatId=%lu passed=1\n",room.members[3].id);fflush(logFile);SetEvent(rejoinGate);}return;
            }
            if(seat==0 && holeCaptured && WaitForSingleObject(gate,0)!=WAIT_OBJECT_0){
                if(!roomSnapshot(room) || reborn::pvp::occupied(room)!=15 || room.members[2].id!=kickedId)return;
                if(!rejoinedAt)rejoinedAt=GetTickCount();
                if(!rejoinedFrame && GetTickCount()-rejoinedAt>=1250){rejoinedFrame=true;qaLobbyCapture("room-rejoined");rejoinedFrameAt=GetTickCount();}
                if(rejoinedFrame && GetTickCount()-rejoinedFrameAt>=250){fprintf(logFile,"QA middle rejoin sameId=%lu mask=15 passed=%d\n",kickedId,qaLobbyCapture("room-rejoined-stable"));fflush(logFile);SetEvent(gate);}else return;
            }
        }
        if(roomSnapshot(room) && reborn::pvp::occupied(room)==expectedMask){if(!fullAt)fullAt=GetTickCount();}else fullAt=0;
        if(!fullAt || GetTickCount()-fullAt<1500)return;
        if(!roomCaptured){roomCaptured=true;
            fprintf(logFile,"QA room roster seat=%d mask=%lu ready=%lu passed=%d\n",seat,reborn::pvp::occupied(room),reborn::pvp::readyMask(room),qaLobbyCapture("room"));fflush(logFile);}
        if(kickTest) {
            if(seat==0 && !kickAt && room.members[2].pid){kickedId=room.members[2].id;send(0x207a,kickedId);kickAt=GetTickCount();
                fprintf(logFile,"QA middle kick target=%lu mask=%lu ready=%lu\n",kickedId,roomSnapshot(room)?reborn::pvp::occupied(room):0,reborn::pvp::readyMask(room));fflush(logFile);return;}
            if(WaitForSingleObject(gate,0)!=WAIT_OBJECT_0)return;
        }
        char modeText[8]={};GetEnvironmentVariableA("REBORN_QA_LOBBY_MODE",modeText,sizeof(modeText));int mode=atoi(modeText);
        if(roomSnapshot(room) && reborn::pvp::occupied(room)==expectedMask && roomOption("GameMode",0)!=mode) {
            if(seat==0) {
                text(request+28,name);text(request+56,"");
                text(request+84,"RoomMode=FreeMode|GameMode="+std::to_string(mode)+"|OverCondition=0|GameScene=4|Difficulty=0|ModeType=0");
                send(0x207b);stageAt=GetTickCount();
                fprintf(logFile,"QA native room mode switch mode=%d guest=%lu\n",mode,room.members[1].id);fflush(logFile);
            }
            return;
        }
        // Native host Start is issued after the guest is ready, as in the UI.
        if(roomSnapshot(room) && reborn::pvp::occupied(room)==expectedMask && (seat>0 || (reborn::pvp::readyMask(room)&~1u)==(expectedMask&~1u))) {
            send(0x2072,1);stage=3;stageAt=GetTickCount();
            fprintf(logFile,"QA native lobby ready seat=%d room=%lu\n",seat,sharedRoomId);fflush(logFile);
        }
    } else if(stage==3 && !InterlockedCompareExchange(&matchRunning,0,0) && !lastSettlement.empty() && lastSettlement!=previousSettlement) {
        reborn::pvp::Room room={};bool stopped=roomSnapshot(room) && !room.started && !reborn::pvp::readyMask(room);
        if(stopped) {
            std::lock_guard<std::mutex> lock(accountMutex);
            fprintf(logFile,"QA native ledger seat=%d xp=%lu gold=%lu roomStopped=1\n",seat,accountExperience,accountGold);fflush(logFile);
            previousSettlement=lastSettlement;++completedRounds;
            qaCompletedRoundBarrier(token,completedRounds,seat,count,true);
            auto stats=reborn::readBattleStats(accountFile+L".match.ini.result.ini");
            fprintf(logFile,"QA native round stats seat=%d round=%lu valid=%lu mode=%lu wins=%lu games=%lu kills=%lu deaths=%lu seconds=%lu\n",seat,completedRounds,stats.valid,stats.mode,stats.wins,stats.games,stats.kills,stats.deaths,stats.seconds);fflush(logFile);
            fprintf(logFile,"QA native round seat=%d round=%lu xp=%lu gold=%lu session=%ls\n",seat,completedRounds,accountExperience,accountGold,lastSettlement.c_str());fflush(logFile);
            char rounds[8]={};GetEnvironmentVariableA("REBORN_QA_LOBBY_ROUNDS",rounds,sizeof(rounds));
            stage=(rounds[0]=='2' && completedRounds<2)?2:4;stageAt=GetTickCount();
            fprintf(logFile,"QA lobby transition seat=%d rounds=%s completed=%lu next=%lu\n",seat,rounds,completedRounds,stage);fflush(logFile);
        }
    }
}
static HWND qaLobbyWindow;
static WNDPROC qaLobbyOriginal;
static LRESULT CALLBACK qaLobbyWindowProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_APP+0x3a1 && qaRoomDepartureEnabled()) {
        updateLocal(nullptr,nullptr,0);return qaRoomDepartureCommand(wp,lp);
    }
    if(message==WM_APP+0x3a0 || (message==WM_TIMER && wp==0x3a0)){
        static DWORD auditAt=0;bool audit=GetTickCount()-auditAt>5000;
        if(audit){auditAt=GetTickCount();fprintf(logFile,"QA lobby dispatch window=%p update begin\n",window);fflush(logFile);}
        updateLocal(nullptr,nullptr,0);
        if(audit){fprintf(logFile,"QA lobby dispatch update end\n");fflush(logFile);}
        qaNativeLobbyTick();return 0;
    }
    LRESULT result=CallWindowProcW(qaLobbyOriginal,window,message,wp,lp);
    if(message==WM_NCDESTROY)qaLobbyWindow=nullptr;
    return result;
}
static void qaBindLobbyWindow(HWND window) {
    char token[64]={};if(!GetEnvironmentVariableA("REBORN_QA_LOBBY_TOKEN",token,sizeof(token)))return;
    if(qaLobbyWindow && qaLobbyWindow!=window){
        if(IsWindow(qaLobbyWindow) && (WNDPROC)GetWindowLongPtrW(qaLobbyWindow,GWLP_WNDPROC)==qaLobbyWindowProc)
            SetWindowLongPtrW(qaLobbyWindow,GWLP_WNDPROC,(LONG_PTR)qaLobbyOriginal);
        KillTimer(qaLobbyWindow,0x3a0);qaLobbyWindow=nullptr;
    }
    WNDPROC current=(WNDPROC)GetWindowLongPtrW(window,GWLP_WNDPROC);
    if(qaLobbyWindow==window && current!=qaLobbyWindowProc){
        fprintf(logFile,"QA lobby procedure changed window=%p current=%p old=%p\n",window,current,qaLobbyOriginal);fflush(logFile);
        qaLobbyWindow=nullptr;
    }
    if(!qaLobbyWindow) {
        qaLobbyOriginal=(WNDPROC)GetWindowLongPtrW(window,GWLP_WNDPROC);
        if(!SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)qaLobbyWindowProc))return;
        qaLobbyWindow=window;SetTimer(window,0x3a0,250,nullptr);
        fprintf(logFile,"QA native lobby bound window=%p\n",window);fflush(logFile);
    }
    if(qaLobbyWindow==window){SetTimer(window,0x3a0,250,nullptr);PostMessageW(window,WM_APP+0x3a0,0,0);}
}
#endif
