#include "pve_bot_fire.h"
#include <stdio.h>
#include <initializer_list>
static BYTE gameSystem[4000]={},visible[768]={},npc[300]={};
static int checks=0;
static DWORD damageLocal=0,damageReporter=0,damageShooter=0,postDamageLocal=0;
using Damage=void (__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD);
static Damage patchedDamage;
static void check(bool ok,const char* label){++checks;if(!ok){fprintf(stderr,"FAIL %s\n",label);ExitProcess(1);}}
static void __fastcall mockDamage(BYTE*,void*,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD shooter,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD){
    damageLocal=*(DWORD*)(visible+608);damageReporter=*(DWORD*)(gameSystem+3100);damageShooter=shooter;
}
static int __fastcall mockUpdate(BYTE* bullet,void*,DWORD dt){
    DWORD seat=*(DWORD*)(bullet+188);
    patchedDamage(npc,0,30,0,0,0,seat,50,100,0,0,0,0,1);
    postDamageLocal=*(DWORD*)(visible+608);
    return (int)((*(DWORD*)(gameSystem+3100)<<8)|*(DWORD*)(visible+608)|dt<<16);
}
int main(){
    BYTE* base=(BYTE*)VirtualAlloc(nullptr,0x120000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);check(base!=nullptr,"mock native image allocated");
    DWORD rvas[]={0x646a0,0x652c0,0x66cc0,0x67a10,0x6a300,0x6bb90,0x6d610,0x3e870};
    DWORD handlers[]={0x10d2f6,0,0,0x10d4c1,0x10d5b2,0,0,0x105d38};
    BYTE expected[8][7]={};int lengths[8]={};
    for(int i=0;i<8;++i){
        BYTE* p=base+rvas[i];
        if(handlers[i]){p[0]=0x6a;p[1]=0xff;p[2]=0x68;*(DWORD*)(p+3)=(DWORD)(base+handlers[i]);lengths[i]=7;}
        else {const BYTE prefix[]={0x55,0x8b,0xec,0x83,0xe4,0xf8};memcpy(p,prefix,6);lengths[i]=6;}
        memcpy(expected[i],p,lengths[i]);p+=lengths[i];
        if(handlers[i]){const BYTE undo[]={0x83,0xc4,8};memcpy(p,undo,3);p+=3;}
        else {const BYTE undo[]={0x8b,0xe5,0x5d};memcpy(p,undo,3);p+=3;}
        p[0]=0xe9;*(DWORD*)(p+1)=(DWORD)((BYTE*)(i==7?(void*)mockDamage:(void*)mockUpdate)-(p+5));
    }
    FlushInstructionCache(GetCurrentProcess(),base,0x120000);
    gameSystem[3132]=1;*(DWORD*)(gameSystem+3100)=2;*(int*)(visible+360)=6;*(DWORD*)(visible+608)=2;*(BYTE**)(npc+124)=visible;
    patchedDamage=(Damage)(base+rvas[7]);
    reborn::PveBotFireFix fix;
    base[rvas[3]]^=1;check(!fix.install(base,gameSystem,visible,0x82,nullptr),"all prologues checked before mutation");
    FILE* probe=tmpfile();if(probe){fix.restore(probe);check(ftell(probe)==0,"failed install leaves no summary state");fclose(probe);}
    base[rvas[3]]^=1;
    check(fix.install(base,gameSystem,visible,0x82,nullptr),"byte-verified native owner hooks install");
    BYTE bullet[704]={};*(BYTE**)(bullet+520)=visible;
    using Update=int (__thiscall*)(void*,DWORD);
    for(int i=0;i<7;++i)for(DWORD seat:{1u,7u,2u,15u,50u})for(bool host:{true,false}){
        gameSystem[3132]=host;*(DWORD*)(bullet+188)=seat;
        bool owned=host && (seat==1 || seat==7);
        DWORD during=owned?seat:2;
        int result=((Update)(base+rvas[i]))(bullet,3);
        check(result==(int)((during<<8)|during|(3u<<16)),"only host bot updates use their own native collision/report seat");
        check(*(DWORD*)(gameSystem+3100)==2 && *(DWORD*)(visible+608)==2,"native human ownership restored after every update");
        check(damageLocal==2 && damageReporter==during && damageShooter==seat,"native hit marker stays human; NPC damage credits original AI");
        check(postDamageLocal==during,"nested NPC damage restores enclosing bullet owner");
    }
    fix.restore();
    for(int i=0;i<8;++i)check(!memcmp(base+rvas[i],expected[i],lengths[i]),"all eight original prologues restored");
    VirtualFree(base,0,MEM_RELEASE);printf("PVE bot fire checks passed=%d\n",checks);return 0;
}
