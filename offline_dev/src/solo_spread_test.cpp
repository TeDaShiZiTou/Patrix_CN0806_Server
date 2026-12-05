#include "solo_spread.h"
#include <stdio.h>
#include <limits>
#include <initializer_list>

using reborn::solo::Spread;
static bool authority;
static void* attrTable[82]={};
static void** attrs=attrTable;
static void* __fastcall getAttrs(void*,void*){return &attrs;}
static char __fastcall getFlag(void*,void*,const char*){return authority?1:0;}
static int checks,failures,events,applied;
static void check(bool ok,const char* label){++checks;if(!ok){++failures;printf("FAIL %s\n",label);}}
static float origin[3]={1,2,3};
static float directions[6][3]={{1,0,0},{0,1,0},{0,0,1},{-1,0,0},{0,-1,0},{0,0,-1}};
static BYTE* mockCore;
static BYTE mockProjectile[200]={};
static char __fastcall nativeFire(void*,void*,void*,void*,void* actualOrigin,int,int,int timestamp){
    using Init=int (__thiscall*)(void*,void*,void*,int);
    for(int i=0;i<6;++i){float d[3];memcpy(d,directions[timestamp?(i?0:5):i],12);
        check(((Init)(mockCore+0x612a0))(mockProjectile,actualOrigin,d,timestamp)==1,"native projectile trampoline returns");
        check(!memcmp(d,directions[i],12),"hooked ABI supplies actual origin and paired direction");}
    return 1;
}

struct Fixture {
    Spread spread;
    BYTE weapon[1200]={},projectile[200]={};
    void* sceneTable[73]={};void** scene=sceneTable;
    DWORD count=~6u;
    Fixture(){
        attrTable[81]=(void*)getFlag;sceneTable[72]=(void*)getAttrs;
        *(void**)(weapon+164)=&scene;*(DWORD*)(weapon+888)=14;*(void**)(weapon+932)=&count;
        spread.enable(true);spread.observer=[](const Spread::Event& e){++events;if(e.applied)++applied;};
    }
    void predict(bool success=true,int pellets=6){
        authority=false;spread.begin(weapon,origin,0);
        for(int i=0;i<pellets;++i){float d[3];memcpy(d,directions[i%6],12);spread.projectile(projectile,origin,d,0);check(!memcmp(d,directions[i%6],12),"prediction unchanged");}
        spread.finish(success);
    }
    void replay(bool expected=true,bool wrongFirst=false,int pellets=6){
        authority=true;spread.begin(weapon,origin,123);
        int before=applied;
        for(int i=0;i<pellets;++i){float d[3];memcpy(d,directions[(wrongFirst || i)?0:(pellets-1)%6],12);float original[3];memcpy(original,d,12);
            spread.projectile(projectile,origin,d,123);
            check(!memcmp(d,expected?directions[i%6]:original,12),expected?"authority follows prediction":"rejected burst unchanged");}
        spread.finish(true);check(applied-before==(expected?pellets:0),"all or no pellets applied");
    }
};

int main(){
    {Fixture f;f.predict();f.replay();f.replay(false);}
    {Fixture f;f.spread.enable(false);f.predict();f.replay(false);}
    {Fixture f;f.predict(false);f.replay(false);}
    {Fixture f;f.predict(true,5);f.replay(false);}
    {Fixture f;f.predict(true,7);f.replay(false);}
    {Fixture f;f.predict();f.count=~5u;f.replay(false);}
    {Fixture f;f.predict();*(DWORD*)(f.weapon+888)=17;f.replay(false);}
    {Fixture f;f.predict();f.replay(false,true);}
    {Fixture f;f.predict();Sleep(270);f.replay(false);}
    {Fixture f;f.predict();origin[0]+=1;f.replay(false);origin[0]-=1;}
    {Fixture f;f.predict();*(DWORD*)(f.weapon+188)=1;f.replay(false);}
    {Fixture f;f.predict();*(DWORD*)(f.weapon+888)=0;authority=false;f.spread.begin(f.weapon,origin,0);f.spread.finish(false);*(DWORD*)(f.weapon+888)=14;f.replay(false);}
    {Fixture f;authority=false;f.spread.begin(f.weapon,origin,0);
        for(int i=0;i<6;++i){float d[3]={0,0,1};if(i==2)d[1]=std::numeric_limits<float>::quiet_NaN();f.spread.projectile(f.projectile,origin,d,0);}f.spread.finish(true);f.replay(false);}
    {Fixture f;authority=false;f.spread.begin(f.weapon,origin,0);
        for(int i=0;i<6;++i){float d[3]={0,0,1};f.spread.projectile(f.projectile,origin,d,i==2?123:0);}f.spread.finish(true);f.replay(false);}
    for(DWORD index: {15u,16u,17u,18u}){Fixture f;*(DWORD*)(f.weapon+888)=index;int pellets=index==16?6:8;f.count=~(DWORD)pellets;f.predict(true,pellets);f.replay(true,false,pellets);}
    {Fixture f;f.count=~33u;f.predict();f.replay(false);}
    {Fixture f;
        mockCore=(BYTE*)VirtualAlloc(nullptr,0xa0000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
        check(mockCore!=nullptr,"allocate ABI fixture");if(!mockCore)return 1;
        check(!f.spread.install(mockCore),"mismatched engine prolog rejected");
        const BYTE fireBytes[]={0x55,0x8b,0xec,0x83,0xe4,0xf8,0x8b,0xe5,0x5d,0xe9,0,0,0,0};
        const BYTE bulletBytes[]={0x8b,0x44,0x24,0x08,0x56,0x8b,0xf1,0x5e,0xb8,1,0,0,0,0xc2,0x0c,0};
        memcpy(mockCore+0x978a0,fireBytes,sizeof(fireBytes));memcpy(mockCore+0x612a0,bulletBytes,sizeof(bulletBytes));
        *(DWORD*)(mockCore+0x978a0+10)=(DWORD)((BYTE*)nativeFire-(mockCore+0x978a0+14));
        check(f.spread.install(mockCore),"both native entry hooks installed");
        using Fire=char (__thiscall*)(void*,void*,void*,void*,int,int,int);
        float recoil[3]={std::numeric_limits<float>::quiet_NaN(),0,0};int before=applied;
        authority=false;check(((Fire)(mockCore+0x978a0))(f.weapon,nullptr,recoil,origin,0,0,0)==1,"predicted fire trampoline returns");
        authority=true;check(((Fire)(mockCore+0x978a0))(f.weapon,nullptr,recoil,origin,0,0,123)==1,"authority fire trampoline returns");
        check(applied-before==6,"ABI hook replays entire burst");
        f.spread.restore();
        check(!memcmp(mockCore+0x978a0,fireBytes,6) && !memcmp(mockCore+0x612a0,bulletBytes,7),"restore restores both native prologues");
        check(f.spread.install(mockCore),"reinstall succeeds after restore");
        f.spread.restore();
        VirtualFree(mockCore,0,MEM_RELEASE);mockCore=nullptr;
    }
    check(events>0,"observer used");
    printf("{\"checks\":%d,\"failures\":%d,\"events\":%d,\"applied\":%d}\n",checks,failures,events,applied);
    return failures?1:0;
}
