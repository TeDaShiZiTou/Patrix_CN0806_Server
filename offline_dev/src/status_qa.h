#pragma once
#ifdef REBORN_PAGE_QA
static void qaNativeStatus(BYTE* gm,BYTE* authority) {
    static int phase=0;static DWORD start=GetTickCount();char enabled[2];
    if(!GetEnvironmentVariableA("REBORN_STATUS_QA",enabled,sizeof(enabled)) || !authority)return;
    auto snapshot=[&](const char* stage){int seat=0;for(BYTE* manager:{gm,authority}){BYTE* unit=*(BYTE**)(*(BYTE**)(manager+28)+172);fprintf(logfile,"STATUS %s seat=%d hp=%d ap=%d amount=%.3f state=%d nativeMoveScale=%.3f\n",stage,seat++,~**(int**)(unit+132),~**(int**)(unit+136),*(float*)(unit+252),*(int*)(unit+256),*(int*)(unit+256)==1?*(float*)(battleCore+0x1358b8):1.0f);}fflush(logfile);};
    DWORD elapsed=GetTickCount()-start;
    if(phase==0 && elapsed>6000) {
        phase=1;BYTE* player=*(BYTE**)(authority+28);BYTE* unit=*(BYTE**)(player+172);int target=*(int*)(player+64);float hit[3]={};
        using Damage=void (__thiscall*)(void*,void*,unsigned,void*,void*,int,int,int,unsigned,int,int,int,int,int);
        auto damage=(Damage)(battleCore+0x32d20);int hp=1000,ap=0;
        for(BYTE* manager:{gm,authority}){BYTE* u=*(BYTE**)(*(BYTE**)(manager+28)+172);**(int**)(u+132)=~hp;**(int**)(u+136)=~ap;}
        DWORD protection=~**(DWORD**)(unit+216);
        fprintf(logfile,"STATUS context manager=%p authorityFlag=%u owner=%p ownerFlag=%u protection=%.3f target=%d resistance=%d\n",authority,authority[601],*(BYTE**)(unit+124),(*(BYTE**)(unit+124))[601],*(float*)&protection,target,*(int*)(unit+280));fflush(logfile);
        snapshot("normal-before");damage(unit,unit,20,hit,hit,0,50,target,100,0,0,0,0,0);snapshot("normal-hit");
        // Retail ABI: element kind/power precede the final flags field.
        damage(unit,unit,0,hit,hit,0,50,target,100,0,0,2,-120,0);snapshot("wet-applied");
        damage(unit,unit,20,hit,hit,0,50,target,100,0,0,0,0,0);snapshot("wet-hit");
    }
    if(phase==1 && elapsed>8000){phase=2;snapshot("decaying");}
    if(phase==2 && elapsed>18000){
        phase=3;snapshot("recovered");
        BYTE* player=*(BYTE**)(authority+28);BYTE* unit=*(BYTE**)(player+172);float hit[3]={};
        using Damage=void (__thiscall*)(void*,void*,unsigned,void*,void*,int,int,int,unsigned,int,int,int,int,int);
        auto damage=(Damage)(battleCore+0x32d20);
        damage(unit,unit,20,hit,hit,0,50,*(int*)(player+64),100,0,0,0,0,0);
        snapshot("recovered-hit");
        fprintf(logfile,"STATUS completed\n");fflush(logfile);
    }
}
#endif
