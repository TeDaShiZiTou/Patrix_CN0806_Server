#pragma once
#ifdef REBORN_PAGE_QA
static void qaEnhanceSnapshot(const char* stage,BYTE* manager,int seat) {
    BYTE* player=*(BYTE**)(manager+28);BYTE* role=*(BYTE**)(player+56);BYTE* unit=*(BYTE**)(player+172);
    fprintf(logfile,"LIFECYCLE %s seat=%d hp=%d ap=%d baseHP=%d baseAP=%d scaleHP=%.3f scaleAP=%.3f water=%d fire=%d",stage,seat,~**(int**)(unit+132),~**(int**)(unit+136),~**(int**)(role+36),~**(int**)(role+40),*(float*)(role+96),*(float*)(role+100),*(int*)(role+68),*(int*)(role+64));
    for(int slot=0;slot<2;++slot){BYTE* weapon=*(BYTE**)(unit+144+4*slot);fprintf(logfile," clip%d=%d reserve%d=%d",slot,~**(int**)(weapon+928),slot,~**(int**)(weapon+940));}
    fprintf(logfile,"\n");fflush(logfile);
}
static void qaEnhanceLifecycle(BYTE* gm,BYTE* authority) {
    static int phase=0;static DWORD start=GetTickCount();
    char enabled[2];if(!GetEnvironmentVariableA("REBORN_ENHANCE_LIFECYCLE",enabled,sizeof(enabled)) || !authority)return;
    DWORD elapsed=GetTickCount()-start;
    if(phase==0 && elapsed>5000) {
        phase=1;int seat=0;for(BYTE* manager:{gm,authority})qaEnhanceSnapshot("initial",manager,seat++);
        for(int pass=0;pass<3;++pass)for(BYTE* manager:{gm,authority}) {
            BYTE* player=*(BYTE**)(manager+28);
            enhanceWeapons(player,nullptr,nullptr,nullptr,nullptr,nullptr);
            fprintf(logfile,"LIFECYCLE reinit weapon pass=%d\n",pass);fflush(logfile);
            DWORD allocator=0;enhanceAvatar(player,nullptr,&allocator,nullptr,nullptr,nullptr,localProfile.avatar);
            fprintf(logfile,"LIFECYCLE reinit avatar pass=%d\n",pass);fflush(logfile);
        }
        seat=0;for(BYTE* manager:{gm,authority})qaEnhanceSnapshot("reinitialized",manager,seat++);
    }
    if(phase==1 && elapsed>8000) {
        phase=2;int seat=0;for(BYTE* manager:{gm,authority}) {
            BYTE* player=*(BYTE**)(manager+28);BYTE* role=*(BYTE**)(player+56);
            ((int (__thiscall*)(void*,DWORD))(battleCore+0x2b980))(player,*(DWORD*)(role+84)+1);
            qaEnhanceSnapshot("levelled",manager,seat++);
        }
    }
    if(phase==2 && elapsed>11000) {
        phase=3;int seat=0;for(BYTE* manager:{gm,authority}) {
            ((int (__thiscall*)(void*))(battleCore+0x29990))(*(BYTE**)(manager+28));
            qaEnhanceSnapshot("respawned",manager,seat++);
        }
        fprintf(logfile,"LIFECYCLE completed\n");fflush(logfile);
    }
}
#endif
