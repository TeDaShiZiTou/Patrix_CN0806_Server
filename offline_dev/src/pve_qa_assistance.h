#pragma once
#if defined(REBORN_LOCAL_PVP_QA) || defined(REBORN_GUNPLAY_QA)
static bool pveQaAssistanceEnabled=false;
static bool pveQaAssistanceApplyingSplash=false;
static DWORD pveQaAssistanceHealthWrites=0,pveQaAssistanceAmmoWrites=0,pveQaAssistanceLastLog=0,pveQaAssistanceStarted=0;
static bool installPveQaAssistance() {
    char setting[32]={};
    DWORD length=GetEnvironmentVariableA("REBORN_QA_PVE_ASSIST",setting,sizeof(setting));
    if(length && (length>=sizeof(setting) || strcmp(setting,"reinforced")))return false;
    pveQaAssistanceEnabled=length!=0;
    pveQaAssistanceStarted=GetTickCount();
    if(pveQaAssistanceEnabled && localProfile.mode!=6)return false;
    fprintf(logfile,"PVEQA assistance mode=%s healthFloor=%d damageScale=%d ammoFloor=%d reserveFloor=%d positionWrites=0 clockWrites=0 outcomeFixture=0 qaOnly=1\n",
        pveQaAssistanceEnabled?"reinforced":"none",pveQaAssistanceEnabled?1000000:0,
        pveQaAssistanceEnabled?1000:0,pveQaAssistanceEnabled?100:0,pveQaAssistanceEnabled?9999:0);
    fflush(logfile);return true;
}
template<class Apply> static void splashPveQaAssistance(BYTE* manager,DWORD victim,int shooter,Apply apply) {
    if(!pveQaAssistanceEnabled || pveQaAssistanceApplyingSplash || nativeMatchEnded || !manager ||
       shooter<0 || shooter>=(sharedBattle?reborn::maxPvpPlayers:1) ||
       (sharedBattle && !pvpTransport.isAuthority()) || GetTickCount()-pveQaAssistanceStarted<90000)return;
    BYTE* pve=*(BYTE**)(manager+24);BYTE** wrappers=pve?*(BYTE***)(pve+72):nullptr;
    DWORD count=pve?*(DWORD*)(pve+80):0;if(!wrappers || count>8192)return;
    std::vector<DWORD> targets;
    for(DWORD i=0;i<count;++i)if(BYTE* wrapper=wrappers[i]){
        BYTE* unit=*(BYTE**)(wrapper+20);DWORD id=*(DWORD*)(wrapper+88);
        if(unit && id!=victim && ~**(LONG**)(unit+136)>0)targets.push_back(id);
    }
    pveQaAssistanceApplyingSplash=true;
    for(DWORD id:targets){
        // Resolve each ID again: the native death handler can remove wrappers.
        BYTE* wrapper=((BYTE* (__thiscall*)(void*,DWORD))(battleCore+0x379f0))(pve,id);
        BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;if(!unit)continue;
        LONG before=~**(LONG**)(unit+136);if(before<=0)continue;
        apply(unit,id,1000000u);
        fprintf(logfile,"PVEQA assistance splash sourceVictim=%lu target=%lu shooter=%d before=%ld after=%ld damage=1000000 trigger=native-damage qaOnly=1\n",
            victim,id,shooter,before,~**(LONG**)(unit+136));
    }
    pveQaAssistanceApplyingSplash=false;fflush(logfile);
}
static void tickPveQaAssistance(BYTE* visible,BYTE* authority) {
    if(!pveQaAssistanceEnabled || nativeMatchEnded || localProfile.mode!=6)return;
    auto floorEncoded=[](BYTE* field,LONG floor,DWORD& writes) {
        if(~**(LONG**)field<floor){
            ((void (__thiscall*)(void*,const LONG*))(battleCore+0x12130))(field,&floor);++writes;
        }
    };
    for(BYTE* manager:{visible,authority})if(manager){
        for(int seat=0;seat<(sharedBattle?reborn::maxPvpPlayers:1);++seat){
            BYTE* player=*(BYTE**)(manager+28+seat*4);
            BYTE* role=player?*(BYTE**)(player+56):nullptr,*unit=player?*(BYTE**)(player+172):nullptr;
            if(!role || !unit || ~**(LONG**)(unit+132)<=0)continue;
            // Use the same encoded integer setter as checkpoint restoration.
            // Do not revive dead actors or alter their native action states.
            floorEncoded(unit+132,1000000,pveQaAssistanceHealthWrites);
            *(float*)(role+92)=1000.f;
            for(int slot=0;slot<3;++slot)if(BYTE* weapon=*(BYTE**)(unit+144+slot*4)){
                if(*(DWORD*)(weapon+888)==20)continue;
                floorEncoded(weapon+924,100,pveQaAssistanceAmmoWrites);
                floorEncoded(weapon+936,9999,pveQaAssistanceAmmoWrites);
            }
        }
    }
    DWORD now=GetTickCount();
    if(!pveQaAssistanceLastLog || now-pveQaAssistanceLastLog>=3000){
        pveQaAssistanceLastLog=now;
        fprintf(logfile,"PVEQA assistance applied mode=reinforced healthWrites=%lu ammoWrites=%lu damageScale=1000 tick=%lu qaOnly=1\n",
            pveQaAssistanceHealthWrites,pveQaAssistanceAmmoWrites,now);fflush(logfile);
    }
}
#endif
