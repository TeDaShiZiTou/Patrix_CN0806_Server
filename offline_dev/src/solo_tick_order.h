#pragma once
#include <windows.h>
#include <string.h>

namespace reborn { namespace solo {
// Both scenes consume one unchanged native delta after local input. This keeps
// variable frame lengths from leaving different firing cooldowns on the host.
class TickOrder {
    using Tick=void (__thiscall*)(void*,int,float);
    inline static TickOrder* active=nullptr;
    BYTE* core=nullptr;
    void* logic=nullptr;
    void** originalTable=nullptr;
    void* shadow[8]={};
    Tick originalTick=nullptr;
    int pendingNow=0;
    float pendingDelta=0;
    bool pending=false;
    static bool code(BYTE* target,const void* bytes,size_t size){
        DWORD old=0;if(!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&old))return false;
        memcpy(target,bytes,size);FlushInstructionCache(GetCurrentProcess(),target,size);
        VirtualProtect(target,size,old,&old);return true;
    }
    static void __fastcall defer(void*,void*,int now,float delta){
        active->pendingNow=now;active->pendingDelta=delta;active->pending=true;
    }
    static void __fastcall input(void* system,void*,float delta){
        TickOrder& order=*active;
        ((void (__thiscall*)(void*,float))(order.core+0xed690))(system,delta);
        if(order.pending){order.pending=false;order.originalTick(order.logic,order.pendingNow,order.pendingDelta);}
    }
public:
    bool install(BYTE* image,void* object){
        const BYTE expected[]={0xe8,0xf2,0xcc,0xff,0xff};
        if(active || !image || !object || memcmp(image+0xf0999,expected,sizeof(expected)))return false;
        core=image;logic=object;originalTable=*(void***)logic;originalTick=(Tick)originalTable[0];
        memcpy(shadow,originalTable,sizeof(shadow));shadow[0]=(void*)defer;
        BYTE call[5]={0xe8};*(DWORD*)(call+1)=(DWORD)((BYTE*)input-(core+0xf099e));
        active=this;*(void***)logic=shadow;
        if(!code(core+0xf0999,call,sizeof(call))){
            *(void***)logic=originalTable;active=nullptr;core=nullptr;logic=nullptr;return false;
        }
        return true;
    }
    void restore(){
        if(active!=this)return;
        if(*(void***)logic==shadow)*(void***)logic=originalTable;
        const BYTE original[]={0xe8,0xf2,0xcc,0xff,0xff};code(core+0xf0999,original,sizeof(original));
        pending=false;active=nullptr;core=nullptr;logic=nullptr;
    }
    ~TickOrder(){restore();}
};
inline TickOrder tickOrder;
} }
