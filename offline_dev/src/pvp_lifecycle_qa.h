#pragma once
#ifdef REBORN_LOCAL_PVP_QA
using QaPlayerRay=int (__thiscall*)(void*,float*,float,int,int,int,int,int,int,int,int,int);
static QaPlayerRay qaOriginalPlayerRay;
static int __fastcall qaPlayerRay(BYTE* node,void*,float* ray,float distance,int limit,int times,int meshesOut,int triangles,int colors,int nodes,int decal,int extra,int last) {
    int result=qaOriginalPlayerRay(node,ray,distance,limit,times,meshesOut,triangles,colors,nodes,decal,extra,last);
    BYTE* player=*(BYTE**)(node+6368);BYTE* body=player?*(BYTE**)(player+172):nullptr;
    BYTE* meshes=*(BYTE**)(node+252);
    int count=meshes?((int (__thiscall*)(void*))(*(void***)meshes)[0])(meshes):0;
    fprintf(logfile,"QA ray bounds seat=%d target=%lu enabled=%u box=%.3f,%.3f,%.3f:%.3f,%.3f,%.3f animation=%p node=%p player=%p\n",localProfile.pvpSeat,*(DWORD*)(node+6304),node[176],*(float*)(node+184),*(float*)(node+188),*(float*)(node+192),*(float*)(node+196),*(float*)(node+200),*(float*)(node+204),*(void**)(node+248),node,player);
    for(int index=0;index<count;++index){
        BYTE* mesh=((BYTE* (__thiscall*)(void*,int))(*(void***)meshes)[1])(meshes,index);
        int vertices=((int (__thiscall*)(void*))(*(void***)mesh)[20/4])(mesh);
        BYTE* data=((BYTE* (__thiscall*)(void*))(*(void***)mesh)[12/4])(mesh);
        float low[3]={10000,10000,10000},high[3]={-10000,-10000,-10000};
        for(int vertex=0;vertex<vertices;++vertex)for(int axis=0;axis<3;++axis){float value=*(float*)(data+vertex*48+axis*4);if(value<low[axis])low[axis]=value;if(value>high[axis])high[axis]=value;}
        fprintf(logfile,"QA ray mesh seat=%d target=%lu index=%d vertices=%d range=%.3f,%.3f,%.3f:%.3f,%.3f,%.3f\n",localProfile.pvpSeat,*(DWORD*)(node+6304),index,vertices,low[0],low[1],low[2],high[0],high[1],high[2]);
    }
    fprintf(logfile,"QA ray seat=%d tick=%lu target=%lu hp=%d hit=%d meshes=%d visible=%u focus=%d,%d local=%d origin=%.3f,%.3f,%.3f direction=%.3f,%.3f,%.3f transform=%.3f,%.3f,%.3f\n",localProfile.pvpSeat,GetTickCount(),*(DWORD*)(node+6304),body?~**(int**)(body+132):-1,result,count,
        ((BYTE (__thiscall*)(void*))(*(void***)node)[40/4])(node),*(int*)(battleSystem+3860),*(int*)(battleSystem+3864),*(int*)(battleSystem+3100),ray[0],ray[1],ray[2],ray[3],ray[4],ray[5],*(float*)(node+72),*(float*)(node+76),*(float*)(node+80));
    return result;
}
static void qaInstallPlayerRay() {
    char trace[8]={};if(!GetEnvironmentVariableA("REBORN_QA_RAY_TRACE",trace,sizeof(trace)))return;
    const BYTE expected[]={0x81,0xec,0xdc,0,0,0};BYTE* target=battleCore+0x801e0;
    if(memcmp(target,expected,sizeof(expected)))return;
    BYTE* stub=(BYTE*)VirtualAlloc(nullptr,sizeof(expected)+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);if(!stub)return;
    memcpy(stub,target,sizeof(expected));stub[sizeof(expected)]=0xe9;*(DWORD*)(stub+sizeof(expected)+1)=(DWORD)((target+sizeof(expected))-(stub+sizeof(expected)+5));
    qaOriginalPlayerRay=(QaPlayerRay)stub;redirectBattleCall(target,(void*)qaPlayerRay);
    fprintf(logfile,"QA ray observer installed\n");
}
// Opt-in QA only: execute native inputs on the game thread. No injected agent,
// HP writes, fabricated hits, or fabricated reward records are used here.
static void qaPvPSubmit(BYTE* command,bool move) {
    BYTE* logic=*(BYTE**)(battleSystem+3148);
    if(localProfile.pvpSeat==0)
        ((void (__thiscall*)(void*,void*,int,int))(battleCore+(move?0xb6e10:0xb70f0)))(logic,command,0,0);
    localPlayerSend(nullptr,nullptr,command);
}
static void qaPvPPosition(BYTE* player,float (&out)[3]) {
    BYTE* node=*(BYTE**)(*(BYTE**)(player+172)+4);
    float scratch[3]={};
    float* value=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
    memcpy(out,value,sizeof(out));
}
static void qaInventoryCapture(BYTE* depot,int seat,int category,const char* suffix="") {
    fprintf(logfile,"QA inventory category seat=%d category=%d counts=%d,%d,%d,%d equipped=%d,%d,%d,%d first=%d,%d,%d flags=%u,%u,%u,%u active=%u\n",seat,category,
        *(int*)(depot+392),*(int*)(depot+396),*(int*)(depot+400),*(int*)(depot+404),
        *(int*)(depot+18920),*(int*)(depot+18932),*(int*)(depot+18944),*(int*)(depot+18956),
        *(int*)(depot+18848),*(int*)(depot+18852),*(int*)(depot+18856),depot[180],depot[181],depot[182],depot[183],depot[324]);
    BYTE* ui=*(BYTE**)(battleSystem+3728);BYTE* panel=*(BYTE**)(ui+176);
    fprintf(logfile,"QA inventory visibility seat=%d category=%d suffix=%s parent=%u,%u child=%u,%u\n",seat,category,suffix,
        ((BYTE (__thiscall*)(void*))(*(void***)panel)[40/4])(panel),
        ((BYTE (__thiscall*)(void*))(*(void***)panel)[48/4])(panel),
        ((BYTE (__thiscall*)(void*))(*(void***)depot)[40/4])(depot),
        ((BYTE (__thiscall*)(void*))(*(void***)depot)[48/4])(depot));
    char label[48];sprintf_s(label,"depot-%d%s",category,suffix);
    DWORD captureTick=GetTickCount();
    fprintf(logfile,"QA capture depot seat=%d category=%d label=%s passed=%d tick=%lu\n",seat,category,label,qaPvPCapture(label),captureTick);fflush(logfile);
}
static void qaInventoryInspect(BYTE* gm,BYTE* authority,int seat,int slot,const char* phase) {
    for(int side=0;side<2;++side){
        BYTE* p=*(BYTE**)((side?authority:gm)+28+seat*4);
        BYTE* body=p?*(BYTE**)(p+172):nullptr;BYTE* weapon=body?*(BYTE**)(body+144+slot*4):nullptr;
        fprintf(logfile,"QA inventory applied seat=%d side=%d slot=%d phase=%s weapon=%lu\n",seat,side,slot,phase,weapon?*(DWORD*)(weapon+888):0xffffffff);
    }
    fflush(logfile);
}
static bool qaPvPLifecycle(BYTE* gm,BYTE* authority) {
    static int enabled=-1;
    if(enabled<0){char value[8];enabled=GetEnvironmentVariableA("REBORN_QA_LIFECYCLE",value,sizeof(value))!=0;}
    if(!enabled || !authority)return false;
    static bool rayInstalled=false;if(!rayInstalled){rayInstalled=true;qaInstallPlayerRay();}
    static DWORD start=GetTickCount(),sampleAt=0,moveAt=0,fireAt=0,reloadAt=0,deadAt=0,revivedAt=0,resultAt=0;
    static bool equipped=false,ended=false;
    static int attacker=-1;
    if(attacker<0){char value[8]={};GetEnvironmentVariableA("REBORN_QA_LIFECYCLE_ATTACKER",value,sizeof(value));attacker=atoi(value);if(attacker<0 || attacker>=reborn::maxPvpPlayers || !(localProfile.pvpMask&(1u<<attacker)))attacker=0;}
    DWORD elapsed=GetTickCount()-start;int seat=localProfile.pvpSeat;
    char inventoryText[8]={};bool inventoryTest=GetEnvironmentVariableA("REBORN_QA_INVENTORY",inventoryText,sizeof(inventoryText))!=0;
    static bool battleCaptured=false,resultCaptured=false,resultStable=false;
    static DWORD resultPanelAt=0,resultCaptureAt=0;
    if(!battleCaptured && elapsed>(inventoryTest?19000u:7000u)){battleCaptured=true;fprintf(logfile,"QA capture battle seat=%d passed=%d\n",seat,qaPvPCapture("battle"));}
    if(resultAt && *(int*)(battleSystem+780)==8 && !resultPanelAt)resultPanelAt=elapsed;
    if(!resultCaptured && resultPanelAt && elapsed-resultPanelAt>500){
        resultCaptured=true;resultCaptureAt=elapsed;BYTE* local=*(BYTE**)(gm+28+seat*4);BYTE* role=local?*(BYTE**)(local+56):nullptr;
        fprintf(logfile,"QA result rewards seat=%d xp=%lu gold=%lu drawOffsets=%u,%u\n",seat,role?*(DWORD*)(role+128):0,role?*(DWORD*)(role+132):0,battleCore[0x563b1],battleCore[0x565c3]);
        fprintf(logfile,"QA capture result seat=%d passed=%d ms=%lu\n",seat,qaPvPCapture("result"),elapsed);
    }
    if(!resultStable && resultCaptured && elapsed-resultCaptureAt>=200){resultStable=true;fprintf(logfile,"QA capture result stable seat=%d passed=%d ms=%lu\n",seat,qaPvPCapture("result-stable"),elapsed);}
    static bool depotOpened=false,depotCaptured[4]={},depotStable[4]={},depotClosed=false,closeObserved=false;
    static DWORD depotCaptureAt[4]={};
    BYTE* depot=*(BYTE**)(*(BYTE**)(battleSystem+3728)+112);
    if(!depotOpened && elapsed>2000){
        depotOpened=true;
        ((void (__thiscall*)(void*,int))(battleCore+0xc25d0))(*(void**)(battleSystem+3728),5);
    }
    for(int category=0;category<(inventoryTest?4:1);++category){
        DWORD captureAt=3600+category*1200;
        if(!depotCaptured[category] && elapsed>captureAt){depotCaptured[category]=true;depotCaptureAt[category]=elapsed;qaInventoryCapture(depot,seat,category);}
        if(!depotStable[category] && depotCaptured[category] && elapsed-depotCaptureAt[category]>=200){depotStable[category]=true;qaInventoryCapture(depot,seat,category,"-stable");}
        if(inventoryTest && category<3 && depotCaptured[category] && !depotCaptured[category+1] && elapsed>captureAt+300 && *(int*)(depot+18908)==category)
            ((void (__thiscall*)(void*,int))(battleCore+0x4b180))(depot,category+1);
    }
    static int switchStage=0;int inventorySlot=seat<2?0:seat;
    static bool reopenCaptured=false,reopenStable=false,closedCaptured=false;
    static DWORD reopenCaptureAt=0;
    if(inventoryTest){
        if(!reopenCaptured && elapsed>12500){reopenCaptured=true;reopenCaptureAt=elapsed;qaInventoryCapture(depot,seat,inventorySlot,"-reopen");}
        if(!reopenStable && reopenCaptured && elapsed-reopenCaptureAt>=200){reopenStable=true;qaInventoryCapture(depot,seat,inventorySlot,"-reopen-stable");}
        if(!closedCaptured && elapsed>16500){closedCaptured=true;fprintf(logfile,"QA capture depot closed seat=%d passed=%d\n",seat,qaPvPCapture("depot-closed"));}
        if(!switchStage && elapsed>7500){switchStage=1;((void (__thiscall*)(void*,int))(battleCore+0x4b180))(depot,inventorySlot);}
        if(switchStage==1 && elapsed>8500 && !((char (__thiscall*)(void*))(battleCore+0x4a1d0))(depot)){
            switchStage=2;char changed=((char (__thiscall*)(void*,int))(battleCore+0x4a210))(depot,0);
            depot[18984]=1;fprintf(logfile,"QA inventory select seat=%d slot=%d row=0 accepted=%d\n",seat,inventorySlot,changed);fflush(logfile);
        }
        if(switchStage==2 && elapsed>10500){switchStage=3;qaInventoryInspect(gm,authority,seat,inventorySlot,"alternate");}
        if(switchStage==3 && elapsed>11500){switchStage=4;((void (__thiscall*)(void*,int))(battleCore+0xc25d0))(*(void**)(battleSystem+3728),5);}
        if(switchStage==4 && elapsed>13500 && !((char (__thiscall*)(void*))(battleCore+0x4a1d0))(depot)){
            switchStage=5;char changed=((char (__thiscall*)(void*,int))(battleCore+0x4a210))(depot,1);depot[18984]=1;
            ((void (__thiscall*)(void*))(battleCore+0x4a2a0))(depot);
            fprintf(logfile,"QA inventory select seat=%d slot=%d row=1 accepted=%d\n",seat,inventorySlot,changed);fflush(logfile);
        }
        if(switchStage==5 && elapsed>15500){switchStage=6;qaInventoryInspect(gm,authority,seat,inventorySlot,"restored");}
    }
    if(!depotClosed && elapsed>(inventoryTest?8500u:4000u) && (!inventoryTest || switchStage>=2) && !((char (__thiscall*)(void*))(battleCore+0x4a1d0))(depot)){
        depotClosed=true;((void (__thiscall*)(void*))(battleCore+0x4a2a0))(depot);
    }
    if(depotClosed && !closeObserved && !depot[324] && !depot[325]){closeObserved=true;fprintf(logfile,"QA inventory closed seat=%d ms=%lu\n",seat,elapsed);fflush(logfile);}
    char naturalText[8]={};bool naturalEnd=GetEnvironmentVariableA("REBORN_QA_NATURAL_END",naturalText,sizeof(naturalText))!=0;
    int targetSeat=localProfile.mode==5?1-attacker%2:((localProfile.pvpMask&(1u<<(attacker^1)))?attacker^1:1-attacker%2);
    BYTE* player=*(BYTE**)(gm+28+seat*4);BYTE* target=*(BYTE**)(gm+28+targetSeat*4);
    if(!player || !target)return false;
    BYTE* unit=*(BYTE**)(player+172);
    int targetHP=~**(int**)(*(BYTE**)(target+172)+132);
    static bool opposingDead[reborn::maxPvpPlayers]={};
    for(int member=0;member<reborn::maxPvpPlayers;++member)if((localProfile.pvpMask&(1u<<member)) && member%2!=attacker%2) {
        BYTE* p=*(BYTE**)(gm+28+member*4);BYTE* body=p?*(BYTE**)(p+172):nullptr;
        if(body && !opposingDead[member] && ~**(int**)(body+132)<=0){opposingDead[member]=true;fprintf(logfile,"QA lifecycle opponent death seat=%d member=%d ms=%lu\n",seat,member,elapsed);}
    }
    static DWORD hostDeadAt=0,hostDeadCaptureAt=0;static bool hostDeadStable=false;
    if(localProfile.mode==5 && localProfile.pvpMask==7 && attacker==1 && opposingDead[0] && !hostDeadAt)hostDeadAt=elapsed;
    if(hostDeadAt && !hostDeadCaptureAt && elapsed-hostDeadAt>=400){hostDeadCaptureAt=elapsed;fprintf(logfile,"QA capture host dead seat=%d passed=%d ms=%lu\n",seat,qaPvPCapture("host-dead"),elapsed);}
    if(hostDeadCaptureAt && !hostDeadStable && elapsed-hostDeadCaptureAt>=200){hostDeadStable=true;fprintf(logfile,"QA capture host dead stable seat=%d passed=%d ms=%lu\n",seat,qaPvPCapture("host-dead-stable"),elapsed);}
    if(!deadAt && targetHP<=0){deadAt=elapsed;fprintf(logfile,"QA lifecycle death seat=%d ms=%lu\n",seat,elapsed);}
    if(deadAt && !revivedAt && targetHP>0){revivedAt=elapsed;fprintf(logfile,"QA lifecycle respawn seat=%d ms=%lu delay=%lu\n",seat,elapsed,elapsed-deadAt);}
    bool reloadWaiting=reloadAt && elapsed-reloadAt<4000;
    if(!reloadWaiting && !nativeMatchEnded && !revivedAt && ~**(int**)(unit+132)>0 && elapsed>1000 && elapsed-moveAt>=500) {
        moveAt=elapsed;
        float lane=(localProfile.mode!=5 && seat==targetSeat)?attacker/2*4.0f:seat/2*4.0f;
        if(localProfile.mode==5 && seat==attacker && localProfile.pvpMask==7 && opposingDead[0])lane=4.0f;
        float position[3]={seat%2==attacker%2?-10.0f:-6.0f,0.2f,lane};
        ((int (__thiscall*)(void*,void*,int))(battleCore+0x264e0))(player,position,0);
        alignas(4) BYTE command[160]={};((void* (__thiscall*)(void*))(battleCore+0xb53b0))(command);
        command[16]=(BYTE)seat;*(int*)(command+12)=(int)(*(float*)(gm+396)*1000);memcpy(command+20,position,sizeof(position));
        qaPvPSubmit(command,true);
    }
    if(!nativeMatchEnded && !equipped && elapsed>1000) {
        equipped=true;alignas(4) BYTE command[160]={};((void* (__thiscall*)(void*))(battleCore+0xb5470))(command);
        *(BYTE**)command=battleCore+0x14653c;*(WORD*)(command+4)=2104;command[16]=(BYTE)seat;command[24]=9;
        ((int (__thiscall*)(void*,int))(battleCore+0x2ecf0))(unit,0);qaPvPSubmit(command,false);
    }
    bool teamElimination=localProfile.mode==5 && localProfile.pvpMask!=3;
    char orderText[8]={};bool reverseTargets=GetEnvironmentVariableA("REBORN_QA_REVERSE_TARGETS",orderText,sizeof(orderText))!=0;
    bool shoots=seat==attacker || (teamElimination && seat%2==attacker%2);
    BYTE* currentWeapon=unit?*(BYTE**)(unit+144):nullptr;
    if(shoots && !nativeMatchEnded && !revivedAt && currentWeapon && ~**(int**)(currentWeapon+924)==0 && elapsed-reloadAt>6000) {
        reloadAt=elapsed;alignas(4) BYTE command[160]={};((void* (__thiscall*)(void*))(battleCore+0xb5470))(command);
        *(BYTE**)command=battleCore+0x14653c;*(WORD*)(command+4)=2104;command[16]=(BYTE)seat;command[24]=7;*(int*)(command+12)=(int)(*(float*)(gm+396)*1000);
        char reloaded=((char (__thiscall*)(void*,int))(battleCore+0x2eec0))(unit,0);qaPvPSubmit(command,false);
        fprintf(logfile,"QA lifecycle native reload seat=%d ms=%lu accepted=%d ammo=%d reserve=%d\n",seat,elapsed,reloaded,~**(int**)(currentWeapon+924),~**(int**)(currentWeapon+936));
        reloadWaiting=true;
    }
    if(shoots && !reloadWaiting && !nativeMatchEnded && !revivedAt && (!deadAt || teamElimination) && elapsed>(inventoryTest?17000u:6500u) && elapsed-fireAt>=500) {
        if(teamElimination){
            target=nullptr;
            int opposing=(localProfile.pvpMask&(1u<<(seat^1)))?seat^1:1-seat%2;
            BYTE* p=*(BYTE**)(gm+28+opposing*4);if(p && ~**(int**)(*(BYTE**)(p+172)+132)>0)target=p;
            if(!target)for(int member=0;member<reborn::maxPvpPlayers;++member)if((localProfile.pvpMask&(1u<<member)) && member%2!=seat%2){
                BYTE* candidate=*(BYTE**)(gm+28+member*4);
                if(candidate && ~**(int**)(*(BYTE**)(candidate+172)+132)>0){target=candidate;break;}
            }
            if(reverseTargets)for(int member=reborn::maxPvpPlayers-1;member>=0;--member)if((localProfile.pvpMask&(1u<<member)) && member%2!=seat%2){
                BYTE* candidate=*(BYTE**)(gm+28+member*4);
                if(candidate && ~**(int**)(*(BYTE**)(candidate+172)+132)>0){target=candidate;break;}
            }
        }
        if(target){
        fireAt=elapsed;float origin[3],destination[3];qaPvPPosition(player,origin);
        BYTE* aimTarget=(localProfile.mode==4 && seat==0 && authority && *(BYTE**)(authority+28+targetSeat*4))?*(BYTE**)(authority+28+targetSeat*4):target;
        qaPvPPosition(aimTarget,destination);
        origin[1]+=1.2f;destination[1]+=1.0f;
        float x=destination[0]-origin[0],y=destination[1]-origin[1],z=destination[2]-origin[2];
        float angles[3]={-atan2f(y,sqrtf(x*x+z*z))*57.2957795f,atan2f(x,z)*57.2957795f,0};
        fprintf(logfile,"QA lifecycle aim seat=%d ms=%lu target=%d origin=%.3f,%.3f,%.3f angles=%.3f,%.3f,%.3f hp=%d\n",seat,elapsed,*(int*)(target+64),origin[0],origin[1],origin[2],angles[0],angles[1],angles[2],~**(int**)(*(BYTE**)(target+172)+132));
        alignas(4) BYTE command[160]={};((void* (__thiscall*)(void*))(battleCore+0xb5470))(command);
        *(BYTE**)command=battleCore+0x14653c;*(WORD*)(command+4)=2104;command[16]=(BYTE)seat;command[24]=0;
        int now=(int)(*(float*)(gm+396)*1000);*(int*)(command+12)=now;
        memcpy(command+52,origin,sizeof(origin));memcpy(command+64,angles,sizeof(angles));
        char fired=((char (__thiscall*)(void*,void*,void*,int))(battleCore+0x22750))(player,command+52,command+64,now);
        memcpy(command+52,origin,sizeof(origin));memcpy(command+64,angles,sizeof(angles));qaPvPSubmit(command,false);
        fprintf(logfile,"QA lifecycle native shot fired=%d ms=%lu ammo=%d reserve=%d target=%d\n",fired,elapsed,currentWeapon?~**(int**)(currentWeapon+924):-1,currentWeapon?~**(int**)(currentWeapon+936):-1,*(int*)(target+64));
        if(currentWeapon)fprintf(logfile,"QA lifecycle projectile seat=%d ms=%lu owner=%lu origin=%.3f,%.3f,%.3f direction=%.3f,%.3f,%.3f\n",seat,elapsed,*(DWORD*)(currentWeapon+188),*(float*)(currentWeapon+1264),*(float*)(currentWeapon+1268),*(float*)(currentWeapon+1272),*(float*)(currentWeapon+1276),*(float*)(currentWeapon+1280),*(float*)(currentWeapon+1284));
        }
    }
    if(!naturalEnd && seat==0 && revivedAt && elapsed-revivedAt>2500 && !ended) {
        ended=true;
        char clock[8]={};
        if(GetEnvironmentVariableA("REBORN_QA_REWARD_CLOCK",clock,sizeof(clock))) {
            // A separate reward-boundary fixture: advance duration fields past
            // the native 180/300-second thresholds, without changing rewards.
            BYTE* ui=*(BYTE**)(battleSystem+3728);BYTE* timer=ui?*(BYTE**)(ui+52):nullptr;
            // Team-deathmatch's native qualification is >420 seconds; mode 0
            // uses the existing >300-second fixture. Neither changes rewards.
            float duration=localProfile.mode==5?421.0f:301.0f;
            if(timer)*(float*)(timer+208)=duration;
            *(float*)(battleSystem+5076)=duration;*(float*)(battleSystem+5080)=duration;
            fprintf(logfile,"QA lifecycle reward duration fixture=%.0f seconds\n",duration);
        }
        // Exercise the retail host GameOver transition and reward calculation;
        // this is an explicit QA end request, not a claim of timer-limit QA.
        ((int (__thiscall*)(void*))(battleCore+0xbef70))(battleSystem);
        fprintf(logfile,"QA lifecycle requested native end ms=%lu\n",elapsed);
    }
    if(elapsed-sampleAt>=(naturalEnd?10000u:1000u)) {
        sampleAt=elapsed;
        if(resultAt) {
            BYTE* ui=*(BYTE**)(battleSystem+3728);BYTE* panel=*(BYTE**)(ui+168);BYTE* child=*(BYTE**)(ui+104);
            fprintf(logfile,"QA result UI seat=%d state=%d clock=%.3f parent=%u,%u child=%u,%u ms=%lu\n",seat,*(int*)(battleSystem+780),*(float*)(battleSystem+140),
                ((BYTE (__thiscall*)(void*))(*(void***)panel)[40/4])(panel),((BYTE (__thiscall*)(void*))(*(void***)panel)[48/4])(panel),
                ((BYTE (__thiscall*)(void*))(*(void***)child)[40/4])(child),((BYTE (__thiscall*)(void*))(*(void***)child)[48/4])(child),elapsed-resultAt);
        }
        for(int side=0;side<2;++side) {
            BYTE* manager=side?authority:gm;
            BYTE* localLogic=*(BYTE**)(battleSystem+3148);
            fprintf(logfile,"QA manager seat=%d side=%d mode=%d round=%d host=%u native=%u clock=%.3f mask=%lu/%lu logicState=%d latency=%lu\n",seat,side,*(int*)(manager+360),*(int*)(manager+392),manager[601],manager[599],*(float*)(manager+404),*(DWORD*)(battleSystem+788),*(DWORD*)(battleSystem+792),*(int*)(localLogic+24),*(DWORD*)(localLogic+44));
            for(int member=0;member<reborn::maxPvpPlayers;++member)if(localProfile.pvpMask&(1u<<member)) {
                BYTE* p=*(BYTE**)(manager+28+member*4);BYTE* body=p?*(BYTE**)(p+172):nullptr;BYTE* role=p?*(BYTE**)(p+56):nullptr;
                if(!body || !role){fprintf(logfile,"QA roster missing seat=%d side=%d member=%d\n",seat,side,member);continue;}
                float pos[3];qaPvPPosition(p,pos);BYTE* weapon=*(BYTE**)(body+144);
                fprintf(logfile,"QA roster seat=%d ms=%lu side=%d member=%d id=%lu team=%d hp=%d ap=%d weapon=%lu pos=%.3f,%.3f,%.3f ended=%d\n",seat,elapsed,side,member,*(DWORD*)role,*(int*)(p+68),~**(int**)(body+132),~**(int**)(body+136),weapon?*(DWORD*)(weapon+888):0xffffffff,pos[0],pos[1],pos[2],nativeMatchEnded);
                fprintf(logfile,"QA death timer seat=%d side=%d member=%d deadClock=%.3f delay=%.3f body=%d player=%d\n",seat,side,member,*(float*)(p+180),*(float*)(manager+408),*(int*)(body+128),*(int*)(p+220));
                fprintf(logfile,"QA collision state seat=%d side=%d member=%d protection=%.3f logicKind=%d\n",seat,side,member,((double (__thiscall*)(void*))(battleCore+0x22950))(body+236),*(int*)(localLogic+52));
                char skinTrace[8]={};if(GetEnvironmentVariableA("REBORN_QA_RAY_TRACE",skinTrace,sizeof(skinTrace))){
                    BYTE* node=*(BYTE**)(body+4);BYTE* animation=*(BYTE**)(node+248);BYTE* resource=animation?*(BYTE**)(animation+224):nullptr;
                    fprintf(logfile,"QA skin resource seat=%d side=%d member=%d node=%p animation=%p resource=%p vtable=%p getMesh=%p frames=%d,%d start=%d speed=%d blend=%d,%d motion=%d\n",seat,side,member,node,animation,resource,resource?*(void**)resource:nullptr,resource?(*(void***)resource)[16/4]:nullptr,animation?*(int*)(animation+300):0,animation?*(int*)(animation+304):0,animation?*(int*)(animation+296):0,animation?*(int*)(animation+308):0,animation?*(int*)(animation+416):0,animation?*(int*)(animation+420):0,*(int*)(node+6192));
                }
            }
            BYTE* first=*(BYTE**)(manager+28);BYTE* second=*(BYTE**)(manager+32);
            if(!first || !second)continue;
            BYTE* a=*(BYTE**)(first+172);BYTE* b=*(BYTE**)(second+172);
            fprintf(logfile,"QA lifecycle sample seat=%d ms=%lu side=%d hp=%d,%d body=%d,%d player=%d,%d ended=%d saved=%d\n",seat,elapsed,side,~**(int**)(a+132),~**(int**)(b+132),*(int*)(a+128),*(int*)(b+128),*(int*)(first+220),*(int*)(second+220),nativeMatchEnded,matchResultSaved);
        }
        if(naturalEnd)fprintf(logfile,"QA natural end seat=%d ms=%lu clock=%.2f limit=%.2f scoreLimit=%d score=%d:%d ended=%d saved=%d\n",seat,elapsed,*(float*)(authority+404),*(float*)(authority+400),*(int*)(authority+436),~**(int**)(authority+440),~**(int**)(authority+444),nativeMatchEnded,matchResultSaved);
        if(naturalEnd)reborn::logNativeMode5ElapsedProbe(logfile,"sample",battleCore,battleSystem,seat,
            (DWORD)localProfile.mode,pvpTransport.isAuthority(),nativeMatchEnded,matchResultSaved);
        fflush(logfile);
    }
    if(matchResultSaved && !resultAt)resultAt=elapsed;
    if(resultStable && elapsed-resultPanelAt>(seat==0?2500u:6000u))return true;
    if(elapsed>(naturalEnd?1500000u:60000u)){fprintf(logfile,"QA lifecycle timeout dead=%lu revived=%lu ended=%d saved=%d\n",deadAt,revivedAt,nativeMatchEnded,matchResultSaved);fflush(logfile);return true;}
    return false;
}
#endif
