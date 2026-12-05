#pragma once
#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace reborn {
// Retail PvE only reports a bullet's NPC collision for gm+608 (the local seat).
// Host-owned AI use that same native collision/report path, once on the visible
// host. Logic-only bullets and all guest/human bullets retain retail ownership.
class PveBotFireFix {
    inline static PveBotFireFix* active=nullptr;
    BYTE* core=nullptr;BYTE* system=nullptr;BYTE* visible=nullptr;DWORD mask=0;
    BYTE original[8][7]={};BYTE* trampolines=nullptr;
    unsigned installed=0,depth=0;DWORD humanSeat=0;
    unsigned long routedUpdates=0,nativeHits=0;
    using Update=int (__thiscall*)(void*,DWORD);
    using Damage=void (__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD);
    static constexpr DWORD rvas[]={0x646a0,0x652c0,0x66cc0,0x67a10,0x6a300,0x6bb90,0x6d610,0x3e870};
    static constexpr BYTE lengths[]={7,6,6,7,7,6,6,7};
    static constexpr DWORD handlers[]={0x10d2f6,0,0,0x10d4c1,0x10d5b2,0,0,0x105d38};
    static bool write(BYTE* target,const BYTE* bytes,size_t size){
        DWORD old=0;if(!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&old))return false;
        memcpy(target,bytes,size);VirtualProtect(target,size,old,&old);
        FlushInstructionCache(GetCurrentProcess(),target,size);return true;
    }
    bool owns(BYTE* bullet)const {
        if(!bullet || !system[3132] || *(BYTE**)(bullet+520)!=visible || *(int*)(visible+360)!=6)return false;
        DWORD seat=*(DWORD*)(bullet+188);return seat<16 && (mask&(1u<<seat));
    }
    template<int Index> static int __fastcall update(BYTE* bullet,void*,DWORD dt){
        auto* self=active;auto originalFn=(Update)(self->trampolines+Index*32);
        if(!self->owns(bullet))return originalFn(bullet,dt);
        DWORD previousSeat=*(DWORD*)(self->visible+608),previousReporter=*(DWORD*)(self->system+3100);
        DWORD previousHuman=self->humanSeat;
        if(!self->depth)self->humanSeat=previousSeat;
        ++self->depth;++self->routedUpdates;
        DWORD seat=*(DWORD*)(bullet+188);
        *(DWORD*)(self->visible+608)=seat;*(DWORD*)(self->system+3100)=seat;
        int result=originalFn(bullet,dt);
        *(DWORD*)(self->visible+608)=previousSeat;*(DWORD*)(self->system+3100)=previousReporter;
        --self->depth;self->humanSeat=previousHuman;return result;
    }
    static void __fastcall damage(BYTE* npc,void*,DWORD a2,DWORD a3,DWORD a4,DWORD a5,DWORD a6,DWORD seat,
                                  DWORD a8,DWORD a9,DWORD a10,DWORD a11,DWORD a12,DWORD a13,DWORD a14){
        auto* self=active;DWORD previous=*(DWORD*)(self->visible+608);
        bool botHit=self->depth && seat<16 && (self->mask&(1u<<seat)) && *(BYTE**)(npc+124)==self->visible;
        // Keep native hit-marker ownership on the real human, while the retail
        // CC730 report attributes damage, XP and kills to the firing AI seat.
        if(botHit){*(DWORD*)(self->visible+608)=self->humanSeat;++self->nativeHits;}
        ((Damage)(self->trampolines+7*32))(npc,a2,a3,a4,a5,a6,seat,a8,a9,a10,a11,a12,a13,a14);
        if(botHit)*(DWORD*)(self->visible+608)=previous;
    }
public:
    bool install(BYTE* module,BYTE* gameSystem,BYTE* visibleManager,DWORD botMask,FILE* log){
        if(!botMask)return true;
        if(active || !module || !gameSystem || !visibleManager || *(int*)(visibleManager+360)!=6)return false;
        for(unsigned i=0;i<8;++i){
            BYTE expected[7]={0x6a,0xff,0x68};
            if(handlers[i])*(DWORD*)(expected+3)=(DWORD)(module+handlers[i]);
            else {const BYTE frame[]={0x55,0x8b,0xec,0x83,0xe4,0xf8};memcpy(expected,frame,6);}
            if(memcmp(module+rvas[i],expected,lengths[i]))return false;
        }
        trampolines=(BYTE*)VirtualAlloc(nullptr,8*32,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
        if(!trampolines)return false;
        core=module;system=gameSystem;visible=visibleManager;mask=botMask&0xffffu;
        void* hooks[]={(void*)update<0>,(void*)update<1>,(void*)update<2>,(void*)update<3>,(void*)update<4>,(void*)update<5>,(void*)update<6>,(void*)damage};
        active=this;
        for(unsigned i=0;i<8;++i){
            BYTE* target=module+rvas[i],*stub=trampolines+i*32;
            memcpy(original[i],target,lengths[i]);memcpy(stub,target,lengths[i]);
            stub[lengths[i]]=0xe9;*(DWORD*)(stub+lengths[i]+1)=(DWORD)((target+lengths[i])-(stub+lengths[i]+5));
            BYTE replacement[7];memset(replacement,0x90,sizeof(replacement));replacement[0]=0xe9;
            *(DWORD*)(replacement+1)=(DWORD)((BYTE*)hooks[i]-target-5);
            if(!write(target,replacement,lengths[i])){restore();return false;}
            ++installed;
        }
        FlushInstructionCache(GetCurrentProcess(),trampolines,8*32);
        if(log){fprintf(log,"PVE bot fire installed mask=0x%lX nativeUpdateHooks=7 nativeDamageRouting=1\n",mask);fflush(log);}
        return true;
    }
    void restore(FILE* log=nullptr){
        if(active==this){
            for(unsigned i=0;i<installed;++i)if(!write(core+rvas[i],original[i],lengths[i]))return;
            active=nullptr;installed=0;
        }
        if(trampolines){VirtualFree(trampolines,0,MEM_RELEASE);trampolines=nullptr;}
        if(log && mask && visible){fprintf(log,"PVE bot fire summary updates=%lu nativeNpcHits=%lu depth=%u localSeat=%lu\n",routedUpdates,nativeHits,depth,*(DWORD*)(visible+608));fflush(log);}
        core=nullptr;system=nullptr;visible=nullptr;mask=0;
    }
    ~PveBotFireFix(){restore();}
};
}
